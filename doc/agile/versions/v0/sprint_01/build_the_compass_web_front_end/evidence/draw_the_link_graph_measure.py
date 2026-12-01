#!/usr/bin/env python3
"""Measures compass.web's Graph screen in headless Chromium, against its budget.

It drives the real screen of a running compass serve, at a base URL and an
environment given as arguments, as link_graph_measure.py drove the signed-off
prototype, and measures the same things the same way. For each run, in a
fresh browser, it records:

- first frame: milliseconds from navigation start to the first animation frame
  after sigma drew the graph, the shell, the environments and the graph route
  included;
- pan and zoom from the first second: the frame rate and the 95th percentile
  frame interval while the camera follows a fixed five-second path of panning
  and zooming between ratios 0.35 and 1, started as soon as the first frame is
  up;
- then each interaction with real input from Playwright's mouse and keyboard:
  - hover and leave on a node of median degree and on the node of highest
    degree: the mouse moves onto the node, which the camera has centred, and
    then off it onto an empty point of the graph;
  - click: a click on the node of highest degree that selects it;
  - search: typing "sprint" a key at a time, then clearing the box;
  - overlay: switching to orphans, dead ends, broken links and back to none.

An interaction's time is the main thread's work: from the input event's first
listener to the end of the page's handler, which includes sigma's synchronous
render, and the microtasks it queued, in which React renders the panel for a
click or an overlay. For a search keystroke it starts when the screen's
debounce fires; React renders the panel for it in a task of its own, which the
frame time holds. Each interaction also gives its frame time: from the input
event to the next animation frame after the handler, which is when the browser
can show the change. Hover, leave and click take the median of five tries in a
run; search and overlay take the slowest of their steps.

It prints one tab-separated line per run, then the median of each column, then
each median against the budget the task's design gives.

Usage:
  [CHROMIUM=<chrome binary>] draw_the_link_graph_measure.py <base URL> <environment>
      [--renderer gpu|swiftshader] [--runs 3] [--cap 180]
"""
import argparse
import os
import statistics

from playwright.sync_api import TimeoutError, sync_playwright

FLAGS = {
    "gpu": ["--use-gl=angle", "--use-angle=gl-egl", "--ignore-gpu-blocklist", "--enable-gpu"],
    "swiftshader": ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"],
}
SEARCH_DEBOUNCE_MS = 120
BUDGET = [
    ("first_frame_ms", "<=", 1500), ("pan_fps", ">=", 55), ("pan_p95_ms", "<=", 20),
    ("hover_ms", "<=", 16), ("leave_ms", "<=", 16), ("hub_hover_ms", "<=", 60), ("hub_leave_ms", "<=", 60),
    ("click_ms", "<=", 50), ("search_ms", "<=", 80), ("overlay_ms", "<=", 150),
]

CAMERA_PATH = """(seconds) => new Promise((done) => {
    const camera = window.compassGraph.sigma.getCamera();
    const stamps = [];
    const start = performance.now();
    const step = (now) => {
        stamps.push(now);
        const t = (now - start) / 1000;
        camera.setState({
            x: 0.5 + 0.25 * Math.sin(t * 1.3),
            y: 0.5 + 0.25 * Math.cos(t * 0.9),
            ratio: 0.35 + 0.65 * (0.5 + 0.5 * Math.cos(t * 1.1)),
        });
        if (t < seconds) requestAnimationFrame(step);
        else {
            const gaps = stamps.slice(1).map((s, i) => s - stamps[i]).sort((a, b) => a - b);
            done({
                fps: (stamps.length - 1) / ((stamps.at(-1) - stamps[0]) / 1000),
                p95: gaps[Math.floor(gaps.length * 0.95)],
                started: start,
            });
        }
    };
    requestAnimationFrame(step);
})"""

PROBE = """(debounce) => {
    const app = window.compassGraph;
    const probe = { pending: null, done: [] };
    const begin = (kind) => () => { probe.pending = { kind, t0: performance.now() }; };
    const finish = (what) => {
        const p = probe.pending;
        if (!p) return;
        probe.pending = null;
        queueMicrotask(() => {
            const end = performance.now();
            requestAnimationFrame(() => probe.done.push({ what, kind: p.kind, work: end - p.t0, frame: performance.now() - p.t0 }));
        });
    };
    window.addEventListener('mousemove', begin('move'), { capture: true });
    window.addEventListener('click', begin('click'), { capture: true });
    app.sigma.on('enterNode', ({ node }) => finish(`enter ${node}`));
    app.sigma.on('leaveNode', ({ node }) => finish(`leave ${node}`));
    app.sigma.on('clickNode', ({ node }) => finish(`click ${node}`));
    document.addEventListener('click', (e) => { if (e.target.closest('[data-testid=graph-panel]')) finish('panel click'); });
    window.addEventListener('input', (e) => {
        if (e.target.id !== 'graph-search') return;
        const t0 = performance.now();
        setTimeout(() => {
            probe.pending = { kind: 'key', t0: t0 + debounce };
            finish('search');
        }, debounce);
    });
    window.measureProbe = probe;
    const g = app.graph;
    const byDegree = g.nodes().sort((a, b) => g.degree(a) - g.degree(b) || (a < b ? -1 : 1));
    const medianDegree = g.degree(byDegree[Math.floor(byDegree.length / 2)]);
    return { medians: byDegree.filter((k) => g.degree(k) === medianDegree), hub: byDegree.at(-1),
             medianDegree, hubDegree: g.degree(byDegree.at(-1)) };
}"""

