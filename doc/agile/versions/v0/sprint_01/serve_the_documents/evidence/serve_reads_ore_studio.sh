#!/usr/bin/env bash
# Answers every read route of compass serve over a scratch copy of ORE
# Studio's main. The copy is synced into a private PostgreSQL cluster on a
# Unix socket with no TCP port and no autovacuum, so the database keeps the
# planner state the sync leaves until the script runs ANALYZE. Two test runs
# and their notes are recorded through compass.db's writes, played by
# compass-bench campaign. compass serve answers first in local mode, with no
# secret, then on 127.0.0.1 behind a gateway secret. Each route is called
# once, then the refusals: no secret, no view, a view the service does not
# serve, an unknown environment, a parameter the route does not take, and a
# run and a campaign the public view does not see. Then latency: five
# passes of 200 rounds, each round one call of every target in turn, each
# call one curl on a new TCP connection, serial; once as the sync leaves the
# database and once after ANALYZE. After each, pg_stat_statements gives the
# statements' share of those calls, search for "sprint" runs 200 times
# alone to set its time over HTTP against its statement's, and auto_explain
# logs EXPLAIN (ANALYZE, BUFFERS) of every statement of one call per
# target. Last, SIGTERM with two keep-alive connections open, one busy and
# one idle.
# Usage: serve_reads_ore_studio.sh <compass bin dir> <scratch dir holding ore/>
# ore/ holds every .org file of ORE Studio's checkout, with its directories,
# outside build/ and .git/; the script makes it a repository of one commit.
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
autovacuum = off
shared_preload_libraries = 'auto_explain,pg_stat_statements'
pg_stat_statements.track_planning = on
auto_explain.log_min_duration = -1
auto_explain.log_analyze = on
auto_explain.log_buffers = on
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
"$pgbin/psql" -h "$sock" -p 54331 -U compass -d compass -q -c "CREATE EXTENSION pg_stat_statements"
conn="host=$sock port=54331 user=compass dbname=compass"
q() { "$pgbin/psql" -h "$sock" -p 54331 -U compass -d compass -At -v ON_ERROR_STOP=1 -c "$1"; }

if [[ ! -d "$ore/.git" ]]; then
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi
local_org="$(git -C "$ore" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"

echo "== sync"
"$bin_dir/compass" db init -C "$ore" --database "$conn" | sed 's/its connection is in .*/its connection is in <local.org>/'
sed -i '/^#+serve_secret:/d' "$local_org"
"$bin_dir/compass" sync -C "$ore" --environment ore 2>&1 | sed 's/in [0-9]* ms/in <n> ms/'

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

start_serve() {
    "$bin_dir/compass" -C "$ore" serve --listen "127.0.0.1:$port" > "$play/serve.log" 2>&1 &
    server=$!
    for _ in $(seq 50); do
        curl -s -o /dev/null "$url/v1/version" && break
        sleep 0.1
    done
    cat "$play/serve.log"
}
stop_serve() {
    local status=0
    kill -TERM "$server"
    wait "$server" || status=$?
    echo "exit status $status"
    server=""
}

echo "== local mode: no secret, and a request that names no view reads through team"
start_serve
for headers in "" "Compass-View: team" "Compass-View: public" "Host: compass.example.org"; do
    code=$(curl -s -o "$play/body" -w '%{http_code}' ${headers:+-H "$headers"} "$url/v1/ore/runs/$run")
    printf '%s %-26s GET /v1/ore/runs/%s\n    %s\n' "$code" "${headers:-(no header)}" "$run" \
        "$(head -c 160 "$play/body" | tr '\n' ' ')"
done
stop_serve

printf '#+serve_secret: %s\n' "$secret" >> "$local_org"
echo "== serve behind the gateway"
start_serve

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

targets=("/v1/version"
    "/v1/ore/search?q=trade%20lifecycle&limit=10"
    "/v1/ore/search?q=sprint&limit=10"
    "/v1/ore/documents/$document?format=org"
    "/v1/ore/documents/$document")
