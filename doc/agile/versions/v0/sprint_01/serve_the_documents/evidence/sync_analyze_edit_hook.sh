#!/usr/bin/env bash
# Times the one-file sync of the edit hook for two builds of compass on one
# database, so the planner state is the same for both and the difference is
# the builds' own. The after build syncs a scratch copy of ORE Studio's main
# into a private PostgreSQL cluster on a Unix socket, autovacuum off, which
# leaves every table analysed; then each round runs the hook once with each
# build, the order flipping each round. Prints each build's times, their
# median and quartiles, and the load average.
# Usage: sync_analyze_edit_hook.sh <before bin dir> <after bin dir>
#            <scratch dir holding ore/> [rounds]
set -euo pipefail
before=$(realpath "$1")
after=$(realpath "$2")
S=$(realpath "$3")
rounds="${4:-30}"
pgbin=/usr/lib/postgresql/18/bin
ore="$S/ore"
pg="$S/pg-hook"
target=doc/agile/versions/v0/sprint_30/see_the_market_as_vendor_quotes/scenario_watch_the_vendors_quotes.org
load() { cut -d' ' -f1 /proc/loadavg; }

rm -rf "${pg:?}"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54336
unix_socket_directories = '$sock'
autovacuum = off
EOF
"$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start
trap '"$pgbin/pg_ctl" -D "$pg/data" -m fast -t 300 -w -s stop || true; rm -rf "${sock:?}" "${pg:?}"; git -C "$ore" checkout -q -- "$target"' EXIT
"$pgbin/createdb" -h "$sock" -p 54336 -U compass compass
q() { "$pgbin/psql" -h "$sock" -p 54336 -U compass -d compass -At -v ON_ERROR_STOP=1 -c "$1"; }
"$after/compass" db init -C "$ore" --database "host=$sock port=54336 user=compass dbname=compass" > /dev/null
"$after/compass" sync -C "$ore" > /dev/null 2>&1
analyses() { q "SELECT sum(analyze_count) FROM pg_stat_user_tables WHERE schemaname IN ('corpus', 'test')"; }
echo "synced by the after build, load average $(load); $(analyses) analyses of the corpus and test tables"

payload="{\"session_id\": \"s\", \"transcript_path\": \"/t.jsonl\", \"cwd\": \"$ore\", \"permission_mode\": \"default\", \"hook_event_name\": \"PostToolUse\", \"tool_name\": \"Edit\", \"tool_input\": {\"file_path\": \"$ore/$target\", \"old_string\": \"a\", \"new_string\": \"b\"}, \"tool_response\": {\"filePath\": \"$ore/$target\", \"type\": \"update\"}, \"tool_use_id\": \"toolu_1\"}"
hook() {
    printf 'x' >> "$ore/$target"
    echo "$payload" | "$1/compass" hook --timings 2>&1 > /dev/null |
        sed -n 's/.*compass: synced ore: 1 documents placed.* in \([0-9]*\) ms$/\1/p'
}
declare -a tb ta
for ((r = 0; r < rounds; ++r)); do
    if (( r % 2 )); then
        ta+=("$(hook "$after")"); tb+=("$(hook "$before")")
    else
        tb+=("$(hook "$before")"); ta+=("$(hook "$after")")
    fi
done
summary() {
    printf '%s\n' "${@:2}" | sort -n | awk -v n="$1" '{ v[NR] = $1 }
        END { printf "%-6s %d syncs, median %d ms, quartiles %d to %d ms, min %d, max %d\n",
              n, NR, v[int((NR + 1) / 2)], v[int((NR + 3) / 4)], v[int((3 * NR + 1) / 4)], v[1], v[NR] }'
}
echo "before: ${tb[*]}"
echo "after:  ${ta[*]}"
summary before "${tb[@]}"
summary after "${ta[@]}"
echo "load average $(load); $(analyses) analyses of the corpus and test tables after the hooks"