CENTRE = """async (key) => {
    const s = window.compassGraph.sigma;
    const d = s.getNodeDisplayData(key);
    s.getCamera().setState({ x: d.x, y: d.y, ratio: 0.08, angle: 0 });
    await new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)));
    const p = s.framedGraphToViewport(d);
    const r = s.getContainer().getBoundingClientRect();
    const radius = s.scaleSize(d.size);
    const picks = (x, y, want) => [[0, 0], [-3, 0], [3, 0], [0, -3], [0, 3]]
        .every(([dx, dy]) => s.getNodeAtPosition({ x: x + dx, y: y + dy }) === want);
    const near = (want, from, to) => {
        for (let ring = from; ring <= to; ring += 1) {
            for (let a = 0; a < 16; a += 1) {
                const x = Math.round(p.x + ring * Math.cos(a * Math.PI / 8));
                const y = Math.round(p.y + ring * Math.sin(a * Math.PI / 8));
                if (x > 0 && y > 0 && x < r.width && y < r.height && picks(x, y, want)) return { x: r.left + x, y: r.top + y };
                if (ring === 0) break;
            }
        }
        return null;
    };
    const on = near(key, 0, radius * 0.8);
    const off = near(null, radius + 4, Math.max(r.width, r.height) / 2);
    return on && off ? { on, off } : null;
}"""


def take(page, count, step, timeout_ms=10000):
    try:
        page.wait_for_function(f"window.measureProbe.done.length >= {count}", timeout=timeout_ms)
    except TimeoutError:
        raise RuntimeError(f"no event for {step}") from None
    page.wait_for_timeout(50)
    return page.evaluate("window.measureProbe.done.splice(0)")


def hover(page, keys, tries=5):
    """Hovers the first of keys that the mouse can reach: one whose own pixels pick it, with empty
    stage near it. The mouse leaves for that empty stage, since leaving the stage over a node keeps
    sigma's hovered node and sigma then ignores the next entry to it."""
    for key in keys[:40]:
        points = page.evaluate(CENTRE, key)
        if points is not None:
            break
    else:
        raise RuntimeError(f"none of {len(keys[:40])} nodes can be hovered alone")
    point, off = points["on"], points["off"]
    enters, leaves = [], []
    page.mouse.move(off["x"], off["y"])
    for _ in range(tries):
        page.wait_for_timeout(150)
        page.evaluate("window.measureProbe.done.splice(0)")
        page.mouse.move(point["x"], point["y"])
        got = take(page, 1, f"hovering {key}")
        if got[0]["what"] != f"enter {key}":
            raise RuntimeError(f"hovering {key} gave {got[0]['what']}")
        enters.append(got[0])
        page.wait_for_timeout(150)
        page.mouse.move(off["x"], off["y"])
        got = take(page, 1, f"leaving {key}")
        leaves.append(got[0])
    return point, off, enters, leaves


def median_of(events, field):
    return statistics.median(e[field] for e in events)


def slowest_of(events, field):
    return max(e[field] for e in events)


