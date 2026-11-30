#!/usr/bin/env python3
"""Writes the sprint and testing prototype's snapshots from a running compass.

Every request is a GET. Answers of routes compass.http has are written as they
come, under the route's own path:

- v1/<env>/sprint.json            GET /v1/{environment}/sprint
- v1/<env>/testing.json           GET /v1/{environment}/testing
- v1/<env>/runs/<run>.json        GET /v1/{environment}/runs/{run}
- v1/<env>/campaigns/<c>/notes.json  GET .../campaigns/{campaign}/notes
- environments.json               GET /v1/environments

Each document the views open (the sprint, its stories and tasks, the backlog's
captures and stories, the scenarios) is written in the response shape the
shell and reader prototype proposes for GET /v1/{environment}/documents/{id},
assembled by that prototype's own snapshot.py.

Three answers have no route yet. They are written in the shape the design note
proposes, computed from real data and marked "proposed":

- v1/<env>/sprint/charts.json: the four sprint charts, from each story's
  * Tasks table and the task states, as ORE Studio's agile-charts.ts defines
  them (Draw the sprint charts);
- v1/<env>/backlog.json: the product backlog's buckets, from the document list
  filtered by path;
- v1/<env>/runs/<run>/attachments.json and the bytes under attachments/: a
  run's screenshots, read from the campaign compass test export wrote to git,
  since no route reads an attachment back.

Usage:
  snapshot.py [--base http://127.0.0.1:8433] [--environment compass] [--today YYYY-MM-DD]
"""
import argparse
import datetime
import importlib.util
import json
import pathlib
import re
import shutil
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[4]
READER = HERE.parents[1] / "shell-and-reader" / "snapshots" / "snapshot.py"

spec = importlib.util.spec_from_file_location("reader_snapshot", READER)
reader = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reader)

STATE_ORDER = ["DISCOVERED", "BACKLOG", "STARTED", "BLOCKED", "DONE", "ABANDONED", "UNKNOWN"]
BUCKETS = ["inbox", "next", "deferred", "discarded"]
BACKLOG = "doc/agile/product_backlog/"
DAY = re.compile(r"^\d{4}-\d{2}-\d{2}$")
ROW_LINK = re.compile(r"\[\[id:([0-9A-Fa-f-]+)\]\[([^\]]*)\]\]")
HEADER = re.compile(r"^#\+(\w+):[ \t]*(.*)$", re.M)
SHOT = re.compile(r"^- \[\[file:([^\]]+/([0-9a-f]{40})\.(png|jpe?g|gif|webp))\]\](?:: (.*))?$", re.M)


def is_day(value):
    if not DAY.match(value):
        return False
    try:
        datetime.date.fromisoformat(value)
        return True
    except ValueError:
        return False


def headers(body):
    return {k.lower(): v.strip() for k, v in HEADER.findall(body)}


def section(body, name):
    """The lines of a top-level heading, up to the next one."""
    m = re.search(rf"^\* {re.escape(name)}[ \t]*$(.*?)(?=^\* |\Z)", body, re.M | re.S)
    return m.group(1) if m else ""


