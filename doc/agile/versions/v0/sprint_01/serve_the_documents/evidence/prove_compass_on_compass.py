#!/usr/bin/env python3
"""Proves compass serve on compass's own documents.

Reads go to the live service compass runs for itself (by default
127.0.0.1:8433) and are compared with the org files of a checkout it
serves. Sync, writes and every destructive step go to a scratch clone of
the repository synced into the database compass_proof, served by the
compass under test on its own loopback port.

The live service is read only by default: no request that could write is
sent to it, and nothing syncs its environment, so the reads compare what
was last synced. --write-live allows writes to the live database: R00 syncs
the environment first, and --record plays the scenario "Use compass on
compass" against the live service and records its run there, as a tester
would.

Each check prints one line: PASS or FAIL, its id, what it proves and what
it measured. The exit status is 1 when any check fails.

Usage:
  prove_compass_on_compass.py --compass <bin> --checkout <worktree>
      --environment <its environment> --scratch <dir>
      [--write-live [--record]] [--built-from <commit>]
"""
import argparse
import base64
import hashlib
import http.client
import json
import os
import pathlib
import re
import shlex
import shutil
import statistics
import struct
import subprocess
import sys
import time
import urllib.parse
import uuid
import zlib

STORY_ID = "C1DC377F-4A1B-4131-B734-FE28DB63CF03"
SCENARIO_ID = "DE112DEB-66AE-4A3B-BDA3-9B547C2D4B66"
STORY_DIR = "doc/agile/versions/v0/sprint_01/serve_the_documents"
SCENARIO_PATH = STORY_DIR + "/scenario_use_compass_on_compass.org"
TASK_PATH = STORY_DIR + "/task_prove_compass_on_compass.org"
# The checkout this script is in, whose scenario and task pages are the ones proven.
SCRIPT_ROOT = pathlib.Path(__file__).resolve().parents[7]

# Each question, its filters, and the page that answers it.
QUESTIONS = [
    ("serve the documents", {"type": "story"}, STORY_DIR + "/story.org"),
    ("serve the documents", {}, STORY_DIR + "/story.org"),
    ("check inventory", {}, "doc/knowledge/compass/check_inventory.org"),
    ("rule table", {}, "doc/knowledge/compass/rule_table.org"),
    ("zettelkasten", {}, "doc/knowledge/documentation/zettelkasten.org"),
    ("Typesense", {"type": "story"},
     "doc/agile/versions/v0/sprint_01/serve_search_with_typesense/story.org"),
    ("cap C++ builds", {}, "doc/llm/memory/cap_cpp_builds_at_j2.org"),
    ("technical space", {}, "doc/knowledge/masd/technical_space.org"),
    ("test campaign document type", {}, "doc/meta/document_type_test_campaign.org"),
    ("MCP conformance runner", {}, STORY_DIR + "/task_serve_mcp.org"),
    ("release notes pipeline", {}, "doc/knowledge/compass/release_notes_pipeline.org"),
    ("viable system model", {}, "doc/meta/viable_system_model.org"),
    ("component architecture", {}, "projects/modeling/component_architecture.org"),
    ("product vision", {}, "doc/identity/product_identity.org"),
    ("load documents by content hash", {}, STORY_DIR + "/task_load_and_sync_the_corpus.org"),
]

READ_TOOLS = ["search_documents", "list_facets", "list_documents", "get_document",
              "get_document_image", "list_backlinks", "list_environments", "get_version",
              "get_sprint_state", "list_scenarios_to_test", "get_run", "list_notes",
              "get_catalogue"]
WRITE_TOOLS = ["start_run", "record_step_result", "finish_run", "attach_screenshot",
               "add_note", "address_note", "sync_environment"]


class Failed(Exception):
    pass


def expect(condition, message):
    if not condition:
        raise Failed(message)


class Response:
    def __init__(self, status, headers, text, ms):
        self.status, self.headers, self.text, self.ms = status, headers, text, ms
        try:
            self.json = json.loads(text) if text else None
        except ValueError:
            self.json = None

    def __repr__(self):
        return f"{self.status} {self.text[:200]}"


def writes(method, path, body):
    """Whether a request could change the service's data. M01 proves that every tool
    the service has is in READ_TOOLS or WRITE_TOOLS."""
    if method in ("GET", "HEAD"):
        return False
    if path.split("?")[0] != "/mcp":
        return True
    if method == "DELETE":
        return False
    try:
        message = json.loads(body) if body else {}
    except ValueError:
        return False
    return (message.get("method") == "tools/call" and
            message.get("params", {}).get("name") in WRITE_TOOLS)


class Http:
    """One service's HTTP door; every call on a new connection, as curl.

    A read-only door refuses to send any request that could write."""

    def __init__(self, address, read_only=False):
        self.host, port = address.rsplit(":", 1)
        self.port = int(port)
        self.address = address
        self.read_only = read_only
        self.called = set()

    def request(self, method, path, body=None, headers=None, tool=None):
        raw = body if body is None or isinstance(body, (bytes, str)) else json.dumps(body)
        if self.read_only and writes(method, path, raw):
            raise Failed(f"read only: refused to send {method} {path} to {self.address}")
        h = list(headers.items()) if isinstance(headers, dict) else list(headers or [])
        if body is not None and not isinstance(body, (bytes, str)):
            body = json.dumps(body)
            if not any(k.lower() == "content-type" for k, _ in h):
                h.append(("Content-Type", "application/json"))
        if isinstance(body, str):
            body = body.encode()
        conn = http.client.HTTPConnection(self.host, self.port, timeout=60)
        t0 = time.perf_counter()
        try:
            conn.putrequest(method, path, skip_host=any(k.lower() == "host" for k, _ in h))
            for k, v in h:
                conn.putheader(k, v)
            if body is not None:
                conn.putheader("Content-Length", str(len(body)))
            conn.endheaders(body)
            r = conn.getresponse()
            text = r.read().decode("utf-8", "replace")
            ms = (time.perf_counter() - t0) * 1000
            if tool and r.status < 300:
                self.called.add(tool)
            return Response(r.status, {k.lower(): v for k, v in r.getheaders()}, text, ms)
        finally:
            conn.close()

    def get(self, path, headers=None, tool=None, **params):
        query = urllib.parse.urlencode(
            [(k, x) for k, v in params.items() for x in (v if isinstance(v, list) else [v])])
        return self.request("GET", path + ("?" + query if query else ""), headers=headers,
                            tool=tool)


class Mcp:
    """A Streamable HTTP MCP session."""

    def __init__(self, door, client="prove-compass", headers=None):
        self.door = door
        self.headers = dict(headers or {})
        self.headers["Accept"] = "application/json, text/event-stream"
        self.next_id = 0
        self.called = set()
        self.samples = []
        r = self.rpc("initialize", {"protocolVersion": "2025-11-25", "capabilities": {},
                                    "clientInfo": {"name": client, "version": "1"}})
        expect(r.status == 200, f"initialize answered {r}")
        self.session = r.headers.get("mcp-session-id")
        self.headers["Mcp-Session-Id"] = self.session
        self.headers["MCP-Protocol-Version"] = r.json["result"]["protocolVersion"]
        n = self.door.request("POST", "/mcp", {"jsonrpc": "2.0",
                                               "method": "notifications/initialized"},
                              self.headers)
        expect(n.status == 202, f"notifications/initialized answered {n}")

    def rpc(self, method, params=None):
        self.next_id += 1
        body = {"jsonrpc": "2.0", "id": self.next_id, "method": method}
        if params is not None:
            body["params"] = params
        return self.door.request("POST", "/mcp", body, self.headers)

    def call(self, tool, arguments):
        """The tool's result: (structuredContent, isError, ms), or the JSON-RPC error."""
        r = self.rpc("tools/call", {"name": tool, "arguments": arguments})
        self.samples.append((tool, r.ms))
        expect(r.status == 200 and r.json is not None, f"tools/call {tool} answered {r}")
        if "error" in r.json:
            return {"rpc_error": r.json["error"]}, True, r.ms
        result = r.json["result"]
        if not result.get("isError"):
            self.called.add(tool)
        return result.get("structuredContent"), result.get("isError", False), r.ms

    def close(self):
        return self.door.request("DELETE", "/mcp", None, self.headers)


class Proof:
    def __init__(self):
        self.rows = []

    def check(self, check_id, what, fn):
        try:
            result, ok = fn(), True
        except Failed as e:
            result, ok = str(e), False
        except Exception as e:  # a crash in a check is that check's failure
            result, ok = f"{type(e).__name__}: {e}", False
        self.rows.append((check_id, ok, what, result))
        print(f"{'PASS' if ok else 'FAIL'}\t{check_id}\t{what}\t{result}", flush=True)
        return ok


def percentile(values, p):
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(round(p / 100 * (len(ordered) - 1))))]


def org_page(path):
    """The ground truth of one org file: its :ID:, keywords and Status rows."""
    text = pathlib.Path(path).read_text(encoding="utf-8")
    page = {"text": text, "keywords": {}, "status": {}}
    m = re.search(r"^:ID:\s*(\S+)", text, re.M)
    page["id"] = m.group(1) if m else None
    for k, v in re.findall(r"^#\+(\w+):[ \t]*(.*)$", text.split("\n*", 1)[0], re.M):
        page["keywords"].setdefault(k.lower(), v.strip())
    status = re.search(r"^\* Status\n(.*?)(?=^\* )", text, re.M | re.S)
    if status:
        for field, value in re.findall(r"^\|[ \t]*([^|\n]+?)[ \t]*\|[ \t]*([^\n]*?)[ \t]*\|[ \t]*$",
                                       status.group(1), re.M):
            page["status"][field] = value
    return page


