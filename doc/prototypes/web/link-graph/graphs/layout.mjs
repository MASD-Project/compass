#!/usr/bin/env node
/*
Lays out an exported link graph once with ForceAtlas2 and writes each node's
position into it, as x and y columns, so the page draws it laid out.

It runs the same packages and settings the page's "Lay out again" runs:
graphology and graphology-layout-forceatlas2 at the versions of
vendor/package.json, ForceAtlas2's inferred settings with Barnes-Hut above
2,000 nodes and outbound attraction distribution, from positions seeded the
same way on every run. It iterates until the mean node moves less than
MOVEMENT of the layout's diagonal an iteration, over SETTLE checks of CHECK
iterations each, or until CAP iterations. The same input gives the same
output, and positions already in the input are ignored.

Usage:
  node layout.mjs --modules <dir with node_modules> <in.json[.gz]> [<out.json[.gz]>]

vendor/build.sh <scratch dir> leaves the packages in <scratch dir>/node_modules.
*/
import { createRequire } from 'node:module';
import { readFileSync, writeFileSync } from 'node:fs';
import { gzipSync, gunzipSync } from 'node:zlib';
import { join, resolve } from 'node:path';

const MOVEMENT = 5e-5;
const CHECK = 10;
const SETTLE = 3;
const CAP = 3000;
const PPN = 10;

const args = process.argv.slice(2);
const at = args.indexOf('--modules');
if (at < 0 || args.length < 3) {
    console.error('usage: layout.mjs --modules <dir with node_modules> <in.json[.gz]> [<out.json[.gz]>]');
    process.exit(2);
}
const modules = resolve(args[at + 1]);
const [input, output = input] = args.filter((_, i) => i !== at && i !== at + 1);
const require = createRequire(join(modules, 'node_modules', 'layout.cjs'));
const Graph = require('graphology');
const forceAtlas2 = require('graphology-layout-forceatlas2');
const iterate = require('graphology-layout-forceatlas2/iterate.js');
const helpers = require('graphology-layout-forceatlas2/helpers.js');

const gz = (path) => path.endsWith('.gz');
const raw = readFileSync(input);
const data = JSON.parse(gz(input) ? gunzipSync(raw) : raw);

const columns = data.node_columns.filter((c) => c !== 'x' && c !== 'y');
const width = columns.length;
const nodes = data.nodes.map((n) => n.slice(0, width));

const graph = new Graph({ type: 'directed', multi: false, allowSelfLoops: false });
let seed = 1;
const rng = () => {
    seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
};
nodes.forEach((_, i) => graph.addNode(i, { x: rng(), y: rng() }));
for (const [s, t] of data.edges) graph.addEdge(s, t);

const settings = {
    ...forceAtlas2.inferSettings(graph),
    barnesHutOptimize: graph.order > 2000,
    outboundAttractionDistribution: true,
};
const full = helpers.assign({}, require('graphology-layout-forceatlas2/defaults.js'), settings);
const matrices = helpers.graphToByteArrays(graph, () => 1);
const m = matrices.nodes;
const count = graph.order;

const snapshot = () => {
    const out = new Float64Array(count * 2);
    for (let i = 0; i < count; i += 1) {
        out[2 * i] = m[i * PPN];
        out[2 * i + 1] = m[i * PPN + 1];
    }
    return out;
};

const started = performance.now();
let iterations = 0;
let calm = 0;
let rate = Infinity;
let last = snapshot();
while (iterations < CAP && calm < SETTLE) {
    for (let k = 0; k < CHECK; k += 1) iterate(full, m, matrices.edges);
    iterations += CHECK;
    const now = snapshot();
    let moved = 0;
    let [x0, x1, y0, y1] = [Infinity, -Infinity, Infinity, -Infinity];
    for (let i = 0; i < count; i += 1) {
        const [x, y] = [now[2 * i], now[2 * i + 1]];
        moved += Math.hypot(x - last[2 * i], y - last[2 * i + 1]);
        if (x < x0) x0 = x; if (x > x1) x1 = x;
        if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    rate = moved / count / (Math.hypot(x1 - x0, y1 - y0) || 1) / CHECK;
    calm = rate < MOVEMENT ? calm + 1 : 0;
    last = now;
}
const seconds = (performance.now() - started) / 1000;

const round = (v) => Math.round(v * 10) / 10;
data.node_columns = [...columns, 'x', 'y'];
data.nodes = nodes.map((n, i) => [...n, round(m[i * PPN]), round(m[i * PPN + 1])]);
data.layout = {
    algorithm: `ForceAtlas2, graphology-layout-forceatlas2 ${require('graphology-layout-forceatlas2/package.json').version}`,
    settings,
    iterations,
    settled: calm >= SETTLE,
};
const text = Buffer.from(JSON.stringify(data));
writeFileSync(output, gz(output) ? gzipSync(text, { level: 9 }) : text);
console.log(`${count} nodes, ${data.edges.length} edges: ${iterations} iterations in ${seconds.toFixed(1)} s, `
    + `${calm >= SETTLE ? 'settled' : 'capped'} at ${rate.toExponential(2)} of the diagonal an iteration -> ${output}`);
