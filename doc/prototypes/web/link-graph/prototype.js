'use strict';

const { Graph, Sigma, forceAtlas2, FA2Layout, assignLayoutChanges } = window.graphlib;

const READER = '../shell-and-reader/';

const GRAPHS = {
    compass: { file: 'graphs/compass.json', label: 'compass', reader: true },
    ore: { file: 'graphs/ore.json.gz', label: 'ore · ORE Studio', reader: false },
};

const ICONS = {
    search: '<circle cx="11" cy="11" r="7"/><path d="m20 20-4-4"/>',
    documents: '<path d="M14 3H6v18h12V7z"/><path d="M14 3v4h4M9 12h6M9 16h6"/>',
    sprint: '<rect x="3" y="4" width="5" height="16" rx="1"/><rect x="10" y="4" width="5" height="10" rx="1"/><rect x="17" y="4" width="4" height="13" rx="1"/>',
    testing: '<path d="M9 3h6M10 3v6l-5 9a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-9V3"/>',
    graph: '<circle cx="6" cy="6" r="2.5"/><circle cx="18" cy="8" r="2.5"/><circle cx="10" cy="18" r="2.5"/><path d="m8.2 7.2 7.5.6M7 8.4l2.2 7.2M16.5 10l-5 6"/>',
    agent: '<path d="M4 5h16v11H9l-5 4z"/><path d="M9 10h.01M12 10h.01M15 10h.01"/>',
};

const SCREENS = [
    { key: 'search', label: 'Search' },
    { key: 'documents', label: 'Documents' },
    { key: 'sprint', label: 'Sprint', later: true },
    { key: 'testing', label: 'Testing', later: true },
    { key: 'graph', label: 'Graph' },
    { key: 'agent', label: 'Agent', later: true },
];

/* Ten hues that hold on both palettes, given to the commonest types; the rest share OTHER. */
const PALETTE = ['#4e9cf5', '#f0883e', '#3fb950', '#a371f7', '#2dd4bf', '#f778ba', '#e3b341', '#f85149', '#79c0ff', '#56d364'];
const OTHER = '#8b949e';

const THEMES = {
    dark: { dim: '#2a2c33', edge: '#30363d', edgeDim: '#1d2026', edgeLit: '#58a6ff', label: '#e3e3e6', tip: '#26262b', tipLine: '#4a5568' },
    light: { dim: '#dcdfe4', edge: '#c3c8cf', edgeDim: '#eceef1', edgeLit: '#0b62c4', label: '#17191c', tip: '#ffffff', tipLine: '#9aa3ad' },
};

const SETTLE = { sampleMs: 250, rate: 0.002, samples: 4, capMs: 120000 };

/* How often the layout's positions reach the graph. Each update makes sigma reprocess every
   node and edge, about 45 ms on ORE Studio's graph, so updating on every iteration held the
   page near 20 frames a second and the worker to the main thread's pace. */
const LAYOUT_APPLY_MS = 200;

/* ForceAtlas2's supervisor, iterating in its worker without waiting for the graph, which takes
   the newest positions at most every LAYOUT_APPLY_MS. */
class PacedLayout extends FA2Layout {
    constructor(graph, params) {
        super(graph, params);
        this.applied = 0;
        this.iterations = 0;
    }

    handleMessage(event) {
        if (!this.running) return;
        this.matrices.nodes = new Float32Array(event.data.nodes);
        this.latest = this.matrices.nodes.slice();
        this.iterations += 1;
        const now = performance.now();
        if (now - this.applied >= LAYOUT_APPLY_MS) {
            assignLayoutChanges(this.graph, this.latest, null);
            this.applied = now;
        }
        this.askForIterations();
    }

    /* The worker holds the matrix while it iterates, so the last copy is what reaches the graph. */
    stop() {
        if (this.running && this.latest) assignLayoutChanges(this.graph, this.latest, null);
        return super.stop();
    }
}

