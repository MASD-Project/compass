'use strict';

const SNAPSHOTS = 'snapshots';
const SNAPSHOT_ENV = 'compass';
const FIXTURE_ID = 'FIXTURE-RAW-HTML';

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
    { key: 'sprint', label: 'Sprint', later: 'Prototype the sprint and testing views', then: 'the sprint board, the backlog and the story and task views' },
    { key: 'testing', label: 'Testing', later: 'Prototype the sprint and testing views', then: 'what needs testing and the scenario runner with screenshots' },
    { key: 'graph', label: 'Graph', later: 'Prototype the link graph in WebGL', then: 'the ID-link graph in WebGL with sigma.js and graphology' },
    { key: 'agent', label: 'Agent', later: 'Prototype the agent panel on llama.cpp', then: 'a compass agent on llama.cpp that cites documents' },
];

const NAMED = [
    { label: 'Story', id: 'D8019709-7EF9-43E0-AC64-85DB34A078BE', view: 'team' },
    { label: 'Task', id: '035104F6-EF08-4889-84DF-F74B1EBBA979', view: 'team' },
    { label: 'Knowledge', id: 'A064D838-F127-4DD6-BB42-9A7902039AEE', view: 'knowledge' },
    { label: 'Images', id: 'BF22B2B0-21F9-42DF-9683-7E58E95B72AD', view: 'team' },
    { label: 'Raw HTML', id: FIXTURE_ID, view: 'fixture' },
];

const params = new URLSearchParams(location.search);
const state = {
    screen: params.get('screen') || 'search',
    env: params.get('env') || SNAPSHOT_ENV,
    q: params.get('q') || '',
    type: params.get('type') || '',
    results: params.get('results') === 'sections' ? 'sections' : 'documents',
    id: params.get('id') || '',
    view: params.get('view') || 'team',
    tab: params.get('tab') === 'response' ? 'response' : 'read',
    filter: params.get('filter') || '',
    theme: params.get('theme') === 'light' ? 'light' : 'dark',
};

function url(changes, hash) {
    const next = { ...state, ...changes };
    const keep = { screen: next.screen, env: next.env, theme: next.theme, results: next.results };
    if (next.screen === 'search') Object.assign(keep, { q: next.q, type: next.type });
    if (next.screen === 'doc') Object.assign(keep, { id: next.id, view: next.view, tab: next.tab });
    if (next.screen === 'documents') Object.assign(keep, { filter: next.filter });
    const defaults = { env: SNAPSHOT_ENV, theme: 'dark', results: 'documents', view: 'team', tab: 'read' };
    const query = new URLSearchParams();
    for (const [key, value] of Object.entries(keep)) {
        if (value && value !== defaults[key]) query.set(key, value);
    }
    return `?${query}${hash ? `#${hash}` : ''}`;
}

function docUrl(id, view, anchor) {
    return url({ screen: 'doc', id, view, tab: 'read' }, anchor ? encodeURIComponent(anchor) : '');
}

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

const cache = new Map();
async function load(path) {
    if (!cache.has(path)) {
        cache.set(path, fetch(`${SNAPSHOTS}/${path}`).then((r) => (r.ok ? r.json() : null)));
    }
    return cache.get(path);
}

/* Org rendering, after @ores/org's renderOrgHtml: uniorg parses, links and images take the
   targets the server resolved, raw HTML becomes text, the sanitiser removes anything that
   could run, and each heading takes the anchor compass stores. */
const { unified, uniorgParse, uniorg2rehype, rehypeSanitize, defaultSchema, rehypeStringify } = window.uniorg;

const SCHEMA = {
    ...defaultSchema,
    attributes: {
        ...defaultSchema.attributes,
        span: [...(defaultSchema.attributes.span || []), ['className', 'unresolved', 'missing-image'], 'title'],
        pre: [...(defaultSchema.attributes.pre || []), ['className', 'raw-html']],
    },
};

const HEADER_KEYWORD = /^#\+[A-Za-z_][A-Za-z0-9_-]*:/;

