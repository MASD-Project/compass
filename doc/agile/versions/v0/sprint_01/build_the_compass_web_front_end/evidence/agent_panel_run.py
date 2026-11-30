#!/usr/bin/env python3
"""Records the compass agent panel's answers from a local model on llama-server.

For one model it starts llama-server on 127.0.0.1 on a free port, asks every
question of agent_panel/questions.json, stops the server by its PID, and writes
doc/prototypes/web/agent-panel/recordings/<model>.json, which the prototype
replays token by token.

The loop retrieves; the model only writes. For each question the script
searches compass.http itself, takes the best sections with their heading
paths, numbers them in the prompt, streams the model's answer, and builds the
citations from the passage numbers the answer names: a number no passage has is
dropped, and the model never writes a link.

The decision 9 questions run two ways. "Two agents": compass's agent answers
from compass.http as above, and ORE Studio's agent answers from its help tool
as ores.agent's help path does. "One agent": ORE Studio's agent searches both
MCP servers itself, compass's /mcp and ORE Studio's search_help, and the model
answers once from both. ORE Studio's MCP is agent_panel/ore_mcp_recording.json,
written by agent_panel_ore_mcp.py from ORE Studio's committed help.ts; nothing
in ORE Studio runs.

Every request to compass is a GET, or an MCP initialize, tools/call of the
read-only search_documents and get_document, and the session's DELETE. Nothing
leaves the machine.

Usage:
  agent_panel_run.py <model> [--compass http://127.0.0.1:8433] [--environment compass]
  <model> is one of the keys of MODELS.
"""
import argparse
import datetime
import hashlib
import itertools
import json
import math
import os
import pathlib
import re
import socket
import subprocess
import time
import urllib.parse
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[6]
OUT = ROOT / "doc/prototypes/web/agent-panel/recordings"

LLAMA = pathlib.Path.home() / ".local/opt/llama.cpp/b12172"
LLAMA_SERVER = LLAMA / "build/bin/llama-server"
MODELS_DIR = pathlib.Path.home() / ".local/share/compass/models"

MODELS = {
    "lfm3-1.7b": {
        "label": "LFM3-1.7B QAD Q4_0",
        "file": "LFM3-1.7B-QAD-Q4_0.gguf",
        "url": "https://huggingface.co/LiquidAI/LFM3-1.7B-GGUF/resolve/cd0c74c575b5c416f3011b5b4c298077f26ca8c2/LFM3-1.7B-QAD-Q4_0.gguf",
        "sha256": "43a7d09a0e9cba91b63eb7052488b9564569bddfd65754d2e426465e572a7452",
        "why": "ORE Studio's pinned model (projects/ores.agent/inference-lock.json)",
    },
    "qwen2.5-7b": {
        "label": "Qwen2.5-7B-Instruct Q4_K_M",
        "file": "Qwen2.5-7B-Instruct-Q4_K_M.gguf",
        "url": "https://huggingface.co/bartowski/Qwen2.5-7B-Instruct-GGUF/resolve/8911e8a47f92bac19d6f5c64a2e2095bd2f7d031/Qwen2.5-7B-Instruct-Q4_K_M.gguf",
        "sha256": "65b8fcd92af6b4fefa935c625d1ac27ea29dcb6ee14589c55a8f115ceaaa1423",
        "why": "the larger comparison: a 7B instruct model at Q4_K_M",
    },
}

THREADS = 8
CONTEXT = 8192
SAMPLING = {"temperature": 0.1, "top_k": 50, "repeat_penalty": 1.1, "seed": 42, "max_tokens": 400}

# Every prompt is read whole, so one question's passages never shorten the next one's first token.
NO_CACHE = {"cache_prompt": False}

# LFM3 thinks before it answers by default; ores.agent turns thinking off the same way for its extraction calls.
THINKING = {"chat_template_kwargs": {"enable_thinking": False}}

PASSAGES = 5
PASSAGE_CHARS = 900
WEAK_SECTION_CHARS = 80
WEAK_HEADINGS = {"see also", "prs", "review", "test scenarios", "measurements", "result", "status"}
STOP_WORDS = set("""
a about an and are as at be by can could do does for from has have how i in is it its me my of on or
our should so that the their them then there these they this to use used uses using was we what when where
which who why will with would you your compass compass's
""".split())

