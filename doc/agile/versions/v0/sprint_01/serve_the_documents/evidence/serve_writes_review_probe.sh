#!/usr/bin/env bash
# Review probe for PR 205: a private cluster on a Unix socket (no TCP), a
# tiny repository, compass serve in local mode (no gateway secret).
# Usage: probe.sh <compass bin dir> <scratch dir>
set -uo pipefail
bin="$1"
S="$2"
pgbin=/usr/lib/postgresql/18/bin
pgport=54361
port=18161
url="http://127.0.0.1:$port"
rm -rf "${S:?}/pg" "${S:?}/repo" "${S:?}/play"
mkdir -p "$S/play" "$S/repo/doc/s1"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$S/pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
printf "listen_addresses = ''\nport = %s\nunix_socket_directories = '%s'\n" "$pgport" "$sock" >> "$S/pg/data/postgresql.conf"
"$pgbin/pg_ctl" -D "$S/pg/data" -l "$S/pg/server.log" -w -s start
server=""
stop_all() {
    [[ -n "$server" ]] && kill "$server" 2> /dev/null
    "$pgbin/pg_ctl" -D "$S/pg/data" -m fast -w -s stop; rm -rf "${sock:?}"
}
trap stop_all EXIT
"$pgbin/createdb" -h "$sock" -p $pgport -U compass compass
conn="host=$sock port=$pgport user=compass dbname=compass"
q() { "$pgbin/psql" -h "$sock" -p $pgport -U compass -d compass -At -c "$1"; }

R="$S/repo"
printf ':PROPERTIES:\n:ID: STORY-1\n:END:\n#+title: Story: One\n#+type: story\n' > "$R/doc/s1/story.org"
printf ':PROPERTIES:\n:ID: SC-1\n:END:\n#+title: Test Scenario: A\n#+type: test_scenario\n\n* Scenario Info\n\n| Field | Value |\n|-------+-------|\n| Parent story | [[id:STORY-1][Story: One]] |\n\n* Steps\n\n** Log in\n\n- Sign in.\n\n** Open\n\n- Open it.\n' > "$R/doc/s1/scenario_a.org"
printf ':PROPERTIES:\n:ID: CFG-1\n:END:\n#+title: Compass configuration\n#+type: meta\n\n* Note kinds\n\n| kind | meaning |\n|------+---------|\n| defect | Wrong. |\n' > "$R/.compass.org"
git -C "$R" init -q
git -C "$R" add -A
git -C "$R" -c user.name=probe -c user.email=probe@localhost commit -q -m snapshot
"$bin/compass" db init -C "$R" --database "$conn" 2>&1 | tail -1
"$bin/compass" sync -C "$R" --environment main 2>&1 | tail -1
"$bin/compass" -C "$R" serve --listen "127.0.0.1:$port" > "$S/play/serve.log" 2>&1 &
server=$!
for _ in $(seq 100); do curl -s -o /dev/null "$url/v1/version" && break; sleep 0.1; done
cat "$S/play/serve.log"

echo "== 1. a cross-site form post, as a browser sends it: no Compass header, text/plain, a foreign Origin"
curl -s -w '\n%{http_code}\n' -X POST "$url/v1/main/runs" \
    -H 'Origin: https://evil.example' -H 'Sec-Fetch-Site: cross-site' \
    -H 'Content-Type: text/plain;charset=UTF-8' --data-binary '{"scenario_id":"SC-1"}' | cut -c1-200
q "SELECT operation, subject, coalesce(actor,'-'), run FROM activity.action"
echo "== 1c. each part alone: a foreign Origin; Sec-Fetch-Site cross-site; same-site; Origin null; another local port; text/plain; JSON from this origin"
for h in 'Origin: https://evil.example' 'Sec-Fetch-Site: cross-site' 'Sec-Fetch-Site: same-site' \
         'Origin: null' "Origin: http://127.0.0.1:3000"; do
    curl -s -o /dev/null -w "$h -> %{http_code}\n" -X POST "$url/v1/main/runs" -H "$h" \
        -H 'Content-Type: application/json' --data-binary '{"scenario_id":"SC-1"}'
done
curl -s -w ' text/plain -> %{http_code}\n' -X POST "$url/v1/main/runs" \
    -H 'Content-Type: text/plain' --data-binary '{"scenario_id":"SC-1"}'
curl -s -o /dev/null -w "Origin: $url, JSON -> %{http_code}\n" -X POST "$url/v1/main/runs" \
    -H "Origin: $url" -H 'Sec-Fetch-Site: same-origin' \
    -H 'Content-Type: application/json' --data-binary '{"scenario_id":"SC-1"}'
