#!/usr/bin/env python3
"""Proves the agent panel prototype in headless Chromium.

Serves doc/prototypes/web/ with a static server it starts and stops itself, so
citations can open documents in the shell-and-reader prototype beside it,
drives the pages with Playwright, prints one PASS or FAIL line per check and
writes the screenshots to agent_panel/ beside this script. What each answer
should say and cite is read here from the recordings, independently of the
page. The exit status is 1 when any check fails.

Usage:
  [CHROMIUM=<chrome binary>] agent_panel_browser_check.py
"""
import json
import os
import pathlib
import re
import socket
import subprocess
import sys
import time
import urllib.parse

from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[6]
WEB = ROOT / "doc/prototypes/web"
PANEL = WEB / "agent-panel"
SHOTS = HERE / "agent_panel"
MODELS = ["lfm3-1.7b", "qwen2.5-7b"]

failures = []


def check(code, what, run):
    try:
        print(f"PASS\t{code}\t{what}\t{run()}")
    except Exception as error:
        failures.append(code)
        print(f"FAIL\t{code}\t{what}\t{error}")


def expect(condition, message):
    if not condition:
        raise AssertionError(message)


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def recording(model):
    return json.loads((PANEL / f"recordings/{model}.json").read_text())


def snapshot_ids():
    index = json.loads((WEB / "shell-and-reader/snapshots/documents/index.json").read_text())
    return {d["org_id"] for d in index}


def open_panel(page, origin, query):
    page.goto(f"{origin}/agent-panel/index.html{query}")


def finish(page, timeout=600000):
    page.wait_for_function("window.agentPanel && window.agentPanel.done", timeout=timeout)


def shot(page, name, full=True):
    page.screenshot(path=str(SHOTS / f"{name}.png"), full_page=full)