SYSTEM = (
    "You answer questions about the compass repository's documents. Answer only from the numbered "
    "passages. After each sentence that uses a passage, cite it with its number in square brackets, "
    "like [2]. If the passages do not answer the question, say so. Answer in at most five sentences."
)

ORE_REPHRASE = (
    "An OreStudio help search found no matches. If a shorter query would preserve the task and "
    "interface, call search_help once with that query. Otherwise return no tool call."
)

ORE_STOP = None
ORE = None


class Compass:
    """compass.http over REST, GETs only."""

    def __init__(self, base, environment):
        self.base = base.rstrip("/")
        self.env = environment
        self.docs = {}
        self.requests = []

    def get(self, path, **query):
        url = f"{self.base}{path}?{urllib.parse.urlencode(query)}" if query else f"{self.base}{path}"
        self.requests.append(("GET", url))
        with urllib.request.urlopen(url, timeout=30) as r:
            return json.load(r)

    def search(self, q, limit):
        return self.get(f"/v1/{self.env}/search", q=q, limit=limit)

    def org(self, org_id):
        if org_id not in self.docs:
            self.docs[org_id] = self.get(f"/v1/{self.env}/documents/{org_id}", format="org")
        return self.docs[org_id]


class CompassMcp(Compass):
    """compass.http's /mcp, as ores.http would forward it: read-only tools only."""

    READ_ONLY = {"search_documents", "get_document"}

    def __init__(self, base, environment):
        super().__init__(base, environment)
        self.session = None
        self.next_id = 1

    def rpc(self, method, params, notify=False):
        body = {"jsonrpc": "2.0", "method": method, "params": params}
        if not notify:
            body["id"] = self.next_id
            self.next_id += 1
        headers = {"content-type": "application/json", "accept": "application/json, text/event-stream",
                   "Compass-View": "team"}
        if self.session:
            headers["Mcp-Session-Id"] = self.session
        request = urllib.request.Request(f"{self.base}/mcp", data=json.dumps(body).encode(), headers=headers,
                                         method="POST")
        self.requests.append(("POST", f"{self.base}/mcp {method} {params.get('name', '')}".strip()))
        with urllib.request.urlopen(request, timeout=30) as r:
            if method == "initialize":
                self.session = r.headers["Mcp-Session-Id"]
            text = r.read().decode()
        return json.loads(text) if text else None

    def __enter__(self):
        self.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                "clientInfo": {"name": "agent-panel-run", "version": "0"}})
        self.rpc("notifications/initialized", {}, notify=True)
        return self

    def __exit__(self, *_):
        request = urllib.request.Request(f"{self.base}/mcp", headers={"Mcp-Session-Id": self.session, "Compass-View": "team"},
                                         method="DELETE")
        self.requests.append(("DELETE", f"{self.base}/mcp session"))
        urllib.request.urlopen(request, timeout=30).close()

    def call(self, name, arguments):
        assert name in self.READ_ONLY, name
        answer = self.rpc("tools/call", {"name": name, "arguments": arguments})
        return answer["result"]["structuredContent"]

    def search(self, q, limit):
        return self.call("search_documents", {"environment": self.env, "q": q, "limit": limit})

    def org(self, org_id):
        if org_id not in self.docs:
            self.docs[org_id] = self.call("get_document", {"environment": self.env, "id": org_id, "format": "org"})
        return self.docs[org_id]


def keywords(question):
    words = re.findall(r"[A-Za-z0-9][A-Za-z0-9.+_'-]*[A-Za-z0-9+]|[A-Za-z0-9]", question)
    seen = []
    for w in words:
        w = w.lower().removesuffix("'s")
        if w not in STOP_WORDS and w not in seen:
            seen.append(w)
    return seen


def search_relaxed(compass, question, want=PASSAGES * 2):
    """The question's keywords together; when too few sections match, each keyword left out in turn."""
    terms = keywords(question)
    tried, hits = [], {}

    def run(q):
        tried.append(q)
        for h in compass.search(q, want)["hits"]:
            key = (h["org_id"], h["anchor"])
            if key not in hits or hits[key]["rank"] < h["rank"]:
                hits[key] = h

    run(" ".join(terms))
    drop = 1
    while len(hits) < 3 and drop < len(terms) - 1 and len(tried) < 12:
        for i in range(len(terms) - drop + 1):
            run(" ".join(terms[:i] + terms[i + drop:]))
        drop += 1
    return tried, sorted(hits.values(), key=lambda h: -h["rank"])


