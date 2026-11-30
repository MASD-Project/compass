"""Times compass's search route on several compass serves over the same data.

Asks each serve's GET /v1/{environment}/search for a page of 20 sections of
each query, once to warm it and then five times, and prints the fastest of
the five in milliseconds and the total each serve reports, so a difference
in totals shows the serves do not hold the same data.

  search_latency_measure.py [--environment compass] <base> [<base> ...]
"""

import argparse
import json
import time
import urllib.parse
import urllib.request

QUERIES = ["task", "document", "search", "compass", "the story of the sprint", "a", "status"]


def search(base, environment, query, limit):
    params = urllib.parse.urlencode({"q": query, "limit": limit})
    url = f"{base}/v1/{urllib.parse.quote(environment)}/search?{params}"
    start = time.perf_counter()
    with urllib.request.urlopen(url) as response:
        body = json.load(response)
    return time.perf_counter() - start, body


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--environment", default="compass")
    parser.add_argument("bases", nargs="+")
    args = parser.parse_args()

    print("| query | " + " | ".join(f"{b} (ms)" for b in args.bases) + " | totals |")
    for query in QUERIES:
        best = []
        totals = []
        for base in args.bases:
            search(base, args.environment, query, 20)
            best.append(min(search(base, args.environment, query, 20)[0] for _ in range(5)))
            totals.append(search(base, args.environment, query, 1)[1]["total"])
        print(f"| {query} | " + " | ".join(f"{b * 1000:.0f}" for b in best) + f" | {totals} |")


if __name__ == "__main__":
    main()
