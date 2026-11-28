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
set -euo pipefail

usage() {
    cat <<'EOF'
usage: product_root_diff.sh <old compass> <new compass> <ORE Studio git dir> <scratch dir> [<option>...]

Extracts ORE Studio's main into <scratch dir>/ore, commits it to a throwaway
repository and runs compass diff over it with the old binary as ORE Studio
configures it, then with the new binary and each <option> passed as --set.
Each run must exit 0 and plan at least one output. Prints whether the two
report the same files with the same bytes.
EOF
}

[ $# -ge 4 ] || { usage >&2; exit 2; }
old="$1"; new="$2"; git_dir="$3"; scratch="$4"; shift 4

ore="$scratch/ore"
rm -rf "${ore:?}"
mkdir -p "$ore"
git --git-dir="$git_dir" archive main | tar -x -C "$ore"
git -C "$ore" init -q
git -C "$ore" add -A
git -C "$ore" -c user.name=scratch -c user.email=scratch@example.invalid \
    commit -qm "ORE Studio main"

settings=()
for option in "$@"; do
    settings+=(--set "$option")
done

run() {
    local name="$1"; shift
    local status=0
    "$@" -C "$ore" diff --files >"$scratch/$name.diff" 2>"$scratch/$name.err" ||
        status=$?
    echo "$status" >"$scratch/$name.status"
    echo "$name: exit $status; $(summary "$name")"
    if [ "$status" -ne 0 ]; then
        echo "$name: compass diff failed; see $scratch/$name.err" >&2
        exit 1
    fi
    if [ "$(outputs "$name")" -eq 0 ]; then
        echo "$name: codegen planned no output; see $scratch/$name.err" >&2
        exit 1
    fi
}

# The first line of the error output is the summary: what would be written
# and what is unchanged. The rest, the directory, the store and the timing,
# differs run to run, so it is dropped.
summary() {
    head -n 1 "$scratch/$1.err" | sed 's/ under .*//'
}

# The outputs the summary counts, written or unchanged, so a run that
# planned nothing cannot pass as identical.
outputs() {
    summary "$1" | awk -F', ' '{
        n = 0
        for (i = 1; i <= NF; i++) { split($i, w, " "); n += w[1] }
        print n
    }'
}

echo "ORE Studio main: $(git --git-dir="$git_dir" rev-parse main)"
run old "$old"
run new "$new" "${settings[@]}"
if cmp -s <(summary old) <(summary new) &&
    cmp -s "$scratch/old.diff" "$scratch/new.diff" &&
    cmp -s <(tail -n +2 "$scratch/old.err") <(tail -n +2 "$scratch/new.err"); then
    echo "same: $(grep -c '^+++ ' "$scratch/old.diff") files differ from disk with either binary, byte for byte alike"
else
    echo "different: see $scratch/old.diff and $scratch/new.diff"
    exit 1
fi
