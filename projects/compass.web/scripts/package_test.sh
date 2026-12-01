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
#   package_test.sh <cpack executable> <build directory>
#
# It also checks the @compass/pages tarball the build packed for ores.web.
#
# The archive goes to a directory of the test's own, so the test never
# replaces the packages a build or a release wrote.
set -u -o pipefail

cpack="$1"
build="$(realpath "$2")"

skip() {
    echo "package_test: skipped: $*"
    exit 77
}

fail() {
    echo "package_test: $*" >&2
    exit 1
}

command -v curl >/dev/null || skip "no curl"
pg_bin=""
if command -v initdb >/dev/null; then
    pg_bin="$(dirname "$(command -v initdb)")"
else
    pg_bin="$(ls -d /usr/lib/postgresql/*/bin 2>/dev/null | sort -V | tail -n 1)"
fi
[ -n "$pg_bin" ] && [ -x "$pg_bin/initdb" ] || skip "no PostgreSQL server programs"

root="$(mktemp -d)"
cluster="$(mktemp -d)"
serve_pid=""
as_postgres=()
cleanup() {
    [ -n "$serve_pid" ] && kill "$serve_pid" 2>/dev/null && wait "$serve_pid" 2>/dev/null
    ${as_postgres[@]+"${as_postgres[@]}"} "$pg_bin/pg_ctl" -D "$cluster/data" -m immediate -w -s stop \
        >/dev/null 2>&1
    rm -rf "$root" "$cluster"
}
trap cleanup EXIT

"$cpack" -G TGZ --config "$build/CPackConfig.cmake" -B "$root/cpack" \
    -D CPACK_OUTPUT_FILE_PREFIX="$root/packages" >"$root/cpack.log" 2>&1 ||
    { cat "$root/cpack.log"; fail "cpack failed"; }
archive="$(ls "$root"/packages/compass-*.tar.gz 2>/dev/null | head -n 1)"
[ -n "$archive" ] || { cat "$root/cpack.log"; fail "cpack wrote no archive"; }
mkdir "$root/unpacked"
tar -xzf "$archive" -C "$root/unpacked" || fail "cannot unpack $(basename "$archive")"
compass="$(find "$root/unpacked" -path '*/bin/compass' -type f | head -n 1)"
[ -n "$compass" ] || fail "$(basename "$archive") holds no bin/compass"
web="$(dirname "$compass")/../share/compass/web"
[ -f "$web/index.html" ] ||
    fail "$(basename "$archive") holds no share/compass/web/index.html beside bin/compass"
assets="$(grep -o '"/assets/[^"]*"' "$web/index.html" | tr -d '"')"
[ -n "$assets" ] || fail "the packed index.html names no asset"
for asset in $assets; do
    [ -f "$web$asset" ] || fail "the packed index.html names $asset, which the archive lacks"
done

pages="$(ls "$build"/packages/compass-pages-*.tgz 2>/dev/null | head -n 1)"
[ -n "$pages" ] || fail "the build wrote no @compass/pages tarball"
mkdir "$root/pages"
tar -xzf "$pages" -C "$root/pages" || fail "cannot unpack $(basename "$pages")"
[ -f "$root/pages/package/dist/index.js" ] || fail "$(basename "$pages") holds no dist/index.js"
clashes="$(tar -tzf "$pages" | sort -f | uniq -Di)"
[ -z "$clashes" ] || fail "$(basename "$pages") holds names that differ only in case: $clashes"
for module in $(cd "$root/pages/package/dist" && find . -name '*.js'); do
    stem="${module%.js}"
    [ -f "$root/pages/package/src/$stem.ts" ] || [ -f "$root/pages/package/src/$stem.tsx" ] ||
        fail "$(basename "$pages") holds dist/${stem#./}.js with no source"
done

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

export HOME="$root/home" GIT_CONFIG_NOSYSTEM=1
mkdir -p "$HOME"
git config --global user.name "package test"
git config --global user.email "package-test@localhost"
repo="$root/package-test"
mkdir -p "$repo/doc"
cat >"$repo/doc/hello.org" <<'EOF'
:PROPERTIES:
:ID: 2E9B6C14-7A3F-4D05-B8E1-0C4F9A6D3B72
:END:
#+title: Hello
#+type: knowledge

A document for the package test.
EOF
git -C "$repo" init -q && git -C "$repo" add -A && git -C "$repo" commit -q -m first ||
    fail "git failed"
(cd "$repo" && "$compass" db init --database "host=$cluster user=compass dbname=postgres" \
    >"$root/init.log" 2>&1) || { cat "$root/init.log"; fail "compass db init failed"; }

(cd "$repo" && exec "$compass" serve --listen 127.0.0.1:0 >"$root/serve.log" 2>&1) &
serve_pid=$!
url=""
for _ in $(seq 300); do
    url="$(sed -n 's|^compass: compass.web at \(http://[^ ]*\)/$|\1|p' "$root/serve.log")"
    [ -n "$url" ] && break
    kill -0 "$serve_pid" 2>/dev/null || break
    sleep 0.1
done
[ -n "$url" ] || { cat "$root/serve.log"; fail "the packed compass did not serve compass.web"; }

curl -fsS -o "$root/index.html" "$url/" || fail "GET / failed"
cmp -s "$root/index.html" "$web/index.html" || fail "GET / is not the packed index.html"
for asset in $assets; do
    curl -fsS -o "$root/asset" "$url$asset" || fail "GET $asset failed"
    cmp -s "$root/asset" "$web$asset" || fail "GET $asset is not the packed file"
done
echo "package_test: $(basename "$archive") served / and $(wc -w <<<"$assets") assets;" \
    "$(basename "$pages") holds only built modules"
