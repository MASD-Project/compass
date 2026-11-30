#!/usr/bin/env python3
"""Measures the link graph prototype in headless Chromium.

For each graph and run, in a fresh browser, it records:

- first frame: milliseconds from navigation start to the first animation frame
  after sigma drew the graph, fetching and decoding the export included;
- pan and zoom while the layout runs: the frame rate, the 95th percentile frame
  interval and the median time sigma spent in a render, while the camera follows
  a fixed five-second path of panning and zooming between ratios 0.35 and 1;
- layout settle: milliseconds from the layout's start until ForceAtlas2's mean
  node movement stays under 0.2% of the layout's diagonal per second for one
  second, the point at which the page stops the layout;
- pan and zoom once settled, on the same path;
- first frame again, warm: the page reloaded in the same browser, its files
  cached and its shaders compiled.

It prints one tab-separated line per run, then the median of each column.

Usage:
  [CHROMIUM=<chrome binary>] link_graph_measure.py [--renderer gpu|swiftshader]
      [--runs 3] [--graphs compass,ore] [--settle-cap 180]
"""
import argparse
import os
import pathlib
import socket
import statistics
import subprocess
import sys
import time

from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent
WEB = HERE.parents[6] / "doc/prototypes/web"
FLAGS = {
    "gpu": ["--use-gl=angle", "--use-angle=gl-egl", "--ignore-gpu-blocklist", "--enable-gpu"],
    "swiftshader": ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"],
}
QUERY = {"compass": "", "ore": "?env=ore"}

CAMERA_PATH = """(seconds) => new Promise((done) => {
    const app = window.linkGraph;
    const camera = app.sigma.getCamera();
    const from = app.renderCount;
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
            const n = Math.min(app.renderCount - from, app.renders.length);
            const renders = (n ? app.renders.slice(-n) : []).sort((a, b) => a - b);
            done({
                fps: (stamps.length - 1) / ((stamps.at(-1) - stamps[0]) / 1000),
                p95: gaps[Math.floor(gaps.length * 0.95)],
                render: renders.length ? renders[Math.floor(renders.length / 2)] : null,
                settled: app.metrics.settleMs > 0,
            });
        }
    };
    requestAnimationFrame(step);
})"""

COLUMNS = ["graph", "run", "renderer", "nodes", "edges", "first_frame_ms", "warm_first_frame_ms",
           "layout_fps", "layout_p95_ms", "layout_render_ms", "settle_ms", "layout_iterations",
           "settled_fps", "settled_p95_ms", "settled_render_ms"]


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def measure(p, flags, origin, graph, settle_cap):
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"), args=flags)
    try:
        page = browser.new_context(viewport={"width": 1440, "height": 900}).new_page()
        page.goto(f"{origin}/link-graph/index.html{QUERY[graph]}")
        page.wait_for_selector("body[data-ready]", timeout=settle_cap * 1000)
        if page.evaluate("document.body.dataset.ready") != "true":
            raise RuntimeError(page.locator("#loading").inner_text())
        page.wait_for_function("window.linkGraph.metrics.firstFrameMs > 0", timeout=settle_cap * 1000)
        page.wait_for_timeout(500)
        during = page.evaluate(CAMERA_PATH, 5)
        page.wait_for_function("window.linkGraph.metrics.settleMs > 0", timeout=settle_cap * 1000, polling=500)
        page.wait_for_timeout(500)
        settled = page.evaluate(CAMERA_PATH, 5)
        m = page.evaluate("""() => ({ ...window.linkGraph.metrics,
            nodes: window.linkGraph.model.graph.order, edges: window.linkGraph.model.graph.size })""")
        page.reload()
        page.wait_for_function("window.linkGraph?.metrics.firstFrameMs > 0", timeout=settle_cap * 1000)
        warm = page.evaluate("window.linkGraph.metrics.firstFrameMs")
        return {
            "renderer": m["renderer"], "nodes": m["nodes"], "edges": m["edges"],
            "first_frame_ms": m["firstFrameMs"], "warm_first_frame_ms": warm,
            "layout_fps": during["fps"] if not during["settled"] else None,
            "layout_p95_ms": during["p95"] if not during["settled"] else None,
            "layout_render_ms": during["render"] if not during["settled"] else None,
            "settle_ms": m["settleMs"], "layout_iterations": m["iterations"],
            "settled_fps": settled["fps"], "settled_p95_ms": settled["p95"], "settled_render_ms": settled["render"],
        }
    finally:
        browser.close()


def show(value):
    if isinstance(value, float):
        return f"{value:.1f}"
    return "" if value is None else str(value)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--renderer", choices=FLAGS, default="gpu")
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--graphs", default="compass,ore")
    parser.add_argument("--settle-cap", type=int, default=180, help="seconds to wait for any one step")
    args = parser.parse_args()
    port = free_port()
    server = subprocess.Popen(
        [sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1", "-d", str(WEB)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    origin = f"http://127.0.0.1:{port}"
    rows = []
    try:
        time.sleep(0.5)
        print("\t".join(COLUMNS), flush=True)
        with sync_playwright() as p:
            for graph in args.graphs.split(","):
                for run in range(1, args.runs + 1):
                    try:
                        row = {"graph": graph, "run": run, **measure(p, FLAGS[args.renderer], origin, graph, args.settle_cap)}
                    except Exception as error:
                        row = {"graph": graph, "run": run, "renderer": f"failed: {str(error).splitlines()[0][:120]}"}
                    rows.append(row)
                    print("\t".join(show(row.get(c)) for c in COLUMNS), flush=True)
    finally:
        server.terminate()
        server.wait()
    for graph in args.graphs.split(","):
        done = [r for r in rows if r["graph"] == graph and "first_frame_ms" in r]
        if not done:
            continue
        median = {c: statistics.median(v) if (v := [r[c] for r in done if r.get(c) is not None]) else None
                  for c in COLUMNS[3:]}
        print("\t".join([graph, "median", done[0]["renderer"]] + [show(median[c]) for c in COLUMNS[3:]]))


if __name__ == "__main__":
    main()
