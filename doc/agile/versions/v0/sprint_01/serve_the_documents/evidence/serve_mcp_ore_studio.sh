#!/usr/bin/env bash
# Drives compass serve's /mcp over a scratch copy of ORE Studio's main. The
# copy is synced into a private PostgreSQL cluster on a Unix socket with no
# TCP port, and compass serve answers on 127.0.0.1 for local callers, the
# team view and the developer's name, as an MCP client on this machine
# reaches it. Then: a session driven by curl, JSON-RPC by JSON-RPC
# (initialize, notifications/initialized, ping, tools/list, tools/call on
# search_documents and get_sprint_state, a refused call, DELETE); the
# official MCP conformance runner on the scenarios compass implements; and
# Claude Code's own MCP client, which connects to the server from a scratch
# project's .mcp.json. Each step prints its exit status.
# Usage: serve_mcp_ore_studio.sh <compass bin dir> <scratch dir holding ore/>
set -euo pipefail
bin_dir="$1"
S="$2"
pgbin=/usr/lib/postgresql/18/bin
pg="$S/pg-mcp"
ore="$S/ore"
play="$S/play-mcp"
port=18081
url="http://127.0.0.1:$port/mcp"

rm -rf "${pg:?}" "${play:?}"
mkdir -p "$play"
sock=$(mktemp -d /tmp/cpg.XXXXXX)
"$pgbin/initdb" -D "$pg/data" -U compass -A trust -E UTF8 --locale=C -N > /dev/null
cat >> "$pg/data/postgresql.conf" <<EOF
listen_addresses = ''
port = 54332
unix_socket_directories = '$sock'
EOF
"$pgbin/pg_ctl" -D "$pg/data" -l "$pg/server.log" -w -s start
server=""
stop_all() {
    [[ -n "$server" ]] && kill "$server" 2> /dev/null || true
    "$pgbin/pg_ctl" -D "$pg/data" -m fast -w -s stop || true
    rm -rf "${sock:?}"
}
trap stop_all EXIT
"$pgbin/createdb" -h "$sock" -p 54332 -U compass compass
conn="host=$sock port=54332 user=compass dbname=compass"

if [[ ! -d "$ore/.git" ]]; then
    git -C "$ore" init -q
    git -C "$ore" add -A
    git -C "$ore" -c user.name=evidence -c user.email=evidence@localhost \
        commit -q -m snapshot
fi
local_org="$(git -C "$ore" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"
rm -f "$local_org"

echo "== sync"
"$bin_dir/compass" db init -C "$ore" --database "$conn"
"$bin_dir/compass" sync -C "$ore" --environment ore 2>&1 | sed 's/in [0-9]* ms/in <n> ms/'

echo "== serve"
"$bin_dir/compass" -C "$ore" serve --listen "127.0.0.1:$port" > "$play/serve.log" 2>&1 &
server=$!
for _ in $(seq 50); do
    curl -s -o /dev/null "http://127.0.0.1:$port/v1/version" && break
    sleep 0.1
done
cat "$play/serve.log"

# One JSON-RPC message to /mcp: prints the status, the session header when
# there is one, and the body cut to a line.
rpc() {
    local label="$1" body="$2" cut="${3:-300}"
    local headers=(-H 'Content-Type: application/json'
                   -H 'Accept: application/json, text/event-stream')
    [[ -n "${session:-}" ]] && headers+=(-H "Mcp-Session-Id: $session"
                                         -H 'MCP-Protocol-Version: 2025-11-25')
    local code
    code=$(curl -s -D "$play/headers" -o "$play/body" -w '%{http_code}' \
        "${headers[@]}" --data-binary "$body" "$url")
    printf '%s %s\n    %s\n' "$code" "$label" "$(head -c "$cut" "$play/body" | tr '\n' ' ')"
}

echo "== a session, driven by curl"
session=""
rpc initialize '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"evidence-curl","version":"1"}}}'
session=$(tr -d '\r' < "$play/headers" | awk -F': ' 'tolower($1) == "mcp-session-id" { print $2 }')
echo "    Mcp-Session-Id: <${#session} hex digits>"
rpc notifications/initialized '{"jsonrpc":"2.0","method":"notifications/initialized"}'
rpc ping '{"jsonrpc":"2.0","id":2,"method":"ping"}'
rpc tools/list '{"jsonrpc":"2.0","id":3,"method":"tools/list"}' 0
python3 -I -c '
import json, sys
tools = json.load(open(sys.argv[1]))["result"]["tools"]
print("    %d tools; name, readOnlyHint destructiveHint idempotentHint, input properties" % len(tools))
for t in tools:
    a = t["annotations"]
    hints = "".join("1" if a[h] else "0" for h in ("readOnlyHint", "destructiveHint", "idempotentHint"))
    props = ",".join(t["inputSchema"].get("properties", {}))
    print("    %-24s %s  %s" % (t["name"], hints, props))
