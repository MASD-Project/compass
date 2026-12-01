#!/usr/bin/env python3
"""Prints talk_to_the_agent/run.json as the org tables of talk_to_the_agent_run.org.

Usage: talk_to_the_agent_summary.py
"""
import json
import pathlib
import statistics

HERE = pathlib.Path(__file__).resolve().parent
run = json.loads((HERE / "talk_to_the_agent/run.json").read_text())


def cell(text):
    return " ".join(text.replace("|", "¦").split())


print("| Question | First token | Tokens/s | Total | Prompt tokens | Cites | Dropped | Cites an expected document | Answer begins |")
print("|-|-|-|-|-|-|-|-|-|")
firsts, rates = [], []
for a in run["answers"]:
    d = a.get("done") or {}
    names = [p["path"].rsplit("/", 1)[-1].removesuffix(".org") + ("#" + p["anchor"] if p["anchor"] else "")
             for p in a["passages"]["passages"] if p["number"] in d.get("cited", [])]
    if a["id"].startswith("q"):
        firsts.append(d.get("first_token_ms", 0) / 1000)
        rates.append(d.get("tokens_per_second", 0))
    expected = ("yes" if a["cites_expected"] else "no") if a["expect"] else "n/a"
    print(f"| {a['id']}: {cell(a['question'])} | {d.get('first_token_ms', 0) / 1000:.1f} s "
          f"| {d.get('tokens_per_second', 0):.1f} | {d.get('total_ms', 0) / 1000:.1f} s "
          f"| {d.get('prompt_tokens', 0)} | {cell(', '.join(names)) or 'nothing'} "
          f"| {d.get('dropped') or 'none'} | {expected} | {cell(a['answer'])[:160]} … |")
print()
print(f"Ten questions: first token median {statistics.median(firsts):.1f} s, "
      f"{min(firsts):.1f} to {max(firsts):.1f} s; writing median {statistics.median(rates):.1f} "
      f"tokens a second; cites an expected document "
      f"{sum(a['cites_expected'] for a in run['answers'] if a['id'].startswith('q'))} of 10.")
for a in run["answers"]:
    if not a["id"].startswith("q"):
        print(f"Check {a['id']}: {'passed' if not a['check'] else 'FAILED: ' + '; '.join(a['check'])}.")
