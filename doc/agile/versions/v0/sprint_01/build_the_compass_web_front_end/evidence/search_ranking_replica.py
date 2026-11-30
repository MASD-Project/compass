#!/usr/bin/env python3
"""Scores ranking weights against the probes without rebuilding compass.

Runs, through psql, a copy of the ORDER BY of compass.db's search over the
database compass syncs into, with the weights given on the command line, and
prints top-1, top-3 and MRR over search_ranking_probes.tsv as
search_ranking_measure.py does over HTTP; a probe's answer may also be one or
more :ID:s, space-separated, as ORE Studio's recorded questions name them
(serve_the_documents/evidence/search_questions.tsv). With --text-only it ranks by the
text alone, as compass did before decision 10. It is a copy: when it and
search_ranking_measure.py disagree on the same weights, compass's query is
the truth and this copy is stale.

  search_ranking_replica.py --database "<conninfo>" [--environment compass]
      [--history 0.5] [--done 0.8] [--abandoned 0.5] [--meta 0.5]
      [--words 20] [--see-also 0.3] [--text-only]
"""

import argparse
import csv
import pathlib
import subprocess

HERE = pathlib.Path(__file__).resolve().parent


def literal(text):
    return "'" + text.replace("'", "''") + "'"


def statement(args, query, doc_type):
    filtered = f"AND d.type = {literal(doc_type)}" if doc_type else ""
    weight = "" if args.text_only else f"""
 * CASE WHEN starts_with(path, 'doc/agile/') THEN {args.history}
        * CASE state WHEN 'DONE' THEN {args.done} WHEN 'ABANDONED' THEN {args.abandoned} ELSE 1 END
        WHEN path ~ '(^|/)([^/]+)/\\2\\.org$' OR path ~ '(^|/)index\\.org$' THEN {args.meta}
        WHEN type = 'meta' THEN {args.meta} ELSE 1 END
 * least(1.0, words / {args.words}::float8)
 * CASE WHEN heading = 'See also' THEN {args.see_also} ELSE 1 END"""
    first = "text = '', " if args.text_only else ""
    return f"""WITH q AS (SELECT websearch_to_tsquery('english', {literal(query)}) AS query),
matched AS (SELECT p.path, d.org_id, d.type, d.state, sc.ord, sc.text,
    ts_rank_cd('{{0.1,0.2,0.4,1.0}}', sc.tsv, q.query, 2) AS rank,
    length(to_tsvector('simple', sc.text)) AS words, h.title AS heading
  FROM q, corpus.placement p
  JOIN corpus.environment e ON e.id = p.environment
  JOIN corpus.document d ON d.hash = p.hash
  JOIN corpus.section sc ON sc.hash = d.hash
  LEFT JOIN corpus.heading h ON h.hash = sc.hash AND h.ord = sc.heading_ord
  WHERE e.name = {literal(args.environment)} AND sc.tsv @@ q.query {filtered})
SELECT path || '|' || coalesce(org_id, '') FROM matched ORDER BY {first}rank{weight} DESC, type, path, ord LIMIT 100"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--database", required=True)
    parser.add_argument("--environment", default="compass")
    parser.add_argument("--probes", type=pathlib.Path, default=HERE / "search_ranking_probes.tsv")
    parser.add_argument("--history", type=float, default=0.5)
    parser.add_argument("--done", type=float, default=0.8)
    parser.add_argument("--abandoned", type=float, default=0.5)
    parser.add_argument("--meta", type=float, default=0.5)
    parser.add_argument("--words", type=int, default=20)
    parser.add_argument("--see-also", type=float, default=0.3)
    parser.add_argument("--text-only", action="store_true")
    args = parser.parse_args()

    with args.probes.open(newline="") as f:
        probes = list(csv.DictReader(f, delimiter="\t"))
    ranks = []
    for probe in probes:
        rows = subprocess.run(["psql", args.database, "-At", "-c",
                               statement(args, probe["query"], probe["type"])],
                              capture_output=True, text=True, check=True).stdout.splitlines()
        documents = list(dict.fromkeys(rows))
        answers = set(probe["answer"].split())
        found = [n for n, row in enumerate(documents, 1) if answers & set(row.split("|"))]
        ranks.append(found[0] if found else 0)
    count = len(ranks)
    top1 = sum(r == 1 for r in ranks)
    top3 = sum(1 <= r <= 3 for r in ranks)
    print(f"top-1 {top1}/{count}  top-3 {top3}/{count}  MRR {sum(1 / r for r in ranks if r) / count:.3f}")


if __name__ == "__main__":
    main()