def plain(org):
    org = re.sub(r"\[\[[^\]]+\]\[([^\]]+)\]\]", r"\1", org)
    org = re.sub(r"\[\[([^\]]+)\]\]", r"\1", org)
    lines = [l for l in org.splitlines()
             if not re.fullmatch(r"\s*\|[\s|+-]*\|?\s*", l) and not l.startswith((":PROPERTIES:", ":END:", ":ID:", "#+"))]
    return re.sub(r"\n{3,}", "\n\n", "\n".join(lines)).strip()


def sections(body):
    """Each heading of an org body: its path, level and own text, in document order."""
    out, path = [], []
    current = {"path": [], "level": 0, "lines": []}
    for line in body.splitlines():
        m = re.match(r"(\*+) (.*)", line)
        if m:
            out.append(current)
            level = len(m.group(1))
            title = re.sub(r"\s+:[\w:@]+:\s*$", "", m.group(2)).strip()
            path = path[:level - 1] + [title]
            current = {"path": list(path), "level": level, "lines": []}
        else:
            current["lines"].append(line)
    out.append(current)
    for s in out:
        s["text"] = plain("\n".join(s["lines"]))
    return out


def slug(path):
    return "-".join(re.sub(r"[^a-z0-9]+", "-", p.lower()).strip("-") for p in path)


def passage_for(compass, hit):
    """The hit's section, or, when it is empty or a list of links, the document's first section with text."""
    doc = compass.org(hit["org_id"])
    secs = sections(doc["body"])
    own = next((s for s in secs if s["path"] == hit["heading_path"]), None)
    weak = (own is None or len(own["text"]) < WEAK_SECTION_CHARS
            or (hit["heading_path"] and hit["heading_path"][-1].lower() in WEAK_HEADINGS))
    chosen, anchor, moved = own, hit["anchor"], False
    if weak:
        better = next((s for s in secs if s["level"] and len(s["text"]) >= WEAK_SECTION_CHARS
                       and s["path"][-1].lower() not in WEAK_HEADINGS), None)
        if better is None:
            return None
        chosen, anchor, moved = better, slug(better["path"]), True
    text = chosen["text"]
    if len(text) > PASSAGE_CHARS:
        text = text[:PASSAGE_CHARS].rsplit(" ", 1)[0] + " …"
    return {
        "source": "compass",
        "org_id": hit["org_id"],
        "title": hit["title"],
        "type": hit["type"],
        "path": hit["path"],
        "heading_path": chosen["path"],
        "anchor": anchor,
        "matched": {"heading_path": hit["heading_path"], "anchor": hit["anchor"], "rank": hit["rank"]},
        "moved_from_weak_section": moved,
        "text": text,
    }


def clauses(question):
    """A compound question's parts, each searched on its own: "How do I X, and what is Y?"."""
    return [c for c in re.split(r",?\s+and\s+(?=(?:what|which|how|where|why|who|when|does|do|is|are)\b)",
                                question, flags=re.I) if c.strip()]


def retrieve(compass, question, limit=PASSAGES):
    started = time.perf_counter()
    tried, ranked = [], []
    for clause in clauses(question):
        queries, hits = search_relaxed(compass, clause)
        tried += queries
        ranked.append(hits)
    hits = [h for group in itertools.zip_longest(*ranked) for h in group if h]
    passages, seen = [], set()
    for h in hits:
        p = passage_for(compass, h)
        if p is None or (p["org_id"], p["anchor"]) in seen:
            continue
        seen.add((p["org_id"], p["anchor"]))
        passages.append(p)
        if len(passages) == limit:
            break
    return {"queries": tried, "passages": passages, "ms": round((time.perf_counter() - started) * 1000)}


def ore_words(text):
    return [w for w in dict.fromkeys(re.findall(r"[a-z0-9]+", text.lower())) if w not in ORE_STOP]


