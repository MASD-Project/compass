"""PageRank over an environment's ID-link graph, to judge it as a search-ranking signal.

Reads the graph that the link graph prototype's export.py writes and prints the
pages PageRank ranks highest, overall and among pages outside doc/agile/.

  search_ranking_pagerank.py <graph.json> [--top 15]
"""

import argparse
import collections
import json
import pathlib

DAMPING = 0.85
ITERATIONS = 80


def pagerank(count, edges):
    out = collections.defaultdict(list)
    for source, target, _ in edges:
        if source != target:
            out[source].append(target)
    rank = [1 / count] * count
    for _ in range(ITERATIONS):
        dangling = sum(rank[i] for i in range(count) if not out[i])
        nxt = [(1 - DAMPING) / count + DAMPING * dangling / count] * count
        for source, targets in out.items():
            for target in targets:
                nxt[target] += DAMPING * rank[source] / len(targets)
        rank = nxt
    return rank


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("graph", type=pathlib.Path)
    parser.add_argument("--top", type=int, default=15)
    args = parser.parse_args()
    graph = json.loads(args.graph.read_text())
    nodes, types = graph["nodes"], graph["types"]
    links_in = collections.Counter(t for s, t, _ in graph["edges"] if s != t)
    rank = pagerank(len(nodes), graph["edges"])
    order = sorted(range(len(nodes)), key=lambda i: -rank[i])
    agile = lambda i: nodes[i][5].startswith("doc/agile/")
    print(f"environment {graph['environment']} at {graph['head']}, synced {graph['synced_at']}: "
          f"{len(nodes)} documents, {len(graph['edges'])} links")
    for label, rows in (("all", order), ("outside doc/agile/", [i for i in order if not agile(i)])):
        print(f"\n| {label} | score | links in | type | where |")
        for i in rows[:args.top]:
            print(f"| {nodes[i][1]} | {rank[i] * len(nodes):.1f} | {links_in[i]} | {types[nodes[i][2]]} | "
                  f"{'work history' if agile(i) else 'knowledge'} |")
    recipes = sorted((i for i in range(len(nodes)) if types[nodes[i][2]] == "recipe"), key=lambda i: -rank[i])
    position = {i: n for n, i in enumerate(order, 1)}
    places = [position[i] for i in recipes]
    if places:
        print(f"\nrecipes: {len(places)}; best placed {places[0]}, median {places[len(places) // 2]}, of {len(nodes)}")


main()
