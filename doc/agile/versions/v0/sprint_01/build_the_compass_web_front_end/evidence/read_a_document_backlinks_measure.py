#!/usr/bin/env python3
"""Asks compass.http for the backlinks of every document a link names and
counts how many carry a heading path and an excerpt that holds the link.

    read_a_document_backlinks_measure.py <base URL> <environment> <id file>

The id file lists one :ID: a line, such as
SELECT DISTINCT target_id FROM corpus.link WHERE target_id IS NOT NULL.
"""
import json
import sys
import urllib.parse
import urllib.request

base, environment, ids = sys.argv[1], sys.argv[2], sys.argv[3]
counts = {"targets": 0, "occurrences": 0, "underHeading": 0, "pathEndsAtAnchor": 0,
          "excerpts": 0, "excerptHoldsLink": 0, "cut": 0, "longest": 0}
missing = []
for target in open(ids).read().split():
    url = f"{base}/v1/{environment}/documents/{urllib.parse.quote(target)}/backlinks"
    try:
        answer = json.load(urllib.request.urlopen(url))
    except urllib.error.HTTPError:
        continue
    counts["targets"] += 1
    for b in answer["backlinks"]:
        counts["occurrences"] += 1
        if b["anchor"]:
            counts["underHeading"] += 1
            if b["headings"] and b["headings"][-1]["anchor"] == b["anchor"]:
                counts["pathEndsAtAnchor"] += 1
        excerpt = b["excerpt"]
        if excerpt:
            counts["excerpts"] += 1
            counts["longest"] = max(counts["longest"], len(excerpt.encode()))
            if f"id:{target}" in excerpt:
                counts["excerptHoldsLink"] += 1
            if excerpt.startswith("… ") or excerpt.endswith(" …"):
                counts["cut"] += 1
        elif len(missing) < 5:
            missing.append(f"{b['document']['path']} -> {target} ({b['text']})")
print(json.dumps(counts))
for m in missing:
    print("no excerpt:", m)
