#!/usr/bin/env python3
"""Proves the link graph prototype in headless Chromium.

Serves doc/prototypes/web/ with a static server it starts and stops itself, so
the graph can open documents in the shell-and-reader prototype beside it,
drives the pages with Playwright, prints one PASS or FAIL line per check and
writes the screenshots beside this script. The expected counts come from the
exported graphs, read here independently of the page. The exit status is 1
when any check fails.

The last check opens the graph a second time in a browser that draws WebGL in
SwiftShader, Chromium's software renderer, to see the page's warning.

Usage:
  [CHROMIUM=<chrome binary>] [GPU=0] link_graph_browser_check.py
"""
import gzip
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
WEB = ROOT / "doc/prototypes/web"
GRAPHS = WEB / "link-graph/graphs"
SHOTS = HERE / "link_graph"
GPU_FLAGS = ["--use-gl=angle", "--use-angle=gl-egl", "--ignore-gpu-blocklist", "--enable-gpu"]
SWIFTSHADER_FLAGS = ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]

STORY = "D8019709-7EF9-43E0-AC64-85DB34A078BE"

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


def load(name):
    path = GRAPHS / name
    data = path.read_bytes()
    return json.loads(gzip.decompress(data) if name.endswith(".gz") else data)


class Expected:
    """What the exported graph says, computed without the page."""

    def __init__(self, data):
        self.ids = [n[0] for n in data["nodes"]]
        self.types = {n[0]: data["types"][n[2]] or "untyped" for n in data["nodes"]}
        self.inbound = {i: 0 for i in self.ids}
        self.outbound = {i: 0 for i in self.ids}
        self.adjacent = {i: set() for i in self.ids}
        for s, t, _ in data["edges"]:
            a, b = self.ids[s], self.ids[t]
            self.outbound[a] += 1
            self.inbound[b] += 1
            self.adjacent[a].add(b)
            self.adjacent[b].add(a)
        self.orphans = {i for i in self.ids if not self.inbound[i] and not self.outbound[i]}
        self.deadends = {i for i in self.ids if self.inbound[i] and not self.outbound[i]}
        self.broken = {n[0] for n in data["nodes"] if n[6] > 0}
        self.edges = len(data["edges"])
        x, y = data["node_columns"].index("x"), data["node_columns"].index("y")
        self.positions = {n[0]: [n[x], n[y]] for n in data["nodes"]}

    def within(self, centre, hops):
        seen, frontier = {centre}, {centre}
        for _ in range(hops):
            frontier = {o for k in frontier for o in self.adjacent[k]} - seen
            seen |= frontier
        return seen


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
            flags = [] if os.environ.get("GPU") == "0" else GPU_FLAGS
            browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"), args=flags)
            context = browser.new_context(viewport={"width": 1440, "height": 900})
            page = context.new_page()
            requests, errors = [], []
            context.on("request", lambda r: requests.append(r.url))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
            page.on("response", lambda r: errors.append(f"{r.status} {r.url}") if r.status >= 400 else None)
            run_checks(page, origin, requests, errors)
            browser.close()
            check("G14", "a software WebGL renderer shows a warning that points to chrome://gpu",
                  lambda: software_warning(p, origin))
    finally:
        server.terminate()
        server.wait()
    print(f"{'FAIL' if failures else 'PASS'}: {len(failures)} failed")
    sys.exit(1 if failures else 0)


def open_graph(page, origin, query=""):
    page.goto(f"{origin}/link-graph/index.html{query}")
    page.wait_for_selector("body[data-ready=true]", timeout=30000)
    page.wait_for_timeout(300)


def software_warning(p, origin):
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"), args=SWIFTSHADER_FLAGS)
    try:
        page = browser.new_context(viewport={"width": 1440, "height": 900}).new_page()
        open_graph(page, origin)
        renderer = page.evaluate("window.linkGraph.metrics.renderer")
        expect("swiftshader" in renderer.lower(), f"the renderer is {renderer!r}")
        warning = page.locator("#gpu-warning")
        expect(warning.is_visible(), "no warning")
        text = warning.inner_text()
        expect("without the GPU" in text and "chrome://gpu" in text and renderer in text, text)
        shot(page, "10_software_renderer_warning")
        return f"renderer {renderer!r}: {text.splitlines()[0]!r}"
    finally:
        browser.close()


def shot(page, name):
    page.screenshot(path=str(SHOTS / f"{name}.png"))
    return name


def display(page, keys):
    return page.evaluate("""(keys) => Object.fromEntries(keys.map((k) => {
        const d = window.linkGraph.sigma.getNodeDisplayData(k);
        return [k, d ? { color: d.color, size: d.size, hidden: Boolean(d.hidden) } : null];
    }))""", list(keys))


