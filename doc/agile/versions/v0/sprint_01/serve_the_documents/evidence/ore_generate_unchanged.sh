#!/usr/bin/env bash
# Generates a scratch copy of ORE Studio's main with two compass binaries,
# each into a fresh output root, and compares every file they write: by
# count, by a hash over each file's path and bytes, and by diff.
# Usage: ore_generate_unchanged.sh <old compass> <new compass> <scratch dir holding ore/>
set -euo pipefail
old="$1"
new="$2"
S="$3"
ore="$S/ore"

tree_hash() { (cd "$1" && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum | cut -d' ' -f1); }

rm -rf "${S:?}/gen-old" "${S:?}/gen-new" "${ore:?}/build/gen"
for which in old new; do
    "${!which}" -C "$ore" generate --out build/gen > "$S/gen-$which.log" 2>&1 || true
    mv "$ore/build/gen" "$S/gen-$which"
    echo "$which: $(grep -o '^[0-9]* written, [0-9]* unchanged, [0-9]* restored, [0-9]* removed' \
        "$S/gen-$which.log" | tail -1); $(find "$S/gen-$which" -type f | wc -l) files; tree $(tree_hash "$S/gen-$which")"
done
if diff -r -q "$S/gen-old" "$S/gen-new"; then
    echo "diff -r: no file differs"
fi