def main():
    SHOTS.mkdir(exist_ok=True)
    port = free_port()
    server = subprocess.Popen(
        [sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1", "-d", str(WEB)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    origin = f"http://127.0.0.1:{port}"
    try:
        for _ in range(50):
            try:
                socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
                break
            except OSError:
                time.sleep(0.1)
        with sync_playwright() as p:
            browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"))
            context = browser.new_context(viewport={"width": 1440, "height": 900})
            page = context.new_page()
            requests, errors = [], []
            context.on("request", lambda r: requests.append(r.url))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
            page.on("response", lambda r: errors.append(f"{r.status} {r.url}") if r.status >= 400 else None)
            run_checks(page, origin, requests, errors)
            browser.close()
    finally:
        server.terminate()
        server.wait()
    print(f"{'FAIL' if failures else 'PASS'}: {len(failures)} failed")
    sys.exit(1 if failures else 0)


def run_checks(page, origin, requests, errors):
    lfm = recording("lfm3-1.7b")
    held = snapshot_ids()

    def home():
        open_panel(page, origin, "")
        finish(page, 30000)
        chips = page.locator(".suggest a").all_inner_texts()
        expect(chips == [q["question"] for q in lfm["questions"]], chips)
        expect(page.locator(".top .brand-mark").get_attribute("src") == "compass_rose.svg", "the top bar carries the compass rose")
        expect(page.locator("#rail a[aria-current=page]").inner_text().strip() == "Agent", "the rail marks Agent")
        shot(page, "01_home")
        return f"{len(chips)} recorded questions offered, the compass rose in the top bar and on the home"
    check("A1", "the Agent screen opens on its recorded questions with the compass logo", home)

    def streams():
        q = max(lfm["questions"], key=lambda x: len(x["answer"]["tokens"]))
        a = q["answer"]
        page.goto("about:blank")
        started = time.perf_counter()
        open_panel(page, origin, f"?q={q['id']}")
        page.wait_for_function("window.agentPanel && window.agentPanel.paints.length > 5", timeout=120000)
        shot(page, "02_streaming")
        mid = page.locator("#answer").inner_text()
        finish(page)
        elapsed = (time.perf_counter() - started) * 1000
        paints = page.evaluate("window.agentPanel.paints")
        lengths = [x["length"] for x in paints if x["target"] == "answer"]
        expect(len(lengths) == len(a["tokens"]), f"{len(lengths)} paints for {len(a['tokens'])} tokens")
        expect(lengths == sorted(lengths) and lengths[-1] == len(a["text"]), "the answer grows to the recorded text")
        span = paints[-1]["at"] - paints[0]["at"]
        recorded = a["tokens"][-1][0] - a["tokens"][0][0]
        expect(abs(span - recorded) < 0.1 * recorded + 500, f"streamed over {span:.0f} ms, recorded {recorded} ms")
        expect(0 < len(mid) < len(re.sub(r"\s+", "", a["text"])) + 50, "a screenshot caught the answer part written")
        shot(page, "03_answered")
        return (f"{q['id']}: {len(lengths)} paints, one per recorded token, over {span / 1000:.1f} s "
                f"(recorded {recorded / 1000:.1f} s); the page took {elapsed / 1000:.1f} s with the first token due at "
                f"{a['first_token_after_question_ms'] / 1000:.1f} s")
    check("A2", "an answer streams token by token at the recorded pace, with no server", streams)

    def citations(model):
        rec = recording(model)
        opened, outside, checked_chips = [], [], 0
        for q in rec["questions"]:
            passages = q["retrieval"]["passages"]
            open_panel(page, origin, f"?model={model}&q={q['id']}&speed=instant")
            finish(page, 30000)
            chips = page.locator("#answer a.cite").evaluate_all("els => els.map(e => e.getAttribute('href'))")
            cited = [passages[n - 1] for n in q["answer"]["citations"] if passages[n - 1]["org_id"] in held]
            expected = {readerish(p) for p in cited}
            expect(set(chips) == expected, f"{q['id']}: chips {chips}, expected {expected}")
            checked_chips += len(chips)
            dropped = page.locator("#answer s.cite.dropped").count()
            expect(dropped == len([n for n in re.findall(r"\[(\d+)", q["answer"]["text"]) if not 1 <= int(n) <= len(passages)]),
                   f"{q['id']}: {dropped} dropped chips")
            outside += [p["path"] for n in q["answer"]["citations"] for p in [passages[n - 1]] if p["org_id"] not in held]
            for p in {(p["org_id"], p["anchor"]): p for p in cited}.values():
                link = page.locator(f"#after .source a.title[href='{readerish(p)}']").first
                link.click()
                page.wait_for_selector("#article h1, #article h2, #article p", timeout=30000)
                page.wait_for_timeout(150)
                expect(f"id={p['org_id']}" in page.url, page.url)
                if p["anchor"]:
                    landed = page.evaluate("[...document.querySelectorAll('.landed')].map(e => [e.id, e.getBoundingClientRect().top])")
                    expect(len(landed) == 1 and landed[0][0] == p["anchor"], f"{q['id']}: landed on {landed}, wanted {p['anchor']}")
                    expect(-5 < landed[0][1] < 200, f"{q['id']}: the heading sits at {landed[0][1]} px")
                else:
                    expect(page.evaluate("window.scrollY") == 0, "a top-of-page citation opens at the top")
                opened.append(f"{q['id']}→{p['path'].rsplit('/', 1)[-1]}#{p['anchor'] or 'top'}")
                if model == "lfm3-1.7b" and len(opened) == 1:
                    shot(page, "04_citation_opened", full=False)
                page.go_back()
                finish(page, 30000)
        return (f"{checked_chips} citation chips, each linking the reader at its heading; {len(opened)} distinct sections "
                f"opened and landed: {', '.join(opened)}; cited but not in the reader's snapshot, so shown without a link: "
                f"{sorted(set(outside)) or 'none'}")

    for code, model in (("A3", "lfm3-1.7b"), ("A4", "qwen2.5-7b")):
        check(code, f"every citation of {model}'s ten answers opens the reader at the cited heading",
              lambda model=model: citations(model))

    def decision9(model):
        rec = recording(model)
        out = []
        for q in rec["mixed"]:
            open_panel(page, origin, f"?view=decision9&model={model}&q={q['id']}&speed=instant")
            finish(page, 30000)
            a = page.locator("#answer-a").inner_text()
            o = page.locator("#answer-o").inner_text()
            b = page.locator("#answer-b").inner_text()
            expect(a and o and b, f"{q['id']}: an answer is missing")
            ore_links = page.locator("#answer-b a.cite.ore").count()
            expect(page.locator("#times tbody tr").count() == 2, "the times table has both ways")
            out.append(f"{q['id']} one-agent ORE chips {ore_links}")
            if q["id"] == "m01":
                shot(page, f"05_decision9_{model}")
        return "; ".join(out)
    for code, model in (("A5", "lfm3-1.7b"), ("A6", "qwen2.5-7b")):
        check(code, f"decision 9 shows {model}'s two agents beside one agent for every mixed question",
              lambda model=model: decision9(model))

    def other_shots():
        open_panel(page, origin, "?model=qwen2.5-7b&q=q05&speed=instant")
        finish(page, 30000)
        shot(page, "06_qwen_answer")
        open_panel(page, origin, "?q=q05&speed=instant&theme=light")
        finish(page, 30000)
        expect(page.evaluate("document.documentElement.dataset.theme") == "light", "light theme")
        shot(page, "07_light")
        page.set_viewport_size({"width": 390, "height": 844})
        open_panel(page, origin, "?q=q05&speed=instant")
        finish(page, 30000)
        overflow = page.evaluate("document.documentElement.scrollWidth - document.documentElement.clientWidth")
        expect(overflow <= 0, f"{overflow} px of horizontal scroll at phone width")
        shot(page, "08_phone")
        page.set_viewport_size({"width": 1440, "height": 900})
        return "Qwen's answer, the light palette, and phone width with no horizontal scroll"
    check("A7", "the other model, the light theme and a phone-width screen", other_shots)

    def typed():
        open_panel(page, origin, "")
        finish(page, 30000)
        page.fill("#ask-input", "What is the meaning of life?")
        page.press("#ask-input", "Enter")
        hint = page.locator("#ask-hint").inner_text()
        expect("Only the recorded questions" in hint, hint)
        page.fill("#ask-input", lfm["questions"][2]["question"])
        page.press("#ask-input", "Enter")
        page.wait_for_url(re.compile(r"q=q03"))
        finish(page)
        return "an unrecorded question says so; a recorded one typed in opens its answer"
    check("A8", "typing a question", typed)

    def origin_only():
        own = origin + "/"
        outside = [u for u in requests if not u.startswith(own)]
        expect(not outside, f"{len(outside)} requests left the origin: {outside[:5]}")
        return f"{len(requests)} requests, all to {origin}"
    check("A9", "no request leaves the page's own origin", origin_only)

    def clean():
        expect(not errors, errors[:5])
        return "no page error, console error or response of 400 or more"
    check("A10", "the pages ran clean", clean)


def readerish(p):
    query = urllib.parse.urlencode({"screen": "doc", "id": p["org_id"]})
    return f"../shell-and-reader/?{query}" + (f"#{urllib.parse.quote(p['anchor'], safe="!'()*~")}" if p["anchor"] else "")


if __name__ == "__main__":
    main()
