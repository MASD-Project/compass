#!/usr/bin/env python3
"""Checks compass.web's Graph screen and the graph route against a running compass serve.

Every expected count comes from the route's answer or from the database, never
from the page. For each environment given it checks:

- G01 the route answers the graph the signed-off prototype exported: the same
  nodes, edges with their link counts, and broken links per node as
  doc/prototypes/web/link-graph/graphs/export.py's SELECT reads from the same
  database, read only (needs --database; the serve's view must see every
  document);
- G02 every node arrives laid out, and the layout settled;
- G03 the screen draws that many nodes and edges, on a GPU renderer;
- G04 a search lights as many documents as hold the text in their title,
  path, :ID: or tags;
- G05 each overlay counts the orphans, dead ends and documents with a broken
  link the route's edges give;
- G06 a click on the best-linked document selects it into the card and the
  address;
- G07 the local graph at 2 hops shows the documents within 2 links of it, in
  either direction;
- G08 a reload of that address restores the search, the centre, the local
  graph and its hops;
- G09 the card's link opens the document in the document view, whose local
  graph draws the route's around answer, which holds at most 150 documents
  and says how many the neighbourhood holds;
- G10 in SwiftShader the screen warns that it draws without the GPU;
- G11 the page raised no error along the way;
- G12 the panel holds the longest match titles without widening.

Screenshots go to the directory given.

Usage:
  [CHROMIUM=<chrome binary>] draw_the_link_graph_browser_check.py <base URL> <shots dir>
      <environment>... [--database "<libpq string>"] [--search sprint]
"""
import argparse
import importlib.util
import json
import os
import pathlib
import sys
import urllib.request

from playwright.sync_api import sync_playwright

GPU = ["--use-gl=angle", "--use-angle=gl-egl", "--ignore-gpu-blocklist", "--enable-gpu"]
SWIFTSHADER = ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
EXPORT = pathlib.Path(__file__).resolve().parents[6] / "prototypes/web/link-graph/graphs/export.py"
LOCAL_CAP = 150

results = []


def check(code, ok, detail):
    results.append((code, ok))
    print(f"{code}\t{'PASS' if ok else 'FAIL'}\t{detail}", flush=True)


def get(base, path):
    with urllib.request.urlopen(f"{base}{path}") as r:
        return json.loads(r.read())