function stripHeader(source) {
    const text = source.replace(/^﻿/, '').replace(/^:PROPERTIES:\r?\n(?:.*\r?\n)*?:END:\r?\n/, '');
    const lines = text.split('\n');
    let at = 0;
    while (at < lines.length && (HEADER_KEYWORD.test(lines[at]) || lines[at].trim() === '')) at += 1;
    return lines.slice(at).join('\n');
}

function walk(node, visit, parent) {
    visit(node, parent);
    if (node.children) for (const child of [...node.children]) walk(child, visit, node);
}

const INTERNAL = /^(id|file|proj):/i;
const BLOCK_PARENTS = new Set(['root', 'section', 'div', 'blockquote', 'li']);

function text(value) {
    return { type: 'text', value };
}

function resolveTargets(tree, response, view) {
    const links = new Map(response.links.map((l) => [l.written, l.target]));
    const images = new Map(response.images.map((i) => [i.written, i.address]));
    walk(tree, (node, parent) => {
        if (node.type === 'raw') {
            const block = parent.type === 'root' || BLOCK_PARENTS.has(parent.tagName);
            const code = { type: 'element', tagName: 'code', properties: {}, children: [text(node.value)] };
            Object.assign(node, block
                ? { type: 'element', tagName: 'pre', properties: { className: ['raw-html'] }, children: [code] }
                : code);
            delete node.value;
            return;
        }
        if (node.type !== 'element') return;
        if (/^h[1-5]$/.test(node.tagName)) node.tagName = `h${Number(node.tagName[1]) + 1}`;
        const href = node.properties.href;
        if (node.tagName === 'a' && typeof href === 'string' && INTERNAL.test(href)) {
            const target = links.get(href);
            if (target) {
                node.properties = { href: docUrl(target.org_id, view, target.anchor), title: target.title };
            } else {
                node.tagName = 'span';
                node.properties = { className: ['unresolved'], title: `${href} is not in the view ${view}` };
            }
        }
        const src = node.properties.src;
        if (node.tagName === 'img' && typeof src === 'string' && INTERNAL.test(src)) {
            const address = images.get(src);
            if (address) {
                node.properties = { src: `${SNAPSHOTS}${address}`, alt: src };
            } else {
                Object.assign(node, {
                    tagName: 'span',
                    properties: { className: ['missing-image'] },
                    children: [text(`No image at ${src}`)],
                });
            }
        }
    });
}

function placeAnchors(tree, anchors, counted) {
    let n = 0;
    walk(tree, (node) => {
        if (node.type !== 'element' || !/^h[2-6]$/.test(node.tagName)) return;
        const anchor = anchors[n];
        n += 1;
        if (anchor === undefined) return;
        node.properties.id = anchor;
        node.children.push({
            type: 'element', tagName: 'a',
            properties: { href: `#${encodeURIComponent(anchor)}`, className: ['heading-anchor'], ariaLabel: 'Link to this heading' },
            children: [text('#')],
        });
    });
    counted(n);
}

function renderOrg(response, view) {
    let headings = 0;
    const processor = unified()
        .use(uniorgParse)
        .use(uniorg2rehype)
        .use(() => (tree) => resolveTargets(tree, response, view))
        .use(rehypeSanitize, SCHEMA)
        .use(() => (tree) => placeAnchors(tree, response.anchors, (n) => { headings = n; }))
        .use(rehypeStringify);
    const out = String(processor.processSync(stripHeader(response.body)));
    return { html: out, headings };
}

const pane = document.getElementById('pane');
const notes = [];

function rail() {
    const current = state.screen === 'doc' ? 'documents' : state.screen;
    document.getElementById('rail').innerHTML = SCREENS.map((s) => html`
        <a href="${url({ screen: s.key, q: '', type: '' })}" ${raw(s.key === current ? 'aria-current="page"' : '')}>
          <svg viewBox="0 0 24 24" aria-hidden="true">${raw(ICONS[s.key])}</svg>${s.label}
          ${raw(s.later ? '<span class="later">later</span>' : '')}
        </a>`).join('');
}

