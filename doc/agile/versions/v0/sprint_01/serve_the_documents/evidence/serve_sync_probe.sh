#!/usr/bin/env bash
# Live probe of POST /v1/{environment}/sync on a throwaway cluster and a
# clone of the checkout $1, with the binary that checkout built.
set -euo pipefail
root=$(cd "$1" && pwd)
compass="$root/build/output/linux-clang-release-ninja/publish/bin/compass"
pg=/usr/lib/postgresql/18/bin
work="$root/build/output/scratch/serve_sync_probe"
rm -rf "$work"
mkdir -p "$work"
port=55871
"$pg/initdb" -D "$work/data" -A trust -U probe >/dev/null
"$pg/pg_ctl" -D "$work/data" -o "-p $port -k '' -c listen_addresses=127.0.0.1" -l "$work/pg.log" -w start >/dev/null
serve_pid=
trap 'kill $serve_pid 2>/dev/null || true; wait $serve_pid 2>/dev/null || true; "$pg/pg_ctl" -D "$work/data" -m fast stop >/dev/null' EXIT
"$pg/createdb" -h 127.0.0.1 -p $port -U probe compass
git clone -q "$root" "$work/repo"
git -C "$work/repo" config user.name prober
"$compass" db init -C "$work/repo" --database "host=127.0.0.1 port=$port user=probe dbname=compass" | tail -1
"$compass" serve -C "$work/repo" --listen 127.0.0.1:55872 >"$work/serve.out" 2>"$work/serve.err" &
serve_pid=$!
for _ in $(seq 50); do grep -q "MCP at" "$work/serve.out" 2>/dev/null && break; sleep 0.2; done
head -2 "$work/serve.out"
env=$(basename "$work/repo")
echo "== POST /v1/$env/sync"
curl -s -w ' %{http_code}\n' -X POST "http://127.0.0.1:55872/v1/$env/sync"
echo "== POST /v1/other/sync"
curl -s -w ' %{http_code}\n' -X POST "http://127.0.0.1:55872/v1/other/sync"
echo "== catalogue has sync_environment"
curl -s http://127.0.0.1:55872/v1/catalogue | grep -o '"tool":"sync_environment"'
echo "== MCP tools/list and tools/call"
init=$(curl -s -D - -o /dev/null -H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream' \
  -d '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"probe","version":"1"}}}' \
  http://127.0.0.1:55872/mcp)
sid=$(printf '%s' "$init" | tr -d '\r' | awk -F': ' 'tolower($1)=="mcp-session-id"{print $2}')
mcp() {
  curl -s -H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream' \
    -H "Mcp-Session-Id: $sid" -H 'MCP-Protocol-Version: 2025-11-25' -d "$1" http://127.0.0.1:55872/mcp
}
mcp '{"jsonrpc":"2.0","method":"notifications/initialized"}' >/dev/null
mcp '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' | python3 -c 'import json,sys; t=json.load(sys.stdin)["result"]["tools"]; print(len(t), "tools;", "sync_environment" in [x["name"] for x in t])'
mcp "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"sync_environment\",\"arguments\":{\"environment\":\"$env\"}}}" \
  | python3 -c 'import json,sys; r=json.load(sys.stdin)["result"]; print("isError", r["isError"], r["structuredContent"])'
echo "== activity.action"
"$pg/psql" -h 127.0.0.1 -p $port -U probe compass -Atc "SELECT operation, subject, coalesce(actor,'-'), environment FROM activity.action ORDER BY id"