const params = new URLSearchParams(location.search);
const state = {
    env: GRAPHS[params.get('env')] ? params.get('env') : 'compass',
    theme: params.get('theme') === 'light' ? 'light' : 'dark',
    q: params.get('q') || '',
    focus: params.get('focus') || '',
    hops: Math.min(4, Math.max(1, Number(params.get('hops')) || 1)),
    local: params.get('local') === '1',
    overlay: ['orphans', 'deadends', 'broken'].includes(params.get('overlay')) ? params.get('overlay') : 'none',
    size: params.get('size') === 'uniform' ? 'uniform' : 'inbound',
};

const metrics = { start: 0 };
const app = { state, metrics, ready: false, renders: [], renderCount: 0 };
window.linkGraph = app;

const escapeHtml = (text) => String(text)
    .replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

function html(strings, ...values) {
    return strings.reduce((out, s, i) => {
        const v = values[i - 1];
        const text = v && v.safe !== undefined ? v.safe : escapeHtml(v ?? '');
        return out + text + s;
    });
}
const raw = (text) => ({ safe: text });
const $ = (id) => document.getElementById(id);

function query(changes = {}) {
    const next = { ...state, ...changes };
    const out = new URLSearchParams();
    if (next.env !== 'compass') out.set('env', next.env);
    if (next.theme !== 'dark') out.set('theme', next.theme);
    if (next.q) out.set('q', next.q);
    if (next.focus) out.set('focus', next.focus);
    if (next.focus && next.local) out.set('local', '1');
    if (next.focus && next.local) out.set('hops', String(next.hops));
    if (next.overlay !== 'none') out.set('overlay', next.overlay);
    if (next.size !== 'inbound') out.set('size', next.size);
    return `?${out}`;
}

function remember() {
    history.replaceState(null, '', query());
}

async function loadJson(path) {
    const response = await fetch(path);
    if (!response.ok) throw new Error(`${response.status} ${path}`);
    if (!path.endsWith('.gz')) return response.json();
    const text = await new Response(response.body.pipeThrough(new DecompressionStream('gzip'))).text();
    return JSON.parse(text);
}

/* The reader prototype's snapshot index, when the page is served beside it. */
async function readerIndex() {
    try {
        const index = await loadJson(`${READER}snapshots/documents/index.json`);
        const views = new Map();
        for (const d of index) if (!views.has(d.org_id) || d.view === 'team') views.set(d.org_id, d.view);
        return views;
    } catch {
        return new Map();
    }
}

function rail() {
    $('rail').innerHTML = SCREENS.map((s) => {
        const href = s.key === 'graph' ? query() : `${READER}${s.key === 'search' ? '' : `?screen=${s.key}`}`;
        return html`<a href="${href}" ${raw(s.key === 'graph' ? 'aria-current="page"' : '')}>
          <svg viewBox="0 0 24 24" aria-hidden="true">${raw(ICONS[s.key])}</svg>${s.label}
          ${raw(s.later ? '<span class="later">later</span>' : '')}</a>`;
    }).join('');
}

function topBar(data) {
    const select = $('env');
    select.innerHTML = Object.entries(GRAPHS).map(([key, g]) =>
        html`<option value="${key}" ${raw(key === state.env ? 'selected' : '')}>${g.label}</option>`).join('');
    select.addEventListener('change', () => {
        location.href = query({ env: select.value, q: '', focus: '', local: false });
    });
    const from = data.source ? ` · from ${data.source.split(' ').pop().slice(0, 8)}` : '';
    $('synced').textContent = `synced ${data.synced_at.slice(0, 19)}Z · ${data.documents} documents${from}`;
}

