#!/usr/bin/env python3
"""Prints where each snapshot search puts the page that answers it.

For each query of queries.tsv, from its snapshot: the answering document's
place among the documents of the first sections, the place of its first
section, and the section ranked first with its snippet.

Usage:
  ranking.py
"""
import json
import pathlib

HERE = pathlib.Path(__file__).resolve().parent


def main():
    first = 0
    searches = json.loads((HERE / "search/index.json").read_text())
    for s in searches:
        answer = json.loads((HERE / f"search/{s['n']}.json").read_text())["response"]
        hits = answer["hits"]
        documents = list(dict.fromkeys(h["path"] for h in hits))
        place = documents.index(s["answer"]) + 1 if s["answer"] in documents else None
        section = next((i + 1 for i, h in enumerate(hits) if h["path"] == s["answer"]), None)
        first += place == 1
        top = hits[0]
        heading = " > ".join(top["heading_path"]) or "top"
        print(f"{s['query']!r}{' type ' + s['type'] if s['type'] else ''}: "
              f"{answer['total']} sections; answer document {place or 'absent'} of {len(documents)}, "
              f"first section {section or 'absent'} of {len(hits)}; first hit "
              f"{top['path'].rsplit('/', 1)[-1]} > {heading}: {top['snippet'][:60]!r}")
    print(f"{first} of {len(searches)} queries put the answering document first")


if __name__ == "__main__":
    main()
