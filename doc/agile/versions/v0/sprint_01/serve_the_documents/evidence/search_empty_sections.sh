#!/usr/bin/env bash
# Syncs a scratch copy of ORE Studio into a private PostgreSQL cluster on a
# Unix socket, then scores each build of compass-bench given on the recorded
# questions and on three queries whose first hits were text-less headings,
# counting the empty snippets among each query's first ten hits. Every build
# runs after a restart, so its first run of each query finds the server's
# buffers cold.
# Usage: search_empty_sections.sh <compass bin dir> <scratch dir holding ore/>
#            <label>=<compass-bench> ...
set -euo pipefail
bin_dir=$(realpath "$1")
S=$(realpath "$2")
shift 2
here=$(cd "$(dirname "$0")" && pwd)
questions="$here/search_questions.tsv"
pgbin=/usr/lib/postgresql/18/bin
pg="$S/pg"
ore="$S/ore"

rm -rf "${pg:?}"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
unix_socket_directories = '$sock'
EOF
start() { "$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start; }
stop() { "$pgbin/pg_ctl" -D "$pg/data" -m fast -t 300 -w -s stop; }
start
trap 'stop || true; rm -rf "${sock:?}"' EXIT
"$pgbin/createdb" -h "$sock" -U compass compass
conn="host=$sock user=compass dbname=compass"
q() { "$pgbin/psql" -h "$sock" -U compass -d compass -At -c "$1"; }

if [[ ! -d "$ore/.git" ]]; then
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi

echo "== sync, load average $(cut -d' ' -f1 /proc/loadavg)"
"$bin_dir/compass" db init -C "$ore" --database "$conn"
"$bin_dir/compass" sync -C "$ore" --environment ore
q "VACUUM ANALYZE"
q "SELECT 'sections', count(*) FROM corpus.section UNION ALL
   SELECT 'sections with no text', count(*) FROM corpus.section
       WHERE text = '' UNION ALL
   SELECT 'documents whose every section has no text', count(*) FROM (
       SELECT hash FROM corpus.section GROUP BY hash
       HAVING bool_and(text = '')) d"

printf 'developer\trelease notes\tX\ndeveloper\tmarket data\tX\n' > "$S/empty.tsv"
printf 'developer\tfx volatility surface\tX\n' >> "$S/empty.tsv"
for build in "$@"; do
    label="${build%%=*}"
    bench="${build#*=}"
    echo "== $label, load average $(cut -d' ' -f1 /proc/loadavg)"
    stop; start
    "$bench" search "$conn" --environment ore --questions "$questions" --repeat 5
    echo "-- the three queries"
    "$bench" search "$conn" --environment ore --questions "$S/empty.tsv" \
        --repeat 5 | sed -n '1,3p'
done
