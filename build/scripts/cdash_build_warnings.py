#!/usr/bin/env python3
"""List the configure and build warnings CDash holds for compass builds.

CDash counts a build's warnings across its subproject children, and each
warning entry carries the build log lines around it, so the count alone
does not say which warnings there are. This reads every child of each
named build through CDash's GraphQL API and prints, per build, the counts
CDash shows and the distinct diagnostic lines (the lines naming a
warning or an error), each with how many entries carried it. A build with
configure warnings also gets the distinct CMake warnings of its configure
log.

Usage:
  python3 -I build/scripts/cdash_build_warnings.py <build id> [<build id> ...]

A build id is the number in a CDash build URL, buildSummary.php?buildid=N.
"""
import collections
import json
import re
import sys
import urllib.request

GRAPHQL = "https://my.cdash.org/graphql"
DIAGNOSTIC = re.compile(r"(warning|error)( C\d+)?:", re.IGNORECASE)
# The last source path on the line: ninja's progress output can run into the
# diagnostic with no newline between them.
SOURCE = re.compile(r".*(projects[/\\][^\s:(]+?\.(?:cpp|hpp|h|ipp)[:(].*)")


def query(text):
    request = urllib.request.Request(
        GRAPHQL, data=json.dumps({"query": text}).encode(),
        headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(request) as response:
        return json.load(response)["data"]["build"]


def entries(build_id):
    """The build's summary and the log text of every warning entry."""
    build = query('{ build(id:"%s"){ name buildWarningsCount '
                  'configureWarningsCount children { edges { node { id '
                  'buildWarningsCount } } } } }' % build_id)
    ids = [build_id] + [edge["node"]["id"]
                        for edge in build["children"]["edges"]
                        if edge["node"]["buildWarningsCount"]]
    texts = []
    for child in ids:
        errors = query('{ build(id:"%s"){ buildErrors(first:1000){ edges { '
                       'node { stdOutput stdError } } } } }' % child)
        for edge in errors["buildErrors"]["edges"]:
            node = edge["node"]
            texts.append((node["stdOutput"] or "") + (node["stdError"] or ""))
    return build, texts


def diagnostics(text):
    """The distinct diagnostic lines of one entry, workspace prefix removed."""
    lines = set()
    for line in text.splitlines():
        if DIAGNOSTIC.search(line) and "note:" not in line:
            source = SOURCE.match(line)
            lines.add(source.group(1) if source else line.strip())
    return lines


def configure_warnings(build_id):
    """The distinct CMake warnings of the configure log, each with its message."""
    build = query('{ build(id:"%s"){ configure { log } } }' % build_id)
    lines = (build["configure"] or {}).get("log", "").replace("\r", "").splitlines()
    return collections.Counter(
        f"{line.strip()} {lines[i + 1].strip()}" if i + 1 < len(lines)
        else line.strip()
        for i, line in enumerate(lines) if line.startswith("CMake Warning"))


def main(build_ids):
    for build_id in build_ids:
        build, texts = entries(build_id)
        counts = collections.Counter()
        for text in texts:
            counts.update(diagnostics(text))
        print(f"{build_id} {build['name']}: build warnings "
              f"{build['buildWarningsCount']}, configure warnings "
              f"{build['configureWarningsCount']}")
        for line, n in sorted(counts.items()):
            print(f"  {n}x {line}")
        if build["configureWarningsCount"]:
            for line, n in sorted(configure_warnings(build_id).items()):
                print(f"  configure: {n}x {line}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
