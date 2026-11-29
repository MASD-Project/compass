#!/bin/bash
# Says, for each file of projects/compass.http, whether git log --follow
# reaches a commit from before the move, and prints the old name's mentions
# left in the tree with the count per file.
# Usage: rename_follow_check.sh <repository root> <move commit>
set -eu
root="$1"
move="$2"
cd "$root"
followed=0
lost=0
while read -r f; do
    if git log --follow --format=%H -- "$f" | grep -qv -e "$move" -e "$(git rev-parse HEAD)"; then
        followed=$((followed + 1))
    else
        lost=$((lost + 1))
        echo "LOST $f"
    fi
done < <(git ls-files projects/compass.http)
echo "followed past the move: ${followed}, lost: ${lost}"
echo
echo "old name left in the tree (pattern: compass::serve, compass.serve, compass_serve, COMPASS_SERVE_, relative serve::):"
grep -rnoE 'compass::serve\b|compass\.serve\b|compass_serve\b|\bCOMPASS_SERVE_|(^|[^[:alnum:]_:])serve::' \
    --exclude-dir=.git --exclude-dir=vcpkg --exclude-dir=build . \
    | grep -v '/evidence/rename_compass_serve_to_compass_http.py' \
    | grep -v '/evidence/rename_follow_check' \
    | awk -F: '{print $1}' | sed 's|^\./||' | sort | uniq -c | sort -rn
