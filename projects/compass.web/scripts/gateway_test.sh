#!/usr/bin/env bash
#
# Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
#
# This program is free software; you can redistribute it and/or modify it under
# the terms of the GNU General Public License as published by the Free Software
# Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT
# ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
# FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along with
# this program; if not, write to the Free Software Foundation, Inc., 51 Franklin
# Street, Fifth Floor, Boston, MA 02110-1301, USA.
#
# Runs compass serve on its own and behind a stand-in for ORE Studio's
# gateway, against a throwaway cluster and fixture repository, with the pages
# mounted by a host shaped like ores.web that installs them from their packed
# tarball:
#
#   gateway_test.sh <compass executable> <@compass/pages tarball>
set -u -o pipefail

compass="$(realpath "$1")"
pages_tarball="$(realpath "$2")"
workspace="$(cd "$(dirname "$0")/.." && pwd)"
web="$workspace/packages/web"

skip() {
    echo "gateway_test: skipped: $*"
    exit 77
}

fail() {
    echo "gateway_test: $*" >&2
    exit 1
}

pg_bin=""
if command -v initdb >/dev/null; then
    pg_bin="$(dirname "$(command -v initdb)")"
else
    pg_bin="$(ls -d /usr/lib/postgresql/*/bin 2>/dev/null | sort -V | tail -n 1)"
fi
[ -n "$pg_bin" ] && [ -x "$pg_bin/initdb" ] || skip "no PostgreSQL server programs"

