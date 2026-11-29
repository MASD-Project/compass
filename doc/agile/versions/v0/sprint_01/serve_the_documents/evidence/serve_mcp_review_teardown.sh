#!/usr/bin/env bash
W="$1"; S="$W/build/output/mcpfix/live"
[ -f "$S/serve.pid" ] && kill "$(cat "$S/serve.pid")" 2>/dev/null
/usr/lib/postgresql/18/bin/pg_ctl -D "$S/pg" -m fast -w -s stop
rm -rf "$(cat "$S/sock")"