async function environments() {
    const answer = await load('environments.json');
    const select = document.getElementById('env');
    const names = (answer?.environments ?? []).map((e) => e.name)
        .sort((a, b) => (a === SNAPSHOT_ENV ? -1 : b === SNAPSHOT_ENV ? 1 : a.localeCompare(b)));
    if (!names.includes(state.env)) names.unshift(state.env);
    select.innerHTML = names.map((n) => html`<option ${raw(n === state.env ? 'selected' : '')}>${n}</option>`).join('');
    select.addEventListener('change', () => { location.href = url({ env: select.value }); });
    const synced = answer?.environments.find((e) => e.name === state.env);
    document.getElementById('synced').textContent = synced
        ? `synced ${synced.synced_at} · ${synced.documents} documents` : '';
}

function seg(label, key, options) {
    return html`<span class="seg"><span>${label}</span>${raw(options.map(([value, name]) => html`
        <a href="${url({ [key]: value }, location.hash.slice(1))}" aria-pressed="${String(state[key] === value)}">${name}</a>`).join(''))}</span>`;
}

function protoBar() {
    const parts = [html`<span class="who">Prototype</span>`];
    if (state.screen === 'search') parts.push(seg('Results', 'results', [['documents', 'by document'], ['sections', 'by section']]));
    if (state.screen === 'doc' && state.id !== FIXTURE_ID) {
        parts.push(seg('View', 'view', [['team', 'team'], ['knowledge', 'knowledge']]));
    }
    if (state.screen === 'doc') parts.push(seg('Show', 'tab', [['read', 'document'], ['response', 'response']]));
    parts.push(seg('Theme', 'theme', [['dark', 'dark'], ['light', 'light']]));
    parts.push(html`<span class="seg"><span>Open</span>${raw(NAMED.map((d) => html`
        <a href="${docUrl(d.id, d.view)}" aria-pressed="${String(state.screen === 'doc' && state.id === d.id && state.view === d.view)}">${d.label}</a>`).join(''))}</span>`);
    for (const note of notes) parts.push(html`<span class="note ${note.warn ? 'warn' : ''}" id="${note.id}">${note.text}</span>`);
    document.getElementById('proto-bar').innerHTML = parts.join('');
}

function gaps(items) {
    return html`<section class="gaps" aria-label="What the build must close"><h2>What the build must close</h2>
        <ol>${raw(items.map((i) => html`<li>${i}</li>`).join(''))}</ol></section>`;
}

function queryBox(big) {
    return html`<form class="query" role="search" action="" method="get">
        <svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="11" cy="11" r="7"/><path d="m20 20-4-4"/></svg>
        <input type="search" name="q" value="${state.q}" placeholder="Search the documents" aria-label="Search the documents" ${raw(big ? 'autofocus' : '')} list="snapshot-queries">
        ${raw(state.env !== SNAPSHOT_ENV ? html`<input type="hidden" name="env" value="${state.env}">` : '')}
        ${raw(state.theme !== 'dark' ? html`<input type="hidden" name="theme" value="${state.theme}">` : '')}
        ${raw(state.results !== 'documents' ? html`<input type="hidden" name="results" value="${state.results}">` : '')}
      </form>`;
}

function suggestions(searches) {
    return html`<datalist id="snapshot-queries">${raw(searches.map((s) => html`<option value="${s.query}">`).join(''))}</datalist>
      <div class="suggest">${raw(searches.map((s) => html`
        <a href="${url({ screen: 'search', q: s.query, type: s.type })}">${s.query}${s.type ? ` · type ${s.type}` : ''}</a>`).join(''))}</div>`;
}

function snippet(value) {
    return escapeHtml(value).replace(/&lt;(\/?)b&gt;/g, '<$1b>');
}

function where(hit) {
    return html`<div class="where"><span class="chip type">${hit.type}</span><span class="path">${hit.path}</span></div>`;
}

function sectionName(hit) {
    return hit.heading_path.length ? hit.heading_path.join(' › ') : 'Top of the page';
}

