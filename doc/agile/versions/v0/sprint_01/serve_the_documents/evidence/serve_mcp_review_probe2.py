"""Depth probes that do not touch the id. Usage: probe2.py <port>"""
import http.client
import json
import sys

PORT = int(sys.argv[1])


def send(method, body=None, headers=None, path="/mcp"):
    conn = http.client.HTTPConnection("127.0.0.1", PORT, timeout=30)
    h = {"Content-Type": "application/json"}
    h.update(headers or {})
    try:
        conn.request(method, path, body=body, headers=h)
        r = conn.getresponse()
        return r.status, dict(r.getheaders()), r.read().decode("utf-8", "replace")
    except Exception as e:
        return None, {}, "NO RESPONSE: %r" % e
    finally:
        conn.close()


def alive():
    return send("GET", None, None, "/v1/version")[0]


s, h, b = send("POST", json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                                   "params": {"clientInfo": {"name": "probe"}}}))
sid = h.get("Mcp-Session-Id")
for depth in (20000, 400000):
    deep = "[" * depth + "]" * depth
    for label, body in (
        ("arguments.q", '{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"search_documents","arguments":{"environment":"main","q":%s}}}' % deep),
        ("arguments.filter", '{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"search_documents","arguments":{"environment":"main","q":"x","filter":%s}}}' % deep.replace("[", '{"a":').replace("]", "}").replace('{"a":}', '{"a":1}')),
        ("params.extra, unknown tool", '{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"nope","arguments":{},"x":%s}}' % deep),
        ("id on a missing session", '{"jsonrpc":"2.0","id":%s,"method":"ping"}' % deep),
    ):
        hdr = {} if label.startswith("id on") else {"Mcp-Session-Id": sid}
        st, _, bd = send("POST", body, hdr)
        print("%s nested %d -> %s %s | alive: %s" % (label, depth, st, bd[:110], alive()))
        if alive() is None:
            sys.exit(0)
