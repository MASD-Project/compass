#!/usr/bin/env bash
# Starts compass serve on loopback over the scratch corpus, if it is not running.
W="$1"; S="$W/build/output/mcpfix/live"; B="$W/build/output/linux-clang-release-ninja/publish/bin"
if [ -f "$S/serve.pid" ] && kill -0 "$(cat "$S/serve.pid")" 2>/dev/null; then echo "already serving"; exit 0; fi
nohup "$B/compass" -C "$S/corpus" serve --listen 127.0.0.1:18205 > "$S/serve.log" 2>&1 &
echo $! > "$S/serve.pid"
for _ in $(seq 50); do
    curl -s -o /dev/null http://127.0.0.1:18205/v1/version && break
    python3 -c "import time; time.sleep(0.2)"
done
echo "serving, pid $(cat "$S/serve.pid")"