function byDocument(hits, answer) {
    const groups = new Map();
    for (const hit of hits) {
        if (!groups.has(hit.org_id)) groups.set(hit.org_id, []);
        groups.get(hit.org_id).push(hit);
    }
    return [...groups.values()].map(([best, ...rest]) => html`
      <article class="result ${best.path === answer ? 'answers' : ''}" data-org-id="${best.org_id}">
        ${raw(where(best))}
        <h3><a href="${docUrl(best.org_id, 'team', best.anchor)}">${best.title}</a>
          ${raw(best.path === answer ? '<span class="answer-tag">answers the question</span>' : '')}</h3>
        <p class="section">${sectionName(best)}</p>
        <p class="snippet">${raw(snippet(best.snippet))}</p>
        ${raw(rest.length ? html`<div class="sitelinks">${raw(rest.map((h) => html`
            <a href="${docUrl(h.org_id, 'team', h.anchor)}">${sectionName(h)}</a>`).join(''))}</div>` : '')}
      </article>`).join('');
}

function bySection(hits, answer) {
    return hits.map((hit) => html`
      <article class="result ${hit.path === answer ? 'answers' : ''}" data-org-id="${hit.org_id}">
        ${raw(where(hit))}
        <h3><a href="${docUrl(hit.org_id, 'team', hit.anchor)}">${hit.title} › ${sectionName(hit)}</a>
          ${raw(hit.path === answer ? '<span class="answer-tag">answers the question</span>' : '')}</h3>
        <p class="snippet">${raw(snippet(hit.snippet))}</p>
        <p class="faint mono">rank ${hit.rank.toFixed(4)}</p>
      </article>`).join('');
}

const SEARCH_GAPS = [
    'Every answer is a snapshot of GET /v1/compass/search for a fixed query, first ten sections. The build searches as the person types.',
    'The snippet carries <b> markup from the server. Under decision 2 compass makes no HTML: the build wants the matched ranges as offsets, or the page escapes everything but <b>, as this one does.',
    'A section with almost no text (an empty PRs or Review table, a See also list) can rank above the section that answers. The ranking is the server\'s; the screen shows it as it comes.',
    'Facets and filters are Search the documents in the browser\'s; this screen has only the query box.',
];

async function searchScreen() {
    const searches = await load('search/index.json');
    if (!state.q) {
        pane.innerHTML = html`<div class="search-home">
            <img class="logo" src="compass_rose.svg" alt="">
            <div class="wordmark">com<span>pass</span></div>
            ${raw(queryBox(true))}
            <p class="faint">The snapshot holds the answers to these queries:</p>
            ${raw(suggestions(searches))}
          </div>${raw(gaps(SEARCH_GAPS))}`;
        return;
    }
    const wanted = state.q.trim().toLowerCase();
    const entry = searches.find((s) => s.query.toLowerCase() === wanted && s.type === state.type)
        ?? searches.find((s) => s.query.toLowerCase() === wanted);
    if (!entry) {
        pane.innerHTML = html`<div class="results-head">${raw(queryBox(false))}</div>
          <div class="empty"><h2>No snapshot answers this query</h2>
            <p class="muted">A prototype has no backend. The snapshot holds these queries:</p>
            ${raw(suggestions(searches))}</div>`;
        return;
    }
    const snap = await load(`search/${entry.n}.json`);
    const { hits, total } = snap.response;
    const docs = [...new Set(hits.map((h) => h.path))];
    const place = docs.indexOf(entry.answer);
    notes.push(place >= 0
        ? { id: 'answer-note', text: `The page that answers is document ${place + 1} of ${docs.length} here.`, warn: place > 0 }
        : { id: 'answer-note', text: `The page that answers, ${entry.answer}, is not in the first ${hits.length} sections.`, warn: true });
    pane.innerHTML = html`<div class="results-head">${raw(queryBox(false))}
        <p class="count">${total} sections match${entry.type ? `, type ${entry.type}` : ''}; the first ${hits.length}, closest first, in ${docs.length} documents. Snapshot of ${snap.response.synced_at}.</p></div>
      <div class="results" id="results">${raw(state.results === 'sections' ? bySection(hits, entry.answer) : byDocument(hits, entry.answer))}</div>
      ${raw(gaps(SEARCH_GAPS))}`;
}

