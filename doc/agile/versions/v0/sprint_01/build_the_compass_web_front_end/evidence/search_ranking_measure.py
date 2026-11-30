#!/usr/bin/env python3
"""Scores compass's search ranking against fixed probe queries.

Asks a running compass serve's GET /v1/{environment}/search for each probe of
search_ranking_probes.tsv, at most 100 sections, groups the sections by
document as compass.web's search page does, and finds where the expected
document lands. Prints a row per probe and then top-1, top-3 and the mean
reciprocal rank over the documents (a document absent from the 100 sections
scores 0).

  search_ranking_measure.py [--base http://127.0.0.1:8462] [--environment compass]
                            [--probes search_ranking_probes.tsv]
"""

import argparse
import csv
import json
import pathlib
import urllib.parse
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent


def search(base, environment, query, doc_type):
    params = {"q": query, "limit": "100"}
    if doc_type:
        params["type"] = doc_type
    url = f"{base}/v1/{urllib.parse.quote(environment)}/search?{urllib.parse.urlencode(params)}"
    with urllib.request.urlopen(url) as response:
        return json.load(response)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", default="http://127.0.0.1:8462")
    parser.add_argument("--environment", default="compass")
    parser.add_argument("--probes", type=pathlib.Path, default=HERE / "search_ranking_probes.tsv")
    args = parser.parse_args()

    with args.probes.open(newline="") as f:
        probes = list(csv.DictReader(f, delimiter="\t"))

    ranks = []
    synced = ""
    print("| # | query | answer at | first document | its section | kind |")
    for n, probe in enumerate(probes, 1):
        answer = search(args.base, args.environment, probe["query"], probe["type"])
        synced = answer["synced_at"]
        documents = list(dict.fromkeys(h["path"] for h in answer["hits"]))
        rank = documents.index(probe["answer"]) + 1 if probe["answer"] in documents else 0
        ranks.append(rank)
        top = answer["hits"][0] if answer["hits"] else None
        section = " > ".join(top["heading_path"]) or "top" if top else ""
        print(f"| {n} | {probe['query']}{' (type ' + probe['type'] + ')' if probe['type'] else ''} "
              f"| {rank or '-'} | {top['title'] if top else '-'} | {section} "
              f"| {top.get('kind', '') if top else ''} |")

    count = len(ranks)
    top1 = sum(r == 1 for r in ranks)
    top3 = sum(1 <= r <= 3 for r in ranks)
    mrr = sum(1 / r for r in ranks if r) / count
    print(f"\nenvironment {args.environment}, synced {synced}: {count} probes")
    print(f"top-1 {top1}/{count} ({top1 / count:.2f})  top-3 {top3}/{count} ({top3 / count:.2f})  "
          f"MRR {mrr:.3f}")


if __name__ == "__main__":
    main()