def task_rows(story_body):
    """Each row of a story's * Tasks table: id, title, state and end date, by the template's columns."""
    rows = []
    for line in section(story_body, "Tasks").splitlines():
        if not line.startswith("|") or line.startswith("|-"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        link = ROW_LINK.search(cells[0])
        if not link or len(cells) < 4:
            continue
        rows.append({"org_id": link.group(1).upper(), "title": link.group(2),
                     "state": cells[1].upper(), "end": cells[3]})
    return rows


def days(start, end):
    a, b = datetime.date.fromisoformat(start), datetime.date.fromisoformat(end)
    return [(a + datetime.timedelta(n)).isoformat() for n in range((b - a).days + 1)]


def charts(compass, sprint, bodies, today):
    """The four series of ORE Studio's buildCharts, in the shape the design note proposes."""
    sprint_doc = headers(bodies[sprint["sprint"]["org_id"]])
    start, end = sprint_doc.get("start_date", ""), sprint_doc.get("end_date", "")
    route_tasks = {t["org_id"].upper(): (s["story"], t) for s in sprint["stories"] for t in s["tasks"]}

    ends, rows_without_document, done_without_end, row_state_differs = [], [], [], []
    rowed = set()
    for s in sprint["stories"]:
        for row in task_rows(bodies[s["story"]["org_id"]]):
            rowed.add(row["org_id"])
            where = {"story": s["story"]["title"], "task": row["title"], "org_id": row["org_id"]}
            if row["org_id"] not in route_tasks:
                rows_without_document.append(where)
            else:
                state = route_tasks[row["org_id"]][1]["state"]
                if state != row["state"]:
                    row_state_differs.append({**where, "row": row["state"], "document": state})
            if row["state"] != "DONE":
                continue
            if is_day(row["end"]):
                if not is_day(start) or row["end"] >= start:
                    ends.append(row["end"])
            else:
                done_without_end.append(where)
    documents_without_row = [{"story": story["title"], "task": t["title"], "org_id": t["org_id"]}
                             for key, (story, t) in route_tasks.items() if key not in rowed]

    by_date = {}
    for d in sorted(ends):
        by_date[d] = by_date.get(d, 0) + 1
    running, burnup = 0, []
    for d, n in by_date.items():
        running += n
        burnup.append({"date": d, "done": running})

    states = [t["state"] for _, t in route_tasks.values()]
    by_state = [{"state": s, "count": states.count(s)} for s in STATE_ORDER if states.count(s)]

    per_day = []
    if is_day(start):
        last = end if is_day(end) else max(today, start)
        per_day = [{"date": d, "day": n + 1, "done": by_date.get(d, 0), "future": d > today}
                   for n, d in enumerate(days(start, last))]

    velocity = []
    for s in sorted(list_all(compass, "sprint"), key=lambda d: d["path"]):
        state = compass.env("/sprint", "team", sprint=s["org_id"])
        velocity.append({"sprint": s["title"], "org_id": s["org_id"],
                         "done": sum(1 for st in state["stories"] if st["story"]["state"] == "DONE")})

    return {
        "proposed": "GET /v1/{environment}/sprint/charts?sprint=",
        "sprint": {**sprint["sprint"], "start_date": start, "end_date": end},
        "today": today,
        "velocity": velocity,
        "burnup": burnup,
        "scope": len(route_tasks),
        "per_day": per_day,
        "by_state": by_state,
        "sources_disagree": {
            "rows_without_document": rows_without_document,
            "documents_without_row": documents_without_row,
            "done_without_end_date": done_without_end,
            "row_state_differs": row_state_differs,
        },
        "synced_at": sprint["synced_at"],
    }


def list_all(compass, kind):
    out, offset = [], 0
    while True:
        page = compass.env("/documents", "team", type=kind, limit=100, offset=offset)
        out += page["documents"]
        offset += len(page["documents"])
        if not page["documents"] or offset >= page["total"]:
            return out


def backlog(compass, tasks_of):
    """The product backlog by bucket, newest first, as the document list filters it by path."""
    items = [d for kind in ("capture", "story") for d in list_all(compass, kind)
             if d["path"].startswith(BACKLOG)]
    buckets = {name: [] for name in BUCKETS}
    for d in items:
        name = d["path"][len(BACKLOG):].split("/", 1)[0]
        entry = {**d, "tasks": tasks_of.get(d["org_id"])} if d["type"] == "story" else d
        buckets.setdefault(name, []).append(entry)
    return {
        "proposed": "GET /v1/{environment}/backlog",
        "buckets": [{"name": n, "items": sorted(v, key=lambda d: d.get("updated", ""), reverse=True)}
                    for n, v in buckets.items()],
    }


def attachments(environment, run, campaign_path, out_dir):
    """A run's screenshots as the campaign export lists them under its run heading."""
    text = (ROOT / campaign_path).read_text()
    m = re.search(rf"^\*\*\* Run {run}:.*?(?=^\*\*\* |^\* |\Z)", text, re.M | re.S)
    found = []
    for written, sha, ext, caption in SHOT.findall(m.group(0) if m else ""):
        source = (ROOT / campaign_path).parent / written
        name = f"{sha}.{ext.lower()}"
        shutil.copyfile(source, out_dir / name)
        found.append({"attachment": sha, "run": run, "step_ord": None, "note": None,
                      "media_type": "image/png" if ext == "png" else f"image/{ext}",
                      "caption": caption or None,
                      "address": f"/v1/{environment}/attachments/{sha}"})
    return {"proposed": "GET /v1/{environment}/runs/{run}/attachments", "attachments": found}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", default="http://127.0.0.1:8433")
    parser.add_argument("--environment", default="compass")
    parser.add_argument("--today", default=datetime.datetime.now(datetime.timezone.utc).date().isoformat())
    args = parser.parse_args()
    env = args.environment
    compass = reader.Compass(args.base, env)

    shutil.rmtree(HERE / "v1", ignore_errors=True)
    base = HERE / "v1" / env

    def write(relative, value):
        path = base / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(value, indent=1, ensure_ascii=False) + "\n")

    (HERE / "environments.json").write_text(
        json.dumps(compass.get("/v1/environments"), indent=1, ensure_ascii=False) + "\n")

    sprint = compass.env("/sprint", "team")
    testing = compass.env("/testing", "team")
    write("sprint.json", sprint)
    write("testing.json", testing)

    captures = [d for d in list_all(compass, "capture") if d["path"].startswith(BACKLOG)]
    wanted = [sprint["sprint"]["org_id"]]
    for s in sprint["stories"]:
        wanted += [s["story"]["org_id"]] + [t["org_id"] for t in s["tasks"]]
    wanted += [d["org_id"] for d in captures]

    runs = []
    for story in testing["stories"]:
        for sc in story["scenarios"]:
            wanted.append(sc["org_id"])
            if sc["latest_run"]:
                runs.append((sc["latest_run"]["id"], story["campaign"]))

    by_id, by_path = reader.listed(compass, "team")
    bodies, index = {}, []
    for org_id in dict.fromkeys(wanted):
        snap = reader.assemble(compass, org_id, "team", by_id, by_path, HERE / "v1")
        if snap is None:
            print(f"{org_id} is not in the view team", file=sys.stderr)
            continue
        response = snap["response"]
        bodies[org_id] = response["body"]
        write(f"documents/{org_id}.json", response)
        d = response["document"]
        index.append({"org_id": org_id, "title": d["title"], "type": d["type"], "path": d["path"]})
    write("documents/index.json", index)

    for run, campaign in runs:
        answer = compass.env(f"/runs/{run}", "team")
        write(f"runs/{run}.json", answer)
        write(f"campaigns/{campaign}/notes.json", compass.env(f"/campaigns/{campaign}/notes", "team"))
        export = next((d for d in list_all(compass, "test_campaign")
                       if d["path"].endswith(f"test_campaign_{campaign}.org")), None)
        shots = base / "attachments"
        shots.mkdir(parents=True, exist_ok=True)
        found = attachments(env, run, export["path"], shots) if export else {"attachments": []}
        write(f"runs/{run}/attachments.json", found)

    tasks_of = {s["story"]["org_id"]: len(s["tasks"]) for s in sprint["stories"]}
    write("backlog.json", backlog(compass, tasks_of))
    write("sprint/charts.json", charts(compass, sprint, bodies, args.today))
    print(f"{len(sprint['stories'])} stories, {len(index)} documents, {len(runs)} runs, today {args.today}")


if __name__ == "__main__":
    main()
