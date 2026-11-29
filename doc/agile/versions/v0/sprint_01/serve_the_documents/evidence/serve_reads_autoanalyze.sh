#!/usr/bin/env bash
# Replays the latency block of serve_reads_ore_studio.sh as it stood at
# 3b301920, with autovacuum on as PostgreSQL ships it: the four targets one
# after another, 200 calls each, straight after a sync, and again until a
# whole block has run after autovacuum first analyses. After each target it
# prints which corpus tables autovacuum has analysed by then, to test
# whether that block measured one planner state or two.
# Usage: serve_reads_autoanalyze.sh <compass bin dir> <scratch dir holding ore/>
set -euo pipefail
bin_dir="$1"
S="$2"
pgbin=/usr/lib/postgresql/18/bin
pg="$S/pg-autoanalyze"
ore="$S/ore"
port=18081
url="http://127.0.0.1:$port"
document=442CB9B0-653A-4C76-8427-0D6C839B4419

rm -rf "${pg:?}"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54334
unix_socket_directories = '$sock'
EOF
"$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start
server=""
stop_all() {
    [[ -n "$server" ]] && kill "$server" 2> /dev/null || true
    "$pgbin/pg_ctl" -D "$pg/data" -m fast -t 300 -w -s stop || true
    rm -rf "${sock:?}"
}
trap stop_all EXIT
"$pgbin/createdb" -h "$sock" -p 54334 -U compass compass
conn="host=$sock port=54334 user=compass dbname=compass"
q() { "$pgbin/psql" -h "$sock" -p 54334 -U compass -d compass -At -v ON_ERROR_STOP=1 -c "$1"; }
local_org="$(git -C "$ore" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"

"$bin_dir/compass" db init -C "$ore" --database "$conn" > /dev/null
sed -i '/^#+serve_secret:/d' "$local_org"
"$bin_dir/compass" sync -C "$ore" --environment ore > /dev/null 2>&1
synced=$(date +%s)
"$bin_dir/compass" -C "$ore" serve --listen "127.0.0.1:$port" > /dev/null 2>&1 &
server=$!
for _ in $(seq 50); do
    curl -s -o /dev/null "$url/v1/version" && break
    sleep 0.1
done

analysed() {
    q "SELECT coalesce(string_agg(relname || ' at ' ||
                (extract(epoch FROM last_autoanalyze)::bigint - $synced) || ' s', ', '
                ORDER BY last_autoanalyze), 'none')
       FROM pg_stat_user_tables
       WHERE schemaname = 'corpus' AND last_autoanalyze IS NOT NULL"
}
latency() {
    local target="$1" began
    began=$(( $(date +%s) - synced ))
    for _ in $(seq 200); do
        curl -s -o /dev/null -w '%{time_total}\n' -H 'Compass-View: team' "$url$target"
    done | sort -n | awk -v t="${target/$document/<document>}" '{ v[NR] = $1 * 1000 }
        END { printf "%-44.44s p50 %6.2f  p95 %6.2f  max %7.2f\n", t, v[int(NR * 0.5)],
              v[int(NR * 0.95)], v[NR] }'
    echo "  calls from $began s after the sync to $(( $(date +%s) - synced )) s;" \
        "corpus tables autoanalysed by then: $(analysed)"
}
echo "seconds are counted from the end of the sync; load average $(cut -d' ' -f1 /proc/loadavg)"
# The block again until a whole block has run after autovacuum's first
# analyse, at most six times.
seen=0
for block in 1 2 3 4 5 6; do
    echo "-- block $block"
    latency "/v1/ore/search?q=trade%20lifecycle&limit=10"
    latency "/v1/ore/search?q=sprint&limit=10"
    latency "/v1/ore/documents/$document?format=org"
    latency "/v1/ore/documents/$document"
    (( seen )) && break
    [[ "$(analysed)" != none ]] && seen=1
done
