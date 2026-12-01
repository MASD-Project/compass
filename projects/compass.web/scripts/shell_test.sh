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
# Opens compass.web's shell in a browser against a compass serve of its own:
#
#   shell_test.sh <compass executable>
#
# The compass must have compass.web beside it, in ../share/compass/web, as a
# build stages it. The script makes a throwaway PostgreSQL cluster, as
# compass.testing's scoped_cluster does, and a throwaway repository with three
# worktrees, the third holding this repository's documents at HEAD, syncs them
# into the cluster and serves the first on a free port, so it reads no
# developer's database, settings or checkout. The testing test exports the
# campaign it records into the third worktree with that compass.
set -u -o pipefail

compass="$(realpath "$1")"
workspace="$(cd "$(dirname "$0")/.." && pwd)"

skip() {
    echo "shell_test: skipped: $*"
    exit 77
}

fail() {
    echo "shell_test: $*" >&2
    exit 1
}

[ -f "$(dirname "$compass")/../share/compass/web/index.html" ] ||
    fail "compass.web is not beside $compass; build the compass.web target"

pg_bin=""
if command -v initdb >/dev/null; then
    pg_bin="$(dirname "$(command -v initdb)")"
else
    pg_bin="$(ls -d /usr/lib/postgresql/*/bin 2>/dev/null | sort -V | tail -n 1)"
fi
[ -n "$pg_bin" ] && [ -x "$pg_bin/initdb" ] || skip "no PostgreSQL server programs"

repository="$(cd "$workspace/../.." && pwd -P)"
[ "$(git -c safe.directory="$repository" -C "$repository" rev-parse --show-toplevel 2>/dev/null)" = \
    "$repository" ] ||
    skip "$repository is not a git checkout, so its documents cannot be archived"

