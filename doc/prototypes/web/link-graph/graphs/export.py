#!/usr/bin/env python3
"""Writes an environment's ID-link graph as JSON, from compass's parsed tables.

The script sends one SELECT through psql and writes nothing to the database.

A node is a document with an :ID:. When two documents of the environment carry
the same :ID:, the first by path is the node and the others are counted in
duplicate_ids. An edge joins a document to the document an id: link of it
names, either by the document's :ID: or by the :ID: of one of its headings.
Links from one document to another collapse into one edge that keeps their
count, and a link to the document itself is dropped. A link whose :ID: no
document of the environment holds is a dead link, counted on the node.

The output is compact so that ORE Studio's graph stays small enough to commit:
each node is a row of node_columns, its type an index into types, and each
edge a row of edge_columns, its ends indices into nodes. A path ending in .gz
is written gzip-compressed.

Usage:
  export.py --environment compass --out graphs/compass.json
      [--database "host=... port=... dbname=..."] [--source "<repository> <commit>"]
"""
import argparse
import gzip
import json
import pathlib
import subprocess

LIVE = "host=/home/marco/.local/share/compass/postgres/18 port=5433 dbname=compass"

QUERY = """
with placed as (
    select d.hash, d.org_id, d.title, d.type, d.tags, d.state, p.path
    from corpus.document d
    join corpus.placement p using (hash)
    join corpus.environment e on e.id = p.environment
    where e.name = :'environment'
),
node as (
    select distinct on (org_id) *
    from placed
    where org_id is not null
    order by org_id, path
),
target as (
    select org_id as written, org_id as node from node
    union
    select h.org_id, n.org_id from corpus.heading h join node n using (hash)
    where h.org_id is not null
),
link as (
    select n.org_id as source, l.target_id
    from corpus.link l
    join node n using (hash)
    where lower(l.type) = 'id' and l.target_id is not null
),
resolved as (
    select l.source, t.node as target
    from link l left join target t on t.written = l.target_id
),
dead as (
    select source, count(*) as links from resolved where target is null group by source
)
select json_build_object(
    'environment', :'environment',
    'head', (select head from corpus.environment where name = :'environment'),
    'synced_at', (select synced_at from corpus.environment where name = :'environment'),
    'documents', (select count(*) from placed),
    'without_id', (select count(*) from placed where org_id is null),
    'duplicate_ids', (select count(*) from placed where org_id is not null) - (select count(*) from node),
    'nodes', (select coalesce(json_agg(json_build_array(
                  n.org_id, n.title, coalesce(n.type, ''), n.tags, n.state, n.path, coalesce(d.links, 0))
                  order by n.path), '[]') from node n left join dead d on d.source = n.org_id),
    'edges', (select coalesce(json_agg(json_build_array(source, target, links) order by source, target), '[]')
              from (select source, target, count(*) as links from resolved
                    where target is not null and target <> source group by source, target) e)
)
"""


def fetch(database, environment):
    answer = subprocess.run(
        ["psql", database, "-X", "-q", "-A", "-t", "-v", "ON_ERROR_STOP=1",
         "-v", f"environment={environment}", "-c", "set default_transaction_read_only = on", "-f", "-"],
        input=QUERY, capture_output=True, text=True, check=True)
    return json.loads(answer.stdout.strip().splitlines()[-1])


def compact(raw, source):
    types = sorted({n[2] for n in raw["nodes"]})
    index = {n[0]: i for i, n in enumerate(raw["nodes"])}
    return {
        "environment": raw["environment"],
        "head": raw["head"],
        "source": source,
        "synced_at": raw["synced_at"],
        "documents": raw["documents"],
        "without_id": raw["without_id"],
        "duplicate_ids": raw["duplicate_ids"],
        "types": types,
        "node_columns": ["id", "title", "type", "tags", "state", "path", "dead_links"],
        "nodes": [[n[0], n[1] or "", types.index(n[2]), n[3], n[4], n[5], n[6]] for n in raw["nodes"]],
        "edge_columns": ["source", "target", "links"],
        "edges": [[index[s], index[t], c] for s, t, c in raw["edges"]],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--database", default=LIVE, help="libpq connection string (default: the live compass)")
    parser.add_argument("--environment", required=True)
    parser.add_argument("--out", required=True, type=pathlib.Path)
    parser.add_argument("--source", help="the repository and commit the environment's tree was copied from, "
                        "when the environment is a copy and its head names the copy")
    args = parser.parse_args()
    graph = compact(fetch(args.database, args.environment), args.source)
    text = json.dumps(graph, ensure_ascii=False, separators=(",", ":")).encode()
    if args.out.suffix == ".gz":
        args.out.write_bytes(gzip.compress(text, mtime=0))
    else:
        args.out.write_bytes(text)
    print(f"{args.environment}: {len(graph['nodes'])} nodes, {len(graph['edges'])} edges, "
          f"{sum(n[6] for n in graph['nodes'])} dead links, {len(text)} bytes of JSON -> {args.out}")


if __name__ == "__main__":
    main()
