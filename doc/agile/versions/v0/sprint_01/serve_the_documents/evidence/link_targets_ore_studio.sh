#!/usr/bin/env bash
# Compares read_document's link-target query before 02e8b23b,
# link_targets_old.sql, with the one it has since, link_targets_new.sql,
# over a scratch copy of ORE Studio's main synced into a private PostgreSQL
# cluster on a Unix socket with no TCP port and no autovacuum. Two pages are
# measured: the one with the most links and 442CB9B0, the page
# serve_reads_ore_studio.sh reads. For each page, both queries' rows are
# diffed, then each query is timed five times, alternating, by the
# Execution Time of EXPLAIN ANALYZE, with one full EXPLAIN (ANALYZE, BUFFERS)
# printed. This runs once as the sync leaves the database and once after
# ANALYZE.
# Usage: link_targets_ore_studio.sh <compass bin dir> <scratch dir holding ore/>
# ore/ holds every .org file of ORE Studio's checkout, with its directories,
# outside build/ and .git/; the script makes it a repository of one commit.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
bin_dir="$1"
S="$2"
pgbin=/usr/lib/postgresql/18/bin
pg="$S/pg-links"
ore="$S/ore"
play="$S/play-links"

rm -rf "${pg:?}" "${play:?}"
mkdir -p "$play"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54333
unix_socket_directories = '$sock'
autovacuum = off
EOF
"$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start
stop_all() {
    "$pgbin/pg_ctl" -D "$pg/data" -m fast -w -s stop || true
    rm -rf "${sock:?}"
}
trap stop_all EXIT
"$pgbin/createdb" -h "$sock" -p 54333 -U compass compass
conn="host=$sock port=54333 user=compass dbname=compass"
q() { "$pgbin/psql" -h "$sock" -p 54333 -U compass -d compass -At -v ON_ERROR_STOP=1 -c "$1"; }
run() {
    "$pgbin/psql" -h "$sock" -p 54333 -U compass -d compass -At -v ON_ERROR_STOP=1 \
        -v env="$env" -v hash="$2" -f - <<< "$1"
}

if [[ ! -d "$ore/.git" ]]; then
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi

echo "== sync"
"$bin_dir/compass" db init -C "$ore" --database "$conn" | sed 's/its connection is in .*/its connection is in <local.org>/'
"$bin_dir/compass" sync -C "$ore" --environment ore 2>&1 | sed 's/in [0-9]* ms/in <n> ms/'
env=$(q "SELECT id FROM corpus.environment WHERE name = 'ore'")
old=$(< "$here/link_targets_old.sql")
new=$(< "$here/link_targets_new.sql")

# The page with the most links that name an :ID:, and the one
# serve_reads_ore_studio.sh reads.
pages=$(q "SELECT d.org_id FROM corpus.link l JOIN corpus.document d ON d.hash = l.hash
           JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $env
           WHERE l.target_id IS NOT NULL AND d.org_id IS NOT NULL
           GROUP BY d.org_id ORDER BY count(*) DESC, d.org_id LIMIT 1")
pages="$pages 442CB9B0-653A-4C76-8427-0D6C839B4419"

measure() {
    echo "-- column statistics in corpus: $(q "SELECT count(*) FROM pg_stats WHERE schemaname = 'corpus'")"
    for id in $pages; do
        local hash links targets
        hash=$(q "SELECT encode(d.hash, 'hex') FROM corpus.document d
                  JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $env
                  WHERE d.org_id = '$id' ORDER BY p.path LIMIT 1")
        links=$(q "SELECT count(*) FROM corpus.link WHERE hash = decode('$hash', 'hex') AND target_id IS NOT NULL")
        targets=$(q "SELECT count(DISTINCT target_id) FROM corpus.link WHERE hash = decode('$hash', 'hex')")
        echo "page $id, path $(q "SELECT path FROM corpus.placement WHERE hash = decode('$hash', 'hex') AND environment = $env ORDER BY path LIMIT 1")"
        echo "  $links links naming an :ID:, $targets distinct :ID:s"
        run "$old" "$hash" | sort > "$play/old.rows"
        run "$new" "$hash" | sort > "$play/new.rows"
        echo "  rows: old $(wc -l < "$play/old.rows"), new $(wc -l < "$play/new.rows"), unresolved targets $(( targets - $(wc -l < "$play/new.rows") ))"
        if diff "$play/old.rows" "$play/new.rows" > "$play/rows.diff"; then
            echo "  diff of the sorted rows: none"
        else
            echo "  diff of the sorted rows:"; sed 's/^/    /' "$play/rows.diff"
        fi
        local times_old=() times_new=()
        for _ in 1 2 3 4 5; do
            times_old+=("$(run "EXPLAIN (ANALYZE) $old" "$hash" | sed -n 's/^Execution Time: \(.*\) ms$/\1/p')")
            times_new+=("$(run "EXPLAIN (ANALYZE) $new" "$hash" | sed -n 's/^Execution Time: \(.*\) ms$/\1/p')")
        done
        printf '  old, ms: %s\n' "${times_old[*]}"
        printf '  new, ms: %s\n' "${times_new[*]}"
        echo "  EXPLAIN (ANALYZE, BUFFERS), old:"
        run "EXPLAIN (ANALYZE, BUFFERS) $old" "$hash" | sed 's/^/    /'
        echo "  EXPLAIN (ANALYZE, BUFFERS), new:"
        run "EXPLAIN (ANALYZE, BUFFERS) $new" "$hash" | sed 's/^/    /'
    done
}

echo "== as the sync leaves the database"
measure
q "ANALYZE" > /dev/null
echo "== after ANALYZE"
measure
