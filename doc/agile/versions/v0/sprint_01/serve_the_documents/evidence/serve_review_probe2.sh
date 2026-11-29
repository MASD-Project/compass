#!/usr/bin/env bash
# Does a pooled connection recover after the database restarts?
set -uo pipefail
W="${W:-$(git rev-parse --show-toplevel)}"
R=$W/build/output/review
B=$W/build/output/linux-clang-release-ninja/publish/bin
U=http://127.0.0.1:18378
"$B/compass" -C "$R/corpus" serve --listen 127.0.0.1:18378 > "$R/serve2.log" 2>&1 &
server=$!
sleep 1
c() { curl -s -o "$R/body" -w '%{http_code} ' --max-time 20 "$U/v1/environments"; head -c 70 "$R/body"; echo; }
echo "before restart"; c
/usr/lib/postgresql/18/bin/pg_ctl -D "$R/pg/data" -m fast -w -s restart -l "$R/pg/server.log"
echo "after restart"
for _ in 1 2 3 4 5 6 7 8; do c; done
sleep 3; c
echo "serve log:"; cat "$R/serve2.log"
echo "fd limit $(ulimit -n)"
kill -TERM "$server"; wait "$server"; echo "exit $?"
