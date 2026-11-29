#!/usr/bin/env bash
# Probes compass serve from PR 202 against the scratch cluster. Loopback only.
set -uo pipefail
W="${W:-$(git rev-parse --show-toplevel)}"
R=$W/build/output/review
B=$W/build/output/linux-clang-release-ninja/publish/bin
S=/tmp/claude-1000/rv202b
C=$R/corpus
conn="host=$S port=54378 user=compass dbname=compass"
P=18378
U=http://127.0.0.1:$P
code() { curl -s -o "$R/body" -w '%{http_code}' --max-time 20 "$@"; }
show() { local c; c=$(code "$@"); printf '%s  %s\n    %s\n' "$c" "${*: -1}" "$(head -c 200 "$R/body" | tr '\n' ' ')"; }

if [[ "${1:-}" == init ]]; then
    "$B/compass" db init -C "$C" --database "$conn"
    "$B/compass" sync -C "$C" --environment main 2>&1 | tail -2
    exit 0
fi

start() {
    "$B/compass" -C "$C" serve "$@" > "$R/serve.log" 2>&1 &
    server=$!
    for _ in $(seq 50); do curl -s -o /dev/null "$U/v1/version" && break; sleep 0.1; done
    cat "$R/serve.log"
}
stop() { kill -TERM "$server" 2>/dev/null; wait "$server"; echo "exit $?"; }

echo "== 0. no secret, wildcard address"
"$B/compass" -C "$C" serve --listen 0.0.0.0:$P; echo "exit $?"
echo "== A. no secret, loopback"
start --listen 127.0.0.1:$P
show "$U/v1/version"
show "$U/v1/environments"
show -H 'Compass-View: public' "$U/v1/environments"
show -H 'Compass-View: public' "$U/v1/main/documents?limit=1"
show "$U/v1/main/documents?limit=4294967295"
wc -c < "$R/body"
show "$U/v1/main/documents?limit=1&offset=4294967295"
show "$U/v1/main/search?q=%00"
show "$U/v1/main/search?q=%ff%fe"
show "$U/v1/main/runs/abc"
show "$U/v1/main/runs/99999999999999999999"
show -X POST "$U/v1/version"
show -X HEAD -I "$U/v1/version"
show "$U/nothing"
show -H 'Host: evil.example' "$U/v1/version"
show -H 'Origin: http://evil.example' -D "$R/hdr" "$U/v1/version"; grep -i 'access-control\|server' "$R/hdr"
echo "-- duplicate view header (public then team)"
show -H 'Compass-View: public' -H 'Compass-View: team' "$U/v1/main/documents?limit=1"
echo "-- long path 7900 bytes"
show "$U/v1/$(head -c 7900 /dev/zero | tr '\0' a)/documents"
echo "-- body with content-length 2 MiB on a GET"
head -c 2097152 /dev/zero > "$R/big"
show -X GET --data-binary @"$R/big" "$U/v1/version"
echo "-- chunked 2 MiB"
show -X GET -H 'Transfer-Encoding: chunked' --data-binary @"$R/big" "$U/v1/version"
echo "-- slow header: open, send partial request line, wait"
python3 -I - "$P" <<'EOF'
import socket, sys, time
s = socket.create_connection(("127.0.0.1", int(sys.argv[1])))
s.sendall(b"GET /v1/version HTTP/1.1\r\nHost: x\r\n")
t = time.time(); s.settimeout(45)
try:
    d = s.recv(100)
    print("closed after %.1fs, got %r" % (time.time() - t, d[:60]))
except Exception as e:
    print("no close in 45s:", e)
EOF
echo "-- many idle connections"
python3 -I - "$P" <<'EOF'
import socket, sys
held = []
try:
    for i in range(3000):
        held.append(socket.create_connection(("127.0.0.1", int(sys.argv[1])), timeout=2))
except Exception as e:
    print("stopped at", len(held), e)
print("held", len(held))
import urllib.request
try:
    print("while held:", urllib.request.urlopen("http://127.0.0.1:%s/v1/version" % sys.argv[1], timeout=5).status)
except Exception as e:
    print("while held: failed:", e)
EOF
show "$U/v1/version"
echo "-- shutdown with an idle keep-alive connection open"
python3 -I - "$P" <<'EOF' &
import socket, sys, time
s = socket.create_connection(("127.0.0.1", int(sys.argv[1])))
s.sendall(b"GET /v1/version HTTP/1.1\r\nHost: x\r\n\r\n"); s.recv(4096); time.sleep(12)
EOF
sleep 1
t0=$(date +%s.%N); stop; t1=$(date +%s.%N); echo "stop took $(echo "$t1 - $t0" | bc) s"
wait

echo "== C. secret"
L="$(git -C "$C" rev-parse --path-format=absolute --git-common-dir)/compass/local.org"
cp "$L" "$R/local.bak"
printf '#+serve_secret: topsecret\n' >> "$L"
start --listen 127.0.0.1:$P
show "$U/v1/version"
show "$U/nothing"
show -H 'Compass-Secret: topsecret' "$U/v1/version"
show -H 'Compass-Secret: topsecrex' "$U/v1/version"
show -H 'Compass-Secret: topsecret' -H 'Compass-View: public' "$U/v1/environments"
show -H 'Compass-Secret: topsecret' -H 'Compass-View: team' "$U/v1/version"
show -H 'Compass-Secret: topsecret' -H 'Compass-View: "x\"' "$U/v1/version"
echo "-- database restart, then requests"
/usr/lib/postgresql/18/bin/pg_ctl -D "$R/pg/data" -m fast -w -s restart -l "$R/pg/server.log"
for i in 1 2 3 4 5 6; do show -H 'Compass-Secret: topsecret' -H 'Compass-View: team' "$U/v1/environments"; done
stop
cp "$R/local.bak" "$L"

echo "== D. schema version refusal"
psql="/usr/lib/postgresql/18/bin/psql -h $S -p 54378 -U compass -d compass -At"
$psql -c "INSERT INTO compass.migration (version, name) VALUES (999, 'future')" > /dev/null
"$B/compass" -C "$C" serve --listen 127.0.0.1:$P; echo "exit $?"
$psql -c "DELETE FROM compass.migration WHERE version = 999" > /dev/null
