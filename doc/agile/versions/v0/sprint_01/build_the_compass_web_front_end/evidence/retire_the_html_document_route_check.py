#!/usr/bin/env python3
"""Checks that a running compass serve answers documents as org only.

Over HTTP and MCP it reads every document of an environment that has an
:ID:, and checks each answer: no format member, the body byte for byte the
file in the checkout, and one stored anchor per heading the file has. It
checks that a format parameter or argument is refused, and that the OpenAPI
document and the MCP tool's input schema name no format. It prints one fact a
line and exits 1 if any does not hold.

  retire_the_html_document_route_check.py <checkout> --environment NAME
      [--base http://127.0.0.1:8452]
"""

import argparse
import json
import pathlib
import re
import sys
import urllib.error
import urllib.parse
import urllib.request

failures = []


def check(fact, holds, detail=""):
    print(f"{'ok  ' if holds else 'FAIL'} {fact}" + (f"\n     {detail}" if detail and not holds else ""))
    if not holds:
        failures.append(fact)


class Door:
    def __init__(self, base):
        self.base = base.rstrip("/")

    def request(self, method, path, body=None, headers=None):
        data = None if body is None else json.dumps(body).encode()
        h = {"Content-Type": "application/json"} if data else {}
        h.update(headers or {})
        req = urllib.request.Request(self.base + path, data=data, method=method, headers=h)
        try:
            with urllib.request.urlopen(req) as r:
                return r.status, dict(r.headers), r.read()
        except urllib.error.HTTPError as e:
            return e.code, dict(e.headers), e.read()

    def get(self, path):
        status, _, raw = self.request("GET", path)
        return status, json.loads(raw) if raw else None


class Mcp:
    def __init__(self, door):
        self.door = door
        self.headers = {"Accept": "application/json, text/event-stream"}
        self.next_id = 0
        status, headers, raw = self.rpc("initialize", {
            "protocolVersion": "2025-11-25", "capabilities": {},
            "clientInfo": {"name": "retire-html-check", "version": "1"}})
        assert status == 200, raw
        lower = {k.lower(): v for k, v in headers.items()}
        self.headers["Mcp-Session-Id"] = lower["mcp-session-id"]
        self.headers["MCP-Protocol-Version"] = json.loads(raw)["result"]["protocolVersion"]
        self.door.request("POST", "/mcp", {"jsonrpc": "2.0",
                                          "method": "notifications/initialized"}, self.headers)

    def rpc(self, method, params=None):
        self.next_id += 1
        body = {"jsonrpc": "2.0", "id": self.next_id, "method": method}
        if params is not None:
            body["params"] = params
        return self.door.request("POST", "/mcp", body, self.headers)

    def result(self, method, params=None):
        return json.loads(self.rpc(method, params)[2])["result"]


def headings(text):
    """The headings org reads in @p text: every line of stars and a space, since
    org ends a block at a heading rather than read the heading as its text."""
    return sum(1 for line in text.split("\n") if re.match(r"^\*+ ", line))


def main():
    a = argparse.ArgumentParser()
    a.add_argument("checkout")
    a.add_argument("--environment", required=True)
    a.add_argument("--base", default="http://127.0.0.1:8452")
    args = a.parse_args()
    root = pathlib.Path(args.checkout)
    door = Door(args.base)
    env = f"/v1/{urllib.parse.quote(args.environment)}"

    documents, offset = [], 0
    while True:
        _, page = door.get(f"{env}/documents?limit=100&offset={offset}")
        documents += page["documents"]
        offset += 100
        if offset >= page["total"]:
            break
    with_id = [d for d in documents if d["org_id"]]
    check(f"the environment lists {len(documents)} documents, {len(with_id)} with an :ID:",
          len(with_id) > 0)

    formatted, differ, anchors_off, refused = [], [], [], []
    seen = set()
    for d in with_id:
        if d["org_id"] in seen:
            continue
        seen.add(d["org_id"])
        status, answer = door.get(f"{env}/documents/{urllib.parse.quote(d['org_id'])}")
        if status != 200:
            refused.append((d["path"], status))
            continue
        if "format" in answer:
            formatted.append(d["path"])
        text = (root / answer["document"]["path"]).read_text(encoding="utf-8")
        if answer["body"] != text:
            differ.append(answer["document"]["path"])
        if len(answer.get("anchors", [])) != headings(text):
            anchors_off.append((answer["document"]["path"], len(answer.get("anchors", [])),
                                headings(text)))
    check(f"every one of the {len(seen)} :ID:s reads with 200", not refused, str(refused[:5]))
    check("no answer has a format member", not formatted, str(formatted[:5]))
    check("every body is the file in the checkout, byte for byte", not differ, str(differ[:5]))
    check("every answer has one stored anchor per heading of the file", not anchors_off,
          str(anchors_off[:5]))

    one = with_id[0]["org_id"]
    for value in ("html", "org"):
        status, answer = door.get(f"{env}/documents/{one}?format={value}")
        check(f"GET ?format={value} is refused with 400 naming format",
              status == 400 and "format" in json.dumps(answer), f"{status} {answer}")

    _, spec = door.get("/openapi.json")
    operation = spec["paths"]["/v1/{environment}/documents/{id}"]["get"]
    names = [p["name"] for p in operation.get("parameters", [])]
    check("the OpenAPI document's get_document takes environment and id only",
          sorted(names) == ["environment", "id"], str(names))
    check("no schema of the OpenAPI document names document_format",
          "document_format" not in json.dumps(spec) and '"html"' not in json.dumps(spec))

    mcp = Mcp(door)
    tools = {t["name"]: t for t in mcp.result("tools/list")["tools"]}
    properties = tools["get_document"]["inputSchema"].get("properties", {})
    check("the MCP tool get_document takes environment and id only",
          sorted(properties) == ["environment", "id"], str(sorted(properties)))
    result = mcp.result("tools/call", {"name": "get_document",
                                       "arguments": {"environment": args.environment,
                                                     "id": one}})
    content = result.get("structuredContent", {})
    path = content.get("document", {}).get("path", "")
    check("the MCP tool answers the org source, with no format",
          not result.get("isError") and "format" not in content and path
          and content["body"] == (root / path).read_text(encoding="utf-8"))
    result = mcp.result("tools/call", {"name": "get_document",
                                       "arguments": {"environment": args.environment,
                                                     "id": one, "format": "org"}})
    check("the MCP tool refuses a format argument as invalid",
          result.get("isError") and result["structuredContent"]["code"] == "invalid"
          and "format" in result["structuredContent"]["message"],
          json.dumps(result.get("structuredContent")))

    print(f"{len(failures)} of the checks failed" if failures else "every check holds")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