curl -s -w ' sync from evil -> %{http_code}\n' -X POST "$url/v1/main/sync" \
    -H 'Origin: https://evil.example' -H 'Content-Type: text/plain' | cut -c1-200
q "SELECT operation || ' ' || count(*) FROM activity.action GROUP BY operation"
echo "== 1b. the same with a forged Compass-Subject and Compass-Actor (not a simple request; curl only)"
curl -s -o /dev/null -w '%{http_code}\n' -X POST "$url/v1/main/runs" -H 'Compass-View: team' \
    -H 'Compass-Subject: someone else' -H 'Compass-Actor: agent:forged' \
    -H 'Content-Type: application/json' --data-binary '{"scenario_id":"SC-1"}'
q "SELECT operation, subject, coalesce(actor,'-'), run FROM activity.action ORDER BY id DESC LIMIT 1"

echo "== 2. sixteen finish_run calls at once on run 1"
for i in 0 1; do
    curl -s -o /dev/null -w '%{http_code} ' -X PUT "$url/v1/main/runs/1/steps/$i" \
        -H 'Content-Type: application/json' --data-binary '{"outcome":"pass"}'
done
echo
for _ in $(seq 16); do
    curl -s -o /dev/null -w '%{http_code}\n' -X POST "$url/v1/main/runs/1/finish" \
        -H 'Content-Type: application/json' --data-binary '{}' &
done > "$S/play/finish.codes"
wait $(jobs -p | grep -v "^$server$") 2> /dev/null
sort "$S/play/finish.codes" | uniq -c
q "SELECT count(*) || ' finish_run actions' FROM activity.action WHERE operation = 'finish_run'"

echo "== 3. sixteen address_note calls at once on one note"
curl -s -w '\n' -X POST "$url/v1/main/campaigns/1/notes" -H 'Content-Type: application/json' \
    --data-binary '{"kind":"defect","text":"x"}'
for _ in $(seq 16); do
    curl -s -o /dev/null -w '%{http_code}\n' -X PATCH "$url/v1/main/notes/1" \
        -H 'Content-Type: application/json' --data-binary '{"reply":"done"}' &
done > "$S/play/address.codes"
wait $(jobs -p | grep -v "^$server$") 2> /dev/null
sort "$S/play/address.codes" | uniq -c
q "SELECT count(*) || ' address_note actions' FROM activity.action WHERE operation = 'address_note'"

echo "== 4. bytes that are no image, declared image/png; and bad base64"
html=$(printf '<html><script>alert(1)</script></html>' | base64 -w0)
curl -s -w '\n%{http_code}\n' -X POST "$url/v1/main/attachments" -H 'Content-Type: application/json' \
    --data-binary "{\"run\":1,\"media_type\":\"image/png\",\"bytes\":\"$html\"}"
curl -s -w '\n%{http_code}\n' -X POST "$url/v1/main/attachments" -H 'Content-Type: application/json' \
    --data-binary '{"run":1,"media_type":"image/png","bytes":"AAA"}' | cut -c1-200
curl -s -w '\n%{http_code}\n' -X POST "$url/v1/main/attachments" -H 'Content-Type: application/json' \
    --data-binary '{"run":1,"media_type":"image/png","bytes":"AA=A"}' | cut -c1-200

echo "== 5. a 17 MiB body to the attachment route"
head -c 17825792 /dev/zero | tr '\0' 'A' > "$S/play/big"
curl -s -o /dev/null -w '%{http_code}\n' -X POST "$url/v1/main/attachments" \
    -H 'Content-Type: application/json' --data-binary "@$S/play/big"

echo "== 6. the database restarts under idle pooled connections; then writes, no read between"
"$pgbin/pg_ctl" -D "$S/pg/data" -m fast -w -s restart
for _ in $(seq 20); do
    curl -s -o /dev/null -w '%{http_code}\n' -X POST "$url/v1/main/runs" \
        -H 'Content-Type: application/json' --data-binary '{"scenario_id":"SC-1"}'
done | uniq -c
q "SELECT count(*) || ' runs' FROM activity.run"

echo "== 7. the action rows, and rows a refusal left"
q "SELECT operation, count(*) FROM activity.action GROUP BY 1 ORDER BY 1"
q "SELECT 'runs without a start_run action: ' || count(*) FROM activity.run r WHERE NOT EXISTS (SELECT 1 FROM activity.action a WHERE a.run = r.id AND a.operation = 'start_run')"
tail -5 "$S/play/serve.log"
