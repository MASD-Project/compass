#!/usr/bin/env bash
# Drives a whole test campaign through compass serve's write routes over a
# scratch copy of ORE Studio's main. The copy is synced into a private
# PostgreSQL cluster on a Unix socket with no TCP port, and compass serve
# answers on 127.0.0.1 behind a gateway secret. curl sends the gateway's
# headers: it starts a run as an agent acting for ana, records each step,
# attaches a screenshot of 2 MiB, adds a note, has ben address it, and
# finishes the run. Then the activity.action rows, the refusals (no subject,
# a wrong secret, a blank subject, a finished run, an unknown note kind), and
# compass test export of the campaign.
# Usage: serve_writes_ore_studio.sh <compass bin dir> <scratch dir holding ore/>
set -euo pipefail
bin_dir="$1"
S="$2"
pgbin=/usr/lib/postgresql/18/bin
pg="$S/pg"
ore="$S/ore"
play="$S/play"
pgport=54332
port=18081
url="http://127.0.0.1:$port"
secret=evidence-secret

rm -rf "${pg:?}" "${play:?}"
mkdir -p "$play"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = $pgport
unix_socket_directories = '$sock'
EOF
"$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start
server=""
stop_all() {
    [[ -n "$server" ]] && kill "$server" 2> /dev/null || true
    "$pgbin/pg_ctl" -D "$pg/data" -m fast -w -s stop || true
    rm -rf "${sock:?}"
}
trap stop_all EXIT
"$pgbin/createdb" -h "$sock" -p $pgport -U compass compass
conn="host=$sock port=$pgport user=compass dbname=compass"
q() { "$pgbin/psql" -h "$sock" -p $pgport -U compass -d compass -At -v ON_ERROR_STOP=1 -c "$1"; }

if [[ ! -d "$ore/.git" ]]; then
    printf '\n* Note kinds\n\n| kind | meaning |\n|------+---------|\n| defect | The product is wrong. |\n| question | The tester needs an answer. |\n' \
        >> "$ore/.compass.org"
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi

echo "== sync"
"$bin_dir/compass" db init -C "$ore" --database "$conn"
"$bin_dir/compass" db status -C "$ore" 2>&1 | head -3
"$bin_dir/compass" sync -C "$ore" --environment ore 2>&1 | sed 's/in [0-9]* ms/in <n> ms/'
local_org="$(git -C "$ore" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"
grep -q '^#+serve_secret:' "$local_org" || printf '#+serve_secret: %s\n' "$secret" >> "$local_org"

read -r scenario steps < <(q "SELECT sc.org_id, (SELECT count(*) FROM test.step st WHERE st.hash = sc.hash)
  FROM test.scenario sc JOIN corpus.placement p ON p.hash = sc.hash
  WHERE sc.story_id IS NOT NULL AND (SELECT count(*) FROM test.step st WHERE st.hash = sc.hash) >= 2
  ORDER BY p.path LIMIT 1" | tr '|' ' ')
echo "scenario $scenario, $steps steps"

echo "== serve"
"$bin_dir/compass" -C "$ore" serve --listen "127.0.0.1:$port" > "$play/serve.log" 2>&1 &
server=$!
for _ in $(seq 50); do
    curl -s -o /dev/null "$url/v1/version" && break
    sleep 0.1
done
cat "$play/serve.log"

# call <method> <target> <body file or -> <subject> [actor] [secret]
call() {
    local method="$1" target="$2" body="$3" subject="$4" actor="${5:-}" key="${6:-$secret}"
    local args=(-s -o "$play/body" -w '%{http_code}' -X "$method"
        -H "Compass-Secret: $key" -H 'Compass-View: team')
    [[ -n "$subject" ]] && args+=(-H "Compass-Subject: $subject")
    [[ -n "$actor" ]] && args+=(-H "Compass-Actor: $actor")
    [[ "$body" != - ]] && args+=(-H 'Content-Type: application/json' --data-binary "@$body")
    local code
    code=$(curl "${args[@]}" "$url$target")
    printf '%s %-6s %s as %s%s\n    %s\n' "$code" "$method" "$target" "${subject:-(nobody)}" \
        "${actor:+ by $actor}" "$(head -c 300 "$play/body" | tr '\n' ' ')"
}
json() { python3 -I -c 'import json, sys; print(json.dumps(dict(a.split("=", 1) for a in sys.argv[2:])), end="")' _ "$@"; }
field() { python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1]))[sys.argv[2]])' "$play/body" "$1"; }

