#!/bin/bash
# Usage: prove_on_ore_studio.sh <compass> <ores.git> <scratch> <rev> <codec> [check-doc ...]
#
# Archives ORE Studio at <rev> into <scratch>/<rev>, copies each check
# document given into its compass/checks/ without its evidence filetag,
# and runs compass check over <codec> alone. The tag keeps the copy here
# out of compass's own checks; dropped, it is the page ORE Studio runs.
# The ORE Studio repository is only read, by git archive.
set -eu
compass=$1; ores=$2; scratch=$3; rev=$4; codec=$5; shift 5
dir=$scratch/$rev
if [ ! -d "$dir" ]; then
    mkdir -p "$dir"
    git --git-dir="$ores" archive "$rev" | tar -x -C "$dir"
    git -C "$dir" init -q
fi
mkdir -p "$dir/compass/checks"
for doc in "$@"; do
    sed 's/^\(#+filetags: .*:\)evidence:$/\1/' "$doc" \
        > "$dir/compass/checks/$(basename "$doc")"
done
git -C "$dir" add -A
git -C "$dir" -c user.name=prove -c user.email=prove@localhost \
    commit -qm "$rev" --allow-empty
"$compass" -C "$dir" -j 2 check --codec "$codec" 2>&1 |
    grep -E "^[^ ].*:[0-9]+:[0-9]+: |diagnostics?$" | cut -c1-240 || true
