#!/bin/bash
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
# Runs the compass executable named by $1 over a fresh git repository:
# generate, diff, check, then check again after fixing the one finding;
# then the same commands configured by a .compass.org.
set -u

compass="$1"
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
export HOME="$root/home" XDG_CONFIG_HOME="$root/home/.config"
export GIT_CONFIG_NOSYSTEM=1

fail() {
    echo "end_to_end: $*" >&2
    exit 1
}

expect() {
    local want="$1" name="$2"
    shift 2
    "$@" >"$root/out" 2>"$root/err"
    local got=$?
    [ "$got" -eq "$want" ] || {
        cat "$root/out" "$root/err" >&2
        fail "$name exited $got, expected $want"
    }
}

repo="$root/repo"
mkdir -p "$repo/doc/meta" "$HOME"
cat >"$repo/doc/meta/document_type_task.org" <<'EOF'
#+title: Document type: task
#+type: meta

* Contract

- Required sections ::
  - =* Goal= — one paragraph.
  - =* Result= — filled at the end.
EOF
printf '#+title: Task: a\n#+type: task\n* Goal\n' >"$repo/doc/task_a.org"
git -C "$repo" init -q || fail "git init failed"
git -C "$repo" add -A || fail "git add failed"

cd "$repo" || fail "no repository"

expect 0 "generate" "$compass" generate
grep -q '^1 written, ' "$root/out" || fail "generate wrote no file"
[ -f build/output/compass/doc/document_index.tsv ] ||
    fail "the index is not under the default output root"

expect 0 "diff" "$compass" diff
[ -s "$root/out" ] && fail "diff printed a diff after generate"

expect 1 "check" "$compass" check
grep -q '^doc/task_a.org:2:9: required_sections/missing_section: ' \
    "$root/out" || fail "check did not report the missing section"

printf '#+title: Task: a\n#+type: task\n* Goal\n* Result\n' \
    >"$repo/doc/task_a.org"
expect 0 "check after the fix" "$compass" check

cat >"$repo/.compass.org" <<'EOF'
#+title: Compass configuration
#+output: configured

* Codecs

| name              | enabled | options        |
|-------------------+---------+----------------|
| document_index    | yes     | path=index.tsv |
| required_sections | no      |                |
EOF
printf '#+title: Task: a\n#+type: task\n* Goal\n' >"$repo/doc/task_a.org"

expect 0 "config" "$compass" config
grep -qx 'output = configured (.compass.org:2)' "$root/out" ||
    fail "config did not report the output root from the file"
grep -qx 'required_sections.enabled = false (.compass.org:9)' "$root/out" ||
    fail "config did not report the disabled codec"

expect 1 "check before the configured outputs are generated" \
    "$compass" check
grep -q '^configured/index.tsv:1:1: document_index/drift: ' "$root/out" ||
    fail "check did not report the output generate would write"

expect 0 "configured generate" "$compass" generate
[ -f configured/index.tsv ] ||
    fail "the index is not where the configuration puts it"

expect 0 "check with required_sections disabled" "$compass" check
expect 1 "check with required_sections enabled on the command line" \
    "$compass" check --set required_sections.enabled=true

printf '* Codecs\n| document_index | perhaps | |\n' >"$repo/.compass.org"
expect 2 "a malformed configuration" "$compass" check
grep -q '^compass: .compass.org:2: enabled is .perhaps.; fix: ' \
    "$root/err" || fail "the configuration error names no line"

expect 2 "an unknown command" "$compass" write

# An older compass-ng on PATH, as a release install leaves one: the hooks
# must run this compass, and a sync that fails must say why somewhere.
rm "$repo/.compass.org"
mkdir -p "$root/old"
printf '#!/bin/sh\necho "old compass-ng ran" >"%s/old/ran"\n' "$root" \
    >"$root/old/compass-ng"
chmod +x "$root/old/compass-ng"
export PATH="$root/old:$PATH"
expect 0 "db hooks install" "$compass" db hooks install
git -c user.name=e2e -c user.email=e2e@localhost commit -q -m first ||
    fail "git commit failed"
git checkout -q -b hooked || fail "git checkout failed"
for _ in $(seq 100); do
    grep -q 'no database is configured' \
        .git/compass-sync-post-checkout.log 2>/dev/null && break
    sleep 0.1
done
[ -e "$root/old/ran" ] && fail "the hook ran the older compass-ng on PATH"
grep -q 'no database is configured' \
    .git/compass-sync-post-checkout.log 2>/dev/null ||
    fail "the hook's failed sync left no reason in its log"
exit 0