latencies() {
    local pass round k
    for pass in 1 2 3 4 5; do
        rm -f "$play"/lat.*
        for ((round = 0; round < 200; ++round)); do
            for k in "${!targets[@]}"; do
                curl -s -o /dev/null -w '%{http_code} %{time_total}\n' \
                    -H "Compass-Secret: $secret" -H 'Compass-View: team' \
                    "$url${targets[$k]}" >> "$play/lat.$k"
            done
        done
        echo "pass $pass, load average $(cut -d' ' -f1 /proc/loadavg)"
        for k in "${!targets[@]}"; do
            sort -k2 -n "$play/lat.$k" | awk -v t="${targets[$k]/$document/<document>}" '
                { v[NR] = $2 * 1000; if ($1 != 200) bad++ }
                END { printf "  %-44.44s p50 %6.2f  p95 %6.2f  max %7.2f  not 200: %d\n",
                      t, v[int(NR * 0.5)], v[int(NR * 0.95)], v[NR], bad }'
        done
    done
}
statistics() {
    echo "column statistics in corpus: $(q "SELECT count(*) FROM pg_stats WHERE schemaname = 'corpus'")," \
        "tables analysed: $(q "SELECT count(*) FROM pg_stat_user_tables
                                WHERE last_analyze IS NOT NULL OR last_autoanalyze IS NOT NULL")"
}
# The database's share of the passes: each statement the server ran at
# least 100 times, by pg_stat_statements, with its mean planning and
# execution time.
statements() {
    q "SELECT format('  calls %s  plan %s  exec %s  stddev %s  max %s  %s', lpad(calls::text, 4),
                     to_char(mean_plan_time, '990.00'), to_char(mean_exec_time, '990.00'),
                     to_char(stddev_exec_time, '990.00'), to_char(max_exec_time, '9990.00'),
                     left(regexp_replace(query, '\s+', ' ', 'g'), 60))
       FROM pg_stat_statements
       WHERE dbid = (SELECT oid FROM pg_database WHERE datname = 'compass') AND calls >= 100
       ORDER BY mean_exec_time DESC"
}
# search "sprint" alone, 200 calls: the time over HTTP against the
# database's time for the search statement.
sprint_alone() {
    q "SELECT pg_stat_statements_reset()" > /dev/null
    for _ in $(seq 200); do
        curl -s -o /dev/null -w '%{http_code} %{time_total}\n' \
            -H "Compass-Secret: $secret" -H 'Compass-View: team' "$url${targets[2]}"
    done | sort -k2 -n | awk '
        { v[NR] = $2 * 1000; sum += v[NR]; if ($1 != 200) bad++ }
        END { printf "  over HTTP: mean %6.2f  p50 %6.2f  p95 %6.2f  max %7.2f  not 200: %d\n",
              sum / NR, v[int(NR * 0.5)], v[int(NR * 0.95)], v[NR], bad }'
    echo "  in the database:"
    statements | grep websearch
}
# One call of every target with auto_explain on, then every statement of
# more than half a millisecond, slowest first, with its plan.
explained() {
    local mark k
    q "ALTER SYSTEM SET auto_explain.log_min_duration = 0" > /dev/null
    q "SELECT pg_reload_conf()" > /dev/null
    sleep 1
    mark=$(wc -l < "$pg/server.log")
    for k in "${!targets[@]}"; do
        echo "call: ${targets[$k]}"
        curl -s -o /dev/null -H "Compass-Secret: $secret" -H 'Compass-View: team' \
            "$url${targets[$k]}"
        sleep 0.2
        tail -n "+$((mark + 1))" "$pg/server.log" | python3 -I -c '
import re, sys
plans, cur = [], None
for line in sys.stdin:
    m = re.search(r"LOG:  duration: ([0-9.]+) ms  plan:", line)
    if m:
        cur = [float(m.group(1)), []]
        plans.append(cur)
    elif cur is not None and line[:1] in ("\t", " "):
        cur[1].append(line.rstrip())
    else:
        cur = None
print("  %d statements, %.2f ms in all" % (len(plans), sum(p[0] for p in plans)))
for ms, body in sorted(plans, key=lambda p: -p[0]):
    if ms < 0.5:
        continue
    print("  statement of %.2f ms" % ms)
    for l in body:
        print("    " + l.strip("\t"))
'
        mark=$(wc -l < "$pg/server.log")
    done
    q "ALTER SYSTEM RESET auto_explain.log_min_duration" > /dev/null
    q "SELECT pg_reload_conf()" > /dev/null
    sleep 1
}

echo "== latency, milliseconds, on $(nproc) cores"
echo "-- as the sync leaves the database"
statistics
q "SELECT pg_stat_statements_reset()" > /dev/null
latencies
echo "-- statements of those passes, milliseconds each"
statements
echo "-- search for sprint alone, as the sync leaves the database, load average $(cut -d' ' -f1 /proc/loadavg)"
sprint_alone
echo "-- auto_explain, as the sync leaves the database"
explained
q "ANALYZE" > /dev/null
echo "-- after ANALYZE"
statistics
q "SELECT pg_stat_statements_reset()" > /dev/null
latencies
echo "-- statements of those passes, milliseconds each"
statements
echo "-- search for sprint alone, after ANALYZE, load average $(cut -d' ' -f1 /proc/loadavg)"
sprint_alone
echo "-- auto_explain, after ANALYZE"
explained

echo "== SIGTERM with two keep-alive connections open"
# Both connections are answered once before SIGTERM. After it, the first
# asks again and a new connection is tried; the second stays idle until
# the server closes it.
python3 -I -c '
import http.client, os, sys, time
port, secret, ready, go = int(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4]
h = {"Compass-Secret": secret, "Compass-View": "team"}
def ask(c):
    c.request("GET", "/v1/version", headers=h)
    r = c.getresponse(); r.read()
    return "%d, Connection: %s" % (r.status, r.getheader("Connection") or "(none)")
busy = http.client.HTTPConnection("127.0.0.1", port)
idle = http.client.HTTPConnection("127.0.0.1", port)
print("before SIGTERM, the first connection:", ask(busy))
print("before SIGTERM, the second connection:", ask(idle))
open(ready, "w").close()
while not os.path.exists(go):
    time.sleep(0.01)
start = time.monotonic()
time.sleep(0.2)
print("after SIGTERM, the first connection:", ask(busy))
try:
    print("after SIGTERM, a new connection:", ask(http.client.HTTPConnection("127.0.0.1", port, timeout=2)))
except OSError as e:
    print("after SIGTERM, a new connection:", type(e).__name__)
idle.sock.settimeout(30)
try:
    how = "closed" if idle.sock.recv(1) == b"" else "sent data on"
except OSError as e:
    how = type(e).__name__ + " on"
print("the server %s the idle second connection %.1f s after SIGTERM" % (how, time.monotonic() - start))
' "$port" "$secret" "$play/ready" "$play/go" &
client=$!
until [[ -e "$play/ready" ]]; do sleep 0.05; done
signalled=$(date +%s%N)
kill -TERM "$server"
touch "$play/go"
status=0
wait "$server" || status=$?
elapsed=$(( ($(date +%s%N) - signalled) / 100000000 ))
echo "the server exited $((elapsed / 10)).$((elapsed % 10)) s after SIGTERM, exit status $status"
server=""
wait "$client"
cat "$play/serve.log"
