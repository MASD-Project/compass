'use strict';

const READER = '../shell-and-reader/';
const SNAPSHOTS = 'snapshots';
const ENV = 'compass';

const ICONS = {
    search: '<circle cx="11" cy="11" r="7"/><path d="m20 20-4-4"/>',
    documents: '<path d="M14 3H6v18h12V7z"/><path d="M14 3v4h4M9 12h6M9 16h6"/>',
    sprint: '<rect x="3" y="4" width="5" height="16" rx="1"/><rect x="10" y="4" width="5" height="10" rx="1"/><rect x="17" y="4" width="4" height="13" rx="1"/>',
    testing: '<path d="M9 3h6M10 3v6l-5 9a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-9V3"/>',
    graph: '<circle cx="6" cy="6" r="2.5"/><circle cx="18" cy="8" r="2.5"/><circle cx="10" cy="18" r="2.5"/><path d="m8.2 7.2 7.5.6M7 8.4l2.2 7.2M16.5 10l-5 6"/>',
    agent: '<path d="M4 5h16v11H9l-5 4z"/><path d="M9 10h.01M12 10h.01M15 10h.01"/>',
};

const RAIL = [
    { key: 'search', label: 'Search', href: READER },
    { key: 'documents', label: 'Documents', href: `${READER}?screen=documents` },
    { key: 'sprint', label: 'Sprint', screen: 'board' },
    { key: 'testing', label: 'Testing', screen: 'testing' },
    { key: 'graph', label: 'Graph', href: '../link-graph/' },
    { key: 'agent', label: 'Agent', href: '../agent-panel/' },
];

/* Every screen, the rail entry it lights and the sprint tab it sits under. */
const SCREENS = {
    board: { rail: 'sprint', tab: 'board', label: 'Board' },
    charts: { rail: 'sprint', tab: 'charts', label: 'Charts' },
    backlog: { rail: 'sprint', tab: 'backlog', label: 'Backlog' },
    story: { rail: 'sprint', label: 'Story' },
    task: { rail: 'sprint', label: 'Task' },
    doc: { rail: 'sprint', label: 'Document' },
    testing: { rail: 'testing', label: 'Testing' },
    scenario: { rail: 'testing', label: 'Scenario' },
};
const SPRINT_TABS = ['board', 'charts', 'backlog'];

/* compass's task states in ORE Studio's order; DISCOVERED sits in the Backlog column, as on ores.web. */
const STATES = ['DISCOVERED', 'BACKLOG', 'STARTED', 'BLOCKED', 'DONE', 'ABANDONED', 'UNKNOWN'];
const COLUMNS = ['BACKLOG', 'STARTED', 'BLOCKED', 'DONE', 'ABANDONED'];
const OUTCOMES = [
    { key: 'pass', label: 'Pass' },
    { key: 'fail', label: 'Fail' },
    { key: 'blocked', label: 'Blocked' },
    { key: 'skipped', label: 'Skip' },
];
const SCENARIO_STATE = {
    untested: 'Untested',
    failed: 'Failed',
    passed: 'Passed',
    changed: 'Changed since its last run',
};
const IMAGE_TYPES = ['image/png', 'image/jpeg', 'image/gif', 'image/webp'];

const params = new URLSearchParams(location.search);
const state = {
    screen: SCREENS[params.get('screen')] ? params.get('screen') : 'board',
    id: params.get('id') || '',
    tab: params.get('tab') || '',
    q: params.get('q') || '',
    run: params.get('run') || '',
    theme: params.get('theme') === 'light' ? 'light' : 'dark',
};
document.documentElement.dataset.theme = state.theme;

/* What the browser check reads. */
const app = { state, ready: false, requests: [], live: null };
window.sprintAndTesting = app;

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
const pane = $('pane');

function url(changes = {}, hash = '') {
    const keep = !changes.screen || changes.screen === state.screen ? state : { screen: state.screen, theme: state.theme };
    const next = { ...keep, ...changes };
    const out = new URLSearchParams();
    if (next.screen !== 'board') out.set('screen', next.screen);
    for (const k of ['id', 'tab', 'q', 'run']) if (next[k]) out.set(k, next[k]);
    if (next.theme !== 'dark') out.set('theme', next.theme);
    const query = out.toString();
    return `${query ? `?${query}` : location.pathname.replace(/.*\//, '') || './'}${hash ? `#${hash}` : ''}`;
}

const cache = new Map();
function load(path) {
    if (!cache.has(path)) {
        cache.set(path, fetch(`${SNAPSHOTS}/${path}`).then((r) => {
            if (!r.ok) throw new Error(`${r.status} ${path}`);
            return r.json();
        }));
    }
    return cache.get(path);
}
const route = (path) => load(`v1/${ENV}/${path}`);

const short = (title) => String(title).replace(/^(Story|Task|Test Scenario|Capture|Sprint):\s*/, '');
const stateTag = (s) => html`<span class="state ${String(s).toLowerCase()}">${String(s).toLowerCase()}</span>`;
const scenarioTag = (s) => html`<span class="state ${s}" title="${SCENARIO_STATE[s] || s}">${s}</span>`;
const outcomeTag = (o) => (o ? html`<span class="state ${o}">${o}</span>` : '<span class="state pending">not marked</span>');
const when = (iso) => (iso ? iso.replace('T', ' ').replace(/:\d\dZ$/, ' UTC') : '');

/* Where a document opens: this prototype's own views for the sprint's types, the reader for the rest. */
let mine = new Map();
let inReader = new Set();
function docHref(id) {
    const key = String(id).toUpperCase();
    const d = mine.get(key);
    if (d) {
        const screen = { story: 'story', task: 'task', test_scenario: 'scenario' }[d.type] || 'doc';
        return url({ screen, id: key, tab: '', q: '', run: '' });
    }
    if (inReader.has(key)) {
        const theme = state.theme === 'dark' ? '' : `&theme=${state.theme}`;
        return `${READER}?screen=doc&id=${key}${theme}`;
    }
    return null;
}

/* Org rendering as the shell and reader prototype does it: uniorg parses, links take the targets
   compass resolved, and the sanitiser removes anything that could run. */
const { unified, uniorgParse, uniorg2rehype, rehypeSanitize, defaultSchema, rehypeStringify } = window.uniorg;
const SCHEMA = {
    ...defaultSchema,
    attributes: {
        ...defaultSchema.attributes,
        span: [...(defaultSchema.attributes.span || []), ['className', 'unresolved'], 'title'],
        pre: [...(defaultSchema.attributes.pre || []), ['className', 'raw-html']],
    },
};
const INTERNAL = /^(id|file|proj):/i;

function walk(node, visit, parent) {
    visit(node, parent);
    if (node.children) for (const child of [...node.children]) walk(child, visit, node);
}

