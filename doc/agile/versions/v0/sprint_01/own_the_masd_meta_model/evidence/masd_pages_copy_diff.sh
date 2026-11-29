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
usage: masd_pages_copy_diff.sh <compass> <ORE Studio git dir> <scratch dir> [<commit>]

Runs compass diff over scratch copies of ORE Studio at <commit>, by default
7ecea3088c, the commit compass's copies were made from:

  own        ORE Studio's configuration as it is, its library alone;
  both       the library @compass,projects/ores.codegen/library with ORE
             Studio's copies of the copied families still in place, which
             must refuse: a node lives in one library;
  own_off    own with tangle, tangle_check, check_inventory and
             physical_inventory off, the codecs that read the templates
             directory alone rather than the layered library;
  copied     the layered library and the same codecs off, over a second
             scratch copy that leaves out ORE Studio's copies of the
             copied families, so compass's copies render them;
  inventory  copied with physical_inventory on, to show what it would
             rewrite: it reads ORE Studio's templates directory alone.

copied must plan and write what own_off does. The compass binary must sit in a
bin directory with share/compass/masd beside it, as a build lays it out.
The scratch directory must not hold ore or ore_without_copies. Nothing
is read from the ORE Studio repository but an archive of <commit>. The files
left out of the second copy are the ones masd_pages_copy.py --sources lists.
EOF
}

[ $# -eq 3 ] || [ $# -eq 4 ] || { usage >&2; exit 2; }
compass="$1"; git_dir="$2"; scratch="$3"; commit="${4:-7ecea3088c}"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

templates=projects/ores.codegen/library/templates

# Each run gets a fresh scratch copy, so nothing is deleted: ORE Studio
# minus the files compass ships is an archive extracted without them.
extract() {
    local into="$1"; shift
    mkdir "$into"
    git --git-dir="$git_dir" archive "$commit" | tar -x -C "$into" "$@"
    git -C "$into" init -q
    git -C "$into" add -A
    git -C "$into" -c user.name=scratch -c user.email=scratch@example.invalid \
        commit -qm "ORE Studio $commit"
}

ore="$scratch/ore"
extract "$ore"

shipped=()
while read -r src; do
    case "$src" in
        "$templates"/*) shipped+=(--exclude="$src") ;;
    esac
done < <(python3 -I "$here/masd_pages_copy.py" --sources "$ore")
without="$scratch/ore_without_copies"
extract "$without" "${shipped[@]}"

layered=(--set codegen.library=@compass,projects/ores.codegen/library)

run() {
    local name="$1" tree="$2"; shift 2
    local status=0
    "$compass" -C "$tree" diff --files "$@" >"$scratch/$name.diff" \
        2>"$scratch/$name.err" || status=$?
    echo "$status" >"$scratch/$name.status"
    echo "$name: exit $status; $(head -n 1 "$scratch/$name.err" | sed 's/ under .*//')"
    return "$status"
}

echo "ORE Studio: $(git --git-dir="$git_dir" rev-parse "$commit")"
run own "$ore"

if run both "$ore" "${layered[@]}"; then
    echo "both: rendered with a node in two libraries" >&2
    exit 1
fi
grep -m 1 'both hold the node' "$scratch/both.err"

echo "left out of the second copy: ${#shipped[@]} files compass ships"

off=(--set tangle.enabled=false --set tangle_check.enabled=false
    --set check_inventory.enabled=false --set physical_inventory.enabled=false)
run own_off "$ore" "${off[@]}"
run copied "$without" "${layered[@]}" "${off[@]}"
summary() { head -n 1 "$scratch/$1.err" | sed "s/ under .*//"; }
if [ "$(summary own_off)" = "$(summary copied)" ] &&
    cmp -s "$scratch/own_off.diff" "$scratch/copied.diff"; then
    echo "copied: plans and writes what own_off does, $(grep -c "^+++ " "$scratch/copied.diff") files to write"
else
    echo "copied: different; see $scratch/copied.diff and $scratch/copied.err"
    exit 1
fi

run inventory "$without" "${layered[@]}" --set tangle.enabled=false \
    --set tangle_check.enabled=false --set check_inventory.enabled=false || true
grep "^  write " "$scratch/inventory.err" || true