def search_help(query):
    """help.ts's searchHelp over the recorded index."""
    terms = ore_words(query)
    hits = []
    for e in ORE["index"]:
        topics = set(ore_words(e["topics"]))
        if not any(t in topics for t in terms):
            continue
        indexed = set(ore_words(f"{e['topics']} {e['keywords']}"))
        title_terms = set(ore_words(e["title"]))
        coverage = sum(t in indexed for t in terms)
        hits.append({"title": e["title"], "excerpt": e["excerpt"], "url": e["url"], "coverage": coverage,
                     "score": coverage + sum(t in title_terms for t in terms)})
    hits = [h for h in hits if h["coverage"] >= math.ceil(len(terms) * 0.6)]
    hits.sort(key=lambda h: -h["score"])
    matches = [{k: h[k] for k in ("title", "excerpt", "url")} for h in hits if h["score"] == hits[0]["score"]][:3]
    return {"tool": "search_help", "status": "ok" if matches else "not_found", "matches": matches}


def format_help(result):
    if not result["matches"]:
        return "I found no matching instructions in the OreStudio help for this release."
    return "\n\n".join(f"**{m['title']}**\n\n{m['excerpt']}\n\n[Source]({m['url']})" for m in result["matches"])


def help_routed(message):
    """Whether help.ts's helpQuery sends the message down ores.agent's help path."""
    return bool(re.match(
        r"^(?:please\s+)?(?:how\s+(?:(?:do|can|could|should|would)\s+(?:i|we)\b|to\b)|(?:show|tell|teach)\s+me\s+how\b"
        r"|where\s+(?:do|can|should)\s+(?:i|we)\b|(?:find|search)\s+(?:(?:the|for)\s+)?(?:orestudio\s+)?"
        r"(?:help|docs|documentation)\b|(?:help|docs|documentation|how-to)\b)", message, re.I))


class Llama:
    def __init__(self, model):
        self.model = model
        self.port = free_port()
        self.url = f"http://127.0.0.1:{self.port}"
        self.args = [str(LLAMA_SERVER), "--model", str(MODELS_DIR / MODELS[model]["file"]), "--alias", model,
                     "--host", "127.0.0.1", "--port", str(self.port), "--ctx-size", str(CONTEXT),
                     "--parallel", "1", "--threads", str(THREADS), "--threads-batch", str(THREADS),
                     "--n-gpu-layers", "0", "--jinja", "--no-ui"]

    def __enter__(self):
        self.log = open(HERE / f"agent_panel/{self.model}.server.log", "w")
        self.proc = subprocess.Popen(self.args, stdout=self.log, stderr=subprocess.STDOUT)
        started = time.perf_counter()
        while True:
            try:
                with urllib.request.urlopen(f"{self.url}/health", timeout=2) as r:
                    if json.load(r).get("status") == "ok":
                        break
            except OSError:
                pass
            if self.proc.poll() is not None:
                raise RuntimeError(f"llama-server exited with {self.proc.returncode}")
            time.sleep(0.5)
        self.load_ms = round((time.perf_counter() - started) * 1000)
        return self

    def __exit__(self, *_):
        self.proc.terminate()
        try:
            self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self.log.close()

    def chat(self, messages, tools=None):
        body = {"model": self.model, "messages": messages, **SAMPLING, **THINKING, **NO_CACHE}
        if tools:
            body["tools"] = tools
        request = urllib.request.Request(f"{self.url}/v1/chat/completions", data=json.dumps(body).encode(),
                                         headers={"content-type": "application/json"})
        started = time.perf_counter()
        with urllib.request.urlopen(request, timeout=900) as r:
            answer = json.load(r)
        return answer, round((time.perf_counter() - started) * 1000)

    def stream(self, messages):
        body = {"model": self.model, "messages": messages, "stream": True,
                "stream_options": {"include_usage": True}, **SAMPLING, **THINKING, **NO_CACHE}
        request = urllib.request.Request(f"{self.url}/v1/chat/completions", data=json.dumps(body).encode(),
                                         headers={"content-type": "application/json"})
        started = time.perf_counter()
        tokens, reasoning, timings, finish = [], [], None, None
        with urllib.request.urlopen(request, timeout=900) as r:
            for raw in r:
                line = raw.decode().strip()
                if not line.startswith("data: ") or line == "data: [DONE]":
                    continue
                chunk = json.loads(line[6:])
                timings = chunk.get("timings", timings)
                for choice in chunk.get("choices", []):
                    finish = choice.get("finish_reason") or finish
                    delta = choice.get("delta") or {}
                    if delta.get("reasoning_content"):
                        reasoning.append(delta["reasoning_content"])
                    text = delta.get("content")
                    if text:
                        tokens.append([round((time.perf_counter() - started) * 1000), text])
        total = round((time.perf_counter() - started) * 1000)
        return {
            "text": "".join(t for _, t in tokens),
            "tokens": tokens,
            "reasoning": "".join(reasoning),
            "ttft_ms": tokens[0][0] if tokens else None,
            "total_ms": total,
            "finish_reason": finish,
            "prompt_tokens": timings and timings.get("prompt_n"),
            "prompt_per_second": timings and round(timings.get("prompt_per_second", 0), 1),
            "generated_tokens": timings and timings.get("predicted_n"),
            "tokens_per_second": timings and round(timings.get("predicted_per_second", 0), 2),
        }


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def prompt(question, passages):
    blocks = []
    for n, p in enumerate(passages, 1):
        where = " › ".join([p["title"], *p["heading_path"]]) if p["source"] == "compass" else f"ORE Studio help › {p['title']}"
        blocks.append(f"[{n}] {where}\n{p['text']}")
    return [{"role": "system", "content": SYSTEM},
            {"role": "user", "content": "Passages:\n\n" + "\n\n".join(blocks) + f"\n\nQuestion: {question}"}]