function renderOrg(text, response, shift = 1) {
    const links = new Map(response.links.map((l) => [l.written, l.target]));
    const resolve = () => (tree) => walk(tree, (node, parent) => {
        if (node.type === 'raw') {
            Object.assign(node, { type: 'element', tagName: 'code', properties: {}, children: [{ type: 'text', value: node.value }] });
            delete node.value;
            return;
        }
        if (node.type !== 'element') return;
        if (/^h[1-5]$/.test(node.tagName)) node.tagName = `h${Math.min(6, Number(node.tagName[1]) + shift)}`;
        const href = node.properties.href;
        if (node.tagName === 'a' && typeof href === 'string' && INTERNAL.test(href)) {
            const target = links.get(href);
            const to = target && docHref(target.org_id);
            if (to) node.properties = { href: to, title: target.title };
            else {
                node.tagName = 'span';
                node.properties = { className: ['unresolved'], title: target ? `${target.title} is in neither snapshot` : `${href} is not in the view` };
            }
        }
        if (node.tagName === 'img') {
            Object.assign(node, { tagName: 'span', properties: { className: ['unresolved'] }, children: [{ type: 'text', value: `image ${node.properties.src}` }] });
        }
    });
    const processor = unified().use(uniorgParse).use(uniorg2rehype).use(resolve)
        .use(rehypeSanitize, SCHEMA).use(rehypeStringify);
    return String(processor.processSync(text));
}