playwright="$workspace/node_modules/.bin/playwright"
[ -x "$playwright" ] || fail "no Playwright in $workspace/node_modules; run npm ci there"
if [ -z "${COMPASS_WEB_CHROME:-}" ]; then
    (cd "$web" &&
        node -e "const {chromium}=require('@playwright/test');
                 process.exit(require('fs').existsSync(chromium.executablePath())?0:1)") ||
        skip "no browser; run npx playwright install chromium, or set COMPASS_WEB_CHROME"
fi

root="$(mktemp -d)"
cluster="$(mktemp -d)"
pids=()
as_postgres=()
stop() {
    for pid in "$@"; do
        kill "$pid" 2>/dev/null && wait "$pid" 2>/dev/null
    done
}
cleanup() {
    stop ${pids[@]+"${pids[@]}"}
    ${as_postgres[@]+"${as_postgres[@]}"} "$pg_bin/pg_ctl" -D "$cluster/data" -m immediate -w -s stop \
        >/dev/null 2>&1
    rm -rf "$root" "$cluster"
}
trap cleanup EXIT

if [ "$(id -u)" -eq 0 ]; then
    id postgres >/dev/null 2>&1 || skip "running as root, and there is no postgres user"
    chown postgres "$cluster"
    as_postgres=(runuser -u postgres --)
fi

${as_postgres[@]+"${as_postgres[@]}"} "$pg_bin/initdb" -D "$cluster/data" -U compass -A trust \
    >"$root/initdb.log" 2>&1 || { cat "$root/initdb.log"; fail "initdb failed"; }
${as_postgres[@]+"${as_postgres[@]}"} "$pg_bin/pg_ctl" -D "$cluster/data" -l "$cluster/server.log" -w -s \
    -o "-k $cluster -c listen_addresses=''" start ||
    { cat "$cluster/server.log"; fail "the cluster did not start"; }

[ -f "$pages_tarball" ] || fail "no @compass/pages tarball at $2; build compass.web"
npm_cache="$(npm config get cache)"

export PLAYWRIGHT_BROWSERS_PATH="${PLAYWRIGHT_BROWSERS_PATH:-$HOME/.cache/ms-playwright}"
export HOME="$root/home" GIT_CONFIG_NOSYSTEM=1
mkdir -p "$HOME"
git config --global user.name "gateway test"
git config --global user.email "gateway-test@localhost"

repo="$root/lighthouse"
mkdir -p "$repo/doc/manual" "$repo/doc/agile/product_backlog/inbox/polish_the_brass"
cat >"$repo/.compass.org" <<'EOF'
#+title: compass settings
#+type: meta

* Views

The views ORE Studio's .compass.org would declare: ores.http maps a
person's roles to one of them.

| view      | documents              |
|-----------+------------------------|
| team      | all                    |
| knowledge | type: knowledge manual |

* Note kinds

| kind   | meaning                                         |
|--------+-------------------------------------------------|
| defect | The product does not do what the scenario says. |
EOF
cat >"$repo/doc/hello.org" <<'EOF'
:PROPERTIES:
:ID: 5A0C1F3E-2B47-4D8E-9C61-7E3F0A9B2D14
:END:
#+title: Hello
#+type: knowledge
#+owner: keeper

The lighthouse keeper works through [[id:479C5308-916C-427A-977E-6636A60EF141][Sprint 1]] and reads
[[id:7C1D9E52-6A3B-4F80-B2C7-1E8D4A6F9B30][The lamp manual]].

[[file:lamp.png]]
EOF
printf '%s' 'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==' |
    base64 -d >"$repo/doc/lamp.png" || fail "base64 failed"
cat >"$repo/doc/manual/lamp.org" <<'EOF'
:PROPERTIES:
:ID: 7C1D9E52-6A3B-4F80-B2C7-1E8D4A6F9B30
:END:
#+title: The lamp manual
#+type: manual

* Filling the lamp

Fill the lighthouse lamp with oil before dusk, clean its glass and keep the
spare mantles dry, so the light burns through the night.
EOF
cat >"$repo/doc/agile/sprint_1.org" <<'EOF'
:PROPERTIES:
:ID: 479C5308-916C-427A-977E-6636A60EF141
:END:
#+title: Sprint 1
#+type: sprint

The lighthouse sprint.

* Status

| Field | Value   |
|-------+---------|
| State | STARTED |
EOF
cat >"$repo/doc/agile/story_keep_the_light.org" <<'EOF'
:PROPERTIES:
:ID: 05FB229B-937C-4934-9644-A21C3726D4A4
:END:
#+title: Story: Keep the light
#+type: story

A story of [[id:479C5308-916C-427A-977E-6636A60EF141][Sprint 1]]: keep the lighthouse lamp burning.

* Tasks

| Task | State | Start | End | Description |
|------+-------+-------+-----+-------------|
| [[id:8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58][Light the lamp]] | STARTED | 2026-11-02 | | Light it at dusk. |
EOF
cat >"$repo/doc/agile/task_light_the_lamp.org" <<'EOF'
:PROPERTIES:
:ID: 8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58
:CUSTODIAN: wickwright
:END:
#+title: Task: Light the lamp
#+type: task
#+owner: wickwright

A task of [[id:05FB229B-937C-4934-9644-A21C3726D4A4][Keep the light]].

* Status

| Field | Value   |
|-------+---------|
| State | STARTED |

* Goal

Light the lighthouse lamp at dusk as [[id:7C1D9E52-6A3B-4F80-B2C7-1E8D4A6F9B30][The lamp manual]] says, and trim its
wick at midnight, so the ships that pass see it from the open sea.

[[file:../lamp.png]]
EOF
cat >"$repo/doc/agile/scenario_light_the_lamp_at_dusk.org" <<'EOF'
:PROPERTIES:
:ID: B22AE41D-AD66-4215-BBC9-1911D2D2D36C
:END:
#+title: Test Scenario: Light the lamp at dusk
#+type: test_scenario
#+todo: PENDING | PASSED FAILED

* Scenario Info

| Field         | Value |
|---------------+-------|
| Verifies task | [[id:8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58][Light the lamp]] |
| Parent story  | [[id:05FB229B-937C-4934-9644-A21C3726D4A4][Keep the light]] |
| Target screen | The lamp room |
| State         | PENDING |

* Steps

** Strike the match

- Strike a match by the lamp.
- Pass: it lights.

** Trim the wick

- Trim its wick to a clean edge.
- Pass: the flame burns without smoke.
EOF
cat >"$repo/doc/agile/product_backlog/inbox/polish_the_brass/story.org" <<'EOF'
:PROPERTIES:
:ID: 2E6F4A19-8D3C-4B71-9A05-C3F7E1D2B864
:END:
#+title: Story: Polish the brass
#+type: story

Polish the brass rail of the lighthouse lamp room every week.
EOF
git -C "$repo" init -q && git -C "$repo" add -A && git -C "$repo" commit -q -m first ||
    fail "git failed"

conninfo="host=$cluster user=compass dbname=postgres"
(cd "$repo" && "$compass" db init --database "$conninfo" >"$root/init.log" 2>&1) ||
    { cat "$root/init.log"; fail "compass db init failed"; }
(cd "$repo" && "$compass" sync >"$root/sync.log" 2>&1) ||
    { cat "$root/sync.log"; fail "compass sync failed"; }
settings="$(git -C "$repo" rev-parse --git-common-dir)/compass/local.org"
[ -f "$settings" ] || settings="$repo/$settings"
[ -f "$settings" ] || fail "compass db init wrote no local settings"

wait_port() {
    local log="$1" pattern="$2" pid="$3" port=""
    for _ in $(seq 300); do
        port="$(sed -n "s|$pattern|\\1|p" "$log" | head -n 1)"
        [ -n "$port" ] && break
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.1
    done
    echo "$port"
}

serve() {
    (cd "$repo" && exec "$compass" serve --listen 127.0.0.1:0 --agent "127.0.0.1:$stub_port" \
        >"$1" 2>&1) &
    serve_pid=$!
    pids+=("$serve_pid")
    serve_port="$(wait_port "$1" '^compass: serving [0-9]* routes on http://127.0.0.1:\([0-9]*\),.*$' \
        "$serve_pid")"
    [ -n "$serve_port" ] || { cat "$1"; fail "compass serve did not start"; }
}

status() {
    local expected="$1" got
    shift
    got="$(curl -s -o /dev/null -w '%{http_code}' "$@")"
    [ "$got" = "$expected" ] || fail "curl $* answered $got, not $expected"
}

node "$web/e2e/llama_stub.mjs" >"$root/llama.log" 2>&1 &
stub_pid=$!
pids+=("$stub_pid")
stub_port="$(wait_port "$root/llama.log" '^llama stub on \([0-9]*\)$' "$stub_pid")"
[ -n "$stub_port" ] || { cat "$root/llama.log"; fail "the llama-server stub did not start"; }

serve "$root/serve-alone.log"
alone="http://127.0.0.1:$serve_port"
environments="$alone/v1/environments"
status 200 "$environments"
status 200 -H 'Host: localhost' "$environments"
status 403 -H 'Host: evil.example' "$environments"
status 403 -H 'Host: 10.0.0.1:8080' "$environments"
status 403 -H 'Sec-Fetch-Site: cross-site' "$environments"
status 403 -H 'Origin: https://evil.example' "$environments"
status 403 -H "Origin: http://127.0.0.1:1" "$environments"
status 403 -H 'Host: evil.example' -H 'Compass-Secret: anything' "$environments"
echo "gateway_test: on its own, compass serve answers loopback and refuses another Host and site"
stop "$serve_pid"

secret="$(head -c 24 /dev/urandom | od -An -tx1 | tr -d ' \n')"
printf '\n#+serve_secret: %s\n' "$secret" >>"$settings"
serve "$root/serve-gateway.log"
behind="http://127.0.0.1:$serve_port"

# The host is installed outside the workspace, so nothing the tarball lacks is
# found in the workspace's node_modules instead. It takes compass.web's tokens
# as ores.web has its own.
host="$root/host"
host_dist="$root/host-dist"
cp -R "$workspace/host" "$host"
rm -rf "$host/node_modules" "$host/dist"
cp "$web/src/tokens.css" "$host/src/tokens.css"
(cd "$host" && npm ci --no-audit --no-fund --prefer-offline --cache "$npm_cache" &&
    npm install --no-save --no-audit --no-fund --prefer-offline --cache "$npm_cache" \
        "$pages_tarball") >"$root/host-install.log" 2>&1 ||
    { cat "$root/host-install.log"; fail "the host did not install the pages' tarball"; }
(cd "$host" && npx tsc --noEmit >"$root/host-typecheck.log" 2>&1) ||
    { cat "$root/host-typecheck.log"; fail "the host does not typecheck against the pages' types"; }
(cd "$host" && HOST_OUT="$host_dist" npx vite build >"$root/host-build.log" 2>&1) ||
    { cat "$root/host-build.log"; fail "the host did not build"; }

COMPASS_HTTP="$behind" COMPASS_SECRET="$secret" GATEWAY_HOST_DIST="$host_dist" \
    node "$web/gateway/gateway.mjs" >"$root/gateway.log" 2>&1 &
gateway_pid=$!
pids+=("$gateway_pid")
gateway_port="$(wait_port "$root/gateway.log" '^gateway on \([0-9]*\)$' "$gateway_pid")"
[ -n "$gateway_port" ] || { cat "$root/gateway.log"; fail "the stand-in gateway did not start"; }

(cd "$web" &&
    COMPASS_GATEWAY_URL="http://127.0.0.1:$gateway_port" COMPASS_HTTP_URL="$behind" \
        COMPASS_SECRET="$secret" COMPASS_ENVIRONMENT=lighthouse \
        COMPASS_AGENT_STUB="http://127.0.0.1:$stub_port" \
        "$playwright" test --config gateway/playwright.config.ts) || fail "gateway.spec.ts failed"

recorded="$("$pg_bin/psql" -h "$cluster" -U compass -d postgres -tA -c \
    "SELECT DISTINCT subject || ' ' || actor FROM activity.action WHERE actor IS NOT NULL")"
[ "$recorded" = "reader@ores agent:grant-7" ] ||
    fail "the gateway's writes recorded '$recorded', not the reader's subject and the agent's actor"
echo "gateway_test: the gateway's write recorded its subject and actor"
