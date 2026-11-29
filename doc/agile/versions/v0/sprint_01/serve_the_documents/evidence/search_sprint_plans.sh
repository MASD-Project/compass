#!/usr/bin/env bash
# Times search_documents' statement for "sprint" with and without planner
# statistics under the same load. ORE Studio's main is synced into two
# databases of one private cluster, on a Unix socket with no TCP port and
# no autovacuum, and only the second is analysed. compass serve answers one
# search on the second so the server log holds the statement's text. Then
# the statement runs 100 times in each database, alternating, each run a
# new psql session that plans it with its parameters as the server does,
# timed by EXPLAIN (ANALYZE, TIMING OFF). One EXPLAIN (ANALYZE) per
# database shows the plan.
# Usage: search_sprint_plans.sh <compass bin dir> <scratch dir holding ore/>
# ore/ holds every .org file of ORE Studio's checkout, with its directories,
# outside build/ and .git/; the script makes it a repository of one commit.
set -euo pipefail
bin_dir="$1"
S="$2"
pgbin=/usr/lib/postgresql/18/bin
pg="$S/pg-sprint"
ore="$S/ore"
play="$S/play-sprint"
port=18082
url="http://127.0.0.1:$port"

rm -rf "${pg:?}" "${play:?}"
mkdir -p "$play"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54335
unix_socket_directories = '$sock'
autovacuum = off
EOF
"$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start
server=""
stop_all() {
    [[ -n "$server" ]] && kill "$server" 2> /dev/null || true
    "$pgbin/pg_ctl" -D "$pg/data" -m fast -t 300 -w -s stop || true
    rm -rf "${sock:?}"
}
trap stop_all EXIT
q() { "$pgbin/psql" -h "$sock" -p 54335 -U compass -d "$1" -At -v ON_ERROR_STOP=1 -c "$2"; }

if [[ ! -d "$ore/.git" ]]; then
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi
local_org="$(git -C "$ore" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"

for db in unanalysed analysed; do
    "$pgbin/createdb" -h "$sock" -p 54335 -U compass "$db"
    "$bin_dir/compass" db init -C "$ore" --database "host=$sock port=54335 user=compass dbname=$db" > /dev/null
    sed -i '/^#+serve_secret:/d' "$local_org"
    "$bin_dir/compass" sync -C "$ore" --environment ore 2>&1 | sed 's/in [0-9]* ms/in <n> ms/'
done
q analysed "ANALYZE" > /dev/null
for db in unanalysed analysed; do
    echo "$db: column statistics in corpus $(q "$db" "SELECT count(*) FROM pg_stats WHERE schemaname = 'corpus'")"
done

q analysed "ALTER DATABASE analysed SET log_statement = 'all'" > /dev/null
mark=$(wc -l < "$pg/server.log")
"$bin_dir/compass" -C "$ore" serve --listen "127.0.0.1:$port" > "$play/serve.log" 2>&1 &
server=$!
for _ in $(seq 50); do
    curl -s -o /dev/null "$url/v1/version" && break
    sleep 0.1
done
echo "search over HTTP on analysed: $(curl -s -o /dev/null -w '%{http_code}' "$url/v1/ore/search?q=sprint&limit=10")"
kill -TERM "$server"
wait "$server" || true
cat "$play/serve.log"
server=""
q analysed "ALTER DATABASE analysed RESET log_statement" > /dev/null

# The statement as the server sent it, from the log: the line that executes
# it and the tab-indented lines that continue it.
statement=$(tail -n "+$((mark + 1))" "$pg/server.log" | python3 -I -c '
import sys
lines, out = sys.stdin.read().split("\n"), None
for i, line in enumerate(lines):
    head, sep, text = line.partition("execute <unnamed>: ")
    if sep and text.startswith("WITH q AS"):
        out = [text]
        for more in lines[i + 1:]:
            if not more.startswith("\t"):
                break
            out.append(more[1:])
        break
print("\n".join(out))
')
environment=$(q analysed "SELECT id FROM corpus.environment WHERE name = 'ore'")
{
    echo "SET plan_cache_mode = force_custom_plan;"
    echo "PREPARE search AS $statement;"
} > "$play/prepare.sql"
arguments="('english', 'sprint', '{0.1,0.2,0.4,1}', '2', '{}', '$environment', '10', '0')"
echo "EXPLAIN (ANALYZE, TIMING OFF) EXECUTE search$arguments;" > "$play/timed.sql"
echo "EXPLAIN (ANALYZE) EXECUTE search$arguments;" > "$play/explain.sql"
echo "100 runs in each database, alternating, load average $(cut -d' ' -f1 /proc/loadavg) at the start"
for _ in $(seq 100); do
    for db in unanalysed analysed; do
        cat "$play/prepare.sql" "$play/timed.sql" |
            "$pgbin/psql" -h "$sock" -p 54335 -U compass -d "$db" -At -q -v ON_ERROR_STOP=1 |
            sed -n 's/^\(Planning\|Execution\) Time: \(.*\) ms$/\1 \2/p' >> "$play/$db.times"
    done
done
echo "load average $(cut -d' ' -f1 /proc/loadavg) at the end; milliseconds per run"
for db in unanalysed analysed; do
    python3 -I -c '
import statistics, sys
db, times = sys.argv[1], {"Planning": [], "Execution": []}
for line in open(sys.argv[2]):
    kind, ms = line.split()
    times[kind].append(float(ms))
for kind, v in times.items():
    q = statistics.quantiles(v, n=4)
    print("%-10s %-9s runs %d  median %7.2f  quartiles %7.2f %7.2f  min %7.2f  max %8.2f"
          % (db, kind.lower(), len(v), statistics.median(v), q[0], q[2], min(v), max(v)))
' "$db" "$play/$db.times"
done
for db in unanalysed analysed; do
    echo "== EXPLAIN (ANALYZE) on $db"
    cat "$play/prepare.sql" "$play/explain.sql" |
        "$pgbin/psql" -h "$sock" -p 54335 -U compass -d "$db" -At -q -v ON_ERROR_STOP=1 | sed 's/^/  /'
done
