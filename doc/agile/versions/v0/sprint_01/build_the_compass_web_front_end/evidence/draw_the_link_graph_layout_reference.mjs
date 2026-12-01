// The reference the layout's tests pin: graphology-layout-forceatlas2 0.10.1's
// iterate.js over the fixtures of projects/compass.db/tests/ops_force_atlas2_tests.cpp,
// from the same seeds and with the same settings as compass.db's force_atlas2.
//
// usage: node draw_the_link_graph_layout_reference.mjs <directory>
//
// <directory> holds node_modules with graphology 0.26.0 and
// graphology-layout-forceatlas2 0.10.1 (npm install both there). Prints, per
// fixture, the FNV-1a 64 digest of every node's x then y as little-endian
// float32 bits, and the positions the tests check by tolerance.
import { createRequire } from 'node:module';
import { join, resolve } from 'node:path';

const require = createRequire(join(resolve(process.argv[2]), 'node_modules', 'x.cjs'));
const Graph = require('graphology');
const forceAtlas2 = require('graphology-layout-forceatlas2');
const iterate = require('graphology-layout-forceatlas2/iterate.js');
const helpers = require('graphology-layout-forceatlas2/helpers.js');
const defaults = require('graphology-layout-forceatlas2/defaults.js');
const PPN = 10;

function layoutOf(count, links) {
    const graph = new Graph({ type: 'directed', multi: false, allowSelfLoops: false });
    let seed = 1;
    const next = () => {
        seed = (seed + 0x6d2b79f5) | 0;
        let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
    for (let n = 0; n < count; n += 1) graph.addNode(n, { x: next(), y: next() });
    for (const [source, target] of links) graph.addEdge(source, target);
    const settings = helpers.assign({}, defaults, {
        ...forceAtlas2.inferSettings(graph),
        barnesHutOptimize: count > 2000,
        outboundAttractionDistribution: true,
    });
    const matrices = helpers.graphToByteArrays(graph, () => 1);
    return {
        count,
        nodes: matrices.nodes,
        iterate: (times) => {
            for (let k = 0; k < times; k += 1) iterate(settings, matrices.nodes, matrices.edges);
        },
    };
}

function digest({ count, nodes }) {
    const bytes = new Uint8Array(new Float32Array(2).buffer);
    const view = new DataView(bytes.buffer);
    let hash = 14695981039346656037n;
    for (let n = 0; n < count; n += 1) {
        view.setFloat32(0, nodes[n * PPN], true);
        view.setFloat32(4, nodes[n * PPN + 1], true);
        for (const b of bytes) hash = ((hash ^ BigInt(b)) * 1099511628211n) & 0xffffffffffffffffn;
    }
    return `0x${hash.toString(16).padStart(16, '0')}`;
}

const at = ({ nodes }, n) => `${n}: ${nodes[n * PPN]} ${nodes[n * PPN + 1]}`;

function ringWithChords(count) {
    const links = [];
    for (let n = 0; n < count; n += 1) links.push([n, (n + 1) % count]);
    for (let n = 0; n < Math.floor(count / 2); n += 5) links.push([n, n + Math.floor(count / 2)]);
    return links;
}

const sevenNodes = [[0, 1], [1, 2], [2, 0], [3, 0], [4, 3], [1, 5]];

const small = layoutOf(7, sevenNodes);
small.iterate(30);
console.log(`seven nodes, 30 iterations: ${digest(small)}`);
for (let n = 0; n < 7; n += 1) console.log(`  ${at(small, n)}`);

const large = layoutOf(2500, ringWithChords(2500));
large.iterate(5);
console.log(`ring of 2500 with chords, 5 iterations: ${digest(large)}`);
for (const n of [0, 1249, 2499]) console.log(`  ${at(large, n)}`);
large.iterate(45);
console.log(`ring of 2500 with chords, 50 iterations: ${digest(large)}`);

const [MOVEMENT, CHECK, SETTLE, CAP] = [5e-5, 10, 3, 3000];
const settling = layoutOf(7, sevenNodes);
const snapshot = () => Array.from({ length: 14 }, (_, i) => settling.nodes[(i >> 1) * PPN + (i & 1)]);
let [iterations, calm, last] = [0, 0, snapshot()];
while (iterations < CAP && calm < SETTLE) {
    settling.iterate(CHECK);
    iterations += CHECK;
    const now = snapshot();
    let moved = 0;
    let [x0, x1, y0, y1] = [Infinity, -Infinity, Infinity, -Infinity];
    for (let n = 0; n < 7; n += 1) {
        const [x, y] = [now[2 * n], now[2 * n + 1]];
        moved += Math.hypot(x - last[2 * n], y - last[2 * n + 1]);
        x0 = Math.min(x0, x);
        x1 = Math.max(x1, x);
        y0 = Math.min(y0, y);
        y1 = Math.max(y1, y);
    }
    const rate = moved / 7 / (Math.hypot(x1 - x0, y1 - y0) || 1) / CHECK;
    calm = rate < MOVEMENT ? calm + 1 : 0;
    last = now;
}
console.log(`seven nodes, at rest after ${iterations} iterations: ${digest(settling)}`);
for (const n of [0, 1]) console.log(`  ${at(settling, n)}`);
