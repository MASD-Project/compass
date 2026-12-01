#!/usr/bin/env python3
"""Asks the compass agent the prototype's ten questions, and the two checks, through compass.http.

Every question goes to compass's agent route, GET /v1/{environment}/agent?q=..., which runs the
loop in compass.http and streams server-sent events: passages, token, then done or failure. The
script reads the stream as a browser would, timing each piece on arrival, and writes what came
back to talk_to_the_agent/run.json. It never calls llama-server; compass does.

The two checks the task's acceptance asks of the real model, which a stub cannot answer:

- nothing: a question that matches no document; the answer must say no document matched and cite
  nothing.
- history: a question whose only matches are under doc/agile/; every passage must be work history
  and the answer must say it comes from the work history.

Usage:
  talk_to_the_agent_run.py <compass url> [--environment compass] [--only q01,nothing]
Exits 1 when a check fails.
"""
import argparse
import json
import pathlib
import re
import sys
import time
import urllib.parse
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent
QUESTIONS = HERE / "agent_panel/questions.json"
OUT = HERE / "talk_to_the_agent/run.json"

CHECKS = [
    {"id": "nothing", "question": "How do I bake sourdough bread?"},
    {"id": "history", "question": "Why did the product owner move the screens from the side rail into a top menu?"},
]

NO_MATCH = re.compile(r"no (compass )?documents? (in compass )?(matched|match|found)|"
                      r"(did not|didn't|could not|couldn't) find (any|a) (compass )?document|"
                      r"no (matching|relevant) (compass )?documents?", re.I)
WORK_HISTORY = re.compile(r"work history", re.I)


def ask(base, environment, question):
    url = f"{base}/v1/{environment}/agent?" + urllib.parse.urlencode({"q": question})
    started = time.perf_counter()
    ms = lambda: round((time.perf_counter() - started) * 1000)
    out = {"question": question, "events": [], "tokens": []}
    with urllib.request.urlopen(url, timeout=1200) as r:
        out["content_type"] = r.headers["content-type"]
        name, data = None, None
        for raw in r:
            line = raw.decode().rstrip("\r\n")
            if line.startswith("event: "):
                name = line[7:]
            elif line.startswith("data: "):
                data = json.loads(line[6:])
            elif line == "" and name:
                out["events"].append(name)
                if name == "passages":
                    out["passages"] = data
                    out["passages_ms"] = ms()
                elif name == "token":
                    out["tokens"].append([ms(), data["text"]])
                else:
                    out[name] = data
                name, data = None, None
    out["answer"] = "".join(t for _, t in out["tokens"])
    out["first_token_seen_ms"] = out["tokens"][0][0] if out["tokens"] else None
    out["total_seen_ms"] = ms()
    return out


def check(item, result):
    done = result.get("done")
    failures = []
    if done is None:
        return [f"no done event: {result.get('failure')}"]
    if item["id"] == "nothing":
        if result["passages"]["passages"]:
            failures.append(f"{len(result['passages']['passages'])} passages matched")
        if not NO_MATCH.search(result["answer"]):
            failures.append("the answer does not say no document matched")
        if done["cited"]:
            failures.append(f"the answer cites {done['cited']}")
    if item["id"] == "history":
        kinds = {p["kind"] for p in result["passages"]["passages"]}
        if kinds != {"work_history"}:
            failures.append(f"the passages are {sorted(kinds)}, not only work history")
        if not WORK_HISTORY.search(result["answer"]):
            failures.append("the answer does not say it comes from the work history")
    return failures


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("compass")
    parser.add_argument("--environment", default="compass")
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    base = args.compass.rstrip("/")
    with urllib.request.urlopen(f"{base}/v1/agent", timeout=10) as r:
        status = json.load(r)
    print(f"model {status['model']} at {status['server']}: {status['health']}", flush=True)
    items = json.loads(QUESTIONS.read_text())["questions"] + CHECKS
    if args.only:
        items = [i for i in items if i["id"] in args.only.split(",")]
    run = {"status": status, "environment": args.environment, "answers": []}
    failed = False
    for item in items:
        result = ask(base, args.environment, item["question"])
        result["id"] = item["id"]
        result["expect"] = item.get("expect", [])
        cited_paths = {result["passages"]["passages"][n - 1]["path"]
                       for n in result.get("done", {}).get("cited", [])}
        result["cites_expected"] = any(p in cited_paths for p in result["expect"])
        verdict = check(item, result)
        result["check"] = verdict
        failed |= bool(verdict)
        run["answers"].append(result)
        done = result.get("done") or {}
        print(f"{item['id']}: first token {done.get('first_token_ms')} ms, "
              f"{done.get('tokens_per_second', 0):.1f} tok/s, total {done.get('total_ms')} ms, "
              f"cited {done.get('cited')} dropped {done.get('dropped')}"
              f"{' FAIL ' + '; '.join(verdict) if verdict else ''}\n  {result['answer'][:300]}",
              flush=True)
    OUT.parent.mkdir(exist_ok=True)
    OUT.write_text(json.dumps(run, indent=1, ensure_ascii=False) + "\n")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
