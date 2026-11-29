#!/usr/bin/env python3
"""Injects one fault at a time into compass.serve's MCP code, rebuilds
compass.serve.tests, runs its [mcp] tests but the conformance runner, and
restores the file. Each fault must turn the suite red: a nonzero exit status,
with the failed tests named, or a crash.

Usage: mcp_injected_faults.py <checkout> <build preset>
"""
import pathlib
import re
import subprocess
import sys

root = pathlib.Path(sys.argv[1])
preset = sys.argv[2]
tests = root / "build/output" / preset / "publish/bin/compass.serve.tests"
endpoint = "projects/compass.serve/src/mcp/endpoint.cpp"
registry = "projects/compass.serve/src/mcp/session_registry.cpp"
route_tools = "projects/compass.serve/src/mcp/route_tools.cpp"
answer = "projects/compass.serve/include/compass.serve/net/answer.hpp"

FAULTS = [
    ("a session answers whoever names its identifier", registry,
     "if (found == entries_.end() || found->second.owner != owner)\n        return std::nullopt;",
     "if (found == entries_.end())\n        return std::nullopt;"),
    ("a read is not stated idempotent", route_tools,
     ".idempotent = !c.writes || c.idempotent", ".idempotent = c.idempotent"),
    ("an unknown tool answers an error result, not -32602", endpoint,
     'co_return rpc_error(id, code::invalid_params, "No tool is named " + name + ".");',
     'answered = tool_result{.text = "No tool is named " + name + ".", .is_error = true};'),
    ("a tool call ignores the arguments its reader refuses", answer,
     'throw domain::refusal::invalid(std::string("The arguments are not valid: ") + e.what());',
     "static_cast<void>(e);"),
    ("the id is checked after the session, as before the fix", endpoint,
     "    if (id.exists() && !id.is_string() && !id.is_integer())\n        co_return rpc_error({},",
     "    if (false)\n        co_return rpc_error({},"),
    ("a null id is refused as -32602, not -32600", endpoint,
     "code::invalid_request,\n                            \"A request's id is a string or an integer.\",",
     "code::invalid_params,\n                            \"A request's id is a string or an integer.\","),
    ("initialize passes without an id", endpoint,
     "        if (!id.exists())\n            co_return rpc_error(\n                {}, code::invalid_request, \"initialize is a request.\"",
     "        if (false)\n            co_return rpc_error(\n                {}, code::invalid_request, \"initialize is a request.\""),
    ("a client's name is not bounded", endpoint,
     "if (!is_client_name(client))", "if (client.size() > 1000000)"),
    ("behind a gateway the client names its own actor", endpoint,
     'if (options_.local && as_session.get_header("Compass-Actor").empty())',
     'if (as_session.get_header("Compass-Actor").empty())'),
    ("a session answers any served revision", endpoint,
     "!version.empty() && version != session->protocol_version",
     "version == \"no such revision\""),
    ("2025-03-26 is served again", endpoint,
     '{"2025-11-25", "2025-06-18"}', '{"2025-11-25", "2025-06-18", "2025-03-26"}'),
    ("an origin with userinfo is local", endpoint,
     " || origin.find('@') != std::string_view::npos", ""),
    ("a notification with no session answers 200", endpoint,
     "\"The request names no Mcp-Session-Id.\",\n                            http_status::bad_request);",
     "\"The request names no Mcp-Session-Id.\",\n                            http_status::ok);"),
    ("GET does not check the revision", endpoint,
     "http_response endpoint::get(const http_request& req) const {\n    if (auto refused = refusal(req))\n        return *refused;",
     "http_response endpoint::get(const http_request& req) const {"),
    ("DELETE checks neither the revision nor the origin", endpoint,
     "http_response endpoint::remove(const http_request& req) const {\n    if (auto refused = refusal(req))\n        return *refused;",
     "http_response endpoint::remove(const http_request& req) const {"),
    ("a session's owner leaves out the view", endpoint,
     'return req.get_header("Compass-View") + "\\n" + req.get_header("Compass-Subject")',
     'return std::string("\\n") + req.get_header("Compass-Subject")'),
    ("a failing tools/list is not caught", endpoint,
     'log_failure("tools/list", e);\n            co_return rpc_error(id, code::internal_error, "The tools could not be listed.");',
     "static_cast<void>(e);\n            throw;"),
    ("a failing tools/list is not logged", endpoint,
     'log_failure("tools/list", e);\n', "static_cast<void>(e);\n"),
    ("a failing tools/call is not caught", endpoint,
     'log_failure("tools/call", e);\n            answered =',
     "static_cast<void>(e);\n            throw;\n            answered ="),
    ("a failing tools/call is not logged", endpoint,
     'log_failure("tools/call", e);\n', "static_cast<void>(e);\n"),
    ("a route's failing tool is not caught", route_tools,
     "    } catch (const std::exception& e) {\n        std::cerr",
     "    } catch (const std::length_error& e) {\n        std::cerr"),
    ("a route's failing tool is not logged", route_tools,
     'std::cerr << ("compass serve: " + found->catalogue.tool + " failed: " + e.what() + "\\n")\n                  << std::flush;',
     "static_cast<void>(e);"),
    ("destructive and idempotent are swapped", route_tools,
     ".destructive = c.writes && c.destructive,\n                       .idempotent = !c.writes || c.idempotent",
     ".destructive = c.writes && c.idempotent,\n                       .idempotent = !c.writes || c.destructive"),
    ("an idle session answers on its own use", registry,
     "    if (now - found->second.last_used > idle_limit_) {\n        entries_.erase(found);\n        return std::nullopt;\n    }\n",
     ""),
    ("idle sessions are never evicted", registry,
     "    std::erase_if(entries_,\n                  [&](const auto& item) { return now - item.second.last_used > idle_limit_; });",
     "    static_cast<void>(now);"),
    ("a full registry grows past its capacity", registry,
     "if (!entries_.empty() && entries_.size() >= capacity_) {",
     "if (!entries_.empty() && entries_.size() >= capacity_ + 1000000) {"),
    ("the tool door lets an escaped NUL through", answer,
     "if (!is_json_text(arguments))", "if (arguments.empty() && !arguments.empty())"),
]


