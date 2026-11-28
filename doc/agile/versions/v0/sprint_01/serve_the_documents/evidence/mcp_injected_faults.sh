#!/usr/bin/env bash
# Injects one fault at a time into compass.serve's MCP code, rebuilds
# compass.serve.tests, runs its [mcp] tests and restores the file. Each fault
# must turn the suite red; the last line of each run is Catch2's summary.
# Usage: mcp_injected_faults.sh <checkout> <build preset>
set -euo pipefail
root="$1"
preset="$2"
tests="$root/build/output/$preset/publish/bin/compass.serve.tests"

inject() {
    local label="$1" file="$2" from="$3" to="$4"
    local path="$root/$file"
    cp "$path" "$path.orig"
    python3 -I -c '
import sys
path, old, new = sys.argv[1:4]
text = open(path).read()
assert text.count(old) == 1, "the fault site is not unique"
open(path, "w").write(text.replace(old, new))
' "$path" "$from" "$to"
    cmake --build --preset "$preset" --target compass.serve.tests > /dev/null
    set +e
    "$tests" "[mcp]" > "$path.run" 2>&1
    local status=$?
    set -e
    mv "$path.orig" "$path"
    touch "$path"
    echo "== $label"
    grep -A1 -E "^-{79}$" "$path.run" | grep -vE "^(-{79}|--|.*\.cpp:[0-9]+|)$" | sort -u | sed "s/^/    failed: /"
    grep "test cases" "$path.run"
    echo "-- exit status $status"
    rm -f "$path.run"
}

cd "$root"
inject "a session answers whoever names its identifier" \
    projects/compass.serve/src/mcp/session_registry.cpp \
    'if (found == entries_.end() || found->second.owner != owner)
        return std::nullopt;' \
    'if (found == entries_.end())
        return std::nullopt;'
inject "a read is not stated idempotent" \
    projects/compass.serve/src/mcp/route_tools.cpp \
    '.idempotent = !c.writes || c.idempotent' \
    '.idempotent = c.idempotent'
inject "an unknown tool answers an error result, not -32602" \
    projects/compass.serve/src/mcp/endpoint.cpp \
    'co_return rpc_error(id, code::invalid_params, "No tool is named " + name + ".");' \
    'answered = tool_result{.text = "No tool is named " + name + ".", .is_error = true};'
inject "a tool call ignores the arguments its reader refuses" \
    projects/compass.serve/include/compass.serve/net/answer.hpp \
    'throw domain::refusal::invalid(std::string("The arguments are not valid: ") + e.what());' \
    'static_cast<void>(e);'
cmake --build --preset "$preset" --target compass.serve.tests > /dev/null
set +e
"$tests" "[mcp]" | grep -E "All tests passed|test cases"
echo "-- restored: exit status $?"