def checkout_pages(checkout):
    """Every org file git sees in the checkout, tracked or not, by path."""
    files = run(["git", "-C", checkout, "ls-files", "-co", "--exclude-standard", "*.org"]
                ).stdout.split()
    return {f: org_page(os.path.join(checkout, f)) for f in files}


def current_sprint(pages):
    """The STARTED sprint the files describe: its :ID:, title and directory."""
    started = sorted((pg["keywords"].get("start_date", ""), f) for f, pg in pages.items()
                     if pg["keywords"].get("type") == "sprint"
                     and pg["status"].get("State") == "STARTED")
    expect(started, "no sprint page is STARTED")
    path = started[-1][1]
    return {"id": pages[path]["id"], "title": pages[path]["keywords"]["title"],
            "dir": os.path.dirname(path) + "/"}


def run(args, cwd=None, stdin=None, check=True):
    r = subprocess.run(args, cwd=cwd, input=stdin, capture_output=True, text=True)
    if check and r.returncode != 0:
        raise Failed(f"{' '.join(map(str, args))} exited {r.returncode}: {r.stderr[-400:]}")
    return r


def psql(database, sql, socket_dir, port):
    r = run(["psql", "-h", socket_dir, "-p", str(port), "-d", database, "-AtX", "-c", sql])
    return [line.split("|") for line in r.stdout.splitlines() if line]


