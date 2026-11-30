#!/usr/bin/env python3
"""Prints the agent panel's recordings as org tables: each answer's times and citations, and decision 9.

Usage:
  agent_panel_summary.py [<recording.json> ...]
  With no argument it reads every recording of doc/prototypes/web/agent-panel/recordings/.
"""
import json
import pathlib
import statistics
import sys

HERE = pathlib.Path(__file__).resolve().parent
RECORDINGS = HERE.parents[6] / "doc/prototypes/web/agent-panel/recordings"


def short(path):
    return path.rsplit("/", 1)[-1].removesuffix(".org") if path.startswith("doc") or path.startswith("projects") else path.rsplit("/", 1)[-1].removesuffix(".html")


def s(ms):
    return "-" if ms is None else f"{ms / 1000:.1f} s"


def cited(passages, numbers):
    return [passages[n - 1].get("path") or passages[n - 1]["url"] for n in numbers]


def main():
    files = [pathlib.Path(a) for a in sys.argv[1:]] or sorted(RECORDINGS.glob("*.json"))
    for f in files:
        rec = json.loads(f.read_text())
        print(f"** {rec['model']['label']} ({f.name})\n")
        print("| Question | First token after asking | Model's first token | Tokens a second | Prompt tokens | Generated | Finish | Retrieved an expected document | Cites an expected document | Cited | Dropped |")
        print("|-|-|-|-|-|-|-|-|-|-|-|")
        for q in rec["questions"]:
            a = q["answer"]
            names = ", ".join(dict.fromkeys(short(p) for p in cited(q["retrieval"]["passages"], a["citations"]))) or "none"
            print(f"| {q['id']} | {s(a['first_token_after_question_ms'])} | {s(a['ttft_ms'])} | {a['tokens_per_second']} | "
                  f"{a['prompt_tokens']} | {a['generated_tokens']} | {a['finish_reason']} | "
                  f"{'yes' if q['retrieved_expected']['any'] else 'no'} | {'yes' if q['score']['any'] else 'no'} | {names} | "
                  f"{', '.join(map(str, a['dropped_citations'])) or '-'} |")
        answers = [q["answer"] for q in rec["questions"]]
        first = [a["first_token_after_question_ms"] for a in answers if a["ttft_ms"] is not None]
        print(f"\nMedian first token after asking {s(statistics.median(first)) if first else '-'} "
              f"(range {s(min(first)) if first else '-'} to {s(max(first)) if first else '-'}); "
              f"median {statistics.median(a['tokens_per_second'] for a in answers):.1f} tokens a second; "
              f"median prompt {statistics.median(a['prompt_per_second'] for a in answers):.0f} tokens a second; "
              f"cites an expected document {sum(q['score']['any'] for q in rec['questions'])} of {len(answers)}; "
              f"retrieved one {sum(q['retrieved_expected']['any'] for q in rec['questions'])} of {len(answers)}; "
              f"answers with no citation {sum(not a['citations'] for a in answers)}; "
              f"dropped citations {sum(len(a['dropped_citations']) for a in answers)}; "
              f"cut at the token limit {sum(a['finish_reason'] == 'length' for a in answers)}; "
              f"server ready in {s(rec['server']['load_ms'])}.\n")
        if not rec["mixed"]:
            continue
        print("| Question | Way | Answers | First token after asking | Total | Cites compass's | Cites ORE Studio's | search_help queries |")
        print("|-|-|-|-|-|-|-|-|")
        for q in rec["mixed"]:
            two, one = q["two_agents"], q["one_agent"]
            ore_q = " → ".join(f"={c['query']}= ({len(c['result']['matches'])})" for c in two["ore"]["calls"])
            print(f"| {q['id']} | two agents | 2 | {s(two['compass']['answer']['first_token_after_question_ms'])} | {s(two['ms'])} | "
                  f"{'yes' if two['compass']['score']['any'] else 'no'} | {'yes' if two['ore']['score']['any'] else 'no'} | {ore_q} |")
            hits = one["score"]["hit"]
            ore_q = " → ".join(f"={c['query']}= ({len(c['result']['matches'])})" for c in one["retrieval"]["ore"]["calls"])
            print(f"| {q['id']} | one agent | 1 | {s(one['answer']['first_token_after_question_ms'])} | {s(one['ms'])} | "
                  f"{'yes' if any(not h.startswith('https://') for h in hits) else 'no'} | "
                  f"{'yes' if any(h.startswith('https://') for h in hits) else 'no'} | {ore_q} |")
        print()


if __name__ == "__main__":
    main()