def measure(p, flags, base, environment, cap):
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"), args=flags)
    try:
        page = browser.new_context(viewport={"width": 1440, "height": 900}).new_page()
        page.goto(f"{base}/{environment}/graph")
        page.wait_for_function("window.compassGraph?.metrics?.firstFrameMs > 0", timeout=cap * 1000, polling="raf")
        pan = page.evaluate(CAMERA_PATH, 5)
        m = page.evaluate("""() => ({ ...window.compassGraph.metrics,
            nodes: window.compassGraph.graph.order, edges: window.compassGraph.graph.size })""")
        page.wait_for_timeout(500)
        nodes = page.evaluate(PROBE, SEARCH_DEBOUNCE_MS)
        _, _, enters, leaves = hover(page, nodes["medians"])
        point, off, hub_enters, hub_leaves = hover(page, [nodes["hub"]])

        clicks = []
        for _ in range(5):
            page.evaluate("document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }))")
            page.mouse.move(off["x"], off["y"])
            page.wait_for_timeout(400)
            page.mouse.move(point["x"], point["y"])
            page.wait_for_timeout(150)
            page.evaluate("window.measureProbe.done.splice(0)")
            page.mouse.click(point["x"], point["y"])
            got = [e for e in take(page, 1, "clicking the hub") if e["what"].startswith("click")]
            if not got or got[0]["what"] != f"click {nodes['hub']}":
                raise RuntimeError(f"clicking the hub gave {got}")
            clicks.append(got[0])
        page.mouse.move(off["x"], off["y"])
        page.evaluate("document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }))")
        page.wait_for_timeout(400)

        keys = []
        page.locator("#graph-search").focus()
        for ch in "sprint":
            page.evaluate("window.measureProbe.done.splice(0)")
            page.keyboard.type(ch)
            keys += take(page, 1, f"typing {ch}")
            page.wait_for_timeout(250)
        page.keyboard.press("ControlOrMeta+a")
        page.evaluate("window.measureProbe.done.splice(0)")
        page.keyboard.press("Backspace")
        keys += take(page, 1, "clearing the search")
        page.wait_for_timeout(250)

        overlays = []
        for name in ("orphans", "deadends", "broken", "none"):
            page.evaluate("window.measureProbe.done.splice(0)")
            page.locator(f"[data-testid=graph-panel] [data-overlay={name}]").click()
            overlays += take(page, 1, f"overlay {name}")
            page.wait_for_timeout(250)

        return {
            "renderer": m["renderer"], "nodes": m["nodes"], "edges": m["edges"],
            "first_frame_ms": m["firstFrameMs"],
            "pan_starts_s": pan["started"] / 1000,
            "pan_fps": pan["fps"], "pan_p95_ms": pan["p95"],
            "median_degree": nodes["medianDegree"], "hub_degree": nodes["hubDegree"],
            "hover_ms": median_of(enters, "work"), "hover_frame_ms": median_of(enters, "frame"),
            "leave_ms": median_of(leaves, "work"), "leave_frame_ms": median_of(leaves, "frame"),
            "hub_hover_ms": median_of(hub_enters, "work"), "hub_hover_frame_ms": median_of(hub_enters, "frame"),
            "hub_leave_ms": median_of(hub_leaves, "work"), "hub_leave_frame_ms": median_of(hub_leaves, "frame"),
            "click_ms": median_of(clicks, "work"), "click_frame_ms": median_of(clicks, "frame"),
            "search_ms": slowest_of(keys, "work"), "search_frame_ms": slowest_of(keys, "frame"),
            "overlay_ms": slowest_of(overlays, "work"), "overlay_frame_ms": slowest_of(overlays, "frame"),
        }
    finally:
        browser.close()


COLUMNS = ["environment", "run", "renderer", "nodes", "edges", "first_frame_ms", "pan_starts_s", "pan_fps", "pan_p95_ms",
           "median_degree", "hub_degree", "hover_ms", "hover_frame_ms", "leave_ms", "leave_frame_ms",
           "hub_hover_ms", "hub_hover_frame_ms", "hub_leave_ms", "hub_leave_frame_ms", "click_ms", "click_frame_ms",
           "search_ms", "search_frame_ms", "overlay_ms", "overlay_frame_ms"]


def show(value):
    if isinstance(value, float):
        return f"{value:.1f}"
    return "" if value is None else str(value)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base", help="where compass serve serves compass.web, such as http://127.0.0.1:8433")
    parser.add_argument("environment", help="the environment whose graph to measure")
    parser.add_argument("--renderer", choices=FLAGS, default="gpu")
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--cap", type=int, default=180, help="seconds to wait for any one step")
    args = parser.parse_args()
    base = args.base.rstrip("/")
    rows = []
    print("\t".join(COLUMNS), flush=True)
    with sync_playwright() as p:
        for run in range(1, args.runs + 1):
            try:
                row = {"environment": args.environment, "run": run,
                       **measure(p, FLAGS[args.renderer], base, args.environment, args.cap)}
            except Exception as error:
                row = {"environment": args.environment, "run": run,
                       "renderer": f"failed: {str(error).splitlines()[0][:160]}"}
            rows.append(row)
            print("\t".join(show(row.get(c)) for c in COLUMNS), flush=True)
    done = [r for r in rows if "first_frame_ms" in r]
    if not done:
        raise SystemExit("no run finished")
    median = {c: statistics.median(v) if (v := [r[c] for r in done if r.get(c) is not None]) else None
              for c in COLUMNS[3:]}
    print("\t".join([args.environment, "median", done[0]["renderer"]] + [show(median[c]) for c in COLUMNS[3:]]))
    print()
    print("measure\tmedian\tbudget\tmet")
    for column, sense, limit in BUDGET:
        value = median[column]
        met = value <= limit if sense == "<=" else value >= limit
        print(f"{column}\t{show(value)}\t{sense} {limit}\t{'yes' if met else 'NO'}")


if __name__ == "__main__":
    main()
