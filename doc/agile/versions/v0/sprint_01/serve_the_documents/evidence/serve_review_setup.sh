#!/usr/bin/env bash
# Throwaway PostgreSQL cluster on a Unix socket (no TCP) and a scratch corpus.
set -euo pipefail
W="${W:-$(git rev-parse --show-toplevel)}"
R=$W/build/output/review
pgbin=/usr/lib/postgresql/18/bin
S=/tmp/claude-1000/rv202b; rm -rf "$R/pg" "$R/corpus" "$S"
mkdir -m 700 -p "$S"
"$pgbin/initdb" -D "$R/pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$R/pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54378
unix_socket_directories = '$S'
unix_socket_permissions = 0700
EOF
"$pgbin/pg_ctl" -D "$R/pg/data" -l "$R/pg/server.log" -w -s start
"$pgbin/createdb" -h "$S" -p 54378 -U compass compass
echo "cluster up, socket dir length ${#R}"
mkdir -p "$R/corpus"
cp -r "$W/doc" "$W/.compass.org" "$R/corpus/"
git -C "$R/corpus" init -q
git -C "$R/corpus" add -A
git -C "$R/corpus" -c user.name=review -c user.email=review@localhost commit -q -m snapshot
find "$R/corpus" -name '*.org' | wc -l