def cite(text, passages):
    named = [int(n) for group in re.findall(r"\[(\d+(?:\s*,\s*\d+)*)\]", text) for n in re.split(r"\s*,\s*", group)]
    used = list(dict.fromkeys(named))
    return [n for n in used if 1 <= n <= len(passages)], [n for n in used if not 1 <= n <= len(passages)]


def score(expect, cited_paths):
    return {"expected": expect, "hit": [p for p in expect if p in cited_paths],
            "any": any(p in cited_paths for p in expect)}


def answer(llama, question, retrieved):
    passages = retrieved["passages"]
    stream = llama.stream(prompt(question, passages))
    valid, dropped = cite(stream["text"], passages)
    return {**stream, "citations": valid, "dropped_citations": dropped,
            "first_token_after_question_ms": retrieved["ms"] + (stream["ttft_ms"] or 0)}


def ore_help(llama, question):
    """ores.agent's help path: search_help with the message, and once, a shorter query the model proposes."""
    calls = [{"query": question, "result": search_help(question)}]
    rephrase_ms = None
    if not calls[0]["result"]["matches"]:
        tool = {"type": "function", "function": {"name": "search_help", "description": ORE["tools"][0]["description"],
                                                 "parameters": ORE["tools"][0]["inputSchema"]}}
        reply, rephrase_ms = llama.chat([{"role": "system", "content": ORE_REPHRASE},
                                         {"role": "user", "content": question}], [tool])
        for call in (reply["choices"][0]["message"].get("tool_calls") or [])[:1]:
            if call["function"]["name"] == "search_help":
                try:
                    q = json.loads(call["function"]["arguments"]).get("query", "").strip()
                except json.JSONDecodeError:
                    q = ""
                if q and q != question:
                    calls.append({"query": q, "result": search_help(q)})
    return {"routed_to_help": help_routed(question), "calls": calls, "rephrase_ms": rephrase_ms,
            "result": calls[-1]["result"] if calls[-1]["result"]["matches"] else calls[0]["result"]}


def ore_passages(result):
    return [{"source": "ore", "title": m["title"], "url": m["url"], "text": m["excerpt"]} for m in result["matches"]]