function stripHeader(body) {
    const text = body.replace(/^﻿/, '').replace(/^:PROPERTIES:\r?\n(?:.*\r?\n)*?:END:\r?\n/, '');
    const lines = text.split('\n');
    let at = 0;
    while (at < lines.length && (/^#\+[A-Za-z_][\w-]*:/.test(lines[at]) || lines[at].trim() === '')) at += 1;
    return lines.slice(at).join('\n');
}

function headers(body) {
    const out = {};
    for (const m of body.matchAll(/^#\+(\w+):[ \t]*(.*)$/gm)) out[m[1].toLowerCase()] = m[2].trim();
    return out;
}

/* A top-level section's body, without its heading. */
function section(body, name) {
    const m = new RegExp(`^\\* ${name}[ \\t]*$([\\s\\S]*?)(?=^\\* |(?![\\s\\S]))`, 'm').exec(body);
    return m ? m[1].trim() : '';
}

/* The * Status table of a document as field and value pairs, the value still org. */
function statusFields(body) {
    const out = [];
    for (const line of section(body, 'Status').split('\n')) {
        if (!line.startsWith('|') || line.startsWith('|-')) continue;
        const cells = line.slice(1, line.lastIndexOf('|')).split('|').map((c) => c.trim());
        if (cells[0] === 'Field') continue;
        out.push(cells);
    }
    return out;
}

/* A story's * Tasks table rows by task :ID:, for their start and end. */
function taskRows(body) {
    const rows = new Map();
    for (const line of section(body, 'Tasks').split('\n')) {
        const id = /\[\[id:([0-9A-Fa-f-]+)\]/.exec(line);
        if (!id) continue;
        const cells = line.slice(1, line.lastIndexOf('|')).split('|').map((c) => c.trim());
        rows.set(id[1].toUpperCase(), { start: cells[2] || '', end: cells[3] || '' });
    }
    return rows;
}

const inline = (text, response) => renderOrg(text, response).replace(/^<p>|<\/p>\s*$/g, '');

/* ---------- The shell ---------- */

async function shell() {
    const env = await load('environments.json');
    $('env').innerHTML = env.environments.map((e) => html`<option ${raw(e.name === ENV ? 'selected' : 'disabled')}>${e.name}${e.name === ENV ? '' : ' (no snapshot)'}</option>`).join('');
    const current = SCREENS[state.screen].rail;
    $('rail').innerHTML = RAIL.map((s) => html`<a href="${s.screen ? url({ screen: s.screen, id: '', tab: '', q: '', run: '' }) : s.href}" ${raw(s.key === current ? 'aria-current="page"' : '')}>
          <svg viewBox="0 0 24 24" aria-hidden="true">${raw(ICONS[s.key])}</svg>${s.label}</a>`).join('');
    const sprint = await route('sprint.json');
    $('synced').textContent = `synced ${when(sprint.synced_at)}`;
}

function protoBar() {
    const seg = (label, items) => html`<span class="seg"><span>${label}</span>${raw(items.map(([text, href, on]) =>
        html`<a href="${href}" aria-pressed="${on ? 'true' : 'false'}">${text}</a>`).join(''))}</span>`;
    const screens = [
        ['Board', url({ screen: 'board', id: '', tab: '', run: '' }), state.screen === 'board'],
        ['Charts', url({ screen: 'charts', id: '', tab: '', run: '' }), state.screen === 'charts'],
        ['Backlog', url({ screen: 'backlog', id: '', tab: '', run: '' }), state.screen === 'backlog'],
        ['Story', url({ screen: 'story', id: 'D8019709-7EF9-43E0-AC64-85DB34A078BE', tab: '', run: '' }), state.screen === 'story'],
        ['Task', url({ screen: 'task', id: '5E34E2ED-23FF-459F-96D5-E3291C34B0C2', tab: '', run: '' }), state.screen === 'task'],
        ['Testing', url({ screen: 'testing', id: '', tab: '', run: '' }), state.screen === 'testing'],
        ['Report', url({ screen: 'scenario', id: 'DE112DEB-66AE-4A3B-BDA3-9B547C2D4B66', tab: 'report', run: '' }), state.screen === 'scenario' && state.tab !== 'steps'],
        ['Runner', url({ screen: 'scenario', id: 'DE112DEB-66AE-4A3B-BDA3-9B547C2D4B66', tab: 'steps', run: 'new' }), state.screen === 'scenario' && state.tab === 'steps'],
    ];
    $('proto-bar').innerHTML = html`<span class="who">Prototype</span>
      ${raw(seg('Screen', screens))}
      ${raw(seg('Theme', [['Dark', url({ theme: 'dark' }), state.theme === 'dark'], ['Light', url({ theme: 'light' }), state.theme === 'light']]))}
      <span class="note">Snapshots of <span class="mono">compass</span>; nothing is sent anywhere.</span>`;
}

function sprintTabs() {
    return html`<nav class="tabs" aria-label="Sprint views">${raw(SPRINT_TABS.map((t) =>
        html`<a href="${url({ screen: t, id: '', tab: '', run: '' })}" ${raw(state.screen === t ? 'aria-current="page"' : '')}>${SCREENS[t].label}</a>`).join(''))}</nav>`;
}

async function sprintHeadline() {
    const charts = await route('sprint/charts.json');
    const s = charts.sprint;
    const day = charts.per_day.findIndex((d) => d.date === charts.today) + 1;
    return html`<div class="headline">
        <select aria-label="Sprint"><option>${s.title}</option></select>
        <h1>${s.title}</h1>${raw(stateTag(s.state))}
        <span class="muted">${day ? `Day ${day}` : ''}${s.start_date ? `, started ${s.start_date}` : ''}${s.end_date ? `, ends ${s.end_date}` : ', no end date'}</span>
        <a class="faint" href="${docHref(s.org_id) || '#'}">Open the sprint's page</a>
      </div>`;
}

/* ---------- Board ---------- */

async function board() {
    const [sprint, testing] = await Promise.all([route('sprint.json'), route('testing.json')]);
    const scenarios = new Map(testing.stories.map((s) => [s.org_id, s]));
    const tasks = sprint.stories.flatMap((s) => s.tasks);
    const done = tasks.filter((t) => t.state === 'DONE').length;
    const count = (st) => sprint.stories.filter((s) => s.story.state === st).length;
    const needle = state.q.toLowerCase();
    const shown = sprint.stories.filter((s) => !needle
        || [s.story.title, s.story.path, ...s.tasks.map((t) => t.title)].some((v) => v.toLowerCase().includes(needle)));
    const extra = [...new Set(sprint.stories.map((s) => s.story.state))].filter((st) => !COLUMNS.includes(st) && st !== 'DISCOVERED');
    const column = (st) => {
        const cards = shown.filter((s) => (s.story.state === 'DISCOVERED' ? 'BACKLOG' : s.story.state) === st);
        return html`<section class="column" aria-label="${st}">
          <header>${raw(stateTag(st))}<span class="faint">${cards.length}</span></header>
          ${raw(cards.length ? cards.map((s) => card(s, scenarios.get(s.story.org_id))).join('') : '<div class="empty">Nothing here</div>')}
        </section>`;
    };
    pane.innerHTML = html`<div class="page">
      ${raw(await sprintHeadline())}
      ${raw(sprintTabs())}
      <div class="tiles">
        <div class="tile"><div class="micro">Stories</div><div class="value">${sprint.stories.length}</div></div>
        <div class="tile"><div class="micro">In flight</div><div class="value">${count('STARTED')}</div></div>
        <div class="tile"><div class="micro">Blocked</div><div class="value">${count('BLOCKED')}</div></div>
        <div class="tile"><div class="micro">Tasks done</div><div class="value">${done}/${tasks.length}</div><div class="sub">${Math.round((100 * done) / tasks.length)}%</div></div>
      </div>
      <form class="filters" id="filter" role="search">
        <input id="q" name="q" type="search" value="${state.q}" placeholder="Search stories and tasks" aria-label="Search the board">
        ${raw(state.q ? html`<a class="ghost" href="${url({ q: '' })}">Clear</a><span class="faint">${shown.length} of ${sprint.stories.length} stories</span>` : '')}
      </form>
      <div class="board">${raw([...COLUMNS, ...extra].map(column).join(''))}</div>
    </div>`;
    $('filter').addEventListener('submit', (e) => {
        e.preventDefault();
        location.search = url({ q: $('q').value.trim() }).replace(/^[^?]*/, '');
    });
}

function card(s, testing) {
    const done = s.tasks.filter((t) => t.state === 'DONE').length;
    const total = s.tasks.length;
    const scenarios = testing ? testing.scenarios : [];
    const need = scenarios.filter((sc) => sc.state !== 'passed').length;
    return html`<a class="story-card" href="${url({ screen: 'story', id: s.story.org_id, q: '' })}">
      <span class="title">${short(s.story.title)}</span>
      <div class="progress" role="img" aria-label="${done} of ${total} tasks done"><span style="width:${total ? (100 * done) / total : 0}%"></span></div>
      <span class="facts"><span>${total} task${total === 1 ? '' : 's'}, ${done} done</span>
        ${raw(scenarios.length ? html`<span class="chip" title="Test scenarios">${scenarios.length} scenario${scenarios.length === 1 ? '' : 's'}${need ? `, ${need} to test` : ', tested'}</span>` : '')}
        ${raw(testing && testing.open_notes ? html`<span class="chip">${testing.open_notes} open notes</span>` : '')}</span>
    </a>`;
}

/* ---------- Charts ---------- */

const W = 560;
const H = 230;
const M = { t: 16, r: 12, b: 26, l: 34 };
const IW = W - M.l - M.r;
const IH = H - M.t - M.b;

function niceMax(v) {
    if (v <= 5) return Math.max(1, v);
    const step = 10 ** Math.floor(Math.log10(v));
    for (const k of [1, 2, 2.5, 5, 10]) if (k * step >= v) return k * step;
    return v;
}

function yAxis(max) {
    const ticks = max <= 5 ? Array.from({ length: max + 1 }, (_, i) => i) : [0, max / 2, max];
    return ticks.map((v) => {
        const y = M.t + IH - (IH * v) / max;
        return `<line class="grid" x1="${M.l}" x2="${W - M.r}" y1="${y}" y2="${y}"/><text x="${M.l - 6}" y="${y + 3.5}" text-anchor="end">${v.toLocaleString('en')}</text>`;
    }).join('');
}

/* Columns with a 4px rounded top and a square base; a hit area the full slot high carries the tooltip. */
function columns(points, { labelEvery = 1, valueLabels = true } = {}) {
    const max = niceMax(Math.max(1, ...points.map((p) => p.value)));
    const slot = IW / points.length;
    const bw = Math.min(24, Math.max(2, slot - 2));
    const r = Math.min(4, bw / 2);
    const marks = points.map((p, i) => {
        const x = M.l + i * slot + (slot - bw) / 2;
        const h = (IH * p.value) / max;
        const y = M.t + IH - h;
        const path = h <= 0 ? '' : h < r
            ? `<rect class="mark" x="${x}" y="${y}" width="${bw}" height="${h}"/>`
            : `<path class="mark${p.future ? ' future' : ''}" d="M${x},${M.t + IH}V${y + r}q0,-${r} ${r},-${r}h${bw - 2 * r}q${r},0 ${r},${r}V${M.t + IH}z"/>`;
        const future = p.future ? `<rect class="mark future" x="${x}" y="${M.t + IH - 6}" width="${bw}" height="6"/>` : '';
        const label = i % labelEvery === 0 || i === points.length - 1
            ? `<text x="${x + bw / 2}" y="${H - 8}" text-anchor="middle">${escapeHtml(p.label)}</text>` : '';
        const value = valueLabels && p.value > 0 ? `<text class="value" x="${x + bw / 2}" y="${y - 4}" text-anchor="middle">${p.value}</text>` : '';
        return `<rect class="hit" data-tip="${escapeHtml(p.tip)}" x="${M.l + i * slot}" y="${M.t}" width="${slot}" height="${IH}"/>${path}${future}${label}${value}`;
    }).join('');
    return `<svg viewBox="0 0 ${W} ${H}" role="img">${yAxis(max)}<line class="base" x1="${M.l}" x2="${W - M.r}" y1="${M.t + IH}" y2="${M.t + IH}"/>${marks}</svg>`;
}

const dayMs = 86400000;
const t = (d) => Date.parse(`${d}T00:00:00Z`);
const mmdd = (d) => d.slice(5);

/* The burn-up: done tasks as a step line over the sprint's days, against the scope as a dashed line. */
function burnup(c) {
    const first = c.sprint.start_date || c.burnup[0]?.date;
    const last = c.per_day.length ? c.per_day[c.per_day.length - 1].date : c.burnup[c.burnup.length - 1]?.date;
    if (!first || !c.burnup.length) return '<p class="hint">No task has a finish date yet.</p>';
    const max = niceMax(Math.max(c.scope, ...c.burnup.map((p) => p.done)));
    const span = Math.max(dayMs, t(last) - t(first));
    const x = (d) => M.l + (IW * (t(d) - t(first))) / span;
    const y = (v) => M.t + IH - (IH * v) / max;
    const daysAll = [];
    for (let d = t(first); d <= t(last); d += dayMs) daysAll.push(new Date(d).toISOString().slice(0, 10));
    let running = 0;
    const byDay = new Map(c.burnup.map((p) => [p.date, p.done]));
    const series = daysAll.map((d) => ({ date: d, done: (running = byDay.get(d) ?? running) }));
    let path = `M${x(first)},${y(0)}`;
    for (const p of series) path += `V${y(p.done)}H${x(p.date) + IW / daysAll.length}`;
    const end = series[series.length - 1];
    const ex = x(end.date) + IW / daysAll.length;
    const area = `${path}V${y(0)}Z`;
    const hits = series.map((p) => `<rect class="hit" data-tip="${escapeHtml(`${p.date}: ${p.done} of ${c.scope} tasks done`)}" data-x="${x(p.date) + IW / daysAll.length / 2}" data-y="${y(p.done)}" x="${x(p.date)}" y="${M.t}" width="${IW / daysAll.length}" height="${IH}"/>`).join('');
    return `<svg viewBox="0 0 ${W} ${H}" role="img" class="burnup">${yAxis(max)}
      <line class="scope" x1="${M.l}" x2="${W - M.r}" y1="${y(c.scope)}" y2="${y(c.scope)}"/>
      <text x="${M.l + 4}" y="${y(c.scope) - 5}">Scope ${c.scope}</text>
      <path class="wash" d="${area}"/><path class="line" d="${path}"/>
      <circle class="dot" cx="${ex}" cy="${y(end.done)}" r="4"/>
      <text class="value" x="${ex - 8}" y="${y(end.done) - 10}" text-anchor="end">${end.done} done</text>
      <line class="base" x1="${M.l}" x2="${W - M.r}" y1="${M.t + IH}" y2="${M.t + IH}"/>
      <text x="${M.l}" y="${H - 8}">${mmdd(first)}</text><text x="${W - M.r}" y="${H - 8}" text-anchor="end">${mmdd(last)}</text>
      <line class="cross" x1="0" x2="0" y1="${M.t}" y2="${M.t + IH}" visibility="hidden"/>
      ${hits}</svg>`;
}

function chartCard(key, title, note, svg, rows, legend = '') {
    return html`<section class="chart-card" data-chart="${key}">
      <h2>${title}<button type="button" class="ghost" data-table="${key}" aria-pressed="false">Table</button></h2>
      ${raw(legend ? `<div>${legend}</div>` : '')}
      <div class="plot">${raw(svg)}</div>
      <div class="table" hidden><div class="scroll-x"><table class="list"><thead><tr>${raw(rows[0].map((h) => html`<th>${h}</th>`).join(''))}</tr></thead>
        <tbody>${raw(rows.slice(1).map((r) => `<tr>${r.map((v, i) => `<td${i ? ' class="num"' : ''}>${escapeHtml(v)}</td>`).join('')}</tr>`).join(''))}</tbody></table></div></div>
      <p class="note">${note}</p>
      <div class="tip" hidden></div>
    </section>`;
}

async function chartsScreen() {
    const c = await route('sprint/charts.json');
    const label = (s) => s[0] + s.slice(1).toLowerCase();
    const disagree = c.sources_disagree;
    const disagreeing = Object.values(disagree).reduce((n, list) => n + list.length, 0);
    const list = (items, line) => items.map((i) => html`<li><a href="${docHref(i.org_id) || '#'}">${short(i.task)}</a> <span class="faint">in ${short(i.story)}${line ? ` ${line(i)}` : ''}</span></li>`).join('');
    pane.innerHTML = html`<div class="page">
      ${raw(await sprintHeadline())}
      ${raw(sprintTabs())}
      ${raw(disagreeing ? html`<details class="disagree"><summary><b>The story tables and the task pages disagree on ${disagreeing} task${disagreeing === 1 ? '' : 's'}.</b> <span class="muted">The burn-up and the days leave them out.</span></summary>
        ${raw(disagree.done_without_end_date.length ? html`<p class="muted">Done with no end date in the story's * Tasks table (${disagree.done_without_end_date.length}):</p><ul>${raw(list(disagree.done_without_end_date))}</ul>` : '')}
        ${raw(disagree.row_state_differs.length ? html`<p class="muted">The row's state is not the page's (${disagree.row_state_differs.length}):</p><ul>${raw(list(disagree.row_state_differs, (i) => `: row ${i.row}, page ${i.document}`))}</ul>` : '')}
        ${raw(disagree.rows_without_document.length ? html`<p class="muted">A row with no task page (${disagree.rows_without_document.length}):</p><ul>${raw(list(disagree.rows_without_document))}</ul>` : '')}
        ${raw(disagree.documents_without_row.length ? html`<p class="muted">A task page with no row (${disagree.documents_without_row.length}):</p><ul>${raw(list(disagree.documents_without_row))}</ul>` : '')}
      </details>` : '')}
      <div class="charts">
        ${raw(chartCard('velocity', 'Velocity', 'Stories done in each sprint of the environment.',
        columns(c.velocity.map((v) => ({ label: v.sprint, value: v.done, tip: `${v.sprint}: ${v.done} stories done` }))),
        [['Sprint', 'Stories done'], ...c.velocity.map((v) => [v.sprint, v.done])]))}
        ${raw(chartCard('burnup', 'Burn-up', 'Tasks done, added up by the day each was finished in its story\'s table, against every task of the sprint.',
        burnup(c), [['Date', 'Tasks done'], ...c.burnup.map((p) => [p.date, p.done]), ['Scope', c.scope]],
        '<span class="key"><i></i>Done</span> &nbsp; <span class="key"><i class="dashed"></i>Scope</span>'))}
        ${raw(chartCard('per-day', 'Tasks done each day', c.per_day.length
        ? 'Tasks finished on each day of the sprint. Days after today are drawn as an outline.'
        : 'This sprint has no start date.',
        c.per_day.length ? columns(c.per_day.map((p) => ({ label: `${p.day === 1 || p.day % 7 === 1 ? mmdd(p.date) : ''}`, value: p.done, future: p.future, tip: `Day ${p.day}, ${p.date}: ${p.done} done${p.future ? ' (after today)' : ''}` })), { labelEvery: 7, valueLabels: false }) : '',
        [['Day', 'Date', 'Done'], ...c.per_day.map((p) => [p.day, p.date, p.future ? `${p.done} (future)` : p.done])]))}
        ${raw(chartCard('by-state', 'Tasks by state', 'Every task of the sprint, by the state its page gives.',
        columns(c.by_state.map((s) => ({ label: label(s.state), value: s.count, tip: `${label(s.state)}: ${s.count} tasks` }))),
        [['State', 'Tasks'], ...c.by_state.map((s) => [label(s.state), s.count])]))}
      </div>
      <p class="hint">Computed when asked from what sync stores, in the shape the design note proposes for <span class="mono">GET /v1/${ENV}/sprint/charts</span>; today is ${c.today}.</p>
    </div>`;
    wireCharts();
}

function wireCharts() {
    for (const cardEl of pane.querySelectorAll('.chart-card')) {
        const tip = cardEl.querySelector('.tip');
        const cross = cardEl.querySelector('.cross');
        cardEl.querySelector('[data-table]').addEventListener('click', (e) => {
            const on = e.currentTarget.getAttribute('aria-pressed') !== 'true';
            e.currentTarget.setAttribute('aria-pressed', String(on));
            e.currentTarget.textContent = on ? 'Chart' : 'Table';
            cardEl.querySelector('.plot').hidden = on;
            cardEl.querySelector('.table').hidden = !on;
        });
        for (const hit of cardEl.querySelectorAll('.hit')) {
            hit.addEventListener('pointerenter', () => {
                tip.textContent = hit.dataset.tip;
                tip.hidden = false;
                const box = cardEl.getBoundingClientRect();
                const h = hit.getBoundingClientRect();
                tip.style.left = `${Math.min(box.width - tip.offsetWidth - 8, Math.max(8, h.left - box.left + h.width / 2 - tip.offsetWidth / 2))}px`;
                tip.style.top = `${Math.max(4, h.top - box.top - 4)}px`;
                if (cross && hit.dataset.x) {
                    cross.setAttribute('x1', hit.dataset.x);
                    cross.setAttribute('x2', hit.dataset.x);
                    cross.setAttribute('visibility', 'visible');
                }
            });
            hit.addEventListener('pointerleave', () => {
                tip.hidden = true;
                if (cross) cross.setAttribute('visibility', 'hidden');
            });
        }
    }
}

/* ---------- Backlog ---------- */

async function backlog() {
    const b = await route('backlog.json');
    const name = (n) => n[0].toUpperCase() + n.slice(1);
    pane.innerHTML = html`<div class="page">
      ${raw(await sprintHeadline())}
      ${raw(sprintTabs())}
      ${raw(b.buckets.map((bucket) => html`<section class="bucket card card-pad">
        <h2>${name(bucket.name)}<span class="chip">${bucket.items.length}</span></h2>
        ${raw(bucket.items.length ? html`<div class="scroll-x"><table class="list"><thead><tr><th>Item</th><th>Kind</th><th class="hide-narrow">Description</th><th>Updated</th></tr></thead><tbody>
          ${raw(bucket.items.map((d) => html`<tr><td><a href="${docHref(d.org_id) || '#'}">${short(d.title)}</a></td>
            <td>${d.type === 'story' ? `Story${d.tasks == null ? '' : `, ${d.tasks} tasks`}` : 'Capture'}</td>
            <td class="hide-narrow muted">${d.description}</td><td class="mono">${d.updated || ''}</td></tr>`).join(''))}
        </tbody></table></div>` : '<p class="hint">Nothing in this bucket.</p>')}
      </section>`).join(''))}
    </div>`;
}

/* ---------- Story and task ---------- */

async function documentOf(id) {
    return route(`documents/${id}.json`);
}

function statusList(body, response) {
    const fields = statusFields(body);
    if (!fields.length) return '';
    return html`<dl class="facts-list">${raw(fields.map(([k, v]) => html`<dt>${k}</dt><dd>${raw(v ? inline(v, response) : '<span class="faint">None</span>')}</dd>`).join(''))}</dl>`;
}

function orgSection(response, name) {
    const text = section(response.body, name);
    if (!text) return '';
    return html`<section><h2 class="section-title">${name}</h2><div class="org">${raw(renderOrg(text, response, 2))}</div></section>`;
}

function wholeDocument(response) {
    return html`<details class="fold card card-pad"><summary>The whole document, rendered from its org</summary>
      <div class="org">${raw(renderOrg(stripHeader(response.body), response))}</div></details>`;
}

function crumbs(items) {
    return html`<nav class="crumbs" aria-label="Breadcrumb">${raw(items.map(([text, href]) => (href ? html`<a href="${href}">${text}</a>` : html`<span>${text}</span>`)).join('<span>›</span>'))}</nav>`;
}

async function story() {
    const [sprint, testing, response] = await Promise.all([route('sprint.json'), route('testing.json'), documentOf(state.id)]);
    const entry = sprint.stories.find((s) => s.story.org_id === state.id);
    const tests = testing.stories.find((s) => s.org_id === state.id);
    const rows = taskRows(response.body);
    const h = headers(response.body);
    const tasks = entry ? entry.tasks : [];
    const done = tasks.filter((t) => t.state === 'DONE').length;
    pane.innerHTML = html`<div class="page">
      ${raw(crumbs([[sprint.sprint.title, url({ screen: 'board', id: '' })], ['Board', url({ screen: 'board', id: '' })], [short(response.document.title)]]))}
      <div class="headline"><h1>${short(response.document.title)}</h1>${raw(stateTag(entry ? entry.story.state : 'UNKNOWN'))}<span class="chip type">story</span></div>
      <p class="muted">${response.document.description}</p>
      <div class="split">
        <div class="page">
          ${raw(orgSection(response, 'Goal'))}
          <section><h2 class="section-title">Tasks <span class="faint">${done} of ${tasks.length} done</span></h2>
            <div class="progress"><span style="width:${tasks.length ? (100 * done) / tasks.length : 0}%"></span></div>
            <div class="scroll-x"><table class="list"><thead><tr><th>Task</th><th>State</th><th>Start</th><th>End</th><th>Scenarios</th></tr></thead><tbody>
            ${raw(tasks.map((t) => {
        const row = rows.get(t.org_id.toUpperCase()) || {};
        const sc = tests ? tests.scenarios.filter((s) => s.task_id === t.org_id) : [];
        return html`<tr><td><a href="${url({ screen: 'task', id: t.org_id })}">${short(t.title)}</a></td><td>${raw(stateTag(t.state))}</td>
                <td class="mono">${row.start || ''}</td><td class="mono">${row.end || ''}</td>
                <td>${raw(sc.map((s) => scenarioTag(s.state)).join(' '))}</td></tr>`;
    }).join(''))}
            </tbody></table></div></section>
          <section><h2 class="section-title">Test scenarios ${raw(tests && tests.campaign ? html`<span class="faint">campaign ${tests.campaign}, ${tests.open_notes} open notes</span>` : '')}</h2>
            ${raw(tests && tests.scenarios.length ? scenarioTable(tests.scenarios, tasks) : '<p class="hint">This story has no test scenarios.</p>')}</section>
          ${raw(orgSection(response, 'Acceptance'))}
          ${raw(wholeDocument(response))}
        </div>
        <aside class="card card-pad">
          <h2 class="section-title">Status</h2>
          ${raw(statusList(response.body, response))}
          <dl class="facts-list" style="margin-top:0.75rem"><dt>Updated</dt><dd>${h.updated || ''}</dd><dt>Path</dt><dd class="mono">${response.document.path}</dd></dl>
          ${raw(inReader.has(state.id) ? html`<p style="margin-top:0.75rem"><a href="${READER}?screen=doc&id=${state.id}${state.theme === 'dark' ? '' : '&theme=light'}">Open in the reader</a></p>` : '')}
        </aside>
      </div>
    </div>`;
}

function scenarioTable(scenarios, tasks = []) {
    const taskTitle = (id) => (tasks.find((t) => t.org_id === id) || {}).title;
    return html`<div class="scroll-x"><table class="list"><thead><tr><th>Scenario</th><th>State</th><th class="hide-narrow">Verifies</th><th>Last run</th><th class="num">Notes</th></tr></thead><tbody>
      ${raw(scenarios.map((s) => html`<tr class="rowlink" data-href="${url({ screen: 'scenario', id: s.org_id, tab: '', run: '' })}">
        <td><a href="${url({ screen: 'scenario', id: s.org_id, tab: '', run: '' })}">${short(s.title)}</a></td>
        <td>${raw(scenarioTag(s.state))}</td>
        <td class="hide-narrow">${raw(s.task_id ? html`<a href="${docHref(s.task_id) || '#'}">${short(taskTitle(s.task_id) || (mine.get(s.task_id) || {}).title || s.task_id)}</a>` : '')}</td>
        <td>${raw(s.latest_run ? html`Run ${s.latest_run.id}, ${s.latest_run.outcome} <span class="faint">by ${s.latest_run.tester}, ${when(s.latest_run.finished_at)}${s.latest_run.current_definition ? '' : ', steps changed since'}</span>` : '<span class="faint">Never run</span>')}</td>
        <td class="num">${s.open_notes}</td></tr>`).join(''))}
    </tbody></table></div>`;
}

async function task() {
    const [sprint, testing, response] = await Promise.all([route('sprint.json'), route('testing.json'), documentOf(state.id)]);
    const parent = sprint.stories.find((s) => s.tasks.some((t) => t.org_id === state.id));
    const me = parent ? parent.tasks.find((t) => t.org_id === state.id) : null;
    const scenarios = testing.stories.flatMap((s) => s.scenarios).filter((s) => s.task_id === state.id);
    const h = headers(response.body);
    const prs = section(response.body, 'PRs');
    pane.innerHTML = html`<div class="page">
      ${raw(crumbs([[sprint.sprint.title, url({ screen: 'board', id: '' })], ...(parent ? [[short(parent.story.title), url({ screen: 'story', id: parent.story.org_id })]] : []), [short(response.document.title)]]))}
      <div class="headline"><h1>${short(response.document.title)}</h1>${raw(stateTag(me ? me.state : 'UNKNOWN'))}<span class="chip type">task</span></div>
      <p class="muted">${response.document.description}</p>
      <div class="split">
        <div class="page">
          ${raw(orgSection(response, 'Goal'))}
          ${raw(orgSection(response, 'Acceptance'))}
          <section><h2 class="section-title">Test scenarios</h2>
            ${raw(scenarios.length ? scenarioTable(scenarios, parent ? parent.tasks : []) : '<p class="hint">No test scenario verifies this task.</p>')}</section>
          ${raw(/\[\[|#\d/.test(prs) ? orgSection(response, 'PRs') : '')}
          ${raw(wholeDocument(response))}
        </div>
        <aside class="card card-pad">
          <h2 class="section-title">Status</h2>
          ${raw(statusList(response.body, response))}
          <dl class="facts-list" style="margin-top:0.75rem">
            <dt>Owner</dt><dd>${h.owner || ''}</dd><dt>Branch</dt><dd class="mono">${h.branch || ''}</dd>
            <dt>Pull request</dt><dd class="mono">${h.pr || ''}</dd><dt>Blocked on</dt><dd>${h.blocked_on || ''}</dd>
            <dt>Created</dt><dd>${h.created || ''}</dd><dt>Updated</dt><dd>${h.updated || ''}</dd>
            <dt>Path</dt><dd class="mono">${response.document.path}</dd></dl>
        </aside>
      </div>
    </div>`;
}

async function doc() {
    const response = await documentOf(state.id);
    const back = response.document.type === 'capture' ? ['Backlog', url({ screen: 'backlog', id: '' })] : ['Board', url({ screen: 'board', id: '' })];
    pane.innerHTML = html`<div class="page">
      ${raw(crumbs([back, [short(response.document.title)]]))}
      <div class="headline"><h1>${short(response.document.title)}</h1><span class="chip type">${response.document.type}</span></div>
      <p class="mono faint">${response.document.path}</p>
      <article class="org card card-pad">${raw(renderOrg(stripHeader(response.body), response))}</article>
    </div>`;
}

/* ---------- Testing ---------- */

async function testingScreen() {
    const [testing, charts] = await Promise.all([route('testing.json'), route('sprint/charts.json')]);
    const withScenarios = testing.stories.filter((s) => s.scenarios.length);
    const all = withScenarios.flatMap((s) => s.scenarios);
    const need = all.filter((s) => s.state !== 'passed');
    const notes = testing.stories.reduce((n, s) => n + s.open_notes, 0);
    const without = testing.stories.length - withScenarios.length;
    pane.innerHTML = html`<div class="page">
      <div class="headline"><select aria-label="Sprint"><option>${testing.sprint.title}</option></select><h1>What needs testing</h1>
        <span class="muted">${testing.sprint.title}${charts.sprint.start_date ? `, started ${charts.sprint.start_date}` : ''}</span></div>
      <div class="tiles">
        <div class="tile"><div class="micro">Scenarios</div><div class="value">${all.length}</div></div>
        <div class="tile"><div class="micro">To test</div><div class="value">${need.length}</div><div class="sub">untested, failed or changed</div></div>
        <div class="tile"><div class="micro">Passed</div><div class="value">${all.length - need.length}</div></div>
        <div class="tile"><div class="micro">Open notes</div><div class="value">${notes}</div></div>
      </div>
      ${raw(need.length ? '' : html`<p class="notice">Nothing needs testing in ${testing.sprint.title}: every scenario passed on its current steps.</p>`)}
      ${raw(withScenarios.map((s) => html`<section class="card card-pad bucket">
        <h2><a href="${url({ screen: 'story', id: s.org_id })}">${short(s.title)}</a>${raw(stateTag(s.state))}
          ${raw(s.campaign ? html`<span class="faint" style="font-weight:400;font-size:12px">campaign ${s.campaign}</span>` : '')}</h2>
        ${raw(scenarioTable(s.scenarios))}
      </section>`).join(''))}
      <p class="hint">${without} of the sprint's ${testing.stories.length} stories have no test scenario.</p>
    </div>`;
}

/* ---------- Scenario: report and runner ---------- */

async function scenario() {
    const [testing, response, sprint] = await Promise.all([route('testing.json'), documentOf(state.id), route('sprint.json')]);
    const story = testing.stories.find((s) => s.scenarios.some((sc) => sc.org_id === state.id));
    const sc = story.scenarios.find((x) => x.org_id === state.id);
    const parent = sprint.stories.find((s) => s.story.org_id === story.org_id);
    const taskTitle = parent && (parent.tasks.find((t) => t.org_id === sc.task_id) || {}).title;
    const closed = sc.state === 'passed';
    const order = closed ? ['report', 'steps', 'story', 'task'] : ['steps', 'report', 'story', 'task'];
    const tab = order.includes(state.tab) ? state.tab : order[0];
    const run = sc.latest_run ? await route(`runs/${sc.latest_run.id}.json`) : null;
    const h = headers(response.body);
    const names = { steps: 'Steps', report: 'Report', story: 'Story', task: 'Task' };
    pane.innerHTML = html`<div class="page">
      ${raw(crumbs([['Testing', url({ screen: 'testing', id: '', tab: '', run: '' })], [short(story.title), url({ screen: 'story', id: story.org_id, tab: '', run: '' })], [short(sc.title)]]))}
      <div class="headline"><h1>${short(sc.title)}</h1>${raw(scenarioTag(sc.state))}</div>
      <p class="muted">${short(story.title)} · ${short(taskTitle || '')} · target <span class="mono">${h.target_dialog || ''}</span></p>
      <nav class="tabs" aria-label="Scenario views">${raw(order.map((k) => html`<a href="${url({ tab: k, run: k === 'steps' ? state.run : '' })}" ${raw(k === tab ? 'aria-current="page"' : '')}>${names[k]}</a>`).join(''))}</nav>
      <div id="tab"></div>
    </div>`;
    const el = $('tab');
    if (tab === 'report') el.innerHTML = await report(run, sc, story);
    else if (tab === 'story') el.innerHTML = (await docPanel(story.org_id));
    else if (tab === 'task') el.innerHTML = sc.task_id ? await docPanel(sc.task_id) : '<p class="hint">This scenario names no task.</p>';
    else await runner(el, run, sc, response);
}

async function docPanel(id) {
    const response = await documentOf(id);
    return html`<article class="card card-pad"><div class="headline"><h2>${short(response.document.title)}</h2><a href="${docHref(id)}">Open</a></div>
      <p class="mono faint">${response.document.path}</p><div class="org">${raw(renderOrg(stripHeader(response.body), response))}</div></article>`;
}

async function shots(run) {
    try {
        return (await route(`runs/${run}/attachments.json`)).attachments;
    } catch {
        return [];
    }
}

const shotSrc = (a) => `${SNAPSHOTS}${a.address}.${a.media_type.split('/')[1].replace('jpeg', 'jpg')}`;

async function report(run, sc, story) {
    if (!run) return '<p class="hint">This scenario has never been run.</p>';
    const [attached, notes] = await Promise.all([shots(run.id), route(`campaigns/${run.campaign}/notes.json`)]);
    const count = (o) => run.steps.filter((s) => s.outcome === o).length;
    const fake = { links: [] };
    const runShots = attached.filter((a) => a.step_ord == null);
    return html`<div class="page">
      <section class="card card-pad">
        <div class="headline"><h2>Run ${run.id}</h2>${raw(outcomeTag(run.finished ? run.finished.outcome : ''))}
          <span class="chip">${count('pass')} passed</span><span class="chip">${count('fail')} failed</span>
          ${raw(count('blocked') ? html`<span class="chip">${count('blocked')} blocked</span>` : '')}${raw(count('skipped') ? html`<span class="chip">${count('skipped')} skipped</span>` : '')}</div>
        <dl class="facts-list" style="margin-top:0.5rem">
          <dt>Tester</dt><dd>${run.tester}</dd><dt>Started</dt><dd>${when(run.started_at)}</dd>
          <dt>Finished</dt><dd>${run.finished ? when(run.finished.at) : 'Not yet'}</dd>
          <dt>Steps</dt><dd class="mono">definition ${run.definition.slice(0, 12)}${sc.latest_run && !sc.latest_run.current_definition ? ', changed since' : ', the scenario\'s current steps'}</dd>
          <dt>Campaign</dt><dd>${run.campaign}, ${short(story.title)}</dd></dl>
        <p class="micro" style="margin-top:0.75rem">Steps at a glance</p>
        <div class="glance">${raw(run.steps.map((s, i) => html`<a class="${s.outcome || ''}" href="#step-${i + 1}" title="${s.title}: ${s.outcome || 'not marked'}">${i + 1}</a>`).join(''))}</div>
      </section>
      ${raw(run.steps.map((s, i) => html`<section class="card step-card" id="step-${i + 1}">
        <h3>${i + 1}. ${s.title} ${raw(outcomeTag(s.outcome))}</h3>
        ${raw(s.notes ? html`<p><span class="micro">Note</span> ${s.notes}</p>` : (s.outcome ? '' : '<p class="hint">Not marked.</p>'))}
        ${raw(attached.filter((a) => a.step_ord === s.ord).map((a) => html`<figure class="shot-large"><img src="${shotSrc(a)}" alt="${a.caption || ''}"><figcaption class="mono faint">${a.caption || a.attachment}</figcaption></figure>`).join(''))}
        <details class="fold"><summary>Instructions</summary><div class="org">${raw(renderOrg(s.body, fake))}</div></details>
      </section>`).join(''))}
      <section class="card step-card">
        <h3>Screenshots of the run</h3>
        ${raw(runShots.length ? runShots.map((a) => html`<figure class="shot-large" style="margin:0"><img src="${shotSrc(a)}" alt="${a.caption || ''}"><figcaption class="faint">${a.caption || ''} <span class="mono">${a.attachment.slice(0, 12)}</span></figcaption></figure>`).join('') : '<p class="hint">None.</p>')}
      </section>
      <section class="card step-card"><h3>Notes on the campaign</h3>
        ${raw(notes.notes.length ? notes.notes.map((n) => html`<p>${n.kind}: ${n.text} <span class="faint">${n.author}, ${when(n.created_at)}${n.addressed ? ', addressed' : ''}</span></p>`).join('') : '<p class="hint">No notes.</p>')}
      </section>
    </div>`;
}

/* The runner's state: one run, its steps with their outcomes, notes and screenshots, and the
   requests compass.http would receive for each change. */
function newRun(definitionRun) {
    return {
        live: true,
        finished: null,
        at: 0,
        steps: definitionRun.steps.map((s) => ({ ord: s.ord, title: s.title, body: s.body, outcome: null, notes: '', shots: [] })),
    };
}

function recordedRun(run, attached) {
    return {
        live: false,
        finished: null,
        at: 0,
        steps: run.steps.map((s) => ({ ...s, notes: s.notes || '', shots: attached.filter((a) => a.step_ord === s.ord) })),
    };
}

function request(line) {
    app.requests.push(line);
    const el = $('requests');
    if (el) {
        el.textContent = app.requests.join('\n');
        el.scrollTop = el.scrollHeight;
    }
}

async function runner(el, run, sc, response) {
    if (!run) {
        el.innerHTML = '<p class="hint">This scenario has never been run; the recorded steps of a run are what the runner walks.</p>';
        return;
    }
    const live = state.run === 'new';
    const r = live ? newRun(run) : recordedRun(run, await shots(run.id));
    app.live = r;
    if (live && !app.requests.length) {
        request(`POST /v1/${ENV}/runs {"scenario_id":"${sc.org_id}"}\n  → a new run and campaign ${run.campaign}, with the ${r.steps.length} steps of definition ${run.definition.slice(0, 12)}`);
    }
    const paint = () => paintRunner(el, r, run, sc);
    paint();
}

function outcomeOf(r) {
    const o = r.steps.map((s) => s.outcome);
    if (o.includes('fail')) return 'failed';
    if (o.includes('blocked')) return 'blocked';
    return 'passed';
}

function paintRunner(el, r, run, sc) {
    const s = r.steps[r.at];
    const marked = r.steps.filter((x) => x.outcome).length;
    const readOnly = !r.live || r.finished;
    el.innerHTML = html`<div class="runner">
      ${raw(!r.live ? html`<p class="notice">Run ${run.id} ${run.finished ? `finished ${when(run.finished.at)} as ${run.finished.outcome}` : 'is open'}. These are its recorded marks; a retest starts a new run of the scenario's current steps.</p>` : '')}
      ${raw(r.finished ? html`<p class="notice">Finished as <b>${r.finished}</b>. compass.http decides the outcome from the marks: failed when a step failed, blocked when one was blocked and none failed, passed otherwise. <span class="mono">compass test export</span> then writes the campaign to git.</p>` : '')}
      <section class="card card-pad" style="display:grid;gap:0.625rem">
        <div class="segments" role="img" aria-label="${marked} of ${r.steps.length} steps marked">${raw(r.steps.map((x, i) => `<span class="${x.outcome || ''}${i === r.at ? ' current' : ''}"></span>`).join(''))}</div>
        <div class="stepnav">
          <button type="button" class="btn" data-go="-1" ${raw(r.at === 0 ? 'disabled' : '')}>Back</button>
          <span class="where">Step ${r.at + 1} of ${r.steps.length}, ${marked} marked</span>
          <button type="button" class="btn" data-go="1" ${raw(r.at === r.steps.length - 1 ? 'disabled' : '')}>Next</button>
        </div>
        <div class="outcomes">
          ${raw(r.live ? html`<button type="button" class="btn primary" id="finish" ${raw(marked < r.steps.length || r.finished ? 'disabled' : '')} title="Every step needs a mark first">Finish the run</button>
            <span class="hint">Each mark and note is recorded as you make it; an unfinished run stays open for later.</span>` : html`<button type="button" class="btn" id="retest">Retest</button>`)}
        </div>
      </section>
      <section class="card step-card">
        <h3>${s.title} ${raw(outcomeTag(s.outcome))}</h3>
        <div class="org">${raw(renderOrg(s.body, { links: [] }))}</div>
        <div class="outcomes" role="group" aria-label="Outcome">
          ${raw(OUTCOMES.map((o) => html`<button type="button" class="btn${s.outcome === o.key ? ` on-${o.key}` : ''}" data-mark="${o.key}" aria-pressed="${s.outcome === o.key}" ${raw(readOnly ? 'disabled' : '')}>${o.label}</button>`).join(''))}
          <button type="button" class="ghost" data-mark="" ${raw(readOnly || !s.outcome ? 'disabled' : '')}>Clear</button>
        </div>
        <label class="micro" for="note">Note</label>
        <textarea id="note" placeholder="What did you see?" ${raw(readOnly ? 'readonly' : '')}>${s.notes}</textarea>
        ${raw(readOnly ? '' : html`<div class="drop" id="drop"><button type="button" class="btn" id="paste">Paste from clipboard</button><span>Paste or drop a screenshot here to attach it to this step. PNG, JPEG, GIF or WebP.</span></div>
          <p class="hint" id="drop-error" hidden></p>`)}
        <div class="thumbs">${raw(s.shots.map((a) => html`<figure><a href="${a.src || shotSrc(a)}" target="_blank" rel="noopener"><img src="${a.src || shotSrc(a)}" alt="${a.caption || 'Screenshot'}"></a><figcaption>${a.caption || a.name || ''}</figcaption></figure>`).join(''))}</div>
      </section>
      ${raw(r.live ? html`<section><p class="micro">What compass.http would receive</p><pre class="requests" id="requests">${app.requests.join('\n')}</pre></section>` : '')}
    </div>`;

    const move = (n) => {
        r.at = Math.min(r.steps.length - 1, Math.max(0, r.at + n));
        paintRunner(el, r, run, sc);
    };
    for (const b of el.querySelectorAll('[data-go]')) b.addEventListener('click', () => move(Number(b.dataset.go)));
    const put = (step) => request(`PUT /v1/${ENV}/runs/{run}/steps/${step.ord} ${JSON.stringify({ outcome: step.outcome, notes: step.notes || null })}`);
    for (const b of el.querySelectorAll('[data-mark]')) {
        b.addEventListener('click', () => {
            s.notes = $('note').value;
            s.outcome = b.dataset.mark || null;
            if (s.outcome) put(s);
            else request(`PUT /v1/${ENV}/runs/{run}/steps/${s.ord}: no route clears a mark; see the design note`);
            // A Pass or a Skip moves on; a Fail or Blocked stays so the tester writes the note first.
            if ((s.outcome === 'pass' || s.outcome === 'skipped') && r.at < r.steps.length - 1) r.at += 1;
            paintRunner(el, r, run, sc);
        });
    }
    const note = $('note');
    if (!readOnly) {
        note.addEventListener('change', () => {
            s.notes = note.value;
            if (s.outcome) put(s);
        });
    }
    const finish = $('finish');
    if (finish) {
        finish.addEventListener('click', () => {
            r.finished = outcomeOf(r);
            request(`POST /v1/${ENV}/runs/{run}/finish\n  → ${r.finished}`);
            paintRunner(el, r, run, sc);
        });
    }
    const retest = $('retest');
    if (retest) retest.addEventListener('click', () => confirmRetest());
    if (!readOnly) wireDrop(r, s, el, run, sc);
}

function confirmRetest() {
    const d = $('dialog');
    d.innerHTML = html`<h2 style="font-size:1.0625rem">Start a retest?</h2>
      <p class="muted" style="margin-top:0.5rem">A retest is a new run of the scenario's current steps. The earlier run stays in the campaign as it is.</p>
      <div class="actions"><button type="button" class="ghost" id="cancel">Cancel</button><a class="btn primary" href="${url({ tab: 'steps', run: 'new' })}">Retest</a></div>`;
    d.querySelector('#cancel').addEventListener('click', () => d.close());
    d.showModal();
}

function wireDrop(r, s, el, run, sc) {
    const zone = $('drop');
    const error = $('drop-error');
    const attach = async (file) => {
        if (!file || !IMAGE_TYPES.includes(file.type)) {
            error.hidden = false;
            error.textContent = 'Only PNG, JPEG, GIF and WebP images can be attached.';
            return;
        }
        const name = file.name && file.name !== 'image.png' ? file.name : `pasted ${new Date().toISOString().slice(11, 19)}`;
        s.shots.push({ src: URL.createObjectURL(file), name, size: file.size });
        request(`POST /v1/${ENV}/attachments {"run":{run},"step_ord":${s.ord},"media_type":"${file.type}","bytes":"<${file.size.toLocaleString('en')} bytes, base64>","caption":null}`);
        paintRunner(el, r, run, sc);
    };
    const first = (items) => [...items].find((i) => i.kind === 'file' && i.type.startsWith('image/'));
    zone.addEventListener('dragover', (e) => { e.preventDefault(); zone.classList.add('over'); });
    zone.addEventListener('dragleave', () => zone.classList.remove('over'));
    zone.addEventListener('drop', (e) => {
        e.preventDefault();
        zone.classList.remove('over');
        attach(e.dataTransfer.files[0]);
    });
    document.onpaste = (e) => {
        const item = first(e.clipboardData.items);
        if (item) {
            e.preventDefault();
            attach(item.getAsFile());
        }
    };
    $('paste').addEventListener('click', async () => {
        try {
            for (const item of await navigator.clipboard.read()) {
                const type = item.types.find((x) => IMAGE_TYPES.includes(x));
                if (type) return attach(new File([await item.getType(type)], 'clipboard', { type }));
            }
            error.hidden = false;
            error.textContent = 'The clipboard holds no image.';
        } catch {
            error.hidden = false;
            error.textContent = 'The browser did not let the page read the clipboard. Press Ctrl+V instead.';
        }
    });
}

/* ---------- Start ---------- */

const RENDER = { board, charts: chartsScreen, backlog, story, task, doc, testing: testingScreen, scenario };

async function main() {
    if (location.protocol === 'file:') {
        pane.innerHTML = '<div class="error"><h1>Serve the folder</h1><p>The prototype reads its snapshots with fetch. Run <span class="mono">python3 -m http.server -d doc/prototypes/web 8000</span> and open <span class="mono">http://127.0.0.1:8000/sprint-and-testing/</span>.</p></div>';
        return;
    }
    const [index, reader] = await Promise.all([route('documents/index.json'),
        fetch(`${READER}snapshots/documents/index.json`).then((r) => (r.ok ? r.json() : [])).catch(() => [])]);
    mine = new Map(index.map((d) => [d.org_id.toUpperCase(), d]));
    inReader = new Set(reader.filter((d) => d.view === 'team').map((d) => d.org_id.toUpperCase()));
    protoBar();
    await shell();
    pane.addEventListener('click', (e) => {
        const row = e.target.closest('tr.rowlink');
        if (row && !e.target.closest('a')) location.href = row.dataset.href;
    });
    try {
        await RENDER[state.screen]();
    } catch (error) {
        pane.innerHTML = html`<div class="error"><h1>Not in the snapshot</h1><p class="muted">${error.message}</p></div>`;
    }
    document.title = `compass · ${SCREENS[state.screen].label}`;
    app.ready = true;
}

main();