function build(data) {
    const graph = new Graph({ type: 'directed', multi: false, allowSelfLoops: false });
    const [ID, TITLE, TYPE, TAGS, STATE, PATH, DEAD] = [0, 1, 2, 3, 4, 5, 6];
    const counts = new Map();
    for (const n of data.nodes) counts.set(n[TYPE], (counts.get(n[TYPE]) || 0) + 1);
    const ranked = [...counts.entries()].sort((a, b) => b[1] - a[1]);
    const colour = new Map(ranked.map(([t], i) => [t, PALETTE[i] ?? OTHER]));
    let seed = 1;
    const rng = () => {
        seed = (seed + 0x6d2b79f5) | 0;
        let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
    for (const n of data.nodes) {
        graph.addNode(n[ID], {
            label: n[TITLE] || n[PATH],
            kind: data.types[n[TYPE]] || 'untyped',
            colour: colour.get(n[TYPE]),
            tags: n[TAGS],
            state: n[STATE],
            path: n[PATH],
            dead: n[DEAD],
            x: rng(),
            y: rng(),
            size: 3,
        });
    }
    for (const [s, t, links] of data.edges) graph.addEdge(data.nodes[s][ID], data.nodes[t][ID], { links });
    const overlays = { orphans: new Set(), deadends: new Set(), broken: new Set() };
    graph.forEachNode((key, attrs) => {
        const inbound = graph.inDegree(key);
        const outbound = graph.outDegree(key);
        attrs.inbound = inbound;
        attrs.outbound = outbound;
        attrs.haystack = `${attrs.label}\n${attrs.path}\n${key}\n${attrs.tags.join(' ')}`.toLowerCase();
        if (inbound === 0 && outbound === 0) overlays.orphans.add(key);
        else if (outbound === 0) overlays.deadends.add(key);
        if (attrs.dead > 0) overlays.broken.add(key);
    });
    const legend = ranked.map(([t, n]) => ({ type: data.types[t] || 'untyped', n, colour: colour.get(t) }));
    return { graph, overlays, legend };
}

const view = { matches: null, local: null, hovered: null, neighbours: null };

function sizeOf(attrs) {
    return state.size === 'uniform' ? 2 : 1.5 + 1.2 * Math.log2(1 + attrs.inbound);
}

function overlaySet() {
    return app.model.overlays[state.overlay] ?? null;
}

function emphasised(key) {
    const overlay = overlaySet();
    return (!view.matches || view.matches.has(key)) && (!overlay || overlay.has(key));
}

function nodeReducer(key, data) {
    if (view.local && !view.local.has(key)) return { ...data, hidden: true };
    const theme = THEMES[state.theme];
    const out = { ...data, size: sizeOf(data) };
    let lit = emphasised(key);
    if (view.hovered) lit = key === view.hovered || view.neighbours.has(key);
    out.color = lit ? data.colour : theme.dim;
    out.zIndex = lit ? 1 : 0;
    if (view.matches && view.matches.has(key) && view.matches.size <= 40) out.forceLabel = true;
    if (key === view.hovered) out.forceLabel = true;
    if (key === state.focus) {
        out.highlighted = true;
        out.forceLabel = true;
        out.zIndex = 2;
        out.color = data.colour;
    }
    if (!lit && key !== state.focus) out.label = null;
    return out;
}

function edgeReducer(key, data) {
    const graph = app.model.graph;
    const s = graph.source(key);
    const t = graph.target(key);
    if (view.local && (!view.local.has(s) || !view.local.has(t))) return { ...data, hidden: true };
    const theme = THEMES[state.theme];
    if (view.hovered) {
        const lit = s === view.hovered || t === view.hovered;
        return { ...data, color: lit ? theme.edgeLit : theme.edgeDim, size: lit ? 1.5 : 0.5, zIndex: lit ? 1 : 0 };
    }
    if (view.matches || overlaySet()) {
        return { ...data, color: emphasised(s) && emphasised(t) ? theme.edge : theme.edgeDim, size: 0.5 };
    }
    return { ...data, color: theme.edge, size: 0.5 };
}

/* sigma's own hover box is white, which hides a light label; this one takes the palette. */
function drawHover(context, data, settings) {
    const theme = THEMES[state.theme];
    const size = settings.labelSize;
    context.font = `600 ${size}px ${settings.labelFont}`;
    const label = data.label || '';
    const width = context.measureText(label).width;
    const pad = 4;
    const x = data.x + data.size + 3;
    context.beginPath();
    context.arc(data.x, data.y, data.size + 2, 0, Math.PI * 2);
    context.fillStyle = theme.tip;
    context.fill();
    context.strokeStyle = theme.edgeLit;
    context.lineWidth = 1.5;
    context.stroke();
    if (!label) return;
    context.fillStyle = theme.tip;
    context.strokeStyle = theme.tipLine;
    context.lineWidth = 1;
    context.beginPath();
    context.roundRect(x, data.y - size / 2 - pad, width + pad * 2, size + pad * 2, 4);
    context.fill();
    context.stroke();
    context.fillStyle = theme.label;
    context.fillText(label, x + pad, data.y + size / 3);
}

function neighbourhood(centre, hops) {
    const graph = app.model.graph;
    const seen = new Set([centre]);
    let frontier = [centre];
    for (let depth = 0; depth < hops; depth += 1) {
        const next = [];
        for (const key of frontier) {
            graph.forEachNeighbor(key, (other) => {
                if (!seen.has(other)) {
                    seen.add(other);
                    next.push(other);
                }
            });
        }
        frontier = next;
    }
    return seen;
}

function fit(keys, duration = 500) {
    const points = [...keys].map((k) => app.sigma.getNodeDisplayData(k)).filter(Boolean);
    if (!points.length) return;
    const xs = points.map((p) => p.x);
    const ys = points.map((p) => p.y);
    const [x0, x1, y0, y1] = [Math.min(...xs), Math.max(...xs), Math.min(...ys), Math.max(...ys)];
    const ratio = Math.min(1.2, Math.max(0.04, 1.3 * Math.max(x1 - x0, y1 - y0)));
    app.sigma.getCamera().animate({ x: (x0 + x1) / 2, y: (y0 + y1) / 2, ratio }, { duration });
}

function plural(n, one, many = `${one}s`) {
    return `${n.toLocaleString('en')} ${n === 1 ? one : many}`;
}

function applySearch() {
    const needle = state.q.trim().toLowerCase();
    const graph = app.model.graph;
    view.matches = null;
    if (needle) {
        view.matches = new Set();
        graph.forEachNode((key, attrs) => {
            if (attrs.haystack.includes(needle)) view.matches.add(key);
        });
    }
    $('search-count').textContent = view.matches ? `${plural(view.matches.size, 'document')} match` : '';
    const shown = view.matches ? [...view.matches]
        .sort((a, b) => graph.getNodeAttribute(b, 'inbound') - graph.getNodeAttribute(a, 'inbound')).slice(0, 8) : [];
    $('matches').innerHTML = shown.map((key) => html`<li><a href="#" data-node="${key}" title="${graph.getNodeAttribute(key, 'path')}">${graph.getNodeAttribute(key, 'label')}</a></li>`).join('');
}

function applyLocal() {
    const has = state.focus && app.model.graph.hasNode(state.focus);
    view.local = has && state.local ? neighbourhood(state.focus, state.hops) : null;
    $('hops').value = String(state.hops);
    $('hops').disabled = !has;
    $('hops-out').textContent = plural(state.hops, 'hop');
    for (const a of $('local-seg').querySelectorAll('a')) {
        a.setAttribute('aria-pressed', String((a.dataset.local === 'local') === Boolean(view.local)));
    }
    $('local-centre').textContent = has
        ? `Centre: ${app.model.graph.getNodeAttribute(state.focus, 'label')}${view.local ? ` · ${plural(view.local.size, 'document')} within ${plural(state.hops, 'hop')}` : ''}`
        : 'Click a node to centre the local graph on it.';
}

function applyOverlay() {
    for (const a of $('overlay-seg').querySelectorAll('a')) a.setAttribute('aria-pressed', String(a.dataset.overlay === state.overlay));
    const { orphans, deadends, broken } = app.model.overlays;
    const text = {
        none: `${plural(orphans.size, 'orphan')}, ${plural(deadends.size, 'dead end')}, ${plural(broken.size, 'document')} with a broken link.`,
        orphans: `${plural(orphans.size, 'orphan')}: no link in or out.`,
        deadends: `${plural(deadends.size, 'dead end')}: linked to, linking to nothing.`,
        broken: `${plural(broken.size, 'document')} with an id: link that no document of the environment holds.`,
    };
    $('overlay-count').textContent = text[state.overlay];
    for (const a of $('size-seg').querySelectorAll('a')) a.setAttribute('aria-pressed', String(a.dataset.size === state.size));
}

function selectedCard() {
    const box = $('selected');
    const graph = app.model.graph;
    if (!state.focus || !graph.hasNode(state.focus)) {
        box.hidden = true;
        return;
    }
    const a = graph.getNodeAttributes(state.focus);
    const readerView = app.reader.get(state.focus);
    const open = readerView
        ? html`<a class="open" id="open-doc" href="${readerUrl(state.focus, readerView)}">Open in the reader</a>`
        : html`<p class="hint" id="no-snapshot">${GRAPHS[state.env].reader
            ? 'The reader prototype holds no snapshot of this document.'
            : 'The reader prototype holds snapshots of compass only.'} Its path is above.</p>`;
    box.hidden = false;
    box.innerHTML = html`<h2 class="micro">Document</h2><div class="doc-card">
        <div class="meta"><span class="chip type">${a.kind}</span>${raw(a.state ? html`<span class="chip">${a.state}</span>` : '')}</div>
        <h3>${a.label}</h3>
        <div class="path">${a.path}</div>
        <div class="meta"><span>${plural(a.inbound, 'document')} link here</span><span>links to ${plural(a.outbound, 'document')}</span>${raw(a.dead ? html`<span>${plural(a.dead, 'dead link')}</span>` : '')}</div>
        ${raw(a.tags.length ? html`<div class="meta">${raw(a.tags.map((t) => html`<span class="chip">${t}</span>`).join(''))}</div>` : '')}
        <div class="path">:ID: ${state.focus}</div>
        ${raw(open)}</div>`;
}

function legend() {
    const items = app.model.legend;
    const named = items.filter((l) => l.colour !== OTHER);
    const rest = items.filter((l) => l.colour === OTHER);
    const rows = named.map((l) => html`<li><span class="swatch" style="background:${l.colour}"></span>${l.type}<span class="n">${l.n}</span></li>`);
    if (rest.length) {
        const n = rest.reduce((sum, l) => sum + l.n, 0);
        rows.push(html`<li title="${rest.map((l) => `${l.type} ${l.n}`).join(', ')}"><span class="swatch" style="background:${OTHER}"></span>${plural(rest.length, 'other type')}<span class="n">${n}</span></li>`);
    }
    $('legend').innerHTML = rows.join('');
}

function protoBar() {
    const m = metrics;
    const parts = [html`<span class="who">Prototype</span>`];
    const seg = (label, key, options) => html`<span class="seg"><span>${label}</span>${raw(options.map(([value, name]) =>
        html`<a href="${query({ [key]: value, ...(key === 'env' ? { q: '', focus: '', local: false } : {}) })}" aria-pressed="${String(state[key] === value)}">${name}</a>`).join(''))}</span>`;
    parts.push(seg('Graph', 'env', [['compass', 'compass'], ['ore', 'ORE Studio']]));
    parts.push(seg('Theme', 'theme', [['dark', 'dark'], ['light', 'light']]));
    const g = app.model?.graph;
    if (g) parts.push(html`<span class="note" id="counts">${plural(g.order, 'node')}, ${plural(g.size, 'edge')}</span>`);
    if (m.firstFrameMs) parts.push(html`<span class="note" id="first-frame">first frame ${Math.round(m.firstFrameMs)} ms</span>`);
    parts.push(html`<span class="note" id="settle">${m.settleMs ? `layout settled in ${(m.settleMs / 1000).toFixed(1)} s` : 'laying out'}</span>`);
    parts.push(html`<span class="note faint" id="renderer">${m.renderer ?? ''}</span>`);
    $('proto-bar').innerHTML = parts.join('');
}

function layoutState() {
    $('layout-state').textContent = metrics.settleMs
        ? `ForceAtlas2 settled in ${(metrics.settleMs / 1000).toFixed(1)} s and stopped.`
        : 'ForceAtlas2 is running in a web worker.';
}

function refresh() {
    applySearch();
    applyLocal();
    applyOverlay();
    selectedCard();
    remember();
    rail();
    app.sigma.refresh({ skipIndexation: true });
}

function select(key, { zoom } = {}) {
    state.focus = key;
    refresh();
    if (key && zoom) fit(view.local ?? [key, ...app.model.graph.neighbors(key)]);
}

function readerUrl(key, readerView) {
    const out = new URLSearchParams({ screen: 'doc', id: key });
    if (readerView !== 'team') out.set('view', readerView);
    if (state.theme !== 'dark') out.set('theme', state.theme);
    return `${READER}?${out}`;
}

function openDocument(key) {
    const readerView = app.reader.get(key);
    if (readerView) location.href = readerUrl(key, readerView);
}

function startLayout() {
    const graph = app.model.graph;
    app.layout?.kill();
    metrics.settleMs = 0;
    const settings = { ...forceAtlas2.inferSettings(graph), barnesHutOptimize: graph.order > 2000, outboundAttractionDistribution: true };
    metrics.layoutSettings = settings;
    const layout = new PacedLayout(graph, { settings });
    app.layout = layout;
    const started = performance.now();
    metrics.layoutStartMs = started;
    let last = null;
    let calm = 0;
    const sample = () => {
        if (app.layout !== layout) return;
        const xs = new Float64Array(graph.order);
        const ys = new Float64Array(graph.order);
        let i = 0;
        let [x0, x1, y0, y1] = [Infinity, -Infinity, Infinity, -Infinity];
        graph.forEachNode((_, a) => {
            xs[i] = a.x; ys[i] = a.y; i += 1;
            if (a.x < x0) x0 = a.x; if (a.x > x1) x1 = a.x;
            if (a.y < y0) y0 = a.y; if (a.y > y1) y1 = a.y;
        });
        if (last) {
            let moved = 0;
            for (let k = 0; k < xs.length; k += 1) moved += Math.hypot(xs[k] - last.xs[k], ys[k] - last.ys[k]);
            const diagonal = Math.hypot(x1 - x0, y1 - y0) || 1;
            const rate = (moved / xs.length / diagonal) * (1000 / SETTLE.sampleMs);
            metrics.movement = rate;
            (metrics.trace ??= []).push([Math.round(performance.now() - started), Number(rate.toPrecision(3))]);
            calm = rate < SETTLE.rate ? calm + 1 : 0;
        }
        last = { xs, ys };
        const elapsed = performance.now() - started;
        if (calm >= SETTLE.samples || elapsed > SETTLE.capMs) {
            layout.stop();
            metrics.settleMs = elapsed;
            metrics.iterations = layout.iterations;
            metrics.settleCapped = elapsed > SETTLE.capMs;
            layoutState();
            protoBar();
            if (view.local) fit(view.local, 300);
            return;
        }
        setTimeout(sample, SETTLE.sampleMs);
    };
    layout.start();
    layoutState();
    setTimeout(sample, SETTLE.sampleMs);
}

function wire() {
    const input = $('search');
    input.value = state.q;
    let timer = 0;
    input.addEventListener('input', () => {
        clearTimeout(timer);
        timer = setTimeout(() => { state.q = input.value; refresh(); }, 120);
    });
    input.addEventListener('keydown', (e) => {
        if (e.key !== 'Enter') return;
        state.q = input.value;
        refresh();
        const first = $('matches').querySelector('a');
        if (first) select(first.dataset.node, { zoom: true });
    });
    $('matches').addEventListener('click', (e) => {
        const a = e.target.closest('a[data-node]');
        if (!a) return;
        e.preventDefault();
        select(a.dataset.node, { zoom: true });
    });
    $('hops').addEventListener('input', () => {
        state.hops = Number($('hops').value);
        state.local = Boolean(state.focus);
        refresh();
        if (view.local) fit(view.local);
    });
    const segs = [['local-seg', 'local'], ['overlay-seg', 'overlay'], ['size-seg', 'size']];
    for (const [id, key] of segs) {
        $(id).addEventListener('click', (e) => {
            const a = e.target.closest('a');
            if (!a) return;
            e.preventDefault();
            const value = a.dataset[key];
            if (key === 'local') {
                if (!state.focus) return;
                state.local = value === 'local';
            } else {
                state[key] = value;
            }
            refresh();
            if (key === 'local') fit(view.local ?? app.model.graph.nodes(), 400);
        });
    }
    $('relayout').addEventListener('click', () => {
        startLayout();
        protoBar();
    });
    const s = app.sigma;
    s.on('clickNode', ({ node }) => select(node));
    s.on('doubleClickNode', (e) => {
        e.preventSigmaDefault();
        openDocument(e.node);
    });
    s.on('enterNode', ({ node }) => {
        view.hovered = node;
        view.neighbours = new Set(app.model.graph.neighbors(node));
        s.refresh({ skipIndexation: true });
    });
    s.on('leaveNode', () => {
        view.hovered = null;
        view.neighbours = null;
        s.refresh({ skipIndexation: true });
    });
    document.addEventListener('keydown', (e) => {
        if (e.key === 'Escape' && document.activeElement !== input) {
            state.local = false;
            select('');
        }
    });
}

function rendererName() {
    const canvas = app.sigma.getCanvases().nodes;
    const gl = canvas.getContext('webgl2') ?? canvas.getContext('webgl');
    const info = gl.getExtension('WEBGL_debug_renderer_info');
    return info ? gl.getParameter(info.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER);
}

async function main() {
    document.documentElement.dataset.theme = state.theme;
    rail();
    if (location.protocol === 'file:') {
        $('loading').innerHTML = html`<div class="empty"><h1>Serve this folder to open the prototype</h1>
          <p class="muted">The page reads its exported graphs with fetch, which a browser refuses from a file. Serve the web prototypes' folder, so the graph can open documents in the reader beside it:</p>
          <pre class="card mono" style="padding: 1rem">python3 -m http.server -d doc/prototypes/web 8000</pre></div>`;
        protoBar();
        return;
    }
    const t0 = performance.now();
    metrics.scriptMs = t0;
    const [data, reader] = await Promise.all([loadJson(GRAPHS[state.env].file), readerIndex()]);
    metrics.fetchMs = performance.now() - t0;
    app.reader = GRAPHS[state.env].reader ? reader : new Map();
    topBar(data);
    const t1 = performance.now();
    app.model = build(data);
    metrics.buildMs = performance.now() - t1;
    legend();
    let renderStart = 0;
    const t2 = performance.now();
    app.sigma = new Sigma(app.model.graph, $('stage'), {
        nodeReducer,
        edgeReducer,
        renderEdgeLabels: false,
        labelFont: "'Inter', -apple-system, 'Segoe UI', Roboto, Helvetica, Arial, sans-serif",
        labelSize: 12,
        labelDensity: 0.35,
        labelGridCellSize: 120,
        labelRenderedSizeThreshold: 7,
        labelColor: { color: THEMES[state.theme].label },
        defaultDrawNodeHover: drawHover,
        zIndex: true,
    });
    metrics.sigmaMs = performance.now() - t2;
    app.sigma.on('beforeRender', () => { renderStart = performance.now(); });
    app.sigma.on('afterRender', () => {
        app.renders.push(performance.now() - renderStart);
        app.renderCount += 1;
        if (app.renders.length > 600) app.renders.shift();
    });
    requestAnimationFrame(() => {
        metrics.firstFrameMs = performance.now();
        protoBar();
    });
    metrics.renderer = rendererName();
    $('loading').hidden = true;
    wire();
    refresh();
    if (state.focus && state.local && view.local) fit(view.local, 0);
    startLayout();
    protoBar();
    app.ready = true;
    document.body.dataset.ready = 'true';
}

main().catch((error) => {
    $('loading').textContent = `The graph did not load: ${error.message}`;
    document.body.dataset.ready = 'error';
    throw error;
});