def visible(page):
    return set(page.evaluate("""() => window.linkGraph.model.graph.filterNodes(
        (k) => !window.linkGraph.sigma.getNodeDisplayData(k).hidden)"""))


def lit(page):
    return set(page.evaluate("""() => window.linkGraph.model.graph.filterNodes(
        (k, a) => window.linkGraph.sigma.getNodeDisplayData(k).color === a.colour)"""))


def click_node(page, key):
    point = page.evaluate("""(k) => {
        const s = window.linkGraph.sigma;
        const a = window.linkGraph.model.graph.getNodeAttributes(k);
        const p = s.graphToViewport({ x: a.x, y: a.y });
        const r = s.getContainer().getBoundingClientRect();
        return { x: r.left + p.x, y: r.top + p.y };
    }""", key)
    page.mouse.move(point["x"], point["y"])
    page.wait_for_timeout(150)
    page.mouse.click(point["x"], point["y"])
    page.wait_for_timeout(250)


def run_checks(page, origin, requests, errors):
    compass = Expected(load("compass.json"))
    ore = Expected(load("ore.json.gz"))

    def shell():
        open_graph(page, origin)
        labels = [t.split("\n")[0].strip() for t in page.locator("#rail a").all_inner_texts()]
        expect(labels == ["Search", "Documents", "Sprint", "Testing", "Graph", "Agent"], labels)
        current = page.locator("#rail a[aria-current=page]").inner_text().strip()
        expect(current.startswith("Graph"), f"the rail marks {current!r}")
        expect(page.locator(".brand img[src='compass_rose.svg']").count() == 1, "no compass logo")
        options = page.locator("#env option").all_inner_texts()
        expect(len(options) == 2, options)
        shot(page, "01_compass_graph")
        renderer = page.evaluate("window.linkGraph.metrics.renderer")
        expect(not page.locator("#gpu-warning").is_visible(), "the software renderer warning shows on the GPU")
        return f"rail {labels}, Graph current, environments {options}, WebGL renderer {renderer!r}, no warning"
    check("G01", "the graph opens in compass.web's shell", shell)


    def counts():
        got = page.evaluate("[window.linkGraph.model.graph.order, window.linkGraph.model.graph.size]")
        expect(got == [len(compass.ids), compass.edges], f"page {got}, export {len(compass.ids)}/{compass.edges}")
        open_graph(page, origin, "?env=ore")
        got_ore = page.evaluate("[window.linkGraph.model.graph.order, window.linkGraph.model.graph.size]")
        expect(got_ore == [len(ore.ids), ore.edges], f"page {got_ore}, export {len(ore.ids)}/{ore.edges}")
        shot(page, "02_ore_graph")
        return f"compass {got[0]} nodes, {got[1]} edges; ORE Studio {got_ore[0]} nodes, {got_ore[1]} edges"
    check("G02", "both exported graphs draw with every node and edge", counts)

    def colour():
        open_graph(page, origin)
        legend = page.evaluate("""() => Object.fromEntries([...document.querySelectorAll('#legend li')]
            .map((li) => [li.textContent.replace(/\\d+$/, '').trim(), li.querySelector('.swatch').style.background]))""")
        shown = display(page, compass.ids)
        by_type = {}
        for key, d in shown.items():
            by_type.setdefault(compass.types[key], set()).add(d["color"])
        mixed = {t: c for t, c in by_type.items() if len(c) != 1}
        expect(not mixed, f"types drawn in more than one colour: {mixed}")
        colours = {next(iter(c)) for c in by_type.values()}
        expect(len(colours) == 11, f"{len(colours)} colours for {len(by_type)} types")
        return f"{len(by_type)} types, each in one colour; {len(colours)} colours, ten named in the legend and one for the rest: {list(legend)[:4]}…"
    check("G03", "nodes are coloured by document type", colour)

    def size():
        hub = max(compass.ids, key=lambda k: compass.inbound[k])
        orphan = next(iter(compass.orphans))
        shown = display(page, [hub, orphan])
        expect(shown[hub]["size"] > shown[orphan]["size"], shown)
        sizes = display(page, compass.ids)
        ordered = sorted(compass.ids, key=lambda k: compass.inbound[k])
        expect(all(sizes[a]["size"] <= sizes[b]["size"] for a, b in zip(ordered, ordered[1:])), "size does not follow inbound links")
        page.locator("#size-seg a[data-size=uniform]").click()
        uniform = {d["size"] for d in display(page, compass.ids).values()}
        expect(len(uniform) == 1, f"uniform sizes {uniform}")
        page.locator("#size-seg a[data-size=inbound]").click()
        return (f"the hub ({compass.inbound[hub]} inbound links) is size {shown[hub]['size']:.1f}, an orphan "
                f"{shown[orphan]['size']:.1f}; size rises with inbound links; uniform gives one size")
    check("G04", "nodes are sized by inbound links", size)

    def search():
        page.locator("#search").fill("sprint")
        page.wait_for_timeout(400)
        expected = page.evaluate("""() => window.linkGraph.model.graph.filterNodes((k, a) => a.haystack.includes('sprint'))""")
        got = lit(page)
        expect(got == set(expected) and got, f"{len(got)} lit, {len(expected)} match")
        count = page.locator("#search-count").inner_text()
        expect(str(len(expected)) in count, count)
        expect(page.locator("#matches a").count() == min(8, len(expected)), "the match list is wrong")
        shot(page, "03_search_highlight")
        first = page.locator("#matches a").first.inner_text()
        page.locator("#matches a").first.click()
        page.wait_for_timeout(700)
        expect(page.locator("#selected h3").inner_text() == first, "a match did not select its document")
        page.locator("#search").fill("")
        page.wait_for_timeout(400)
        return f"'sprint' lights {len(got)} documents and dims {len(compass.ids) - len(got)}; {count}; a match selects {first!r}"
    check("G05", "a search highlights the matching nodes", search)

    def local():
        open_graph(page, origin)
        click_node(page, STORY)
        expect(page.evaluate("window.linkGraph.state.focus") == STORY, "clicking the story did not select it")
        page.locator("#local-seg a[data-local=local]").click()
        seen = []
        for hops in (1, 2, 3, 4):
            page.locator("#hops").fill(str(hops))
            page.wait_for_timeout(700)
            got = visible(page)
            want = compass.within(STORY, hops)
            expect(got == want, f"{hops} hops: {len(got)} shown, {len(want)} within reach")
            seen.append(f"{hops}: {len(got)}")
            if hops in (1, 3):
                shot(page, f"04_local_graph_{hops}_hops")
        expect(f"local=1&hops=4" in page.url and f"focus={STORY}" in page.url, page.url)
        open_graph(page, origin, f"?focus={STORY}&local=1&hops=2")
        restored = visible(page)
        expect(restored == compass.within(STORY, 2), "the address does not restore the local graph")
        page.locator("#local-seg a[data-local=whole]").click()
        page.wait_for_timeout(300)
        expect(len(visible(page)) == len(compass.ids), "the whole graph did not come back")
        return f"around the story, documents shown by hops {', '.join(seen)}, each the breadth-first reach; the address restores it"
    check("G06", "a slider shows the local graph 1 to 4 hops from a chosen document", local)

    def overlays():
        out = []
        for name, graph, expected in (("compass", "", compass), ("ORE Studio", "?env=ore", ore)):
            open_graph(page, origin, graph)
            for overlay, want in (("orphans", expected.orphans), ("deadends", expected.deadends),
                                  ("broken", expected.broken)):
                page.locator(f"#overlay-seg a[data-overlay={overlay}]").click()
                page.wait_for_timeout(500)
                got = lit(page)
                expect(got == want, f"{name} {overlay}: {len(got)} lit, {len(want)} expected")
                out.append(f"{name} {len(want)} {overlay}")
                if name == "compass":
                    shot(page, f"05_overlay_{overlay}")
            page.locator("#overlay-seg a[data-overlay=none]").click()
        return "; ".join(out)
    check("G07", "orphans, dead ends and broken links show as an overlay", overlays)

    def open_document():
        open_graph(page, origin)
        click_node(page, STORY)
        card = page.locator("#selected .doc-card")
        expect(card.locator("h3").inner_text() == "Story: Build the compass web front end", card.inner_text())
        expect("story.org" in card.locator(".path").first.inner_text(), "no path")
        shot(page, "06_node_selected")
        page.locator("#open-doc").click()
        page.wait_for_selector("body[data-ready=true]", timeout=10000)
        expect("/shell-and-reader/" in page.url and STORY in page.url, page.url)
        title = page.locator(".doc-head h1").inner_text()
        expect(title == "Story: Build the compass web front end", title)
        shot(page, "07_opened_in_reader")
        open_graph(page, origin)
        no_snapshot = next(k for k in compass.ids if compass.types[k] == "recipe")
        page.evaluate("(k) => window.linkGraph.sigma.emit('clickNode', { node: k })", no_snapshot)
        page.wait_for_timeout(200)
        expect(page.locator("#no-snapshot").count() == 1 and page.locator("#open-doc").count() == 0, "a document with no snapshot offers a link")
        open_graph(page, origin, "?env=ore")
        hub = max(ore.ids, key=lambda k: ore.inbound[k])
        page.evaluate("(k) => window.linkGraph.sigma.emit('clickNode', { node: k })", hub)
        page.wait_for_timeout(200)
        ore_card = page.locator("#selected .doc-card").inner_text()
        expect(page.locator("#no-snapshot").count() == 1, ore_card)
        shot(page, "08_ore_node_without_snapshot")
        return (f"the story opens in the reader with its title; a compass recipe with no snapshot and "
                f"ORE Studio's hub show their title and path: {' / '.join(ore_card.splitlines()[1:3])!r}")
    check("G08", "clicking a node opens its document, or shows its title and path", open_document)

    def light():
        open_graph(page, origin, "?theme=light")
        expect(page.evaluate("document.documentElement.dataset.theme") == "light", "not light")
        shot(page, "09_light")
        return "light palette"
    check("G09", "the light palette applies", light)

    def laid_out():
        out = []
        for name, query, expected in (("compass", "", compass), ("ORE Studio", "?env=ore", ore)):
            open_graph(page, origin, query)
            got = page.evaluate("""() => {
                const g = window.linkGraph.model.graph;
                return { running: Boolean(window.linkGraph.layout),
                         positions: Object.fromEntries(g.mapNodes((k, a) => [k, [a.x, a.y]])) };
            }""")
            expect(not got["running"], f"{name}: a layout runs on load")
            moved = [k for k in expected.ids if got["positions"][k] != expected.positions[k]]
            expect(not moved, f"{name}: {len(moved)} nodes away from the export's positions")
            out.append(f"{name} {len(expected.ids)} nodes at the export's positions")
        return "; ".join(out) + "; no layout runs on load"
    check("G12", "the graph draws the positions laid out at export, with no layout on load", laid_out)

    def hover_and_relayout():
        open_graph(page, origin)
        before = display(page, compass.ids)
        hub = max(compass.ids, key=lambda k: compass.inbound[k])
        page.evaluate("(k) => window.linkGraph.sigma.emit('enterNode', { node: k })", hub)
        during = display(page, compass.ids)
        edges = page.evaluate("""(k) => {
            const s = window.linkGraph.sigma, g = window.linkGraph.model.graph;
            const lit = g.edges(k).map((e) => s.getEdgeDisplayData(e).color);
            const other = g.filterEdges((e, a, from, to) => from !== k && to !== k).map((e) => s.getEdgeDisplayData(e).color);
            return { lit: [...new Set(lit)], other: [...new Set(other)], n: lit.length };
        }""", hub)
        unchanged = [k for k in compass.ids if k != hub and k not in compass.adjacent[hub] and during[k] != before[k]]
        expect(not unchanged, f"hovering dims {len(unchanged)} nodes outside the neighbourhood")
        expect(len(edges["lit"]) == 1 and edges["lit"] != edges["other"] and len(edges["other"]) == 1, edges)
        page.evaluate("(k) => window.linkGraph.sigma.emit('leaveNode', { node: k })", hub)
        expect(display(page, compass.ids) == before, "leaving the hub does not restore the graph")
        page.locator("#relayout").click()
        expect("web worker" in page.locator("#layout-state").inner_text(), page.locator("#layout-state").inner_text())
        page.wait_for_function("window.linkGraph.metrics.settleMs > 0", timeout=180000)
        finite = page.evaluate("""() => window.linkGraph.model.graph.everyNode((k, a) => Number.isFinite(a.x) && Number.isFinite(a.y))""")
        expect(finite, "a position is not a number after laying out again")
        settled = page.locator("#layout-state").inner_text()
        return (f"hovering the hub lights its {edges['n']} edges in {edges['lit'][0]} and leaves the other "
                f"{len(compass.ids) - 1 - len(compass.adjacent[hub])} nodes as they were; leaving restores every node; "
                f"Lay out again: {settled!r}")
    check("G13", "hover lights a node's links without dimming the graph; Lay out again runs and stops", hover_and_relayout)


    def origin_only():
        own = (origin + "/", f"blob:{origin}/")
        outside = [u for u in requests if not u.startswith(own)]
        expect(not outside, f"{len(outside)} requests left the origin: {outside[:5]}")
        blobs = sum(u.startswith("blob:") for u in requests)
        return f"{len(requests)} requests, all to {origin} ({blobs} the layout worker's blob: script of the same origin)"
    check("G10", "no request leaves the page's own origin", origin_only)

    def no_errors():
        expect(not errors, errors[:5])
        return "no page error, no console error, no response of 400 or more"
    check("G11", "the pages raise no errors", no_errors)


if __name__ == "__main__":
    main()
