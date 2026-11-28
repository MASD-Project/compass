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
usage: masd_library_diff.sh <old compass> <new compass> <ORE Studio git dir> <scratch dir>

Runs compass diff over a scratch copy of ORE Studio's main three times and
compares each with the first:

  old      the old binary, as ORE Studio configures it;
  layered  the new binary, its library @compass,projects/ores.codegen/library;
  shipped  the same, with ORE Studio's cmake_component_root.mustache deleted
           and tangle, tangle_check and check_inventory off, so compass's
           copy renders it. With tangle off its outputs are not planned, so
           only the files shipped would write are compared with old's.

Each run must exit 0 and plan at least one output. The new binary is given
the options Name the product root added. It must sit
in a bin directory with share/compass/masd beside it, as a build or the
package lays it out.
EOF
}

[ $# -eq 4 ] || { usage >&2; exit 2; }
old="$1"; new="$2"; git_dir="$3"; scratch="$4"

ore="$scratch/ore"
rm -rf "${ore:?}"
mkdir -p "$ore"
git --git-dir="$git_dir" archive main | tar -x -C "$ore"
git -C "$ore" init -q
git -C "$ore" add -A
git -C "$ore" -c user.name=scratch -c user.email=scratch@example.invalid \
    commit -qm "ORE Studio main"

product=(--set codegen.product=ores
    --set component_files.library=projects/ores.codegen/library
    --set physical_inventory.directory=projects/ores.codegen/library/templates
    --set physical_inventory.product=ores
    --set component_docs.product=ores
    --set component_docs.exceptions=projects/ores.codegen/docs_exceptions.txt
    --set codegen.library=@compass,projects/ores.codegen/library)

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

same_as_old() {
    if cmp -s <(summary old) <(summary "$1") &&
        cmp -s "$scratch/old.diff" "$scratch/$1.diff" &&
        cmp -s <(tail -n +2 "$scratch/old.err") <(tail -n +2 "$scratch/$1.err"); then
        echo "$1: same as old, $(grep -c '^+++ ' "$scratch/$1.diff") files"
    else
        echo "$1: different; see $scratch/$1.diff and $scratch/$1.err"
        return 1
    fi
}

same_files_as_old() {
    if cmp -s "$scratch/old.diff" "$scratch/$1.diff"; then
        echo "$1: writes the same files as old, $(grep -c '^+++ ' "$scratch/$1.diff") files"
    else
        echo "$1: different; see $scratch/$1.diff and $scratch/$1.err"
        return 1
    fi
}

echo "ORE Studio main: $(git --git-dir="$git_dir" rev-parse main)"
run old "$old"
run layered "$new" "${product[@]}"
same_as_old layered

rm "$ore/projects/ores.codegen/library/templates/cmake_component_root.mustache"
run shipped "$new" "${product[@]}" --set tangle.enabled=false \
    --set tangle_check.enabled=false --set check_inventory.enabled=false
same_files_as_old shipped