async function documentIndex() {
    const index = (await load('documents/index.json')) ?? [];
    return [...index, { view: 'fixture', org_id: FIXTURE_ID, title: 'Fixture: raw HTML in a document', type: 'knowledge', path: 'snapshots/fixtures/raw_html.json', named: 'raw HTML' }];
}

async function documentsScreen() {
    const index = await documentIndex();
    const types = [...new Set(index.map((d) => d.type))].sort();
    const shown = index.filter((d) => !state.filter || d.type === state.filter)
        .sort((a, b) => (b.named ? 1 : 0) - (a.named ? 1 : 0) || a.title.localeCompare(b.title));
    pane.innerHTML = html`<div class="doc-list">
        <h1>Documents</h1>
        <p class="muted">The ${index.length} documents the snapshot holds: those the acceptance names, every search result, and what the named ones link to.</p>
        <div class="filters">${raw([['', 'all'], ...types.map((t) => [t, t])].map(([value, name]) => html`
          <a href="${url({ filter: value })}" aria-pressed="${String(state.filter === value)}">${name}</a>`).join(''))}</div>
        <table><thead><tr><th>Title</th><th>Type</th><th>View</th><th>Path</th></tr></thead><tbody>
        ${raw(shown.map((d) => html`<tr>
          <td><a href="${docUrl(d.org_id, d.view)}">${d.title}</a>${raw(d.named ? html` <span class="chip">${d.named}</span>` : '')}</td>
          <td><span class="chip type">${d.type}</span></td><td><span class="chip view">${d.view}</span></td>
          <td class="mono faint">${d.path}</td></tr>`).join(''))}
        </tbody></table></div>
        ${raw(gaps(['The list is the snapshot\'s, not GET /v1/compass/documents with its filters and paging, which Read a document in the browser and Search the documents in the browser use.']))}`;
}

const DOC_GAPS = [
    'body is today\'s format=org answer. anchors, links and images are assembled by snapshot.py: no route answers them yet. Read a document in the browser adds them to GET /v1/{environment}/documents/{id}.',
    'anchors come from the id attributes of the html answer\'s headings, the only place compass shows the anchors it stores today; that answer retires with Retire the HTML document route.',
    'images name an address on an image route under the view that does not exist yet; the bytes are copies from the checkout.',
    'Backlinks are GET /v1/{environment}/documents/{id}/backlinks, a route of their own, and stay one.',
];

function responseView(snap) {
    const r = snap.response;
    const cut = 600;
    const shown = { ...r, body: r.body.length > cut ? `${r.body.slice(0, cut)}… (${r.body.length - cut} more characters)` : r.body };
    return html`<p class="muted">What GET /v1/compass/documents/${r.document.org_id} would answer under the view ${snap.view}, as the design note proposes.</p>
      <pre class="card response" style="padding: 1rem">${JSON.stringify(shown, null, 2)}</pre>`;
}

function aside(snap, article) {
    const outline = [...article.querySelectorAll('h2, h3, h4, h5')].map((h) => {
        const level = Number(h.tagName[1]) - 1;
        const name = h.firstChild?.textContent ?? '';
        return html`<li class="l${level}"><a href="#${encodeURIComponent(h.id)}">${name}</a></li>`;
    });
    const first = new Map();
    for (const b of snap.backlinks) if (!first.has(b.document.org_id)) first.set(b.document.org_id, b);
    const backlinks = [...first.values()].map((b) => html`<li><a href="${docUrl(b.document.org_id, snap.view, b.anchor)}" title="${b.text}">${b.document.title}</a></li>`);
    return html`<section><h2 class="micro">On this page</h2><ol>${raw(outline.join(''))}</ol></section>
      <section><h2 class="micro">Linked from (${backlinks.length})</h2><ul>${raw(backlinks.join('') || '<li class="faint">Nothing links here.</li>')}</ul></section>`;
}