def run(label, file, old, new):
    path = root / file
    original = path.read_text()
    if original.count(old) != 1:
        sys.exit(f"{label}: the fault site is not unique in {file}")
    path.write_text(original.replace(old, new))
    try:
        subprocess.run(["cmake", "--build", "--preset", preset, "-j2",
                        "--target", "compass.serve.tests"],
                       cwd=root, check=True, stdout=subprocess.DEVNULL)
        ran = subprocess.run([str(tests), "[mcp]~[conformance]"], cwd=root,
                             capture_output=True, text=True)
    finally:
        path.write_text(original)
    failed = sorted(set(re.findall(r"^-{79}\n(.+)\n", ran.stdout, re.M)) -
                    {"compass.serve.tests is a Catch2 v3 test binary."})
    summary = [line for line in ran.stdout.splitlines() if "test cases" in line]
    print(f"== {label}")
    for name in failed:
        print(f"    failed: {name}")
    print(summary[-1] if summary else f"    no summary: the binary ended with {ran.returncode}")
    print(f"-- exit status {ran.returncode}")
    return ran.returncode != 0


red = sum(run(*fault) for fault in FAULTS)
subprocess.run(["cmake", "--build", "--preset", preset, "-j2", "--target",
                "compass.serve.tests"], cwd=root, check=True, stdout=subprocess.DEVNULL)
restored = subprocess.run([str(tests), "[mcp]~[conformance]"], cwd=root,
                          capture_output=True, text=True)
print(f"== {red} of {len(FAULTS)} faults turn [mcp] red")
print([line for line in restored.stdout.splitlines() if "test cases" in line or
       "All tests passed" in line][-1])
print(f"-- restored: exit status {restored.returncode}")
sys.exit(0 if red == len(FAULTS) and restored.returncode == 0 else 1)