def png(width, height, pixels):
    """A PNG of 8-bit RGB rows."""
    raw = b"".join(b"\x00" + bytes(row) for row in pixels)

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2,
                                                              0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def bar_chart(values, width=160, height=48):
    """A small PNG with one bar per value, scaled to the largest."""
    top = max(values) or 1
    bar = max(1, width // max(1, len(values)) - 2)
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            i = x // (bar + 2)
            inside = i < len(values) and x % (bar + 2) < bar and \
                height - y <= values[i] / top * (height - 4)
            row += [40, 110, 200] if inside else [250, 250, 250]
        rows.append(row)
    return png(width, height, rows)


# ---------------------------------------------------------------------------
# Reads on the live service, against the checkout's files.


def prove_reads(p, live, env, checkout, compass):
    base = f"/v1/{env}"
    pages = checkout_pages(checkout)
    files = list(pages)
    by_id = {pg["id"]: f for f, pg in pages.items() if pg["id"]}
    current = current_sprint(pages)

    def sync_first():
        if live.read_only:
            r = live.get(f"{base}/search", q="sync", limit=1)
            expect(r.status == 200, r)
            return f"read only: not synced; the reads compare what was synced at " \
                   f"{r.json['synced_at']}"
        r = live.request("POST", f"{base}/sync", {}, tool="sync_environment")
        if r.status == 200:
            expect(not r.json["errors"], r)
            return f"the route: {r.json['placed']} placed, {r.json['parsed']} parsed, " \
                   f"in {r.ms:.0f} ms"
        expect(r.status == 409 and "compass sync" in r.json["message"], r)
        out = run([compass, "-C", checkout, "sync"]).stdout.strip()
        return f"the route refuses a worktree the server does not serve from, 409; {out}"
    p.check("R00", "sync the environment before comparing it with its files, unless read only",
            sync_first)

    def catalogue():
        r = live.get("/v1/catalogue", tool="get_catalogue")
        expect(r.status == 200, r)
        routes = r.json["routes"]
        mcp = [x for x in routes if x["transport"]]
        plain = [x for x in routes if x["answers_no_tool"]]
        tools = [x["tool"] for x in routes if not x["transport"] and not x["answers_no_tool"]]
        expect(sorted(tools) == sorted(READ_TOOLS + WRITE_TOOLS),
               f"tools differ: {set(tools) ^ set(READ_TOOLS + WRITE_TOOLS)}")
        expect(len(mcp) == 3, f"{len(mcp)} routes for /mcp")
        expect(not any(x["writes"] for x in plain), plain)
        writes = sorted(x["tool"] for x in routes if x["writes"])
        expect(writes == sorted(WRITE_TOOLS), f"writes: {writes}")
        return f"{len(routes)} routes: {len(READ_TOOLS)} reads, {len(WRITE_TOOLS)} writes, " \
               f"{len(mcp)} for /mcp, {len(plain)} with no tool " \
               f"({', '.join(x['path'] for x in plain)})"
    p.check("R01", "GET /v1/catalogue lists every route", catalogue)

    def version():
        r = live.get("/v1/version", tool="get_version")
        expect(r.status == 200 and r.json["api_version"] == "v1", r)
        return r.text
    p.check("R02", "GET /v1/version", version)

    def environments():
        r = live.get("/v1/environments", tool="list_environments")
        expect(r.status == 200, r)
        mine = [e for e in r.json["environments"] if e["name"] == env]
        expect(mine, f"{env} not listed")
        placed = sorted(set(files) - {".compass.org"})
        expect(mine[0]["documents"] == len(placed),
               f"{mine[0]['documents']} documents, {len(placed)} org files besides .compass.org")
        return (f"{len(r.json['environments'])} environments; {env} holds "
                f"{mine[0]['documents']}, every org file but .compass.org")
    p.check("R03", "GET /v1/environments counts the checkout's org files", environments)

    ranks = []

    def relevance():
        lines = []
        for q, filters, answer in QUESTIONS:
            r = live.get(f"{base}/search", tool="search_documents", q=q, limit=50, **filters)
            expect(r.status == 200, f"{q}: {r}")
            seen = []
            for hit in r.json["hits"]:
                if hit["path"] not in seen:
                    seen.append(hit["path"])
            rank = seen.index(answer) + 1 if answer in seen else None
            ranks.append(rank)
            lines.append(f"{q!r}{'+' + str(filters) if filters else ''}: "
                         f"{rank if rank else 'missing'}")
        found = [x for x in ranks if x]
        expect(len(found) == len(QUESTIONS) and max(found) <= 10, "; ".join(lines))
        top = sum(1 for x in ranks if x == 1)
        return (f"{top} of {len(QUESTIONS)} first, all in the top {max(found)}; "
                f"document ranks: " + "; ".join(lines))
    p.check("R04", "search ranks the page that answers each question", relevance)

    def search_shape():
        r = live.get(f"{base}/search", q="sync", type="task",
                     tag=["serve_the_documents"], limit=5)
        expect(r.status == 200 and r.json["total"] > 0, r)
        for hit in r.json["hits"]:
            expect(hit["type"] == "task", hit)
            expect("serve_the_documents" in pages[hit["path"]]["keywords"]["filetags"], hit)
        expect(any("<b>" in h["snippet"] for h in r.json["hits"]), "no snippet highlights")
        page2 = live.get(f"{base}/search", q="sync", type="task",
                         tag=["serve_the_documents"], limit=5, offset=5)
        expect(page2.status == 200, page2)
        first = {(h["org_id"], h["anchor"]) for h in r.json["hits"]}
        second = {(h["org_id"], h["anchor"]) for h in page2.json["hits"]}
        expect(not first & second, "the second page repeats the first")
        return f"{r.json['total']} sections; filters, snippets and paging hold"
    p.check("R05", "search filters by type and tag, highlights and pages", search_shape)

    def read_org():
        r = live.get(f"{base}/documents/{STORY_ID}", tool="get_document")
        expect(r.status == 200, r)
        on_disk = pages[STORY_DIR + "/story.org"]["text"]
        expect(r.json["body"] == on_disk, "the org body differs from the file on disk")
        return f"{len(on_disk)} bytes, identical to the file"
    p.check("R06", "GET a document as org gives the file's bytes", read_org)

    def read_references():
        r = live.get(f"{base}/documents/{STORY_ID}")
        expect(r.status == 200 and "format" not in r.json, r)
        for anchor in ("goal", "status", "acceptance", "tasks", "decisions"):
            expect(anchor in r.json["anchors"], f"no anchor {anchor}")
        targets = {link["written"]: link["target"] for link in r.json["links"]}
        story = pages[STORY_DIR + "/story.org"]["text"]
        task_ids = re.findall(r"^\| \[\[id:([0-9A-F-]+)\]", story.split("* Tasks", 1)[1], re.M)
        for t in task_ids:
            target = targets.get(f"id:{t}")
            expect(target and target["org_id"] == t, f"task {t} not resolved")
        refused = live.get(f"{base}/documents/{STORY_ID}", format="html")
        expect(refused.status == 400, refused)
        return f"anchors on every heading, {len(task_ids)} task links resolved, format=html refused"
    p.check("R07", "GET a document: stored anchors and id links resolved, no HTML",
            read_references)

    def sections():
        r = live.get(f"{base}/search", q="websearch_to_tsquery", limit=20)
        expect(r.status == 200 and r.json["hits"], r)
        checked = 0
        for hit in r.json["hits"][:5]:
            if not hit["anchor"]:
                continue
            d = live.get(f"{base}/documents/{hit['org_id']}")
            expect(hit["anchor"] in d.json["anchors"],
                   f"{hit['path']}#{hit['anchor']} is no anchor of its page")
            checked += 1
        expect(checked, "no hit had an anchor")
        return f"{checked} section hits each land on an anchor of their page"
    p.check("R08", "a section hit's anchor is a heading of the page", sections)

    def backlinks():
        r = live.get(f"{base}/documents/{STORY_ID}/backlinks", tool="list_backlinks")
        expect(r.status == 200, r)
        got = {b["document"]["path"] for b in r.json["backlinks"]}
        want = {f for f, pg in pages.items() if f"id:{STORY_ID}" in pg["text"]
                and pg["id"] != STORY_ID and f != ".compass.org"}
        expect(got == want, f"extra {sorted(got - want)}, missing {sorted(want - got)}")
        return f"{len(got)} pages link to the story, as grep finds"
    p.check("R09", "backlinks are the pages whose text links the story", backlinks)

    def listing():
        r = live.get(f"{base}/documents", tool="list_documents", type="task",
                     tag=["serve_the_documents"], limit=100)
        expect(r.status == 200, r)
        got = {d["path"] for d in r.json["documents"]}
        want = {f for f, pg in pages.items() if pg["keywords"].get("type") == "task"
                and ":serve_the_documents:" in pg["keywords"].get("filetags", "")}
        expect(got == want, f"extra {got - want}, missing {want - got}")
        return f"{len(got)} tasks of the story"
    p.check("R10", "list documents by type and tag matches the files", listing)

    def facets():
        r = live.get(f"{base}/facets", tool="list_facets")
        expect(r.status == 200, r)
        got = {t["value"]: t["count"] for t in r.json["types"]}
        want = {}
        for f, pg in pages.items():
            if f != ".compass.org" and pg["keywords"].get("type"):
                want[pg["keywords"]["type"]] = want.get(pg["keywords"]["type"], 0) + 1
        expect(got == want, f"differ: {set(got.items()) ^ set(want.items())}")
        return f"{len(got)} types, {sum(got.values())} typed documents, as the files say"
    p.check("R11", "facets count each type as the files do", facets)

    def sprint():
        r = live.get(f"{base}/sprint", tool="get_sprint_state")
        expect(r.status == 200, r)
        expect(r.json["sprint"]["title"] == current["title"] and
               r.json["sprint"]["state"] == "STARTED", r.json["sprint"])
        wrong = []
        tasks = 0
        for s in r.json["stories"]:
            pg = pages[s["story"]["path"]]
            if pg["status"].get("State") != s["story"]["state"]:
                wrong.append(f"{s['story']['path']}: {s['story']['state']}")
            for t in s["tasks"]:
                tasks += 1
                if pages[t["path"]]["status"].get("State") != t["state"]:
                    wrong.append(f"{t['path']}: {t['state']}")
        stories_on_disk = {f for f, pg in pages.items()
                           if pg["keywords"].get("type") == "story"
                           and f.startswith(current["dir"])}
        listed = {s["story"]["path"] for s in r.json["stories"]}
        expect(listed == stories_on_disk, f"stories differ: {listed ^ stories_on_disk}")
        expect(not wrong, "; ".join(wrong[:5]))
        return (f"{current['title']} STARTED, as its page says; {len(listed)} stories and "
                f"{tasks} tasks, every state as filed")
    p.check("R12", "sprint state matches the story and task pages", sprint)

    def testing():
        r = live.get(f"{base}/testing", tool="list_scenarios_to_test")
        expect(r.status == 200, r)
        story = [s for s in r.json["stories"] if s["org_id"] == STORY_ID]
        expect(story, "the story is not listed")
        scenarios = {s["org_id"]: s for s in story[0]["scenarios"]}
        if SCENARIO_ID in by_id:
            expect(SCENARIO_ID in scenarios, "this scenario is not listed")
        return (f"{len(r.json['stories'])} stories; Serve the documents has "
                f"{len(scenarios)} scenario(s): "
                + ", ".join(f"{s['title']} {s['state']}" for s in scenarios.values()))
    p.check("R13", "what needs testing lists the story's scenario", testing)

    def views():
        knowledge = live.get(f"{base}/documents", headers={"Compass-View": "knowledge"},
                             limit=100)
        expect(knowledge.status == 200, knowledge)
        types = {d["type"] for d in knowledge.json["documents"]}
        expect(types <= {"knowledge", "manual"}, types)
        public = live.get("/v1/environments", headers={"Compass-View": "public"})
        expect(public.status == 200, public)
        hidden = live.get(f"{base}/documents/{STORY_ID}", headers={"Compass-View": "public"})
        expect(hidden.status == 404, f"public reads the story: {hidden}")
        unknown = live.get("/v1/version", headers={"Compass-View": "nobody"})
        expect(unknown.status == 401 and unknown.json["code"] == "no_view", unknown)
        twice = live.request("GET", "/v1/version",
                             headers=[("Compass-View", "team"), ("Compass-View", "public")])
        expect(twice.status == 400, f"a repeated Compass-View: {twice}")
        return (f"knowledge sees {len(knowledge.json['documents'])} of types {sorted(types)}; "
                f"public sees {len(public.json['environments'])} environments and not the "
                "story; an unknown view 401; a repeated view 400")
    p.check("R14", "views: knowledge, public, unknown and repeated", views)

    def errors():
        cases = [
            ("GET", "/v1/nope/search?q=x", None, {}, 404, "unknown_environment"),
            ("GET", f"{base}/documents/NOPE", None, {}, 404, "not_found"),
            ("GET", f"{base}/search?q=x&bogus=1", None, {}, 400, "invalid"),
            ("GET", f"{base}/search?q=x&limit=101", None, {}, 400, "invalid"),
            ("GET", f"{base}/search", None, {}, 400, "invalid"),
            ("POST", f"{base}/runs", "{", {"Content-Type": "application/json"}, 400, "invalid"),
            ("POST", f"{base}/runs", '{"scenario_id": "x"}', {"Content-Type": "text/plain"},
             415, "unsupported_media_type"),
            ("GET", "/v1/nowhere", None, {}, 404, None),
            ("GET", "/v1/version", None, {"Origin": "https://evil.example"}, 403, "forbidden"),
            ("GET", "/v1/version", None, {"Sec-Fetch-Site": "cross-site"}, 403, "forbidden"),
            ("GET", "/v1/version", None, {"Sec-Fetch-Site": "same-site"}, 403, "forbidden"),
            ("GET", "/v1/version", None, {"Origin": "null"}, 403, "forbidden"),
            ("GET", "/v1/version", None, {"Origin": "http://127.0.0.1:1"}, 403, "forbidden"),
            ("GET", "/v1/version", None, {"Host": "evil.example"}, 403, "forbidden"),
            ("GET", "/v1/version", None, {"Origin": f"http://{live.address}"}, 200, None),
            ("POST", "/mcp", "{}", {"Origin": "https://evil.example",
                                   "Content-Type": "application/json"}, 403, None),
        ]
        skipped = [c for c in cases if live.read_only and writes(c[0], c[1], c[2])]
        cases = [c for c in cases if c not in skipped]
        out = []
        for method, path, body, headers, status, code in cases:
            r = live.request(method, path, body, headers)
            expect(r.status == status, f"{method} {path} {headers}: {r}, wanted {status}")
            if code:
                expect(r.json and r.json.get("code") == code and r.json.get("message"),
                       f"{method} {path}: {r.text[:200]}")
            out.append(str(r.status))
        return (f"{len(cases)} refusals with the documented status and code: " + " ".join(out)
                + (f"; {len(skipped)} write refusals left to the proof server, read only"
                   if skipped else ""))
    p.check("R15", "errors and cross-site refusals have their status and shape", errors)

    def synced_at():
        r = live.get(f"{base}/search", q="sync")
        expect(re.match(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$", r.json["synced_at"]), r.json)
        return f"synced_at {r.json['synced_at']}"
    p.check("R16", "every answer says when its environment was synced", synced_at)

    def link_outside_view():
        types = {pg["id"]: pg["keywords"].get("type") for pg in pages.values() if pg["id"]}
        for f, pg in sorted(pages.items()):
            if pg["keywords"].get("type") != "knowledge":
                continue
            outside = [t for t in re.findall(r"\[\[id:([0-9A-Fa-f-]+)\]", pg["text"])
                       if types.get(t) not in (None, "knowledge", "manual")]
            if not outside:
                continue
            def target(headers):
                r = live.get(f"{base}/documents/{pg['id']}", headers=headers)
                expect(r.status == 200, r)
                entry = [x for x in r.json["links"] if x["written"] == f"id:{outside[0]}"]
                expect(len(entry) == 1, f"{f}: {len(entry)} links to id:{outside[0]}")
                return entry[0]["target"]
            team = target({})
            expect(team and team["org_id"] == outside[0], f"{f}: team gets {team}")
            knowledge = target({"Compass-View": "knowledge"})
            expect(knowledge is None, f"{f}: knowledge gets {knowledge}")
            return f"{f} links {types[outside[0]]} {outside[0]}: a target for team, " \
                   "none for knowledge"
        raise Failed("no knowledge page links outside the view")
    p.check("R17", "a link outside the caller's view has no target", link_outside_view)

    def metadata_filters():
        want = {f for f, pg in pages.items() if pg["keywords"].get("owner") == "marco"
                and pg["keywords"].get("type") == "task"}
        got, offset = set(), 0
        while True:
            owned = live.get(f"{base}/documents", keyword=["owner:marco"], type="task",
                             limit=100, offset=offset)
            expect(owned.status == 200, owned)
            page = {d["path"] for d in owned.json["documents"]}
            expect(not page & got, f"offset {offset} repeats {sorted(page & got)[:3]}")
            got |= page
            if len(page) < 100:
                break
            offset += 100
        expect(got == want, f"owner:marco extra {sorted(got - want)[:5]}, missing "
                            f"{sorted(want - got)[:5]}")
        done = live.get(f"{base}/documents", type="task", state="DONE",
                        tag=["serve_the_documents"], limit=100)
        want_done = {f for f, pg in pages.items() if pg["status"].get("State") == "DONE"
                     and pg["keywords"].get("type") == "task"
                     and ":serve_the_documents:" in pg["keywords"].get("filetags", "")}
        got_done = {d["path"] for d in done.json["documents"]}
        expect(got_done == want_done, f"DONE extra {got_done - want_done}, missing "
                                      f"{want_done - got_done}")
        sprint = live.get(f"{base}/search", q="sync", sprint=current["title"], limit=100)
        expect(sprint.status == 200 and sprint.json["total"] > 0, sprint)
        expect(all(h["path"].startswith(current["dir"]) for h in sprint.json["hits"]),
               [h["path"] for h in sprint.json["hits"]
                if not h["path"].startswith(current["dir"])][:3])
        return (f"keyword owner:marco {len(got)} tasks, state DONE {len(got_done)} of the "
                f"story's tasks, sprint filter {sprint.json['total']} sections, all as filed")
    p.check("R18", "keyword, state and sprint filters match the files", metadata_filters)

    def sprint_names():
        names = (current["id"], current["title"], os.path.basename(current["dir"].rstrip("/")))
        answers = [live.get(f"{base}/sprint", sprint=name) for name in names]
        expect(all(a.status == 200 and a.json["sprint"]["title"] == current["title"]
                   for a in answers), answers)
        missing = live.get(f"{base}/sprint", sprint="Sprint 99")
        expect(missing.status == 404, missing)
        return f"by :ID:, title and directory {names}; an unknown sprint 404 " \
               f"{missing.json['code']}"
    p.check("R19", "a sprint is named by its :ID:, title or directory", sprint_names)

    def openapi():
        catalogue = live.get("/v1/catalogue")
        expect(catalogue.status == 200, catalogue)
        routes = {(x["method"].lower(), x["path"]) for x in catalogue.json["routes"]}
        doc = live.get("/openapi.json")
        expect(doc.status == 200 and doc.json and doc.json["openapi"] == "3.0.3", doc)
        documented = {(m, path) for path, ops in doc.json["paths"].items() for m in ops}
        expect(documented == routes, f"undocumented {routes - documented}, "
                                     f"unknown {documented - routes}")
        page = live.get("/swagger")
        expect(page.status == 200 and "swagger-ui" in page.text, page)
        scripts = re.findall(r'(?:src|href)="([^"]+)"', page.text)
        expect(scripts and not any("//" in x for x in scripts),
               f"the page loads from another host: {scripts}")
        loaded = [live.get(x if x.startswith("/") else "/swagger/" + x.split("/")[-1])
                  for x in scripts]
        expect(all(x.status == 200 for x in loaded), loaded)
        return f"/openapi.json documents all {len(routes)} routes; /swagger loads " \
               f"{len(scripts)} files, all from the server"
    p.check("R20", "GET /openapi.json documents every route and /swagger loads nothing "
                   "from another host", openapi)
    return ranks


# ---------------------------------------------------------------------------
# MCP on the live service, compared with the HTTP door.


def invalid_calls(env):
    """One invalid call of every tool."""
    return [
        ("search_documents", {"environment": env}),
        ("search_documents", {"environment": env, "q": "x", "limit": 101}),
        ("search_documents", {"environment": env, "q": "x", "bogus": 1}),
        ("list_facets", {"environment": "nope"}),
        ("list_documents", {"environment": env, "limit": "ten"}),
        ("get_document", {"environment": env, "id": "NOPE"}),
        ("get_document", {"environment": env, "id": STORY_ID, "format": "html"}),
        ("get_document_image", {"environment": env, "id": STORY_ID, "link": "nope.png"}),
        ("list_backlinks", {"environment": env, "id": "NOPE"}),
        ("list_environments", {"extra": 1}),
        ("get_version", {"extra": 1}),
        ("get_sprint_state", {"environment": env, "sprint": "Sprint 99"}),
        ("list_scenarios_to_test", {"environment": "nope"}),
        ("get_run", {"environment": env, "run": 999999999}),
        ("list_notes", {"environment": env, "campaign": 999999999}),
        ("get_catalogue", {"extra": 1}),
        ("start_run", {"environment": env, "scenario_id": "NOPE"}),
        ("record_step_result", {"environment": env, "run": 999999999, "step_ord": 1,
                                "outcome": "maybe"}),
        ("finish_run", {"environment": env, "run": 999999999}),
        ("attach_screenshot", {"environment": env, "run": 999999999,
                               "media_type": "text/plain", "bytes": "aGk="}),
        ("add_note", {"environment": env, "campaign": 999999999, "kind": "nonsense",
                      "text": "x"}),
        ("address_note", {"environment": env, "note": 999999999}),
        ("sync_environment", {"environment": "nope"}),
    ]


def refuse_each(mcp, calls):
    kinds = {}
    for tool, args in calls:
        content, is_error, _ = mcp.call(tool, args)
        expect(is_error, f"{tool}({args}) was not refused: {content}")
        code = content.get("code") or content.get("rpc_error", {}).get("code")
        kinds[str(code)] = kinds.get(str(code), 0) + 1
    return kinds


def prove_mcp_write_refusals(p, door, env):
    def refusals():
        mcp = Mcp(door)
        calls = [c for c in invalid_calls(env) if c[0] in WRITE_TOOLS]
        kinds = refuse_each(mcp, calls)
        mcp.close()
        return f"{len(calls)} invalid write calls refused on {door.address}: {kinds}"
    p.check("M05", "each write tool refuses invalid input, on the proof server", refusals)


def prove_mcp_reads(p, live, env):
    mcp = Mcp(live)

    def tools_list():
        r = mcp.rpc("tools/list")
        tools = {t["name"]: t for t in r.json["result"]["tools"]}
        expect(set(tools) == set(READ_TOOLS + WRITE_TOOLS),
               set(tools) ^ set(READ_TOOLS + WRITE_TOOLS))
        for name in WRITE_TOOLS:
            expect(tools[name]["annotations"].get("readOnlyHint") is False,
                   f"{name} is not marked as a write")
        return f"{len(tools)} tools, one per route; the {len(WRITE_TOOLS)} writes are " \
               "not read-only"
    p.check("M01", "tools/list gives one tool per read and write route", tools_list)

    same_as_http = [
        ("search_documents", {"environment": env, "q": "serve the documents", "limit": 5},
         f"/v1/{env}/search", {"q": "serve the documents", "limit": 5}),
        ("list_facets", {"environment": env}, f"/v1/{env}/facets", {}),
        ("list_documents", {"environment": env, "filter": {"type": "story"}, "limit": 50},
         f"/v1/{env}/documents", {"type": "story", "limit": 50}),
        ("get_document", {"environment": env, "id": STORY_ID},
         f"/v1/{env}/documents/{STORY_ID}", {}),
        ("list_backlinks", {"environment": env, "id": STORY_ID},
         f"/v1/{env}/documents/{STORY_ID}/backlinks", {}),
        ("list_environments", {}, "/v1/environments", {}),
        ("get_version", {}, "/v1/version", {}),
        ("get_sprint_state", {"environment": env}, f"/v1/{env}/sprint", {}),
        ("list_scenarios_to_test", {"environment": env}, f"/v1/{env}/testing", {}),
        ("get_catalogue", {}, "/v1/catalogue", {}),
    ]

    def same_answers():
        differ = []
        for tool, args, path, params in same_as_http:
            content, is_error, _ = mcp.call(tool, args)
            expect(not is_error, f"{tool}: {content}")
            h = live.get(path, **params).json
            for key in ("synced_at",):
                if isinstance(h, dict) and isinstance(content, dict) and key in h:
                    h.pop(key)
                    content.pop(key, None)
            if tool == "list_environments":
                for e in h["environments"] + content["environments"]:
                    e.pop("synced_at", None)
            if content != h:
                differ.append(tool)
        expect(not differ, f"differ from HTTP: {differ}")
        return f"{len(same_as_http)} read tools answer as their routes do"
    p.check("M02", "each read tool answers as its HTTP route", same_answers)


    invalid = invalid_calls(env)

    def refusals():
        sent = [(tool, args) for tool, args in invalid
                if not (live.read_only and tool in WRITE_TOOLS)]
        kinds = refuse_each(mcp, sent)
        if len(sent) < len(invalid):
            return (f"{len(sent)} refused, every read tool at least once: {kinds}; read "
                    f"only, so the {len(invalid) - len(sent)} write tools are refused on the "
                    "proof server, M05")
        return f"{len(invalid)} refused, every tool at least once: {kinds}"
    p.check("M03", "each tool refuses invalid input as an error result", refusals)

    def protocol():
        unknown = mcp.rpc("tools/call", {"name": "nope", "arguments": {}})
        expect(unknown.json["error"]["code"] == -32602, unknown)
        method = mcp.rpc("nope")
        expect(method.json["error"]["code"] == -32601, method)
        ping = mcp.rpc("ping")
        expect(ping.json.get("result") == {}, ping)
        bad = live.request("POST", "/mcp", "{", {"Content-Type": "application/json",
                                                 "Accept": mcp.headers["Accept"]})
        expect(bad.status == 400, bad)
        plain = live.request("POST", "/mcp", "{}", {"Content-Type": "text/plain"})
        expect(plain.status == 415, plain)
        end = mcp.close()
        expect(end.status == 204, end)
        gone = mcp.rpc("ping")
        expect(gone.status == 404, gone)
        return "unknown tool -32602, unknown method -32601, ping, bad JSON 400, text/plain " \
               "415, DELETE 204, the ended session 404"
    p.check("M04", "MCP protocol errors and the session lifecycle", protocol)


# ---------------------------------------------------------------------------
# Sync, writes and export on a scratch clone synced into compass_proof.


class ProofRepo:
    def __init__(self, compass, scratch, source, socket_dir, port, http_port):
        self.compass = compass
        self.scratch = pathlib.Path(scratch)
        self.repo = self.scratch / "proofrepo"
        self.env = "proofrepo"
        self.source = source
        self.socket_dir = socket_dir
        self.pg_port = port
        self.conninfo = f"host={socket_dir} port={port} dbname=compass_proof"
        self.door = Http(f"127.0.0.1:{http_port}")
        self.server = None

    def sql(self, statement):
        return psql("compass_proof", statement, self.socket_dir, self.pg_port)

    def git(self, *args, cwd=None):
        return run(["git", "-C", str(cwd or self.repo), "-c", "user.name=Proof",
                    "-c", "user.email=proof@localhost", *args])

    def cli(self, *args, cwd=None, stdin=None, check=True):
        return run([self.compass, "-C", str(cwd or self.repo), *args], stdin=stdin,
                   check=check)

    def write(self, relative, text):
        path = self.repo / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def setup(self):
        for path in (self.repo, self.scratch / "proofwt"):
            if path.exists():
                shutil.rmtree(path)
        head = run(["git", "-C", self.source, "rev-parse", "HEAD"]).stdout.strip()
        run(["git", "init", "-q", "-b", "main", str(self.repo)])
        self.git("fetch", "-q", "--depth", "1", "file://" + self.source_repo(), head)
        self.git("checkout", "-q", "-B", "main", "FETCH_HEAD")
        for rel in (SCENARIO_PATH, TASK_PATH):
            shutil.copy(SCRIPT_ROOT / rel, self.repo / rel)
        self.git("add", SCENARIO_PATH, TASK_PATH)
        committed = [str(x.relative_to(self.repo))
                     for x in (self.repo / STORY_DIR).glob("test_campaign_*")]
        if committed:
            self.git("rm", "-r", "-q", *committed)
        self.git("commit", "-q", "--allow-empty", "-m",
                 "the scenario under proof, without the committed campaign pages")
        self.ensure_database()
        self.sql("DROP SCHEMA IF EXISTS corpus, test, activity, compass CASCADE")
        self.cli("db", "init", "--database", self.conninfo)

    def ensure_database(self):
        exists = psql("postgres", "SELECT 1 FROM pg_database WHERE datname = 'compass_proof'",
                      self.socket_dir, self.pg_port)
        if not exists:
            run(["createdb", "-h", self.socket_dir, "-p", str(self.pg_port), "compass_proof"])

    def source_repo(self):
        common = run(["git", "-C", self.source, "rev-parse", "--path-format=absolute",
                      "--git-common-dir"]).stdout.strip()
        return str(pathlib.Path(common).parent)

    def serve(self):
        try:
            taken = self.door.get("/v1/version")
        except OSError:
            taken = None
        if taken is not None:
            raise SystemExit(f"abort: {self.door.address} already answers ({taken.status}); "
                             "choose a free --proof-port")
        log = open(self.scratch / "serve-proof.log", "w")
        self.server = subprocess.Popen(
            [self.compass, "-C", str(self.repo), "serve", "--listen", self.door.address],
            stdout=log, stderr=subprocess.STDOUT)
        for _ in range(100):
            if self.server.poll() is not None:
                break
            try:
                r = self.door.get("/v1/environments")
            except OSError:
                time.sleep(0.1)
                continue
            names = [e["name"] for e in r.json["environments"]] if r.status == 200 else []
            if self.server.poll() is None and names == [self.env]:
                return
            break
        self.stop()
        raise SystemExit(f"abort: the proof server on {self.door.address} is not the one "
                         f"this run started over compass_proof; see {log.name}")

    def stop(self):
        if self.server and self.server.poll() is None:
            self.server.terminate()
            self.server.wait(10)

    def wait_for(self, predicate, seconds=20):
        end = time.time() + seconds
        while time.time() < end:
            if predicate():
                return True
            time.sleep(0.2)
        return False

    def hits(self, q, env=None):
        r = self.door.get(f"/v1/{env or self.env}/search", q=q)
        return [h["path"] for h in r.json["hits"]] if r.status == 200 else None


def start_proof(p, pr, timings):
    def first_sync():
        t0 = time.perf_counter()
        out = pr.cli("sync").stdout
        timings["sync_first_ms"] = (time.perf_counter() - t0) * 1000
        again = pr.cli("sync").stdout
        timings["sync_unchanged_ms"] = float(re.search(r"in (\d+) ms", again).group(1))
        expect("placements 0 added, 0 changed, 0 removed" in again, again)
        return f"{out.strip()} / again: {again.strip()}"
    p.check("S01", "compass sync loads the clone, and a second sync changes nothing",
            first_sync)
    pr.serve()


def prove_sync(p, pr, timings):
    word = "zyxwordproof"

    target = "doc/knowledge/documentation/zettelkasten.org"

    def cli_sync():
        with open(pr.repo / target, "a") as f:
            f.write(f"\nThe word {word}1 marks an uncommitted edit.\n")
        t0 = time.perf_counter()
        out = pr.cli("sync").stdout
        timings["sync_one_file_ms"] = (time.perf_counter() - t0) * 1000
        expect(pr.hits(f"{word}1") == [target], pr.hits(f"{word}1"))
        return out.strip()
    p.check("S02", "an uncommitted edit is found after compass sync", cli_sync)

    def route_sync():
        with open(pr.repo / target, "a") as f:
            f.write(f"\nThe word {word}2 marks a sync through the route.\n")
        r = pr.door.request("POST", f"/v1/{pr.env}/sync", {}, tool="sync_environment")
        expect(r.status == 200 and r.json["placed"] > 0, r)
        expect(pr.hits(f"{word}2") == [target], pr.hits(f"{word}2"))
        return f"POST /v1/{pr.env}/sync {r.status}, {r.json['placed']} placed, in {r.ms:.0f} ms"
    p.check("S03", "an edit is found after POST /v1/{environment}/sync", route_sync)

    def mcp_sync():
        with open(pr.repo / target, "a") as f:
            f.write(f"\nThe word {word}3 marks a sync through MCP.\n")
        mcp = Mcp(pr.door)
        content, is_error, ms = mcp.call("sync_environment", {"environment": pr.env})
        expect(not is_error, content)
        expect(pr.hits(f"{word}3") == [target], pr.hits(f"{word}3"))
        mcp.close()
        return f"sync_environment in {ms:.0f} ms"
    p.check("S04", "an edit is found after the MCP tool sync_environment", mcp_sync)

    def edit_hook():
        with open(pr.repo / target, "a") as f:
            f.write(f"\nThe word {word}4 marks an edit the hook syncs.\n")
        payload = json.dumps({
            "session_id": "proof", "transcript_path": "/dev/null", "cwd": str(pr.repo),
            "permission_mode": "default", "hook_event_name": "PostToolUse",
            "tool_name": "Edit", "tool_input": {"file_path": str(pr.repo / target),
                                                "old_string": "a", "new_string": "b"},
            "tool_response": {"filePath": str(pr.repo / target), "type": "update"}})
        r = pr.cli("hook", stdin=payload, check=False)
        expect(pr.hits(f"{word}4") == [target],
               f"hits {pr.hits(word + '4')}; hook exit {r.returncode} {r.stdout[-200:]}"
               f"{r.stderr[-200:]}")
        return f"compass hook exit {r.returncode}"
    p.check("S05", "an edit is found after the PostToolUse edit hook", edit_hook)

    def check_syncs():
        with open(pr.repo / target, "a") as f:
            f.write(f"\nThe word {word}5 marks an edit compass check syncs.\n")
        r = pr.cli("check", "--codec", "document_index", "--no-blame", check=False)
        expect(pr.hits(f"{word}5") == [target],
               f"hits {pr.hits(word + '5')}; check exit {r.returncode}")
        return f"compass check exit {r.returncode}, then found"
    p.check("S06", "compass check syncs at its end", check_syncs)

    def hooks_install():
        out = pr.cli("db", "hooks", "install").stdout
        hook = (pr.repo / ".git/hooks/post-checkout").read_text()
        line = [x for x in hook.splitlines() if " sync " in x][0]
        program = shlex.split(line)[0]
        resolved = shutil.which(program) or program
        expect(os.path.samefile(resolved, pr.compass),
               f"the hook runs {resolved}, not the compass that installed it, {pr.compass}")
        expect("/dev/null" not in line, f"the hook discards the sync's output: {line}")
        return f"{out.strip().splitlines()[0]}; it runs {program}"
    p.check("S07", "db hooks install names the compass that installed it", hooks_install)

    def checkout_hook():
        pr.git("checkout", "-q", "-b", "proof-branch")
        pr.write("doc/proof_branch.org", ":PROPERTIES:\n:ID: 0B9E0F0C-0000-4000-8000-00000000B0B0"
                 "\n:END:\n#+title: Proof branch page\n#+type: knowledge\n\nThe word "
                 f"{word}6 is only on the branch.\n")
        pr.git("add", "doc/proof_branch.org")
        pr.git("commit", "-q", "-m", "a page on a branch")
        pr.git("checkout", "-q", "main")
        gone = pr.wait_for(lambda: pr.hits(f"{word}6") == [], 20)
        pr.git("checkout", "-q", "proof-branch")
        back = pr.wait_for(lambda: pr.hits(f"{word}6") == ["doc/proof_branch.org"], 20)
        log = pr.repo / ".git/compass-sync-post-checkout.log"
        expect(gone and back, f"after checkout main: {gone}; after checkout branch: {back}; "
               f"hook log: {log.read_text()[-300:] if log.exists() else 'none'}")
        return "post-checkout synced each switch: the page left with main and came back"
    p.check("S08", "git's post-checkout hook syncs a branch switch", checkout_hook)

    def merge_hook():
        pr.git("checkout", "-q", "main")
        pr.wait_for(lambda: pr.hits(f"{word}6") == [], 20)
        pr.git("merge", "-q", "--no-ff", "-m", "merge the branch", "proof-branch")
        found = pr.wait_for(lambda: pr.hits(f"{word}6") == ["doc/proof_branch.org"], 20)
        expect(found, "the merged page was not found")
        return "post-merge synced the merged page"
    p.check("S09", "git's post-merge hook syncs a merge", merge_hook)

    def rename_and_delete():
        pr.git("mv", "doc/proof_branch.org", "doc/proof_renamed.org")
        pr.cli("sync")
        d = pr.door.get(f"/v1/{pr.env}/documents/0B9E0F0C-0000-4000-8000-00000000B0B0")
        expect(d.status == 200 and d.json["document"]["path"] == "doc/proof_renamed.org", d)
        expect(pr.hits(f"{word}6") == ["doc/proof_renamed.org"], pr.hits(f"{word}6"))
        (pr.repo / "doc/proof_renamed.org").unlink()
        pr.cli("sync")
        gone = pr.door.get(f"/v1/{pr.env}/documents/0B9E0F0C-0000-4000-8000-00000000B0B0")
        expect(gone.status == 404, gone)
        expect(pr.hits(f"{word}6") == [], pr.hits(f"{word}6"))
        return "renamed: same :ID:, new path; deleted: 404 and no hit"
    p.check("S10", "a rename keeps the :ID: at the new path; a deletion is gone", rename_and_delete)

    wt = pr.scratch / "proofwt"

    def second_environment():
        before = int(pr.sql("SELECT count(*) FROM corpus.document")[0][0])
        pr.git("worktree", "add", "-q", str(wt), "-b", "proof-wt")
        listed = pr.wait_for(lambda: any(
            e["name"] == "proofwt" for e in pr.door.get("/v1/environments").json["environments"]),
            30)
        expect(listed, "the worktree's checkout hook did not sync it")
        after = int(pr.sql("SELECT count(*) FROM corpus.document")[0][0])
        placed = pr.sql("SELECT e.name, count(*) FROM corpus.placement p JOIN "
                        "corpus.environment e ON e.id = p.environment GROUP BY e.name "
                        "ORDER BY e.name")
        expect(pr.hits(f"{word}1", "proofwt") == [], "the worktree sees main's edit")
        expect(after - before <= 2, f"{before} documents became {after}")
        return (f"placements {dict(placed)}; documents {before} then {after}: the worktree "
                "shares main's rows, and only main sees its uncommitted edit")
    p.check("S11", "a worktree is a second environment sharing the rows", second_environment)

    def prune():
        pr.git("worktree", "remove", "--force", str(wt))
        out = pr.cli("db", "prune").stdout
        names = [e["name"] for e in pr.door.get("/v1/environments").json["environments"]]
        expect(names == [pr.env], f"environments after prune: {names}; {out}")
        return out.strip().replace("\n", " / ")
    p.check("S12", "db prune drops the removed worktree's environment", prune)

    def release():
        out = pr.cli("sync", "--commit", "main", "--environment", "release").stdout
        envs = {e["name"]: e for e in pr.door.get("/v1/environments").json["environments"]}
        expect(envs.get("release", {}).get("kind") == "release", envs)
        expect(pr.hits(f"{word}1", "release") == [], "the release sees an uncommitted edit")
        expect(pr.hits(f"{word}1") == [target], "the worktree lost its edit")
        pr.cli("db", "prune", "--environment", "release")
        return out.strip()
    p.check("S13", "sync --commit loads a release from git's objects, without edits", release)

    with open(pr.repo / target) as f:
        text = f.read()
    (pr.repo / target).write_text(text.split(f"\nThe word {word}1")[0] + "\n")
    pr.cli("sync")


def prove_writes(p, pr, timings):
    env = pr.env
    who = {"Compass-View": "team", "Compass-Subject": "Proof Tester",
           "Compass-Actor": "prove_compass_on_compass"}
    d = pr.door
    state = {}

    def scenario_state():
        r = d.get(f"/v1/{env}/testing")
        story = [s for s in r.json["stories"] if s["org_id"] == STORY_ID][0]
        sc = [s for s in story["scenarios"] if s["org_id"] == SCENARIO_ID][0]
        return sc["state"], story

    def play(outcomes, label):
        r = d.request("POST", f"/v1/{env}/runs", {"scenario_id": SCENARIO_ID}, who,
                      tool="start_run")
        expect(r.status == 200, r)
        run_id, steps = r.json["run"], r.json["steps"]
        state["campaign"] = r.json["campaign"]
        expect(len(steps) == 5, f"{len(steps)} steps")
        for step, outcome in zip(steps, outcomes):
            s = d.request("PUT", f"/v1/{env}/runs/{run_id}/steps/{step['ord']}",
                          {"outcome": outcome, "notes": f"{label} | {outcome}"}, who,
                          tool="record_step_result")
            expect(s.status in (200, 204), s)
        f = d.request("POST", f"/v1/{env}/runs/{run_id}/finish", {}, who, tool="finish_run")
        expect(f.status == 200, f)
        return run_id, steps, f.json["outcome"]

    def green():
        expect(scenario_state()[0] == "untested", scenario_state()[0])
        run_id, _, outcome = play(["pass"] * 5, "first run")
        expect(outcome == "passed", outcome)
        got = d.get(f"/v1/{env}/runs/{run_id}", tool="get_run")
        expect(got.json["tester"] == "Proof Tester" and len(got.json["steps"]) == 5, got)
        expect(scenario_state()[0] == "passed", scenario_state()[0])
        state["green"] = run_id
        return f"run {run_id}: untested then passed, tester Proof Tester"
    p.check("W01", "a green run moves the scenario from untested to passed", green)

    def failed():
        run_id, steps, outcome = play(["pass", "pass", "fail", "pass", "skipped"],
                                      "second run")
        expect(outcome == "failed", outcome)
        expect(scenario_state()[0] == "failed", scenario_state()[0])
        state["failed"], state["steps"] = run_id, steps
        return f"run {run_id}: a failed step fails the run and the scenario"
    p.check("W02", "a failed step fails the run and the scenario", failed)

    def screenshot():
        image = bar_chart([3, 5, 8, 13, 21])
        body = {"run": state["failed"], "step_ord": state["steps"][2]["ord"],
                "media_type": "image/png", "bytes": base64.b64encode(image).decode(),
                "caption": "the failed step"}
        r = d.request("POST", f"/v1/{env}/attachments", body, who, tool="attach_screenshot")
        expect(r.status == 200, r)
        body["caption"] = "the failed step, again"
        again = d.request("POST", f"/v1/{env}/attachments", body, who)
        expect(again.status == 200 and again.json["attachment"] == r.json["attachment"], again)
        state["attachment"] = r.json["attachment"]
        return f"{len(image)}-byte PNG stored once as {r.json['attachment'][:12]}"
    p.check("W03", "a screenshot is stored once by its bytes", screenshot)

    def notes():
        r = d.request("POST", f"/v1/{env}/campaigns/{state['campaign']}/notes",
                      {"scenario_id": SCENARIO_ID, "step_ord": state["steps"][2]["ord"],
                       "kind": "defect", "text": "the sprint step failed | with a bar"}, who,
                      tool="add_note")
        expect(r.status == 200, r)
        note = r.json["note"]
        general = d.request("POST", f"/v1/{env}/campaigns/{state['campaign']}/notes",
                            {"kind": "suggestion", "text": "* not a heading"}, who)
        expect(general.status == 200, general)
        listed = d.get(f"/v1/{env}/campaigns/{state['campaign']}/notes", tool="list_notes")
        expect(len(listed.json["notes"]) == 2, listed)
        expect(scenario_state()[1]["open_notes"] == 2, scenario_state()[1])
        a = d.request("PATCH", f"/v1/{env}/notes/{note}", {"reply": "fixed on the branch"},
                      who, tool="address_note")
        expect(a.status in (200, 204), a)
        expect(scenario_state()[1]["open_notes"] == 1, scenario_state()[1])
        state["note"] = note
        return f"two notes, one addressed with a reply; open notes 2 then 1"
    p.check("W04", "notes are added, listed and addressed", notes)

    def retest():
        run_id, _, outcome = play(["pass"] * 5, "retest")
        expect(outcome == "passed" and scenario_state()[0] == "passed", outcome)
        return f"run {run_id}: the retest passes the scenario again"
    p.check("W05", "a retest after a failure passes the scenario", retest)

    def mcp_writes():
        mcp = Mcp(pr.door, client="prove-compass")
        t0 = time.perf_counter()
        started, err, _ = mcp.call("start_run", {"environment": env, "scenario_id": SCENARIO_ID})
        expect(not err, started)
        for step in started["steps"]:
            c, err, _ = mcp.call("record_step_result", {"environment": env,
                                                        "run": started["run"],
                                                        "step_ord": step["ord"],
                                                        "outcome": "pass"})
            expect(not err, c)
        c, err, _ = mcp.call("attach_screenshot", {
            "environment": env, "run": started["run"], "media_type": "image/png",
            "bytes": base64.b64encode(bar_chart([1, 2])).decode()})
        expect(not err, c)
        c, err, _ = mcp.call("finish_run", {"environment": env, "run": started["run"]})
        expect(not err and c["outcome"] == "passed", c)
        n, err, _ = mcp.call("add_note", {"environment": env, "campaign": started["campaign"],
                                          "kind": "question", "text": "asked through MCP"})
        expect(not err, n)
        c, err, _ = mcp.call("address_note", {"environment": env, "note": n["note"]})
        expect(not err, c)
        for tool, args in (("get_run", {"environment": env, "run": started["run"]}),
                           ("list_notes", {"environment": env,
                                           "campaign": started["campaign"]})):
            content, err, _ = mcp.call(tool, args)
            path = (f"/v1/{env}/runs/{started['run']}" if tool == "get_run"
                    else f"/v1/{env}/campaigns/{started['campaign']}/notes")
            expect(not err and content == d.get(path).json, f"{tool} differs from HTTP")
        timings["mcp_run_of_5_steps_ms"] = (time.perf_counter() - t0) * 1000
        mcp.close()
        actors = pr.sql(f"SELECT DISTINCT actor FROM activity.action WHERE run = "
                        f"{started['run']}")
        expect(actors == [["mcp:prove-compass"]], actors)
        writes = [ms for tool, ms in mcp.samples if tool in WRITE_TOOLS]
        timings["mcp_write_p50_ms"] = statistics.median(writes)
        timings["mcp_write_max_ms"] = max(writes)
        return (f"a run of 5 steps, a screenshot and a note through MCP in "
                f"{timings['mcp_run_of_5_steps_ms']:.0f} ms, each write p50 "
                f"{timings['mcp_write_p50_ms']:.1f} ms, max {timings['mcp_write_max_ms']:.1f} "
                "ms; actor mcp:prove-compass")
    p.check("W06", "every write tool works through MCP and names the client", mcp_writes)

    def refusals():
        before = pr.sql("SELECT count(*) FROM activity.action")[0][0]
        no_subject = {"Compass-View": "team"}
        cases = [
            ("POST", f"/v1/{env}/runs", {"scenario_id": SCENARIO_ID}, no_subject, 401),
            ("POST", f"/v1/{env}/runs", {"scenario_id": SCENARIO_ID},
             {"Compass-View": "team", "Compass-Subject": "  "}, 401),
            ("POST", f"/v1/{env}/runs", {"scenario_id": "NOPE"}, who, 404),
            ("POST", f"/v1/{env}/runs", {}, who, 400),
            ("PUT", f"/v1/{env}/runs/{state['green']}/steps/1", {"outcome": "pass"}, who, 409),
            ("PUT", f"/v1/{env}/runs/{state['green']}/steps/1", {"outcome": "maybe"}, who,
             400),
            ("POST", f"/v1/{env}/runs/{state['green']}/finish", {}, who, 409),
            ("POST", f"/v1/{env}/campaigns/{state['campaign']}/notes",
             {"kind": "nonsense", "text": "x"}, who, 400),
            ("POST", f"/v1/{env}/campaigns/{state['campaign']}/notes",
             {"kind": "defect", "text": ""}, who, 400),
            ("PATCH", f"/v1/{env}/notes/{state['note']}", {}, who, 409),
            ("POST", f"/v1/{env}/attachments", {"run": state["green"],
                                                "media_type": "text/plain",
                                                "bytes": "aGk="}, who, 400),
            ("POST", f"/v1/{env}/attachments", {"run": state["green"],
                                                "media_type": "image/png",
                                                "bytes": "not base64"}, who, 400),
        ]
        got = []
        for method, path, body, headers, status in cases:
            r = d.request(method, path, body, headers)
            got.append(f"{r.status}")
            expect(r.status == status, f"{method} {path} {body}: {r}, wanted {status}")
        unfinished = d.request("POST", f"/v1/{env}/runs", {"scenario_id": SCENARIO_ID}, who)
        f = d.request("POST", f"/v1/{env}/runs/{unfinished.json['run']}/finish", {}, who)
        expect(f.status == 400 and "no result" in f.json["message"], f)
        after = pr.sql("SELECT count(*) FROM activity.action")[0][0]
        expect(int(after) == int(before) + 1, f"{before} actions became {after}")
        return (f"{len(cases) + 1} refused writes ({' '.join(got)} 400) wrote no action; "
                "an unfinished run's finish names its steps")
    p.check("W07", "refused writes answer their status and write nothing", refusals)

    def recorded():
        rows = pr.sql("SELECT operation, subject, coalesce(actor, ''), count(*) FROM "
                      "activity.action GROUP BY 1, 2, 3 ORDER BY 1, 2, 3")
        operations = {r[0] for r in rows}
        expect({"start_run", "record_step_result", "finish_run", "attach_screenshot",
                "add_note", "address_note"} <= operations, operations)
        http_rows = [r for r in rows if r[2] == "prove_compass_on_compass"]
        expect(all(r[1] == "Proof Tester" for r in http_rows), http_rows)
        return "; ".join(f"{r[0]} by {r[1]} via {r[2] or '-'} x{r[3]}" for r in rows)
    p.check("W08", "activity.action records each write with its subject and actor", recorded)

    def changed():
        path = pr.repo / SCENARIO_PATH
        path.write_text(path.read_text().replace(
            "Pass: the first hit is /Story: Serve the documents/.",
            "Pass: the first hit is /Story: Serve the documents/, with a snippet."))
        pr.cli("sync")
        expect(scenario_state()[0] == "changed", scenario_state()[0])
        return "a passed scenario whose steps change is changed"
    p.check("W09", "editing a passed scenario's steps marks it changed", changed)

    def export():
        out = pr.cli("test", "export", "--environment", env).stdout
        pages = sorted((pr.repo / STORY_DIR).glob("test_campaign_*.org"))
        expect(len(pages) == 1, f"{pages}; {out}")
        text = pages[0].read_text()
        pngs = sorted((pr.repo / STORY_DIR / pages[0].stem).glob("*.png"))
        expect(len(pngs) == 2, pngs)
        expect("| Proof Tester " in text, "the tester is not on the page")
        todo = re.findall(r"^\*\*\* TODO Note ", text, re.M)
        done = re.findall(r"^\*\*\* DONE Note ", text, re.M)
        expect((len(todo), len(done)) == (1, 2),
               f"{len(todo)} open and {len(done)} addressed note headings, wanted 1 and 2")
        expect("\\vert{}" in text, "the | of a step's notes was not escaped")
        expect(",* not a heading" in text, "a note's heading-shaped line was not escaped")
        before = pages[0].stat().st_mtime_ns
        again = pr.cli("test", "export", "--environment", env).stdout
        expect(pages[0].stat().st_mtime_ns == before, f"the second export rewrote: {again}")
        check = pr.cli("check", "--codec", "required_sections", "--no-blame", check=False)
        mentions = [x for x in (check.stdout + check.stderr).splitlines() if "test_campaign" in x]
        expect(not mentions, mentions[:3])
        return (f"{pages[0].relative_to(pr.repo)}, {len(pngs)} PNGs; the second export "
                f"touched nothing; compass check names nothing in it")
    p.check("W10", "test export writes the campaign page and PNGs, idempotently", export)

    def exported_page_served():
        pr.cli("sync")
        page = sorted((pr.repo / STORY_DIR).glob("test_campaign_*.org"))[0]
        org_id = org_page(page)["id"]
        r = d.get(f"/v1/{env}/documents/{org_id}")
        expect(r.status == 200 and r.json["document"]["type"] == "test_campaign", r)
        want = f"{page.stem}/{state['attachment']}.png"
        image = [x for x in r.json["images"] if x["written"].endswith(want)]
        expect(len(image) == 1 and image[0]["address"], f"{want} not among {r.json['images']}")
        png = d.get(image[0]["address"], tool="get_document_image")
        expect(png.status == 200 and png.json["media_type"] == "image/png"
               and base64.b64decode(png.json["bytes"]).startswith(b"\x89PNG"), png)
        return f"the synced campaign page names its screenshot {image[0]['written']}, " \
               f"read at {image[0]['address']}"
    p.check("W11", "the exported page is served, its screenshots through the image route",
            exported_page_served)


# ---------------------------------------------------------------------------
# Latency.


def prove_latency(p, live, env, timings):
    def search_latency():
        samples = []
        for _ in range(10):
            for q, filters, _answer in QUESTIONS:
                r = live.get(f"/v1/{env}/search", q=q, **filters)
                samples.append(r.ms)
        timings["search_p50_ms"] = statistics.median(samples)
        timings["search_p95_ms"] = percentile(samples, 95)
        timings["search_max_ms"] = max(samples)
        return (f"{len(samples)} searches: p50 {timings['search_p50_ms']:.1f} ms, "
                f"p95 {timings['search_p95_ms']:.1f} ms, max {timings['search_max_ms']:.1f} ms; "
                f"{load()}")
    p.check("P01", "search latency over the question set, measured under the load it "
            "prints, not a claim", search_latency)

    def mcp_latency():
        mcp = Mcp(live)
        for tool, args in (("get_version", {}),
                           ("search_documents", {"environment": env, "q": "sync"}),
                           ("get_sprint_state", {"environment": env})):
            samples = [mcp.call(tool, args)[2] for _ in range(30)]
            timings[f"mcp_{tool}_p50_ms"] = statistics.median(samples)
            timings[f"mcp_{tool}_p95_ms"] = percentile(samples, 95)
        mcp.close()
        return ", ".join(f"{k} {v:.1f}" for k, v in timings.items() if k.startswith("mcp_")
                         and k.endswith(("p50_ms", "p95_ms")) and "write" not in k) + \
            f"; {load()}"
    p.check("P02", "MCP call latency, measured under the load it prints", mcp_latency)

    def http_reads():
        out = []
        for name, path, params in (("document", f"/v1/{env}/documents/{STORY_ID}", {}),
                                   ("sprint", f"/v1/{env}/sprint", {}),
                                   ("facets", f"/v1/{env}/facets", {}),
                                   ("backlinks", f"/v1/{env}/documents/{STORY_ID}/backlinks",
                                    {})):
            samples = [live.get(path, **params).ms for _ in range(30)]
            timings[f"http_{name}_p50_ms"] = statistics.median(samples)
            out.append(f"{name} p50 {statistics.median(samples):.1f} ms "
                       f"p95 {percentile(samples, 95):.1f}")
        return "; ".join(out) + f"; {load()}"
    p.check("P03", "HTTP read latency per route, measured under the load it prints",
            http_reads)


# ---------------------------------------------------------------------------
# The scenario played on the live service, recorded as a real run.


def record_scenario(p, live, env, checkout, compass, timings):
    who = {"Compass-View": "team", "Compass-Subject": run(
        ["git", "-C", checkout, "config", "user.name"]).stdout.strip(),
        "Compass-Actor": "claude-code:prove_compass_on_compass"}
    base = f"/v1/{env}"
    pages = checkout_pages(checkout)
    current = current_sprint(pages)
    started = live.request("POST", f"{base}/runs", {"scenario_id": SCENARIO_ID}, who)
    expect(started.status == 200, started)
    run_id, campaign = started.json["run"], started.json["campaign"]
    by_title = {s["title"]: s["ord"] for s in started.json["steps"]}
    failed_steps = []

    def step(title, fn):
        try:
            notes, outcome = fn(), "pass"
        except Exception as e:
            notes, outcome = f"{type(e).__name__}: {e}", "fail"
            failed_steps.append(title)
        r = live.request("PUT", f"{base}/runs/{run_id}/steps/{by_title[title]}",
                         {"outcome": outcome, "notes": notes[:1000]}, who)
        expect(r.status in (200, 204), r)
        print(f"{outcome.upper()}\tstep\t{title}\t{notes}", flush=True)

    def find():
        r = live.get(f"{base}/search", q="serve the documents", type="story")
        expect(r.json["hits"][0]["org_id"] == STORY_ID, r.json["hits"][0]["title"])
        return f"first hit {r.json['hits'][0]['title']}, {r.ms:.0f} ms"
    step("Find the story by searching", find)

    def read():
        d = live.get(f"{base}/documents/{STORY_ID}").json
        story = pages[STORY_DIR + "/story.org"]["text"]
        expect(d["body"] == story, "the body is not the story's org")
        expect("tasks" in d["anchors"], "no tasks anchor")
        targets = {link["written"]: link["target"] for link in d["links"]}
        task_ids = re.findall(r"^\| \[\[id:([0-9A-F-]+)\]", story.split("* Tasks", 1)[1], re.M)
        unresolved = [x for x in task_ids if (targets.get(f"id:{x}") or {}).get("org_id") != x]
        expect(task_ids and not unresolved, f"task links not resolved: {unresolved}")
        return f"the org, anchors on the headings; the {len(task_ids)} task links resolved"
    step("Read the story", read)

    def sprint():
        r = live.get(f"{base}/sprint").json
        expect(r["sprint"]["title"] == current["title"] and r["sprint"]["state"] == "STARTED",
               r["sprint"])
        story = [s for s in r["stories"] if s["story"]["org_id"] == STORY_ID][0]
        for t in story["tasks"]:
            on_disk = org_page(os.path.join(checkout, t["path"]))["status"].get("State")
            expect(on_disk == t["state"], f"{t['title']}: {t['state']}, the page {on_disk}")
        return (f"{current['title']} STARTED; {len(story['tasks'])} tasks of the story, "
                "states as filed")
    step("Ask where the sprint stands", sprint)

    def testing():
        r = live.get(f"{base}/testing").json
        story = [s for s in r["stories"] if s["org_id"] == STORY_ID][0]
        expect(any(s["org_id"] == SCENARIO_ID for s in story["scenarios"]), "not listed")
        return "Use compass on compass is listed under Serve the documents"
    step("Find this scenario to test", testing)

    def edit():
        word = f"dogfoodword{int(time.time())}"
        relative = f"doc/dogfood_{word}.org"
        target = pathlib.Path(checkout) / relative
        expect(not target.exists(), f"{relative} exists")
        try:
            target.write_text(f":PROPERTIES:\n:ID: {str(uuid.uuid4()).upper()}\n:END:\n"
                              f"#+title: Dogfood probe\n#+type: knowledge\n\nThe word {word} "
                              "is on this untracked page only.\n", encoding="utf-8")
            run([compass, "-C", checkout, "sync"])
            hits = [h["path"] for h in live.get(f"{base}/search", q=word).json["hits"]]
            expect(hits == [relative], hits)
        finally:
            target.unlink(missing_ok=True)
            run([compass, "-C", checkout, "sync"])
        hits = live.get(f"{base}/search", q=word).json["hits"]
        expect(hits == [], hits)
        return (f"{word} found on the new untracked page {relative} after compass sync, "
                "gone after the page was removed")
    step("See an edit after a sync", edit)

    values = [timings.get(k, 0) for k in ("search_p50_ms", "search_p95_ms",
                                          "mcp_search_documents_p50_ms",
                                          "mcp_get_sprint_state_p50_ms")]
    image = bar_chart(values or [1])
    a = live.request("POST", f"{base}/attachments", {
        "run": run_id, "media_type": "image/png", "bytes": base64.b64encode(image).decode(),
        "caption": "Latency in ms: search p50, search p95, MCP search p50, MCP sprint p50"},
        who)
    expect(a.status == 200, a)
    finished = live.request("POST", f"{base}/runs/{run_id}/finish", {}, who)
    expect(finished.status == 200, finished)
    for title in failed_steps:
        live.request("POST", f"{base}/campaigns/{campaign}/notes",
                     {"scenario_id": SCENARIO_ID, "step_ord": by_title[title],
                      "kind": "defect", "text": f"{title} failed; see the run's step notes."},
                     who)
    return run_id, campaign, finished.json["outcome"]


def load():
    return (f"load average {' '.join(f'{x:.1f}' for x in os.getloadavg())} on "
            f"{os.cpu_count()} cores")


def build_identity(o):
    """The compass under test: its version's commit, or the commit it was built from,
    and the bytes of the binary."""
    version = run([o.compass, "--version"]).stdout
    fields = dict(re.findall(r"^(\w+): (.*)$", version, re.M))
    commit = fields.get("commit", "unknown")
    if commit.startswith("unknown"):
        commit = f"{o.built_from} (from --built-from)" if o.built_from else \
            "unknown, and no --built-from"
    binary = pathlib.Path(o.compass).read_bytes()
    mtime = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(os.path.getmtime(o.compass)))
    return (f"# compass under test: {o.compass} {version.split()[1]}, commit {commit}, "
            f"built {fields.get('built', '?')}; sha256 {hashlib.sha256(binary).hexdigest()}, "
            f"mtime {mtime}")


def main():
    a = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    a.add_argument("--compass", required=True, help="the compass binary under test")
    a.add_argument("--checkout", required=True, help="a checkout the live service serves")
    a.add_argument("--environment", required=True, help="that checkout's environment")
    a.add_argument("--live", default="127.0.0.1:8433",
                   help="the live service, or 'proof' to read from the scratch clone's")
    a.add_argument("--proof-port", type=int, default=8434)
    a.add_argument("--scratch", required=True)
    a.add_argument("--socket-dir", default=os.path.expanduser(
        "~/.local/share/compass/postgres/18"))
    a.add_argument("--pg-port", type=int, default=5433)
    a.add_argument("--only", default="reads,mcp,sync,writes,latency")
    a.add_argument("--write-live", action="store_true",
                   help="allow writes to the live service's database: sync its environment "
                        "first, and --record")
    a.add_argument("--record", action="store_true",
                   help="play the scenario on the live service and record the run there; "
                        "needs --write-live")
    a.add_argument("--built-from", help="the commit the compass under test was built from, "
                                        "when its --version does not say")
    o = a.parse_args()
    if o.record and not o.write_live:
        a.error("--record writes to the live database; pass --write-live as well")
    o.compass = os.path.abspath(o.compass)
    if o.live != "proof" and o.live.rsplit(":", 1)[-1] == str(o.proof_port):
        a.error("--proof-port is the live service's port")
    parts = set(o.only.split(","))
    p = Proof()
    timings = {}
    print(build_identity(o), flush=True)
    mode = ("every check on the proof server over compass_proof" if o.live == "proof" else
            "writes to the live database allowed" if o.write_live else "live read only")
    print(f"# checkout {o.checkout} at "
          f"{run(['git', '-C', o.checkout, 'rev-parse', 'HEAD']).stdout.strip()}; "
          f"live {o.live}, environment {o.environment}, "
          f"{mode}; {load()}", flush=True)
    pr = ProofRepo(o.compass, o.scratch, o.checkout, o.socket_dir, o.pg_port, o.proof_port)
    proof_first = o.live == "proof"
    if proof_first:
        pr.setup()
        start_proof(p, pr, timings)
        live, env, checkout = pr.door, pr.env, str(pr.repo)
    else:
        live = Http(o.live, read_only=not o.write_live)
        env, checkout = o.environment, o.checkout
    if "reads" in parts:
        prove_reads(p, live, env, checkout, o.compass)
    if "mcp" in parts:
        prove_mcp_reads(p, live, env)
    if "latency" in parts:
        prove_latency(p, live, env, timings)
    if parts & {"sync", "writes"}:
        try:
            if not proof_first:
                pr.setup()
                start_proof(p, pr, timings)
            prove_sync(p, pr, timings)
            if "writes" in parts:
                prove_writes(p, pr, timings)
                if live.read_only:
                    prove_mcp_write_refusals(p, pr.door, pr.env)
            if parts >= {"reads", "sync", "writes"}:
                p.check("C01", "every route is exercised over HTTP or MCP", lambda: (
                    expect(set(READ_TOOLS + WRITE_TOOLS) <= live.called | pr.door.called,
                           set(READ_TOOLS + WRITE_TOOLS) - live.called - pr.door.called)
                    or f"all {len(READ_TOOLS + WRITE_TOOLS)}"))
        finally:
            pr.stop()
    elif proof_first:
        pr.stop()
    if o.record:
        p.check("D01", "the scenario played and recorded on the live service",
                lambda: "run {} of campaign {}: {}".format(
                    *record_scenario(p, live, o.environment, o.checkout, o.compass, timings)))
    print("# timings, measured under the load above, not claims: "
          + json.dumps({k: round(v, 1) for k, v in timings.items()}))
    failed = [r[0] for r in p.rows if not r[1]]
    print(f"# {len(p.rows) - len(failed)} of {len(p.rows)} checks pass"
          + (f"; failed: {' '.join(failed)}" if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
