#!/usr/bin/env python3
"""Proves the shell-and-reader prototype in headless Chromium.

Serves doc/prototypes/web/shell-and-reader/ with a static server it starts and
stops itself, drives the pages with Playwright, prints one PASS or FAIL line
per check and writes the screenshots beside this script. The exit status is 1
when any check fails.

Usage:
  [CHROMIUM=<chrome binary>] shell_and_reader_browser_check.py
"""
import json
import os
import pathlib
import socket
import subprocess
import sys
import time

from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[6]
PROTOTYPE = ROOT / "doc/prototypes/web/shell-and-reader"
SHOTS = HERE / "shell_and_reader"

STORY = "D8019709-7EF9-43E0-AC64-85DB34A078BE"
TASK = "035104F6-EF08-4889-84DF-F74B1EBBA979"
THEMES = "A064D838-F127-4DD6-BB42-9A7902039AEE"
RELEASE_NOTES = "BF22B2B0-21F9-42DF-9683-7E58E95B72AD"
FACET = "B079DA67-8408-4BD0-A93C-D108AC780872"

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


def main():
    SHOTS.mkdir(exist_ok=True)
    port = free_port()
    server = subprocess.Popen(
        [sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1", "-d", str(PROTOTYPE)],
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
            page = browser.new_page(viewport={"width": 1440, "height": 900})
            requests, errors = [], []
            page.on("request", lambda r: requests.append(r.url))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.on("response", lambda r: errors.append(f"{r.status} {r.url}") if r.status >= 400 else None)
            run_checks(page, origin, requests, errors)
            browser.close()
    finally:
        server.terminate()
        server.wait()
    print(f"{'FAIL' if failures else 'PASS'}: {len(failures)} failed")
    sys.exit(1 if failures else 0)


def open_page(page, origin, query, hash_=""):
    page.goto(f"{origin}/index.html{query}{hash_}")
    page.wait_for_selector("body[data-ready=true]", timeout=10000)


def shot(page, name):
    page.screenshot(path=str(SHOTS / f"{name}.png"))
    return name


def run_checks(page, origin, requests, errors):
    def shell():
        open_page(page, origin, "")
        rail = page.locator("#rail a").all_inner_texts()
        labels = [r.split("\n")[0].strip() for r in rail]
        expect(labels == ["Search", "Documents", "Sprint", "Testing", "Graph", "Agent"], labels)
        expect(page.locator("#env").input_value() == "compass", "the picker is not on compass")
        options = page.locator("#env option").count()
        expect(page.locator(".search-home input[name=q]").is_visible(), "no query box")
        shot(page, "01_search_home")
        open_page(page, origin, "?screen=graph")
        expect("Prototype the link graph in WebGL" in page.locator("#pane").inner_text(), "no later pane")
        return f"rail {labels}, {options} environments in the picker"
    check("B01", "the shell renders", shell)

    def search():
        open_page(page, origin, "?results=sections&q=prototype+the+shell")
        ranks = [float(t.split()[1]) for t in page.locator(".result .mono").all_inner_texts()]
        expect(len(ranks) >= 5 and ranks == sorted(ranks, reverse=True), f"ranks out of order {ranks}")
        shot(page, "03_search_by_section")
        open_page(page, origin, "?q=serve+the+documents")
        results = page.locator(".result")
        expect(results.count() >= 3, "too few results")
        first = results.first
        expect(first.locator(".chip.type").inner_text() != "", "the first result shows no type")
        expect(first.locator("h3 a").inner_text() != "", "the first result shows no title")
        expect(first.locator(".snippet").inner_text().strip() != "", "the first result shows no snippet")
        shot(page, "02_search_results")
        href = first.locator("h3 a").get_attribute("href")
        first.locator("h3 a").click()
        page.wait_for_selector("body[data-ready=true]", timeout=10000)
        anchor = page.evaluate("decodeURIComponent(location.hash.slice(1))")
        heading = page.locator(f"[id='{anchor}']")
        expect(anchor and heading.count() == 1, f"no heading {anchor!r} from {href}")
        expect("landed" in (heading.get_attribute("class") or ""), "the heading is not marked")
        top = heading.bounding_box()["y"]
        at_end = page.evaluate("Math.ceil(scrollY + innerHeight) >= document.documentElement.scrollHeight")
        expect(0 <= top < 200 or (at_end and top < 900), f"the heading sits at y={top}, out of sight")
        shot(page, "04_search_result_opened")
        opened = f"{page.url.split('/')[-1]} at {heading.inner_text().strip('# ')!r}, y={top:.0f}"
        open_page(page, origin, "?q=technical+space")
        page.locator(".result h3 a").first.click()
        page.wait_for_selector("body[data-ready=true]", timeout=10000)
        mid = page.locator(".landed")
        mid_top = mid.bounding_box()["y"]
        expect(mid.count() == 1 and 0 <= mid_top < 200, f"technical space lands at y={mid_top}")
        shot(page, "04_search_result_opened_mid_page")
        return (f"{len(ranks)} sections in falling rank; the first result opens {opened}; "
                f"technical space opens at {mid.inner_text().strip('# ')!r}, y={mid_top:.0f}")
    check("B02", "a search ranks its results and a result opens its document at its heading", search)

    def kinds():
        seen = []
        for name, id_, view, test in [
            ("story", STORY, "team", "table"),
            ("task", TASK, "team", "table"),
            ("knowledge", THEMES, "team", "table, pre code"),
            ("images", RELEASE_NOTES, "team", "img"),
        ]:
            open_page(page, origin, f"?screen=doc&id={id_}&view={view}")
            article = page.locator("#article")
            for selector in test.split(", "):
                expect(article.locator(selector).count() > 0, f"{name}: no {selector}")
            snap = json.loads((PROTOTYPE / f"snapshots/documents/{view}/{id_}.json").read_text())
            ids = page.eval_on_selector_all("#article :is(h2,h3,h4,h5,h6)", "hs => hs.map(h => h.id)")
            expect(ids == snap["response"]["anchors"], f"{name}: anchors {ids} != {snap['response']['anchors']}")
            seen.append(f"{name} {len(ids)} anchors")
            shot(page, f"05_doc_{name}")
        loaded = page.eval_on_selector_all("#article img", "is => is.map(i => i.complete && i.naturalWidth)")
        expect(len(loaded) == 4 and all(loaded), f"images not loaded {loaded}")
        page.locator("#article img").first.scroll_into_view_if_needed()
        shot(page, "05_doc_images_charts")
        open_page(page, origin, f"?screen=doc&id={FACET}")
        missing = page.locator("#article .missing-image").inner_text()
        expect("masd_facet_taxonomy.png" in missing, missing)
        open_page(page, origin, f"?screen=doc&id={STORY}&tab=response")
        expect('"anchors"' in page.locator("#article").inner_text(), "no response view")
        shot(page, "09_doc_response")
        return "; ".join(seen) + f"; {len(loaded)} images loaded; a missing image shows its path"
    check("B03", "every document kind renders with compass's anchors", kinds)

    def all_anchors():
        index = json.loads((PROTOTYPE / "snapshots/documents/index.json").read_text())
        off = []
        for d in index:
            open_page(page, origin, f"?screen=doc&id={d['org_id']}&view={d['view']}")
            ids = page.eval_on_selector_all("#article :is(h2,h3,h4,h5,h6)", "hs => hs.map(h => h.id)")
            snap = json.loads((PROTOTYPE / f"snapshots/documents/{d['view']}/{d['org_id']}.json").read_text())
            if ids != snap["response"]["anchors"]:
                off.append(f"{d['path']}: {len(ids)} headings, {len(snap['response']['anchors'])} anchors")
        expect(not off, "; ".join(off))
        return f"{len(index)} snapshot documents, each heading carries compass's anchor"
    check("B04", "every snapshot document's headings take compass's anchors in order", all_anchors)

    def outside_view():
        open_page(page, origin, f"?screen=doc&id={THEMES}&view=knowledge")
        article = page.locator("#article")
        plain = article.locator("span.unresolved", has_text="Handle a hotfix")
        expect(plain.count() == 1, "Handle a hotfix is not plain text")
        expect(article.locator("a", has_text="Handle a hotfix").count() == 0, "Handle a hotfix is a link")
        expect(article.locator("a", has_text="Agile process").count() >= 1, "Agile process is not a link")
        shot(page, "06_doc_knowledge_view")
        open_page(page, origin, f"?screen=doc&id={THEMES}&view=team")
        team = page.locator("#article a", has_text="Handle a hotfix").count()
        expect(team >= 1, "under team the link is not a link")
        return "under knowledge, Handle a hotfix is plain text and Agile process a link; under team both are links"
    check("B05", "a link outside the view shows as plain text", outside_view)

    def raw_html():
        open_page(page, origin, "?screen=doc&id=FIXTURE-RAW-HTML&view=fixture")
        page.locator("#article b").first.hover() if page.locator("#article b").count() else None
        page.wait_for_timeout(300)
        ran = page.evaluate("window.rawHtmlRan")
        expect(ran is None, f"raw HTML ran: {ran}")
        article = page.locator("#article")
        text = article.inner_text()
        for piece in ("<script>window.rawHtmlRan = 'export block script';</script>",
                      "<img src=\"x\" onerror=", "<b onmouseover="):
            expect(piece in text, f"{piece!r} is not shown as text")
        expect(article.locator("script, img, [onerror], [onmouseover], [style]").count() == 0,
               "an element from raw HTML is in the page")
        expect(article.locator("pre.raw-html").count() >= 1, "the export block is not a block of text")
        expect(article.locator("a[href^=javascript]").count() == 0, "a javascript: link survived")
        shot(page, "07_doc_raw_html")
        return "the export block, the inline snippet and the prose show as text; nothing ran"
    check("B06", "an export html block shows as text and never runs", raw_html)

    def light():
        open_page(page, origin, f"?screen=doc&id={TASK}&theme=light")
        expect(page.evaluate("document.documentElement.dataset.theme") == "light", "not light")
        shot(page, "08_doc_task_light")
        return "light palette"
    check("B07", "the light palette applies", light)

    def origin_only():
        outside = [u for u in requests if not u.startswith(origin + "/")]
        expect(not outside, f"{len(outside)} requests left the origin: {outside[:5]}")
        return f"{len(requests)} requests, all to {origin}"
    check("B08", "no request leaves the page's own origin", origin_only)

    def no_errors():
        expect(not errors, errors[:5])
        return "no page error and no console error"
    check("B09", "the pages raise no errors", no_errors)


if __name__ == "__main__":
    main()
