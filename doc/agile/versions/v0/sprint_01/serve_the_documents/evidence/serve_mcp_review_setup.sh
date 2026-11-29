#!/usr/bin/env bash
# Throwaway cluster on a Unix socket (no TCP) and a scratch corpus for compass serve.
set -euo pipefail
W="$1"; S="$W/build/output/mcpfix/live"; bin="$W/build/output/linux-clang-release-ninja/publish/bin"
pgbin=/usr/lib/postgresql/18/bin
rm -rf "$S/pg" "$S/corpus"; mkdir -p "$S/corpus"
sock=$(mktemp -d /tmp/m204.XXXXXX); chmod 700 "$sock"; echo "$sock" > "$S/sock"
"$pgbin/initdb" -D "$S/pg" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$S/pg/postgresql.conf" <<CONF
listen_addresses = ''
port = 54378
unix_socket_directories = '$sock'
unix_socket_permissions = 0700
CONF
"$pgbin/pg_ctl" -D "$S/pg" -l "$S/pg.log" -w -s start
"$pgbin/createdb" -h "$sock" -p 54378 -U compass compass
cp "$W/.compass.org" "$S/corpus/"; mkdir -p "$S/corpus/doc"; cp -r "$W/doc/recipes" "$S/corpus/doc/"
git -C "$S/corpus" init -q; git -C "$S/corpus" add -A
git -C "$S/corpus" -c user.name=review -c user.email=review@localhost commit -q -m snapshot
"$bin/compass" db init -C "$S/corpus" --database "host=$sock port=54378 user=compass dbname=compass"
"$bin/compass" sync -C "$S/corpus" --environment main 2>&1 | tail -2
