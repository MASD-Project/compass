#!/usr/bin/env bash
# Review mutations for PR 205: one fault at a time into writes.cpp, rebuild
# compass.serve.tests, run [writes], restore the file from HEAD.
set -uo pipefail
root="$1"
build="$root/build/output/linux-clang-release-ninja"
file="$root/projects/compass.serve/src/query/writes.cpp"
cd "$root/build/output/review/run" || exit 1

verdict() {
    "$build/publish/bin/compass.serve.tests" "[writes]" 2>&1 | grep -E '^(test cases|All tests passed)'
}

printf '%-52s %s\n' "baseline" "$(verdict)"

fault() {
    local name="$1" edit="$2"
    python3 -I -c 'import sys; p = sys.argv[1]; s = open(p).read(); t = eval(sys.argv[2]); assert t != s, "the fault changes nothing"; open(p, "w").write(t)' \
        "$file" "$edit" || exit 1
    if ninja -C "$build" -j2 compass.serve.tests > /dev/null; then
        printf '%-52s %s\n' "$name" "$(verdict)"
    else
        printf '%-52s does not build\n' "$name"
    fi
    git -C "$root" checkout -q -- projects/compass.serve/src/query/writes.cpp
}

fault "a note of another environment is seen" \
    's.replace("\"WHERE n.id = $1::bigint AND ca.environment = $2\\n\"", "\"WHERE n.id = $1::bigint AND $2::text = $2::text\\n\"")'
fault "no write locks its run or note" \
    's.replace("\"\\nFOR UPDATE OF r\"", "\"\"").replace("\")\\nFOR UPDATE OF n\"", "\")\"")'
fault "the action row is written after the commit" \
    's.replace("record(c, who, std::move(a));\n    tx.commit();", "tx.commit();\n    record(c, who, std::move(a));")'
ninja -C "$build" -j2 compass.serve.tests > /dev/null
printf '%-52s %s\n' "restored" "$(verdict)"
git -C "$root" status --porcelain -- projects | wc -l
