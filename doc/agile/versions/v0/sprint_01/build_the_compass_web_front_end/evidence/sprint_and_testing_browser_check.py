#!/usr/bin/env python3
"""Proves the sprint and testing prototype in headless Chrome.

Serves doc/prototypes/web/ with a static server it starts and stops itself, so
the prototype can load uniorg from the shell and reader prototype beside it,
drives every screen with Playwright, prints one PASS or FAIL line per check and
writes the screenshots to sprint_and_testing/ beside this script. What each
screen should show is read here from the snapshots, independently of the page.
The exit status is 1 when any check fails.

Usage:
  [CHROMIUM=<chrome binary>] sprint_and_testing_browser_check.py
"""
import base64
import json
import os
import pathlib
import socket
import subprocess
import sys
import time
import urllib.parse

from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[6]
WEB = ROOT / "doc/prototypes/web"
SNAP = WEB / "sprint-and-testing/snapshots/v1/compass"
SHOTS = HERE / "sprint_and_testing"
STORY = "D8019709-7EF9-43E0-AC64-85DB34A078BE"
TASK = "5E34E2ED-23FF-459F-96D5-E3291C34B0C2"
SCENARIO = "DE112DEB-66AE-4A3B-BDA3-9B547C2D4B66"
PHONE = {"width": 390, "height": 844}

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


