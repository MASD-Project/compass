#!/usr/bin/env python3
"""Writes the prototype's snapshots from a running compass.

Every request is a GET. The script reads the environment list, the search
answers for the queries in queries.tsv, and each document the prototype opens,
and writes them as JSON beside itself.

A document is written in the response shape the design note proposes for
GET /v1/{environment}/documents/{id}: body, anchors, links and images. Today's
routes do not answer that shape, so the script assembles it from them:

- body is the org answer (format=org);
- anchors are the id attributes of the headings in the html answer, which is
  the only place compass shows the anchors it stores;
- links resolve each id:, file: and proj: link the org holds against the
  documents the view lists and the targets the html answer links;
- images name an address on an image route that does not exist yet, and the
  bytes are copied from the checkout.

Usage:
  snapshot.py [--base http://127.0.0.1:8433] [--environment compass]
"""
import argparse
import json
import pathlib
import posixpath
import re
import shutil
import sys
import urllib.error
import urllib.parse
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[4]
SEARCH_LIMIT = 10

# The documents the acceptance names, each with the view it is read through.
NAMED = [
    ("story", "D8019709-7EF9-43E0-AC64-85DB34A078BE", "team"),
    ("task", "035104F6-EF08-4889-84DF-F74B1EBBA979", "team"),
    ("table and source block", "A064D838-F127-4DD6-BB42-9A7902039AEE", "knowledge"),
    ("table and source block", "A064D838-F127-4DD6-BB42-9A7902039AEE", "team"),
    ("images", "BF22B2B0-21F9-42DF-9683-7E58E95B72AD", "team"),
    ("missing image", "B079DA67-8408-4BD0-A93C-D108AC780872", "team"),
]

IMAGE = re.compile(r"\.(png|jpe?g|gif|svg|webp)$", re.I)
LINK = re.compile(r"\[\[([^\]\n]+)\](?:\[([^\]\n]*)\])?\]")
HEADING_ID = re.compile(r'<h[2-9] id="([^"]*)"')
DOCS_HREF = re.compile(r'href="/docs/([0-9A-Fa-f-]+)(?:#([^"]*))?"')
BLOCK = re.compile(r"^\s*#\+begin_(src|example|export)\b.*?^\s*#\+end_\1\b", re.I | re.M | re.S)


class Compass:
    def __init__(self, base, environment):
        self.base = base.rstrip("/")
        self.environment = environment

    def get(self, path, view=None, **query):
        pairs = [(k, v) for k, v in query.items() if v not in (None, "")]
        url = f"{self.base}{path}" + ("?" + urllib.parse.urlencode(pairs) if pairs else "")
        request = urllib.request.Request(url, method="GET")
        if view:
            request.add_header("Compass-View", view)
        try:
            with urllib.request.urlopen(request) as response:
                return json.load(response)
        except urllib.error.HTTPError as error:
            if error.code == 404:
                return None
            raise

    def env(self, path, view=None, **query):
        return self.get(f"/v1/{self.environment}{path}", view, **query)


def listed(compass, view):
    """Every document the view holds, by :ID: and by path."""
    by_id, offset = {}, 0
    while True:
        page = compass.env("/documents", view, limit=100, offset=offset)
        for d in page["documents"]:
            by_id[d["org_id"]] = d
        offset += len(page["documents"])
        if not page["documents"] or offset >= page["total"]:
            break
    return by_id, {d["path"]: d for d in by_id.values()}


def written_links(body):
    """Each bracket link once, in the order the org first writes it, outside blocks."""
    seen = {}
    for m in LINK.finditer(BLOCK.sub("", body)):
        seen.setdefault(m.group(1), m.group(2))
    return seen


def target_path(document_path, written):
    kind, _, rest = written.partition(":")
    rest = rest.split("::", 1)[0]
    if kind == "proj":
        return posixpath.normpath(rest)
    return posixpath.normpath(posixpath.join(posixpath.dirname(document_path), rest))