' "$play/body"
rpc "tools/call search_documents" '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"search_documents","arguments":{"environment":"ore","q":"trade lifecycle","limit":2}}}' 400
python3 -I -c '
import json, sys
r = json.load(open(sys.argv[1]))["result"]
s = r["structuredContent"]
print("    isError %s, total %s, hits:" % (r["isError"], s["total"]))
for h in s["hits"]:
    print("      %s (%s)" % (h["title"][:70], h["type"]))
' "$play/body"
rpc "tools/call get_sprint_state" '{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"get_sprint_state","arguments":{"environment":"ore"}}}' 400
python3 -I -c '
import json, sys
r = json.load(open(sys.argv[1]))["result"]
s = r["structuredContent"]
print("    isError %s, sprint %s %s, %d stories" % (r["isError"], s["sprint"]["title"], s["sprint"]["state"], len(s["stories"])))
' "$play/body"
rpc "tools/call search_documents, an argument its schema does not allow" '{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"search_documents","arguments":{"environment":"ore","q":"x","colour":"red"}}}'
rpc "tools/call get_sprint_state, an environment the database lacks" '{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"get_sprint_state","arguments":{"environment":"nowhere"}}}'
rpc "tools/call on a tool no route declares" '{"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"drop_tables","arguments":{}}}'
rpc "an unknown method" '{"jsonrpc":"2.0","id":9,"method":"resources/list"}'
printf '%s DELETE\n' "$(curl -s -o /dev/null -w '%{http_code}' -X DELETE -H "Mcp-Session-Id: $session" "$url")"
rpc "ping on the ended session" '{"jsonrpc":"2.0","id":10,"method":"ping"}'
session=""
printf '%s GET\n' "$(curl -s -o /dev/null -w '%{http_code}' "$url")"
printf '%s POST from a foreign Origin\n' "$(curl -s -o /dev/null -w '%{http_code}' \
    -H 'Origin: http://evil.example' -H 'Content-Type: application/json' \
    --data-binary '{"jsonrpc":"2.0","id":1,"method":"ping"}' "$url")"

echo "== the official MCP conformance runner, @modelcontextprotocol/conformance@0.1.16"
for scenario in server-initialize ping tools-list dns-rebinding-protection; do
    set +e
    npx --offline @modelcontextprotocol/conformance@0.1.16 server --url "$url" \
        --scenario "$scenario" > "$play/conformance.txt" 2>&1
    status=$?
    set -e
    grep -v '^npm notice' "$play/conformance.txt" | sed -e 's/\x1b\[[0-9;]*m//g' \
        -e 's/^[0-9T:.-]*Z //'
    echo "-- $scenario: exit status $status"
done

echo "== Claude Code's MCP client, from a scratch project"
project="$play/claude-project"
mkdir -p "$project"
(cd "$project" && claude mcp add --transport http --scope project compass "$url" > /dev/null)
cat "$project/.mcp.json"
echo
# A project's .mcp.json servers wait for the person's approval; the scratch
# project approves them in its own local settings, so nothing outside it
# changes.
mkdir -p "$project/.claude"
echo '{"enableAllProjectMcpServers": true}' > "$project/.claude/settings.local.json"
set +e
(cd "$project" && claude mcp list) > "$play/claude.txt" 2>&1
status=$?
set -e
grep compass "$play/claude.txt" || cat "$play/claude.txt"
echo "-- claude mcp list: exit status $status"
set +e
(cd "$project" && timeout 300 claude -p --strict-mcp-config --mcp-config .mcp.json \
    --allowedTools mcp__compass__get_sprint_state --output-format json \
    "Call the compass tool get_sprint_state with environment ore, then reply with only the sprint's title and state, nothing else.") \
    > "$play/claude-call.json" 2> "$play/claude-call.err"
status=$?
set -e
python3 -I -c '
import json, sys
try:
    r = json.load(open(sys.argv[1]))
    print("    result: %s" % r.get("result", "").strip())
except Exception as e:
    print("    no JSON answer: %s" % e)
' "$play/claude-call.json"
echo "-- claude -p calling get_sprint_state: exit status $status"

echo "== SIGTERM"
kill -TERM "$server"
wait "$server" && echo "exit status 0"
server=""
cat "$play/serve.log"