async function docScreen() {
    const path = state.id === FIXTURE_ID ? 'fixtures/raw_html.json' : `documents/${state.view}/${state.id}.json`;
    const snap = await load(path);
    if (!snap) {
        const other = (await documentIndex()).find((d) => d.org_id === state.id && d.view !== state.view);
        pane.innerHTML = html`<div class="empty"><h1>No snapshot of this document under the view ${state.view}</h1>
          <p class="muted">compass answers 404 for a document outside the caller's view, and the snapshot holds only the documents the prototype opens.</p>
          ${raw(other ? html`<p><a href="${docUrl(state.id, other.view)}">Open it under the view ${other.view}</a></p>` : '')}</div>`;
        return;
    }
    const r = snap.response;
    const d = r.document;
    pane.innerHTML = html`<div class="reader">
        <div>
          <header class="doc-head">
            <div class="meta"><span class="chip type">${d.type}</span><span class="chip view" title="The view the document was read through">view ${snap.view}</span><span class="mono">${d.path}</span></div>
            <h1>${d.title}</h1>
            <p class="muted">${d.description}</p>
            <div class="meta"><span>updated ${d.updated}</span>${raw(d.tags.map((t) => html`<span class="chip">${t}</span>`).join(''))}</div>
          </header>
          <nav class="tabs" aria-label="Show">
            <a href="${url({ tab: 'read' })}" aria-selected="${String(state.tab === 'read')}">Document</a>
            <a href="${url({ tab: 'response' })}" aria-selected="${String(state.tab === 'response')}">Response</a>
          </nav>
          <article class="org" id="article"></article>
        </div>
        <aside id="aside"></aside>
      </div>${raw(gaps(DOC_GAPS))}`;
    const article = document.getElementById('article');
    if (state.tab === 'response') {
        article.innerHTML = responseView(snap);
        return;
    }
    const rendered = renderOrg(r, snap.view);
    article.innerHTML = rendered.html;
    document.getElementById('aside').innerHTML = aside(snap, article);
    notes.push({
        id: 'anchor-note',
        text: `${r.anchors.length} anchors from compass, ${rendered.headings} headings parsed`,
        warn: r.anchors.length !== rendered.headings,
    });
    land();
    window.addEventListener('hashchange', land);
    // An image that loads after the jump moves the heading, so jump again once all have.
    await Promise.all([...article.querySelectorAll('img')].map((img) => img.decode().catch(() => {})));
    land();
}

function land() {
    for (const old of document.querySelectorAll('.landed')) old.classList.remove('landed');
    const anchor = decodeURIComponent(location.hash.slice(1));
    const target = anchor && document.getElementById(anchor);
    if (target) {
        target.classList.add('landed');
        target.scrollIntoView({ block: 'start' });
    }
}

function laterScreen(screen) {
    pane.innerHTML = html`<div class="later-pane">
        <span class="micro" style="color: var(--color-roadmap)">Not drawn here</span>
        <h1>${screen.label}</h1>
        <p class="muted">${screen.later} draws ${screen.then}. This prototype draws the shell, search and the document view.</p>
      </div>`;
}

async function main() {
    document.documentElement.dataset.theme = state.theme;
    rail();
    if (location.protocol === 'file:') {
        pane.innerHTML = html`<div class="empty"><h1>Serve this folder to open the prototype</h1>
          <p class="muted">The page reads its JSON snapshots beside it, which a browser refuses to do from a file. Any static server works, for example:</p>
          <pre class="card response" style="padding: 1rem">python3 -m http.server -d doc/prototypes/web/shell-and-reader 8000</pre></div>`;
        protoBar();
        return;
    }
    await environments();
    const screen = SCREENS.find((s) => s.key === state.screen);
    if (state.env !== SNAPSHOT_ENV) {
        pane.innerHTML = html`<div class="empty"><h1>No snapshot of ${state.env}</h1>
          <p class="muted">The prototype holds snapshots of the ${SNAPSHOT_ENV} environment only. The build reads every environment compass.http lists.</p>
          <p><a href="${url({ env: SNAPSHOT_ENV })}">Back to ${SNAPSHOT_ENV}</a></p></div>`;
    } else if (state.screen === 'doc' && state.id) {
        await docScreen();
    } else if (screen?.later) {
        laterScreen(screen);
    } else if (state.screen === 'documents' || state.screen === 'doc') {
        await documentsScreen();
    } else {
        await searchScreen();
    }
    protoBar();
    document.body.dataset.ready = 'true';
}

main();
