#!/usr/bin/env bash
# Compares two builds of compass on what a fresh sync leaves the planner.
# Each trial syncs a scratch copy of ORE Studio's main into a new private
# PostgreSQL cluster on a Unix socket, with no TCP port and autovacuum off,
# so the only statistics are the ones the sync itself gathers. It then
# serves the copy and times 200 rounds of the four read targets, each round
# one call of every target in turn, each call one curl on a new connection;
# then five one-file syncs through the edit hook, as an agent's edit runs
# them. The before build's trials then time by hand the ANALYZE the after
# build runs at the end of its first sync. The trials alternate the builds, and the order flips each trial, so
# the machine's load falls on both alike; every stage prints the load
# average.
# Usage: sync_analyze_ore_studio.sh <before bin dir> <after bin dir>
#            <scratch dir holding ore/> [trials]
# ore/ is `git archive main` of ORE Studio; the script makes it a
# repository of one commit.
set -euo pipefail
before=$(realpath "$1")
after=$(realpath "$2")
S=$(realpath "$3")
trials="${4:-3}"
pgbin=/usr/lib/postgresql/18/bin
ore="$S/ore"
port=18082
url="http://127.0.0.1:$port"
document=442CB9B0-653A-4C76-8427-0D6C839B4419
target=doc/agile/versions/v0/sprint_30/see_the_market_as_vendor_quotes/scenario_watch_the_vendors_quotes.org
targets=("/v1/ore/search?q=trade%20lifecycle&limit=10"
    "/v1/ore/search?q=sprint&limit=10"
    "/v1/ore/documents/$document?format=org"
    "/v1/ore/documents/$document")

if [[ ! -d "$ore/.git" ]]; then
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi
local_org="$(git -C "$ore" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"
load() { cut -d' ' -f1 /proc/loadavg; }

pg="" sock="" server=""
stop_all() {
    [[ -n "$server" ]] && kill "$server" 2> /dev/null && wait "$server" 2> /dev/null || true
    server=""
    if [[ -n "$pg" ]]; then
        "$pgbin/pg_ctl" -D "$pg/data" -m fast -t 300 -w -s stop || true
        rm -rf "${sock:?}" "${pg:?}"
    fi
    pg=""
}
trap stop_all EXIT

cluster() {
    pg="$S/pg-analyze"
    rm -rf "${pg:?}"
    sock=$(mktemp -d /tmp/cpg.XXXXXX)
    "$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
    cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54335
unix_socket_directories = '$sock'
autovacuum = off
EOF
    "$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start
    "$pgbin/createdb" -h "$sock" -p 54335 -U compass compass
}
q() { "$pgbin/psql" -h "$sock" -p 54335 -U compass -d compass -At -v ON_ERROR_STOP=1 -c "$1"; }
analysed() {
    q "SELECT count(*) FILTER (WHERE last_analyze IS NOT NULL) || ' of ' || count(*)
              || ' corpus and test tables analysed, ' || sum(analyze_count) || ' analyses'
       FROM pg_stat_user_tables WHERE schemaname IN ('corpus', 'test')"
}

trial() {
    local label="$1" bin="$2" k round s e
    cluster
    "$bin/compass" db init -C "$ore" --database "host=$sock port=54335 user=compass dbname=compass" > /dev/null
    sed -i '/^#+serve_secret:/d' "$local_org"
    s=$(date +%s%N)
    "$bin/compass" sync -C "$ore" --environment ore > /dev/null 2>&1
    e=$(date +%s%N)
    echo "-- $label: first sync $(( (e - s) / 1000000 )) ms wall, load average $(load); $(analysed)"

    "$bin/compass" -C "$ore" serve --listen "127.0.0.1:$port" > "$S/serve.log" 2>&1 &
    server=$!
    for _ in $(seq 100); do
        curl -s -o /dev/null "$url/v1/version" && break
        sleep 0.1
    done
    rm -f "$S"/lat.*
    for ((round = 0; round < 200; ++round)); do
        for k in "${!targets[@]}"; do
            curl -s -o /dev/null -w '%{http_code} %{time_total}\n' \
                -H 'Compass-View: team' "$url${targets[$k]}" >> "$S/lat.$k"
        done
    done
    kill "$server"
    wait "$server" 2> /dev/null || true
    server=""
    echo "   200 rounds served, load average $(load)"
    for k in "${!targets[@]}"; do
        sort -k2 -n "$S/lat.$k" | awk -v t="${targets[$k]/$document/<document>}" '
            { v[NR] = $2 * 1000; if ($1 != 200) bad++ }
            END { printf "   %-44.44s p50 %6.2f  p95 %6.2f  max %8.2f  not 200: %d\n",
                  t, v[int(NR * 0.5)], v[int(NR * 0.95)], v[NR], bad }'
    done

    local payload="{\"session_id\": \"s\", \"transcript_path\": \"/t.jsonl\", \"cwd\": \"$ore\", \"permission_mode\": \"default\", \"hook_event_name\": \"PostToolUse\", \"tool_name\": \"Edit\", \"tool_input\": {\"file_path\": \"$ore/$target\", \"old_string\": \"a\", \"new_string\": \"b\"}, \"tool_response\": {\"filePath\": \"$ore/$target\", \"type\": \"update\"}, \"tool_use_id\": \"toolu_1\"}"
    local times=()
    for _ in 1 2 3 4 5; do
        printf 'x' >> "$ore/$target"
        times+=("$(echo "$payload" | "$bin/compass" hook --timings 2>&1 > /dev/null |
            sed -n 's/.*compass: synced ore: 1 documents placed.* in \([0-9]*\) ms$/\1/p')")
    done
    git -C "$ore" checkout -q -- "$target"
    echo "   edit hook one-file syncs: ${times[*]} ms, load average $(load); after them $(analysed)"
    if [[ "$label" == before ]]; then
        s=$(date +%s%N)
        q "ANALYZE corpus.document, corpus.environment, corpus.heading, corpus.link,
           corpus.placement, corpus.section, test.scenario, test.step"
        e=$(date +%s%N)
        echo "   the ANALYZE the after build runs, by hand: $(( (e - s) / 1000000 )) ms, load average $(load)"
    fi
    stop_all
}

echo "ORE Studio copy: $(find "$ore" -name '*.org' -not -path '*/.git/*' | wc -l) org files; $(nproc) cores"
echo "== warm the store, not measured"
cluster
"$before/compass" db init -C "$ore" --database "host=$sock port=54335 user=compass dbname=compass" > /dev/null
"$before/compass" sync -C "$ore" --environment ore > /dev/null 2>&1
stop_all
for ((t = 1; t <= trials; ++t)); do
    echo "== trial $t"
    if (( t % 2 )); then
        trial before "$before"
        trial after "$after"
    else
        trial after "$after"
        trial before "$before"
    fi
done