def main():
    global ORE, ORE_STOP
    parser = argparse.ArgumentParser()
    parser.add_argument("model", choices=MODELS)
    parser.add_argument("--compass", default="http://127.0.0.1:8433")
    parser.add_argument("--environment", default="compass")
    parser.add_argument("--thinking", action="store_true", help="leave the model's thinking on; writes <model>.thinking.json")
    args = parser.parse_args()
    if args.thinking:
        THINKING.clear()
    name = f"{args.model}.thinking" if args.thinking else args.model

    ORE = json.loads((HERE / "agent_panel/ore_mcp_recording.json").read_text())
    ORE_STOP = set(ORE["stop_words"])
    questions = json.loads((HERE / "agent_panel/questions.json").read_text())
    spec = MODELS[args.model]
    with open(MODELS_DIR / spec["file"], "rb") as f:
        digest = hashlib.file_digest(f, "sha256").hexdigest()
    if digest != spec["sha256"]:
        raise SystemExit(f"{spec['file']}: sha256 {digest}, expected {spec['sha256']}")
    OUT.mkdir(parents=True, exist_ok=True)

    compass = Compass(args.compass, args.environment)
    synced = compass.get(f"/v1/{args.environment}/search", q="compass", limit=1)["synced_at"]
    record = {
        "model": {"key": args.model, **spec},
        "server": {
            "build": "llama.cpp b12172, CPU only (no CUDA: the GPU's driver is not loaded)",
            "commit": subprocess.run(["git", "-C", str(LLAMA), "rev-parse", "HEAD"], capture_output=True,
                                     text=True).stdout.strip(),
            "command": " ".join(Llama(args.model).args).replace(str(pathlib.Path.home()), "~"),
            "sampling": {**SAMPLING, **THINKING, **NO_CACHE},
        },
        "machine": {"cpu": cpu(), "threads": THREADS, "gpu": "none used"},
        "compass": {"url": args.compass, "environment": args.environment, "synced_at": synced},
        "recorded_at": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "questions": [],
        "mixed": [],
    }
    with Llama(args.model) as llama:
        record["server"]["load_ms"] = llama.load_ms
        llama.stream([{"role": "user", "content": "Say ready."}])
        for q in questions["questions"]:
            retrieved = retrieve(compass, q["question"])
            a = answer(llama, q["question"], retrieved)
            cited = [retrieved["passages"][n - 1]["path"] for n in a["citations"]]
            record["questions"].append({**q, "retrieval": retrieved, "answer": a, "score": score(q["expect"], cited),
                                        "retrieved_expected": score(q["expect"], [p["path"] for p in retrieved["passages"]])})
            print(f"{q['id']}\tttft {a['ttft_ms']} ms\t{a['tokens_per_second']} tok/s\tcites {cited}", flush=True)
        for q in questions["mixed"]:
            started = time.perf_counter()
            compass_side = retrieve(compass, q["question"])
            two_compass = answer(llama, q["question"], compass_side)
            ore_side = ore_help(llama, q["question"])
            two_ms = round((time.perf_counter() - started) * 1000)

            started = time.perf_counter()
            with CompassMcp(args.compass, args.environment) as mcp:
                via_mcp = retrieve(mcp, q["question"])
                mcp_requests = list(mcp.requests)
            ore_for_one = ore_help(llama, q["question"])
            passages = via_mcp["passages"] + ore_passages(ore_for_one["result"])
            before_model = round((time.perf_counter() - started) * 1000)
            one = answer(llama, q["question"], {**via_mcp, "passages": passages, "ms": before_model})
            one_ms = round((time.perf_counter() - started) * 1000)
            one_cited = [passages[n - 1].get("path") or passages[n - 1]["url"] for n in one["citations"]]
            record["mixed"].append({
                **q,
                "two_agents": {
                    "compass": {"retrieval": compass_side, "answer": two_compass,
                                "score": score(q["expect"], [compass_side["passages"][n - 1]["path"]
                                                             for n in two_compass["citations"]])},
                    "ore": {**ore_side, "answer": format_help(ore_side["result"]),
                            "score": score(q["expect_ore"], [m["url"] for m in ore_side["result"]["matches"]])},
                    "ms": two_ms,
                },
                "one_agent": {
                    "retrieval": {"compass_mcp": via_mcp, "mcp_requests": mcp_requests, "ore": ore_for_one},
                    "passages": passages,
                    "answer": one,
                    "score": score(q["expect"] + q["expect_ore"], one_cited),
                    "ms": one_ms,
                },
            })
            print(f"{q['id']}\ttwo agents {two_ms} ms\tone agent {one_ms} ms\tone cites {one_cited}", flush=True)
    record["compass"]["requests"] = len(compass.requests)
    (OUT / f"{name}.json").write_text(json.dumps(record, indent=1, ensure_ascii=False) + "\n")


def cpu():
    for line in pathlib.Path("/proc/cpuinfo").read_text().splitlines():
        if line.startswith("model name"):
            return line.split(":", 1)[1].strip() + f", {os.cpu_count()} cores"
    return "unknown"


if __name__ == "__main__":
    main()