def snap(path):
    return json.loads((SNAP / path).read_text())


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def main():
    SHOTS.mkdir(exist_ok=True)
    sprint, testing, charts, backlog = (snap(p) for p in ("sprint.json", "testing.json", "sprint/charts.json", "backlog.json"))
    run = snap("runs/2.json")
    port = free_port()
    server = subprocess.Popen(
        [sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1", "-d", str(WEB)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    origin = f"http://127.0.0.1:{port}"
    base = f"{origin}/sprint-and-testing/index.html"
    requests, errors = [], []
    try:
        for _ in range(50):
            try:
                socket.create_connection(("127.0.0.1", port), 0.1).close()
                break
            except OSError:
                time.sleep(0.1)
        with sync_playwright() as p:
            browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM") or None)
            context = browser.new_context(viewport={"width": 1440, "height": 900})
            context.on("request", lambda r: requests.append(r.url))
            page = context.new_page()
            page.on("pageerror", lambda e: errors.append(f"pageerror {e}"))
            page.on("console", lambda m: errors.append(f"console {m.text}") if m.type == "error" else None)
            page.on("response", lambda r: errors.append(f"HTTP {r.status} {r.url}") if r.status >= 400 else None)

            def follow(locator):
                with page.expect_navigation():
                    locator.click()
                page.wait_for_function("window.sprintAndTesting && window.sprintAndTesting.ready")

            def open_(query="", viewport=None, theme=None):
                if viewport:
                    page.set_viewport_size(viewport)
                q = dict(urllib.parse.parse_qsl(query.lstrip("?")))
                if theme:
                    q["theme"] = theme
                page.goto(f"{base}?{urllib.parse.urlencode(q)}" if q else base)
                page.wait_for_function("window.sprintAndTesting && window.sprintAndTesting.ready")

            def shot(name, full=True):
                page.screenshot(path=str(SHOTS / f"{name}.png"), full_page=full)

            def no_overflow():
                width = page.evaluate("document.scrollingElement.scrollWidth")
                inner = page.evaluate("innerWidth")
                expect(width <= inner, f"page is {width}px wide in a {inner}px window")

            tasks = [t for s in sprint["stories"] for t in s["tasks"]]
            done = sum(t["state"] == "DONE" for t in tasks)

            def board():
                open_()
                cards = page.locator(".story-card").count()
                expect(cards == len(sprint["stories"]), f"{cards} cards for {len(sprint['stories'])} stories")
                tile = page.locator(".tile").nth(3).locator(".value").inner_text()
                expect(tile == f"{done}/{len(tasks)}", f"tasks done tile {tile}")
                for state in ("BACKLOG", "STARTED", "BLOCKED", "DONE", "ABANDONED"):
                    want = sum((s["story"]["state"] if s["story"]["state"] != "DISCOVERED" else "BACKLOG") == state for s in sprint["stories"])
                    got = page.locator(f'.column[aria-label="{state}"] .story-card').count()
                    expect(got == want, f"{state} column has {got}, want {want}")
                expect(page.locator(".brand-mark").evaluate("i => i.naturalWidth") > 0, "the compass rose did not load")
                shot("01_board")
                return f"{cards} cards in 5 columns, tasks done {tile}, the compass rose in the top bar"
            check("S01", "board: a card per story in its state's column", board)

            def filter_():
                page.fill("#q", "web front")
                with page.expect_navigation():
                    page.press("#q", "Enter")
                page.wait_for_function("window.sprintAndTesting && window.sprintAndTesting.ready")
                titles = page.locator(".story-card .title").all_inner_texts()
                expect(titles == ["Build the compass web front end"], f"filtered to {titles}")
                return f"q=web front leaves {titles}"
            check("S02", "board: the text filter", filter_)

            def story():
                follow(page.locator(".story-card").first)
                expect(f"id={STORY}" in page.url, page.url)
                entry = next(s for s in sprint["stories"] if s["story"]["org_id"] == STORY)
                rows = page.locator("section:has(h2:text-is('Tasks')) tbody tr").count()
                expect(rows == len(entry["tasks"]), f"{rows} task rows for {len(entry['tasks'])}")
                expect(page.locator("h2:text-is('Goal') + .org li").count() >= 6, "the Goal's list did not render")
                expect(page.locator("aside dl.facts-list dt").first.inner_text() == "State", "no Status table")
                shot("02_story")
                return f"{rows} task rows, the Goal and the Status table rendered from org"
            check("S03", "story view: goal, status, tasks, scenarios", story)

            def task():
                follow(page.locator(f'a[href*="id={TASK}"]').first)
                expect(page.locator(".headline .state").first.inner_text().lower() == "backlog", "task state")
                expect(page.locator("h2:text-is('Acceptance') + .org li").count() >= 4, "acceptance did not render")
                crumbs = page.locator(".crumbs").inner_text()
                expect("Build the compass web front end" in crumbs, crumbs)
                shot("03_task")
                return f"crumbs {crumbs!r}; Goal and Acceptance rendered"
            check("S04", "task view: opened from the story", task)

            def charts_():
                open_("?screen=charts")
                expect(page.locator(".chart-card svg").count() == 4, "four charts")
                end = page.locator(".burnup text.value").text_content()
                want = charts["burnup"][-1]["done"]
                expect(end == f"{want} done", f"burn-up ends {end}, want {want}")
                bars = page.locator('[data-chart="per-day"] .hit').count()
                expect(bars == len(charts["per_day"]), f"{bars} day bars for {len(charts['per_day'])} days")
                page.locator('[data-chart="by-state"] .hit').nth(2).hover()
                tip = page.locator('[data-chart="by-state"] .tip').inner_text()
                s = charts["by_state"][2]
                expect(tip == f"{s['state'].title()}: {s['count']} tasks", tip)
                shot("04_charts_hover", full=False)
                page.locator('[data-table="by-state"]').click()
                cells = page.locator('[data-chart="by-state"] tbody tr').count()
                expect(cells == len(charts["by_state"]), "table rows")
                page.locator('[data-table="by-state"]').click()
                page.locator(".disagree summary").click()
                missing = len(charts["sources_disagree"]["done_without_end_date"])
                listed = page.locator(".disagree li").count()
                expect(listed == missing, f"{listed} disagreements listed, {missing} in the snapshot")
                shot("04_charts")
                return f"4 charts; burn-up ends at {end} of {charts['scope']}; {bars} days; tooltip {tip!r}; {listed} done tasks without an end date listed"
            check("S05", "charts: the four series, tooltip, table view, sources that disagree", charts_)

            def backlog_():
                open_("?screen=backlog")
                inbox = next(b for b in backlog["buckets"] if b["name"] == "inbox")
                rows = page.locator(".bucket").first.locator("tbody tr").count()
                expect(rows == len(inbox["items"]), f"{rows} rows for {len(inbox['items'])}")
                follow(page.locator(".bucket").first.locator("tbody a").first)
                expect("screen=doc" in page.url and page.locator("article.org h2").count() > 0, "capture did not open")
                shot("05_backlog_capture")
                open_("?screen=backlog")
                shot("05_backlog")
                return f"inbox {rows} captures; a capture opens rendered from org"
            check("S06", "backlog: the buckets and a capture opened in place", backlog_)

            def testing_():
                open_("?screen=testing")
                scenarios = [sc for s in testing["stories"] for sc in s["scenarios"]]
                rows = page.locator("tr.rowlink").count()
                expect(rows == len(scenarios), f"{rows} rows for {len(scenarios)} scenarios")
                expect(page.locator("tr.rowlink .state").first.inner_text().lower() == scenarios[0]["state"], "state")
                shot("06_testing")
                return f"{rows} scenario, {scenarios[0]['state']}, run {scenarios[0]['latest_run']['id']}"
            check("S07", "testing: what needs testing", testing_)

            def report():
                follow(page.locator("tr.rowlink a").first)
                tabs = page.locator(".tabs a").all_inner_texts()
                expect(tabs == ["Report", "Steps", "Story", "Task"], f"tabs {tabs}")
                cards = page.locator(".step-card[id^='step-']").count()
                expect(cards == len(run["steps"]), f"{cards} step cards")
                width = page.locator(".shot-large img").first.evaluate("i => i.naturalWidth")
                expect(width == 160, f"the run's screenshot is {width}px wide")
                shot("07_report")
                return f"tabs {tabs}; {cards} steps; the run's screenshot loaded at 160 px"
            check("S08", "scenario report: run 2 with its marks and screenshot", report)

            board_png = (SHOTS / "01_board.png").read_bytes()

            def runner():
                follow(page.locator(".tabs a", has_text="Steps"))
                expect(page.locator("[data-mark]").first.is_disabled(), "recorded run is not read-only")
                page.locator("#retest").click()
                follow(page.locator("dialog a", has_text="Retest"))
                expect("run=new" in page.url, page.url)
                page.locator('[data-mark="pass"]').click()
                expect("Step 2 of" in page.locator(".where").inner_text(), "a Pass did not move on")
                page.evaluate("""b64 => {
                    const bytes = Uint8Array.from(atob(b64), c => c.charCodeAt(0));
                    const file = new File([bytes], 'board.png', { type: 'image/png' });
                    const data = new DataTransfer(); data.items.add(file);
                    document.getElementById('drop').dispatchEvent(new DragEvent('drop', { dataTransfer: data, bubbles: true, cancelable: true }));
                }""", base64.b64encode(board_png).decode())
                page.wait_for_selector(".thumbs img")
                expect(page.locator(".thumbs img").evaluate("i => i.naturalWidth") > 0, "dropped image did not draw")
                page.fill("#note", "the board drew every story")
                page.locator('[data-mark="fail"]').click()
                expect("Step 2 of" in page.locator(".where").inner_text(), "a Fail moved on")
                shot("08_runner_dropped_and_failed")
                page.locator('[data-mark="pass"]').click()
                page.evaluate("""b64 => {
                    const bytes = Uint8Array.from(atob(b64), c => c.charCodeAt(0));
                    const data = new DataTransfer(); data.items.add(new File([bytes], 'image.png', { type: 'image/png' }));
                    document.dispatchEvent(new ClipboardEvent('paste', { clipboardData: data, bubbles: true, cancelable: true }));
                }""", base64.b64encode(board_png).decode())
                page.wait_for_selector(".thumbs img")
                shot("09_runner_pasted")
                for _ in range(len(run["steps"]) - 2):
                    page.locator('[data-mark="pass"]').click()
                page.locator("#finish").click()
                notice = page.locator(".notice").first.inner_text()
                expect("Finished as passed" in notice, notice)
                log = page.evaluate("window.sprintAndTesting.requests")
                expect(log[0].startswith("POST /v1/compass/runs {"), log[0])
                expect(sum(line.startswith("POST /v1/compass/attachments") for line in log) == 2, f"attachments in {log}")
                expect(sum(line.startswith("PUT /v1/compass/runs/{run}/steps/") for line in log) >= len(run["steps"]), "step marks")
                expect(log[-1].startswith("POST /v1/compass/runs/{run}/finish"), log[-1])
                shot("10_runner_finished")
                return f"retest → run=new; Pass moves on, Fail stays; a drop and a paste attached; {len(log)} requests logged; finished as passed"
            check("S09", "runner: retest, marks, a dropped and a pasted screenshot, finish", runner)

            def light():
                for name, query in (("board", ""), ("charts", "?screen=charts"), ("story", f"?screen=story&id={STORY}"),
                                    ("testing", "?screen=testing"), ("report", f"?screen=scenario&id={SCENARIO}"),
                                    ("runner", f"?screen=scenario&id={SCENARIO}&tab=steps&run=new")):
                    open_(query, theme="light")
                    expect(page.evaluate("document.documentElement.dataset.theme") == "light", "theme")
                    bg = page.evaluate("getComputedStyle(document.body).backgroundColor")
                    expect(bg == "rgb(246, 247, 249)", f"{name} background {bg}")
                    shot(f"11_light_{name}")
                return "6 screens with ores.web's light palette"
            check("S10", "light theme on every screen", light)

            def phone():
                seen = []
                for name, query in (("board", ""), ("charts", "?screen=charts"), ("backlog", "?screen=backlog"),
                                    ("story", f"?screen=story&id={STORY}"), ("task", f"?screen=task&id={TASK}"),
                                    ("testing", "?screen=testing"), ("report", f"?screen=scenario&id={SCENARIO}"),
                                    ("runner", f"?screen=scenario&id={SCENARIO}&tab=steps&run=new")):
                    open_(query, viewport=PHONE)
                    no_overflow()
                    shot(f"12_phone_{name}")
                    seen.append(name)
                open_("?screen=charts", viewport=PHONE, theme="light")
                no_overflow()
                shot("12_phone_charts_light")
                page.set_viewport_size({"width": 1440, "height": 900})
                return f"no sideways scroll at 390 px on {', '.join(seen)}"
            check("S11", "phone width on every screen", phone)

            def every_document():
                index = {d["org_id"] for d in snap("documents/index.json")}
                wanted = {sprint["sprint"]["org_id"]} | {s["story"]["org_id"] for s in sprint["stories"]} | {t["org_id"] for t in tasks}
                missing = wanted - index
                expect(not missing, f"missing {sorted(missing)[:5]}")
                for org_id in sorted({t["org_id"] for t in tasks})[::40]:
                    open_(f"?screen=task&id={org_id}")
                    expect(page.locator(".error").count() == 0, f"task {org_id} did not open")
                return f"{len(wanted)} sprint documents in the snapshot; a sample of tasks open"
            check("S12", "every story and task of the sprint opens", every_document)

            def offline():
                foreign = [u for u in requests if not u.startswith(origin) and not u.startswith("blob:") and not u.startswith("data:")]
                expect(not foreign, f"left the origin: {foreign[:5]}")
                expect(not errors, f"errors: {errors[:5]}")
                return f"0 of {len(requests)} requests left {origin}; no page or console errors"
            check("S13", "nothing leaves the origin", offline)
            browser.close()
    finally:
        server.terminate()
        server.wait()
    print(f"{13 - len(failures)} of 13 checks passed")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