playwright="$workspace/node_modules/.bin/playwright"
[ -x "$playwright" ] || fail "no Playwright in $workspace/node_modules; run npm ci there"
if [ -z "${COMPASS_WEB_CHROME:-}" ]; then
    (cd "$workspace/packages/web" &&
        node -e "const {chromium}=require('@playwright/test');
                 process.exit(require('fs').existsSync(chromium.executablePath())?0:1)") ||
        skip "no browser; run npx playwright install chromium, or set COMPASS_WEB_CHROME"
fi

root="$(mktemp -d)"
cluster="$(mktemp -d)"
serve_pid=""
stub_pid=""
as_postgres=()
cleanup() {
    [ -n "$serve_pid" ] && kill "$serve_pid" 2>/dev/null && wait "$serve_pid" 2>/dev/null
    [ -n "$stub_pid" ] && kill "$stub_pid" 2>/dev/null && wait "$stub_pid" 2>/dev/null
    ${as_postgres[@]+"${as_postgres[@]}"} "$pg_bin/pg_ctl" -D "$cluster/data" -m immediate -w -s stop \
        >/dev/null 2>&1
    rm -rf "$root" "$cluster"
}
trap cleanup EXIT

# initdb refuses to run as root, so a root caller, such as the CI container,
# runs the server as postgres.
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

export PLAYWRIGHT_BROWSERS_PATH="${PLAYWRIGHT_BROWSERS_PATH:-$HOME/.cache/ms-playwright}"
export HOME="$root/home" GIT_CONFIG_NOSYSTEM=1
mkdir -p "$HOME"
git config --global user.name "shell test"
git config --global user.email "shell-test@localhost"

repo="$root/shell-test"
mkdir -p "$repo/doc"
cat >"$repo/doc/hello.org" <<'EOF'
:PROPERTIES:
:ID: 5A0C1F3E-2B47-4D8E-9C61-7E3F0A9B2D14
:END:
#+title: Hello
#+type: knowledge

A document for compass.web's shell test, written in [[id:479C5308-916C-427A-977E-6636A60EF141][Sprint 1]].

* The log

Each night the lighthouse keeper's log records the weather, the ships that
passed, the oil burnt and the hours the lamp was lit, so the next keeper
knows the coast.

* The lamp

[[file:lamp.png]]

Save [[file:chart.svg][the chart]].

#+begin_export html
<script>window.rawHtmlRan = true</script>
#+end_export

* Document title

A heading whose anchor is the id the page gives its own title.
EOF
printf '%s' 'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==' |
    base64 -d >"$repo/doc/lamp.png" || fail "base64 failed"
cat >"$repo/doc/chart.svg" <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg"><script>window.chartRan = true</script></svg>
EOF
mkdir -p "$repo/doc/agile"
cat >"$repo/doc/agile/task_light_the_lamp.org" <<'EOF'
:PROPERTIES:
:ID: 8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58
:END:
#+title: Task: Light the lamp
#+type: task

A task of [[id:05FB229B-937C-4934-9644-A21C3726D4A4][Keep the light]].

* Status

| Field | Value   |
|-------+---------|
| State | STARTED |

* Goal

Light the lighthouse lamp at dusk and trim its wick at midnight, so the
ships that pass the point at night see it from the open sea.
EOF
cat >"$repo/doc/agile/story_keep_the_light.org" <<'EOF'
:PROPERTIES:
:ID: 05FB229B-937C-4934-9644-A21C3726D4A4
:END:
#+title: Story: Keep the light
#+type: story

A story of [[id:479C5308-916C-427A-977E-6636A60EF141][Sprint 1]].

* Tasks

| Task | State | Start | End | Description |
|------+-------+-------+-----+-------------|
| [[id:8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58][Light the lamp]] | STARTED | 2026-11-02 | | Light it at dusk. |

* Watches

The night is kept in three watches, each handed over at the bell with the
log signed by the one who kept it and read by the one who takes it.

** First watch

From eight in the evening to midnight: the glass is cleaned, the clockwork
wound and the weather written down at each hour.

** Middle watch

From midnight to four: the hardest watch, kept awake with tea, the
clockwork wound again and the ships counted as they round the point.

** Morning watch

From four to eight: the light is put out at sunrise, the glass covered from
the sun and the log closed for the day.

* Charts

The charts the crew keeps, none of them in this repository yet:

- [[file:charts/chart_01.org][Chart 1]]
- [[file:charts/chart_02.org][Chart 2]]
- [[file:charts/chart_03.org][Chart 3]]
- [[file:charts/chart_04.org][Chart 4]]
- [[file:charts/chart_05.org][Chart 5]]
- [[file:charts/chart_06.org][Chart 6]]
- [[file:charts/chart_07.org][Chart 7]]
- [[file:charts/chart_08.org][Chart 8]]
- [[file:charts/chart_09.org][Chart 9]]
- [[file:charts/chart_10.org][Chart 10]]
- [[file:charts/chart_11.org][Chart 11]]
- [[file:charts/chart_12.org][Chart 12]]
- [[file:charts/chart_13.org][Chart 13]]
- [[file:charts/chart_14.org][Chart 14]]
- [[file:charts/chart_15.org][Chart 15]]
- [[file:charts/chart_16.org][Chart 16]]
- [[file:charts/chart_17.org][Chart 17]]
- [[file:charts/chart_18.org][Chart 18]]
- [[file:charts/chart_19.org][Chart 19]]
- [[file:charts/chart_20.org][Chart 20]]
- [[file:charts/chart_21.org][Chart 21]]
- [[file:charts/chart_22.org][Chart 22]]
- [[file:charts/chart_23.org][Chart 23]]
- [[file:charts/chart_24.org][Chart 24]]
- [[file:charts/chart_25.org][Chart 25]]
- [[file:charts/chart_26.org][Chart 26]]
- [[file:charts/chart_27.org][Chart 27]]
- [[file:charts/chart_28.org][Chart 28]]
- [[file:charts/chart_29.org][Chart 29]]
- [[file:charts/chart_30.org][Chart 30]]
- [[file:charts/chart_31.org][Chart 31]]
- [[file:charts/chart_32.org][Chart 32]]
- [[file:charts/chart_33.org][Chart 33]]
- [[file:charts/chart_34.org][Chart 34]]
- [[file:charts/chart_35.org][Chart 35]]
- [[file:charts/chart_36.org][Chart 36]]
- [[file:charts/chart_37.org][Chart 37]]
- [[file:charts/chart_38.org][Chart 38]]
- [[file:charts/chart_39.org][Chart 39]]
- [[file:charts/chart_40.org][Chart 40]]

* Stores

Oil, wicks and glass, counted each Sunday.

* Relief

The relief boat calls on the first of the month.
EOF
cat >"$repo/doc/agile/sprint_1.org" <<'EOF'
:PROPERTIES:
:ID: 479C5308-916C-427A-977E-6636A60EF141
:END:
#+title: Sprint 1
#+type: sprint

* Status

| Field | Value   |
|-------+---------|
| State | STARTED |
EOF
git -C "$repo" init -q && git -C "$repo" add -A && git -C "$repo" commit -q -m first ||
    fail "git failed"
git -C "$repo" worktree add -q "$root/shell-test-other" || fail "git worktree add failed"

git -C "$repo" worktree add -q "$root/compass" || fail "git worktree add of compass failed"
rm -rf "$root/compass/doc"
git -c safe.directory="$repository" -C "$repository" archive HEAD doc | tar -x -C "$root/compass" ||
    fail "this repository's documents could not be archived"
git -C "$root/compass" add -A && git -C "$root/compass" commit -q -m "compass's documents" ||
    fail "git failed in the compass worktree"

conninfo="host=$cluster user=compass dbname=postgres"
(cd "$repo" && "$compass" db init --database "$conninfo" >"$root/init.log" 2>&1) ||
    { cat "$root/init.log"; fail "compass db init failed"; }
(cd "$root/compass" && "$compass" sync >"$root/sync-compass.log" 2>&1) ||
    { cat "$root/sync-compass.log"; fail "compass sync of this repository's documents failed"; }
(cd "$root/shell-test-other" && "$compass" sync >"$root/sync-other.log" 2>&1) ||
    { cat "$root/sync-other.log"; fail "compass sync of the second worktree failed"; }
(cd "$repo" && "$compass" sync >"$root/sync.log" 2>&1) ||
    { cat "$root/sync.log"; fail "compass sync failed"; }

node "$workspace/packages/web/e2e/llama_stub.mjs" >"$root/llama.log" 2>&1 &
stub_pid=$!
stub_port=""
for _ in $(seq 100); do
    stub_port="$(sed -n 's|^llama stub on \([0-9]*\)$|\1|p' "$root/llama.log")"
    [ -n "$stub_port" ] && break
    kill -0 "$stub_pid" 2>/dev/null || break
    sleep 0.1
done
[ -n "$stub_port" ] || { cat "$root/llama.log"; fail "the llama-server stub did not start"; }

(cd "$repo" && exec "$compass" serve --listen 127.0.0.1:0 --agent "127.0.0.1:$stub_port" \
    >"$root/serve.log" 2>&1) &
serve_pid=$!
url=""
for _ in $(seq 300); do
    url="$(sed -n 's|^compass: compass.web at \(http://[^ ]*\)/$|\1|p' "$root/serve.log")"
    [ -n "$url" ] && break
    kill -0 "$serve_pid" 2>/dev/null || break
    sleep 0.1
done
[ -n "$url" ] || { cat "$root/serve.log"; fail "compass serve did not start with compass.web"; }

(cd "$workspace/packages/web" &&
    COMPASS_WEB_URL="$url" COMPASS_WEB_REPOSITORY=compass COMPASS_WEB_COMPASS="$compass" \
        COMPASS_WEB_CHECKOUT="$root/compass" COMPASS_AGENT_STUB="http://127.0.0.1:$stub_port" \
        "$playwright" test)