echo "== a whole campaign, through the gateway's headers"
agent=agent:G-42
json scenario_id="$scenario" > "$play/start.json"
call POST /v1/ore/runs "$play/start.json" ana "$agent"
run=$(field run)
campaign=$(field campaign)
for ((i = 0; i < steps; ++i)); do
    if ((i == 1)); then
        json outcome=fail notes="The tenant list is empty." > "$play/step.json"
    else
        json outcome=pass > "$play/step.json"
    fi
    call PUT "/v1/ore/runs/$run/steps/$i" "$play/step.json" ana "$agent"
done
python3 -I - "$run" "$play/attach.json" <<'EOF'
import base64, json, struct, sys, zlib
# A PNG of 2 MiB: an 8-byte signature and a single IDAT of incompressible
# noise, so the body is past the server's 1 MiB default and under the
# route's 16 MiB.
noise = bytes((i * 2654435761 >> 13) & 0xFF for i in range(2 * 1024 * 1024))
def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 0, 0, 0, 0)) \
    + chunk(b"IDAT", noise) + chunk(b"IEND", b"")
json.dump({"run": int(sys.argv[1]), "step_ord": 1, "media_type": "image/png",
           "bytes": base64.b64encode(png).decode(), "caption": "The empty tenant list"},
          open(sys.argv[2], "w"))
EOF
echo "attach body: $(stat -c %s "$play/attach.json") bytes"
call POST /v1/ore/attachments "$play/attach.json" ana "$agent"
json scenario_id="$scenario" kind=defect text="The tenant list is empty after provisioning." \
    > "$play/note.json"
python3 -I -c 'import json, sys; d = json.load(open(sys.argv[1])); d["step_ord"] = 1; json.dump(d, open(sys.argv[1], "w"))' "$play/note.json"
call POST "/v1/ore/campaigns/$campaign/notes" "$play/note.json" ana "$agent"
note=$(field note)
json reply="Seeded the tenants; please retest." > "$play/address.json"
call PATCH "/v1/ore/notes/$note" "$play/address.json" ben
call POST "/v1/ore/runs/$run/finish" - ana
call GET "/v1/ore/runs/$run" - ana

echo "== activity.action"
q "SELECT id, to_char(at, 'HH24:MI:SS'), operation, subject, coalesce(actor, '-'),
          coalesce(run::text, '-'), coalesce(note::text, '-'), coalesce(step_ord::text, '-'),
          coalesce(left(encode(attachment, 'hex'), 12), '-')
   FROM activity.action ORDER BY id" | sed 's/^/    /'
echo "    run.tester $(q "SELECT tester FROM activity.run WHERE id = $run");" \
    "note.author $(q "SELECT author FROM activity.note WHERE id = $note");" \
    "note.addressed_by $(q "SELECT addressed_by FROM activity.note WHERE id = $note")"

echo "== refusals"
before=$(q "SELECT count(*) FROM activity.action")
call POST /v1/ore/runs "$play/start.json" ""
call POST /v1/ore/runs "$play/start.json" ana "" wrong-secret
call POST /v1/ore/runs "$play/start.json" " "
call PUT "/v1/ore/runs/$run/steps/0" "$play/step.json" ana
json kind=rant text="Unknown kind." > "$play/rant.json"
call POST "/v1/ore/campaigns/$campaign/notes" "$play/rant.json" ana
call PATCH "/v1/ore/notes/$note" "$play/address.json" ana
call PUT "/v1/ore/runs/999999/steps/0" "$play/step.json" ana
echo "activity.action rows before the refusals $before, after $(q "SELECT count(*) FROM activity.action")"

kill -TERM "$server"
wait "$server" || true
server=""

echo "== compass test export"
"$bin_dir/compass" test export -C "$ore" --environment ore
page=$(git -C "$ore" status --porcelain --untracked-files=all | awk '/test_campaign_[0-9]*\.org$/ { print $2 }')
echo "-- $page, the run and the note"
awk '/^\*\*\* Run /,/^\| Outcome/' "$ore/$page"
awk '/^\*\*\* DONE Note /,/^#\+begin_example/' "$ore/$page"
git -C "$ore" status --porcelain --untracked-files=all
