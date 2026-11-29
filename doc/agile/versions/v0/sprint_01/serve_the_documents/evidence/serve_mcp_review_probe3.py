"""Probes the fixes the review's probes do not reach. Usage: probe3.py <port>"""
import json
import sys

sys.argv = sys.argv[:2]
exec(open(__file__.replace("serve_mcp_review_probe3.py", "serve_mcp_review_probe.py")).read().split('print("== browser')[0])

sid, s, b = init(version="2025-06-18")
show("a 2025-06-18 session, header 2025-11-25", rpc(sid, {"jsonrpc": "2.0", "id": 2, "method": "ping"}, {"MCP-Protocol-Version": "2025-11-25"}))
show("the same session, its own header", rpc(sid, {"jsonrpc": "2.0", "id": 2, "method": "ping"}, {"MCP-Protocol-Version": "2025-06-18"}))
show("initialize asking 2025-03-26", send("POST", json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-03-26", "clientInfo": {"name": "old"}}})))
show("client name of 65 characters", send("POST", json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"clientInfo": {"name": "a" * 65}}})))
show("client name with a newline", send("POST", json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"clientInfo": {"name": "a\nb"}}})))
pub, _, _ = init(extra={"Compass-View": "public"})
show("list_environments, public view", call(pub, "list_environments", {}, {"Compass-View": "public"}), 300)
team, _, _ = init()
show("list_environments, team view", call(team, "list_environments", {}), 300)
show("own Origin, same-origin", send("POST", json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"clientInfo": {"name": "page"}}}), {"Origin": "http://127.0.0.1:%d" % PORT, "Sec-Fetch-Site": "same-origin"}), 120)
show("no Content-Type", send("POST", '{"jsonrpc":"2.0","id":1,"method":"ping"}', {"Content-Type": ""}), 160)
