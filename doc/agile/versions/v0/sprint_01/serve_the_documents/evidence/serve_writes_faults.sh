#!/usr/bin/env bash
# Injects one fault at a time into the write half, rebuilds the test binary
# that covers it, runs that binary's tests and restores the file. Each
# fault must make its suite fail.
# Usage: serve_writes_faults.sh <build dir>
set -uo pipefail
root=$(git rev-parse --show-toplevel)
build="$1"

# fault <name> <file> <python expression over s> <test target> <test filter>
fault() {
    local name="$1" file="$2" edit="$3" target="$4" filter="$5"
    python3 -I -c 'import sys; p = sys.argv[1]; s = open(p).read(); t = eval(sys.argv[2]); assert t != s, "the fault changes nothing"; open(p, "w").write(t)' \
        "$root/$file" "$edit" || exit 1
    if ninja -C "$build" -j2 "$target" > /dev/null; then
        local summary
        summary=$("$build/publish/bin/$target" "$filter" 2>&1 | grep -E '^(test cases|All tests passed)')
        printf '%-44s %s\n' "$name" "$summary"
    else
        printf '%-44s does not build\n' "$name"
    fi
    git -C "$root" checkout -q -- "$file"
}

fault "a write records no actor" projects/compass.serve/src/query/writes.cpp \
    's.replace("a.actor = who.actor;", "a.actor = std::nullopt;")' \
    compass.serve.tests "[writes]"
fault "a run of another environment is seen" projects/compass.serve/src/query/writes.cpp \
    's.replace("\"WHERE r.id = $1::bigint AND ca.environment = $2\\n\"", "\"WHERE r.id = $1::bigint AND $2::text = $2::text\\n\"")' \
    compass.serve.tests "[writes]"
fault "a conflict answers 400" projects/compass.serve/src/app/service.cpp \
    's.replace("case conflict: return {http_status::conflict, \"conflict\", e.what()};", "case conflict: break;")' \
    compass.serve.tests "[writes]"
fault "migration 3 lacks the note index" projects/compass.db/src/ops/migrations.cpp \
    's.replace("CREATE INDEX action_note ON activity.action (note) WHERE note IS NOT NULL;\n", "")' \
    compass.db.tests "[migrations]"
fault "the export names the person as an agent" projects/compass.db/src/query/campaign_export.cpp \
    's.replace("a.actor <> a.subject", "a.actor IS NOT NULL")' \
    compass.cli.tests "[test_export]"
ninja -C "$build" -j2 compass.serve.tests compass.db.tests compass.cli.tests > /dev/null
echo "restored: $(git -C "$root" status --porcelain -- projects | wc -l) files differ from HEAD"