def assemble(compass, org_id, view, by_id, by_path, images_dir):
    org = compass.env(f"/documents/{org_id}", view, format="org")
    if org is None:
        return None
    html = compass.env(f"/documents/{org_id}", view)["body"]
    summary = org["document"]
    hrefs = {}
    for doc, anchor in DOCS_HREF.findall(html):
        hrefs.setdefault((anchor or doc).upper(), (doc.upper(), anchor))

    def summary_of(target_id, anchor):
        d = by_id[target_id]
        return {"org_id": target_id, "anchor": anchor, "title": d["title"]}

    links, images = [], []
    for written, description in written_links(org["body"]).items():
        kind = written.partition(":")[0].lower()
        if kind not in ("id", "file", "proj"):
            continue
        if kind != "id" and description is None and IMAGE.search(written):
            path = target_path(summary["path"], written)
            source = ROOT / path
            address = None
            if source.is_file():
                n = len(images)
                name = f"{n}{source.suffix.lower()}"
                address = f"/v1/{compass.environment}/documents/{org_id}/images/{name}"
                out = images_dir / compass.environment / "documents" / org_id / "images" / name
                out.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, out)
            images.append({"written": written, "address": address})
            continue
        target = None
        if kind == "id":
            key = written[3:].upper()
            if key in by_id:
                target = summary_of(key, "")
            elif key in hrefs and hrefs[key][0] in by_id:
                target = summary_of(*hrefs[key])
        else:
            hit = by_path.get(target_path(summary["path"], written))
            if hit:
                target = summary_of(hit["org_id"], "")
        links.append({"written": written, "target": target})

    return {
        "view": view,
        "response": {
            "document": summary,
            "format": "org",
            "body": org["body"],
            "anchors": HEADING_ID.findall(html),
            "links": links,
            "images": images,
            "synced_at": org["synced_at"],
        },
        "backlinks": compass.env(f"/documents/{org_id}/backlinks", view)["backlinks"],
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", default="http://127.0.0.1:8433")
    parser.add_argument("--environment", default="compass")
    args = parser.parse_args()
    compass = Compass(args.base, args.environment)

    for stale in ("documents", "search", "v1"):
        shutil.rmtree(HERE / stale, ignore_errors=True)
    (HERE / "documents").mkdir()
    (HERE / "search").mkdir()

    def write(relative, value):
        path = HERE / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(value, indent=1, ensure_ascii=False) + "\n")

    write("environments.json", compass.get("/v1/environments"))

    wanted = [(view, org_id, label) for label, org_id, view in NAMED]
    follow = {(view, org_id) for _, org_id, view in NAMED}
    searches = []
    rows = (HERE / "queries.tsv").read_text().splitlines()[1:]
    for n, row in enumerate(rows):
        query, kind, answer = row.split("\t")
        answer_doc = compass.env("/search", "team", q=query, type=kind, limit=SEARCH_LIMIT)
        write(f"search/{n}.json", {"query": query, "type": kind, "answer": answer,
                                    "response": answer_doc})
        searches.append({"n": n, "query": query, "type": kind, "answer": answer})
        for hit in answer_doc["hits"]:
            wanted.append(("team", hit["org_id"], None))
    write("search/index.json", searches)

    views = {}
    index = []
    done = set()
    for view, org_id, label in wanted:
        if (view, org_id) in done:
            continue
        done.add((view, org_id))
        if view not in views:
            views[view] = listed(compass, view)
        snapshot = assemble(compass, org_id, view, *views[view], HERE / "v1")
        if snapshot is None:
            print(f"{org_id} is not in the view {view}", file=sys.stderr)
            continue
        write(f"documents/{view}/{org_id}.json", snapshot)
        if (view, org_id) in follow:
            wanted.extend((view, link["target"]["org_id"], None)
                          for link in snapshot["response"]["links"] if link["target"])
        d = snapshot["response"]["document"]
        index.append({"view": view, "org_id": org_id, "title": d["title"], "type": d["type"],
                      "path": d["path"], "named": label})
    write("documents/index.json", index)
    print(f"{len(searches)} searches, {len(index)} documents")


if __name__ == "__main__":
    main()
