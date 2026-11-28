#!/usr/bin/env bash
# Answers every read route of compass serve over a scratch copy of ORE
# Studio's main. The copy is synced into a private PostgreSQL cluster on a
# Unix socket with no TCP port, two test runs and their notes are recorded
# through compass.db's writes, played by compass-bench campaign, and
# compass serve answers on 127.0.0.1 behind a gateway secret. Each route is
# called once, then the refusals: no secret, no view, a view the service
# does not serve, an unknown environment, a parameter the route does not
# take, and a run and a campaign the public view does not see. Last, the
# latency of search and get_document over 200 calls each, on the database
# as the sync leaves it and again once ANALYZE has given the planner its
# statistics, and SIGTERM.
# Usage: serve_reads_ore_studio.sh <compass bin dir> <scratch dir holding ore/>
set -euo pipefail
bin_dir="$1"
S="$2"
pgbin=/usr/lib/postgresql/18/bin
pg="$S/pg"
ore="$S/ore"
play="$S/play"
port=18080
url="http://127.0.0.1:$port"
secret=evidence-secret

rm -rf "${pg:?}" "${play:?}"
mkdir -p "$play"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54331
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
"$pgbin/createdb" -h "$sock" -p 54331 -U compass compass
conn="host=$sock port=54331 user=compass dbname=compass"
q() { "$pgbin/psql" -h "$sock" -p 54331 -U compass -d compass -At -v ON_ERROR_STOP=1 -c "$1"; }

if [[ ! -d "$ore/.git" ]]; then
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi

echo "== sync"
"$bin_dir/compass" db init -C "$ore" --database "$conn"
"$bin_dir/compass" sync -C "$ore" --environment ore 2>&1 | sed 's/in [0-9]* ms/in <n> ms/'
printf '#+serve_secret: %s\n' "$secret" >> "$(git -C "$ore" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"

# Two scenarios of one story of ORE Studio, with their steps.
mapfile -t picked < <(q "SELECT sc.org_id || ' ' || (SELECT count(*) FROM test.step st
                              WHERE st.hash = sc.hash)
  FROM test.scenario sc JOIN corpus.placement p ON p.hash = sc.hash
  WHERE sc.story_id IN (SELECT story_id FROM test.scenario GROUP BY story_id
                        HAVING count(*) > 1)
  ORDER BY sc.story_id, p.path LIMIT 2")
read -r a na <<< "${picked[0]}"
read -r b nb <<< "${picked[1]}"
{
    echo "start $a ana"
    for ((i = 0; i < na; ++i)); do echo "step $i pass"; done
    echo "finish"
    echo "start $b ben"
    echo "step 0 fail The tenant list is empty."
    echo "note defect $b 0 The tenant list is empty after provisioning."
    echo "note question - - Which tenant should a tester provision?"
} > "$play/script.txt"
"$bin_dir/compass-bench" campaign "$conn" --environment ore \
    --script "$play/script.txt" --note-kinds defect,question > /dev/null
run=$(q "SELECT min(id) FROM activity.run")
campaign=$(q "SELECT min(id) FROM activity.campaign")
document=$(q "SELECT d.org_id FROM corpus.document d JOIN corpus.placement p ON p.hash = d.hash
              WHERE d.type = 'knowledge' AND d.org_id IS NOT NULL ORDER BY p.path LIMIT 1")
echo "run $run, campaign $campaign, document $document"

echo "== serve"
"$bin_dir/compass" -C "$ore" serve --listen "127.0.0.1:$port" > "$play/serve.log" 2>&1 &
server=$!
for _ in $(seq 50); do
    curl -s -o /dev/null "$url/v1/version" && break
    sleep 0.1
done
cat "$play/serve.log"

get() {
    local view="$1" target="$2"
    local headers=(-H "Compass-Secret: $secret")
    [[ -n "$view" ]] && headers+=(-H "Compass-View: $view")
    curl -s -o "$play/body" -w '%{http_code}' "${headers[@]}" "$url$target"
}
show() {
    local view="$1" target="$2"
    local code
    code=$(get "$view" "$target")
    printf '%s %-8s GET %s\n    %s\n' "$code" "${view:-(none)}" "$target" \
        "$(head -c 240 "$play/body" | tr '\n' ' ')"
}

echo "== every read route, through the team view"
for target in /v1/version /v1/environments /v1/catalogue \
    "/v1/ore/search?q=trade%20lifecycle&limit=2" \
    "/v1/ore/search?q=trade&tag=knowledge&tag=domain&limit=1" \
    "/v1/ore/facets?q=trade&facet_keyword=type" \
    "/v1/ore/documents?type=story&limit=2" \
    "/v1/ore/documents/$document?format=org" \
    "/v1/ore/documents/$document" \
    "/v1/ore/documents/$document/backlinks" \
    /v1/ore/sprint /v1/ore/testing \
    "/v1/ore/runs/$run" "/v1/ore/campaigns/$campaign/notes"; do
    show team "$target"
done

echo "== the catalogue states list parameters as arrays"
get team /v1/catalogue > /dev/null
python3 -I -c '
import json, sys
routes = json.load(open(sys.argv[1]))["routes"]
for r in routes:
    for p in r["query_params"]:
        if p["type"] == "array":
            print(r["tool"], p["name"], p["type"], p.get("items"))
' "$play/body" | sort | uniq

echo "== refusals"
printf '%s no secret\n' "$(curl -s -o "$play/body" -w '%{http_code}' -H 'Compass-View: team' "$url/v1/environments")"
cat "$play/body"; echo
show "" /v1/environments
show secret-club /v1/environments
show team /v1/nowhere/documents
show team "/v1/ore/documents?colour=red"
show public "/v1/ore/runs/$run"
show public "/v1/ore/campaigns/$campaign/notes"

echo "== latency, 200 calls each, milliseconds"
latency() {
    local target="$1"
    for _ in $(seq 200); do
        curl -s -o /dev/null -w '%{time_total}\n' -H "Compass-Secret: $secret" \
            -H 'Compass-View: team' "$url$target"
    done | sort -n | awk -v t="$target" '{ v[NR] = $1 * 1000 }
        END { printf "%-48s p50 %6.2f  p95 %6.2f  max %6.2f\n", t, v[int(NR * 0.5)],
              v[int(NR * 0.95)], v[NR] }'
}
latencies() {
    latency "/v1/ore/search?q=trade%20lifecycle&limit=10"
    latency "/v1/ore/search?q=sprint&limit=10"
    latency "/v1/ore/documents/$document?format=org"
    latency "/v1/ore/documents/$document"
}
echo "-- as the sync leaves the database"
latencies
q "ANALYZE" > /dev/null
echo "-- after ANALYZE"
latencies

echo "== SIGTERM"
kill -TERM "$server"
wait "$server" && echo "exit status 0"
server=""
cat "$play/serve.log"