def exported(database, environment):
    spec = importlib.util.spec_from_file_location("export", EXPORT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    raw = module.fetch(database, environment)
    nodes = {n[0]: n[6] for n in raw["nodes"]}
    edges = {(s, t): c for s, t, c in raw["edges"]}
    return nodes, edges


def served(graph):
    ids = [n["id"] for n in graph["nodes"]]
    nodes = {n["id"]: n["broken_links"] for n in graph["nodes"]}
    edges = {(ids[e["source"]], ids[e["target"]]): e["links"] for e in graph["edges"]}
    return ids, nodes, edges


def counts(graph):
    n = len(graph["nodes"])
    inbound, outbound = [0] * n, [0] * n
    for e in graph["edges"]:
        inbound[e["target"]] += 1
        outbound[e["source"]] += 1
    orphans = sum(1 for i in range(n) if inbound[i] == 0 and outbound[i] == 0)
    deadends = sum(1 for i in range(n) if inbound[i] > 0 and outbound[i] == 0)
    broken = sum(1 for x in graph["nodes"] if x["broken_links"] > 0)
    return inbound, {"orphans": orphans, "deadends": deadends, "broken": broken}


def within(graph, centre, hops):
    near = {i: set() for i in range(len(graph["nodes"]))}
    for e in graph["edges"]:
        near[e["source"]].add(e["target"])
        near[e["target"]].add(e["source"])
    seen, frontier = {centre}, [centre]
    for _ in range(hops):
        reached = []
        for k in frontier:
            for o in near[k]:
                if o not in seen:
                    seen.add(o)
                    reached.append(o)
        frontier = reached
    return seen


def matches(graph, q):
    q = q.lower()
    return sum(1 for n in graph["nodes"]
               if q in f"{n['title'] or n['path']}\n{n['path']}\n{n['id']}\n{' '.join(n['tags'])}".lower())


def first_frame(page):
    page.wait_for_function("window.compassGraph?.metrics?.firstFrameMs > 0", timeout=120_000, polling="raf")


def node_point(page, key):
    return page.evaluate("""(key) => {
        const hook = window.compassGraph;
        const { x, y } = hook.graph.getNodeAttributes(key);
        const p = hook.sigma.graphToViewport({ x, y });
        const box = hook.sigma.getContainer().getBoundingClientRect();
        return { x: box.left + p.x, y: box.top + p.y };
    }""", key)


def visible(page):
    return page.evaluate("""() => {
        const { graph, sigma } = window.compassGraph;
        return graph.filterNodes((k) => !sigma.getNodeDisplayData(k)?.hidden).length;
    }""")


def run(p, base, shots, environment, database, q):
    graph = get(base, f"/v1/{environment}/graph?limit=20000")
    ids, nodes, edges = served(graph)
    if database:
        want_nodes, want_edges = exported(database, environment)
        check("G01", nodes == want_nodes and edges == want_edges and not graph["truncated"],
              f"{environment}: route {len(nodes)} nodes, {len(edges)} edges, {sum(nodes.values())} broken; "
              f"export.py {len(want_nodes)}, {len(want_edges)}, {sum(want_nodes.values())}")
    placed = all(isinstance(n["x"], (int, float)) and isinstance(n["y"], (int, float)) for n in graph["nodes"])
    check("G02", placed and graph["layout"] is not None and graph["layout"]["settled"],
          f"{environment}: all placed {placed}, layout {graph['layout']}")

    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"), args=GPU)
    page = browser.new_context(viewport={"width": 1440, "height": 900}).new_page()
    page.set_default_timeout(20_000)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(f"{base}/{environment}/graph")
    first_frame(page)
    footer = page.get_by_test_id("graph-footer").inner_text()
    metrics = page.evaluate("() => window.compassGraph.metrics")
    drawn = page.evaluate("() => [window.compassGraph.graph.order, window.compassGraph.graph.size]")
    check("G03", drawn == [len(ids), len(edges)] and not metrics["software"]
          and f"{len(ids)} nodes, {len(edges)} edge" in footer,
          f"{environment}: drawn {drawn}, renderer {metrics['renderer']}, first frame {metrics['firstFrameMs']:.0f} ms")
    page.screenshot(path=f"{shots}/{environment}_01_graph.png")

    box = page.locator("input[type=search]")
    box.fill(q)
    want = matches(graph, q)
    page.wait_for_timeout(500)
    text = page.get_by_test_id("graph-match-count").inner_text()
    lit = page.evaluate("() => window.compassGraph.graph.filterNodes((k, a) => a.haystack.includes(%r)).length" % q)
    check("G04", text.replace(",", "").startswith(f"{want} ") and lit == want,
          f"{environment}: '{q}' lights {want} documents: {text}")
    fit = page.evaluate("""() => {
        const panel = document.querySelector('[data-testid=graph-panel]');
        const box = document.querySelector('#graph-search').getBoundingClientRect();
        return { scroll: panel.scrollWidth, client: panel.clientWidth,
                 over: box.right - panel.getBoundingClientRect().right };
    }""")
    check("G12", fit["scroll"] <= fit["client"] and fit["over"] <= 0.5,
          f"{environment}: the panel holds the matches' titles: {fit}")
    page.screenshot(path=f"{shots}/{environment}_02_search.png")
    page.locator("input[type=search]").fill("")
    page.wait_for_timeout(500)

    inbound, overlay = counts(graph)
    for name, n in overlay.items():
        page.locator(f"[data-overlay={name}]").click()
        text = page.get_by_test_id("graph-overlay-count").inner_text()
        check("G05", str(n) in text.replace(",", ""), f"{environment}: {name} {n}: {text}")
        page.screenshot(path=f"{shots}/{environment}_03_overlay_{name}.png")
    page.locator("[data-overlay=none]").click()

    hub = max(range(len(ids)), key=lambda i: inbound[i])
    page.keyboard.press("Escape")
    point = node_point(page, ids[hub])
    page.mouse.click(point["x"], point["y"])
    card = page.get_by_test_id("graph-card")
    card.wait_for(timeout=10_000)
    check("G06", ids[hub] in card.inner_text() and f"focus={ids[hub]}" in page.url,
          f"{environment}: selected {graph['nodes'][hub]['title']!r} ({inbound[hub]} inbound)")
    page.screenshot(path=f"{shots}/{environment}_04_selected.png")

    page.locator("[data-local=local]").click()
    page.locator("input[type=range]").focus()
    page.keyboard.press("ArrowRight")
    want_local = len(within(graph, hub, 2))
    page.wait_for_timeout(1000)
    check("G07", visible(page) == want_local, f"{environment}: 2 hops shows {want_local} documents")
    page.screenshot(path=f"{shots}/{environment}_05_local_2_hops.png")

    page.locator("input[type=search]").fill(q)
    page.wait_for_timeout(400)
    address = page.url
    page.reload()
    first_frame(page)
    restored = page.locator("input[type=search]").input_value()
    check("G08", restored == q and visible(page) == want_local and page.url == address
          and ids[hub] in page.get_by_test_id("graph-card").inner_text(),
          f"{environment}: reload of {address.split('?', 1)[-1]}")

    page.get_by_test_id("graph-open").click()
    page.wait_for_url(f"**/{environment}/docs/{ids[hub]}")
    around = get(base, f"/v1/{environment}/graph?around={ids[hub]}&hops=1")
    want_circles = min(around["total"], LOCAL_CAP)
    picture = page.get_by_test_id("local-graph")
    picture.locator("circle").nth(want_circles - 1).wait_for(timeout=10_000)
    circles = picture.locator("circle").count()
    check("G09", circles == want_circles and len(around["nodes"]) == want_circles
          and around["truncated"] == (around["total"] > LOCAL_CAP),
          f"{environment}: document view draws {circles}, the around answer holds {len(around['nodes'])} of the "
          f"neighbourhood's {around['total']} documents")
    page.screenshot(path=f"{shots}/{environment}_06_document.png")
    check("G11", not errors, f"{environment}: page errors {errors}")
    browser.close()


def software(p, base, shots, environment):
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"), args=SWIFTSHADER)
    page = browser.new_context(viewport={"width": 1440, "height": 900}).new_page()
    page.goto(f"{base}/{environment}/graph")
    first_frame(page)
    warning = page.get_by_test_id("gpu-warning")
    ok = warning.is_visible() and "SwiftShader" in warning.inner_text()
    check("G10", ok, f"{environment}: {warning.inner_text() if warning.count() else 'no warning'}")
    page.screenshot(path=f"{shots}/{environment}_07_software_renderer.png")
    browser.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base")
    parser.add_argument("shots", type=pathlib.Path)
    parser.add_argument("environments", nargs="+")
    parser.add_argument("--database")
    parser.add_argument("--search", default="sprint")
    args = parser.parse_args()
    args.shots.mkdir(parents=True, exist_ok=True)
    with sync_playwright() as p:
        for environment in args.environments:
            run(p, args.base, args.shots, environment, args.database, args.search)
        software(p, args.base, args.shots, args.environments[0])
    failed = [c for c, ok in results if not ok]
    print(f"{len(results) - len(failed)} of {len(results)} checks pass")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
