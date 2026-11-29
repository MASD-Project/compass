"""Probes compass serve's /mcp over real HTTP. Usage: probe.py <port>"""
import http.client
import json
import sys

PORT = int(sys.argv[1])


def send(method, body=None, headers=None, path="/mcp"):
    conn = http.client.HTTPConnection("127.0.0.1", PORT, timeout=20)
    h = {"Accept": "application/json, text/event-stream"}
    if body is not None and not (headers and "Content-Type" in headers):
        h["Content-Type"] = "application/json"
    h.update(headers or {})
    try:
        conn.request(method, path, body=body, headers=h)
        r = conn.getresponse()
        return r.status, dict(r.getheaders()), r.read().decode("utf-8", "replace")
    except Exception as e:
        return None, {}, "NO RESPONSE: %r" % e
    finally:
        conn.close()


def show(label, result, cut=260):
    status, headers, body = result
    print("%s -> %s %s" % (label, status, body[:cut].replace("\n", " ")))
    return result


def init(name="probe", extra=None, version="2025-11-25"):
    params = {"protocolVersion": version, "capabilities": {}}
    if name is not None:
        params["clientInfo"] = {"name": name, "version": "1"}
    s, h, b = send("POST", json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                                       "params": params}), extra)
    return h.get("Mcp-Session-Id") or h.get("mcp-session-id"), s, b


def rpc(session, payload, extra=None):
    h = {"Mcp-Session-Id": session} if session else {}
    h.update(extra or {})
    return send("POST", payload if isinstance(payload, str) else json.dumps(payload), h)


def call(session, name, args, extra=None):
    return rpc(session, {"jsonrpc": "2.0", "id": 7, "method": "tools/call",
                         "params": {"name": name, "arguments": args}}, extra)


print("== browser-shaped requests (the #205 hole)")
ping = '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"clientInfo":{"name":"web"}}}'
show("cross-site Origin, text/plain", send("POST", ping, {"Origin": "https://evil.example", "Content-Type": "text/plain"}))
show("no Origin, text/plain", send("POST", ping, {"Content-Type": "text/plain"}))
show("no Origin, Sec-Fetch-Site cross-site", send("POST", ping, {"Sec-Fetch-Site": "cross-site", "Content-Type": "text/plain"}))
show("Origin http://localhost:9999, cross-site, text/plain", send("POST", ping, {"Origin": "http://localhost:9999", "Sec-Fetch-Site": "cross-site", "Content-Type": "text/plain"}))
show("Origin null", send("POST", ping, {"Origin": "null"}))
show("Origin http://localhost:1@evil.example", send("POST", ping, {"Origin": "http://localhost:1@evil.example"}))
show("Origin http://127.0.0.1.evil.example", send("POST", ping, {"Origin": "http://127.0.0.1.evil.example"}))
show("Host evil.example, no Origin", send("POST", ping, {"Host": "evil.example"}))
show("HTTP read route, cross-site Origin", send("GET", None, {"Origin": "https://evil.example"}, "/v1/version"))

print("== sessions")
sid, s, b = init()
print("session id:", sid, "len", len(sid or ""))
ids = {init()[0] for _ in range(50)}
print("50 more ids distinct:", len(ids) == 50)
show("ping", rpc(sid, {"jsonrpc": "2.0", "id": 2, "method": "ping"}))
show("oldest of 51 same-owner sessions", rpc(sid, {"jsonrpc": "2.0", "id": 2, "method": "ping"}))
sid, _, _ = init()
show("another subject's use", rpc(sid, {"jsonrpc": "2.0", "id": 2, "method": "ping"}, {"Compass-Subject": "mallory"}))
show("another view's use", rpc(sid, {"jsonrpc": "2.0", "id": 2, "method": "ping"}, {"Compass-View": "public"}))
show("notification without session", send("POST", '{"jsonrpc":"2.0","method":"notifications/initialized"}'))
show("header version 2025-03-26 on a 2025-11-25 session", rpc(sid, {"jsonrpc": "2.0", "id": 2, "method": "ping"}, {"MCP-Protocol-Version": "2025-03-26"}))
show("batch at 2025-03-26", rpc(init(version="2025-03-26")[0], '[{"jsonrpc":"2.0","id":1,"method":"ping"}]', {"MCP-Protocol-Version": "2025-03-26"}))

print("== JSON-RPC")
show("id null", rpc(sid, '{"jsonrpc":"2.0","id":null,"method":"ping"}'))
show("id 1.5", rpc(sid, '{"jsonrpc":"2.0","id":1.5,"method":"ping"}'))
show("initialize, id an object", send("POST", '{"jsonrpc":"2.0","id":{"a":true},"method":"initialize"}'))
show("request without method", rpc(sid, '{"jsonrpc":"2.0","id":3}'))
show("tools/call params a string", rpc(sid, '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":"x"}'))

print("== tools")
s, h, b = rpc(sid, {"jsonrpc": "2.0", "id": 3, "method": "tools/list"})
tools = json.loads(b)["result"]["tools"]
print("content-type:", h.get("Content-Type"), "tools:", len(tools))
for t in tools:
    sch = t["inputSchema"]
    assert sch.get("type") == "object", t["name"]
    print("  %-24s keys=%s required=%s addl=%s" % (t["name"], sorted(sch.keys()), sch.get("required"), sch.get("additionalProperties")))
print(json.dumps(tools[0], indent=None)[:1500])
show("get_version", call(sid, "get_version", {}), 400)
show("search limit 101", call(sid, "search_documents", {"environment": "main", "q": "compass", "limit": 101}), 300)
show("search limit 4294967295", call(sid, "search_documents", {"environment": "main", "q": "compass", "limit": 4294967295}), 200)
show("search NUL in q", call(sid, "search_documents", {"environment": "main", "q": "a\u0000b"}), 300)
show("search lone surrogate", rpc(sid, '{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"search_documents","arguments":{"environment":"main","q":"\\ud800"}}}'), 300)
show("search via public view session", call(init(extra={"Compass-View": "public"})[0], "list_documents", {"environment": "main"}, {"Compass-View": "public"}), 200)
show("list_documents team", call(sid, "list_documents", {"environment": "main", "limit": 1}), 200)
show("list_environments", call(sid, "list_environments", {}), 300)
show("unknown view", send("POST", ping, {"Compass-View": "nope"}))
nameless, _, _ = init(name=None)
show("get_version, no clientInfo", call(nameless, "get_version", {}), 200)

print("== size and depth")
big = "x" * 900000
bsid, s, b = init(name=big)
print("900 kB client name accepted:", s, "session", bool(bsid))
for depth in (1000, 20000, 100000, 400000):
    deep = "[" * depth + "]" * depth
    show("initialize, id nested %d deep" % depth, send("POST", '{"jsonrpc":"2.0","id":%s,"method":"initialize"}' % deep), 80)
    show("  server alive", send("GET", None, None, "/v1/version"), 60)
for depth in (20000, 400000):
    deep = "[" * depth + "]" * depth
    show("tools/call, arguments.q nested %d deep" % depth, rpc(sid, '{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"search_documents","arguments":{"environment":"main","q":%s}}}' % deep), 120)
    show("  server alive", send("GET", None, None, "/v1/version"), 60)
