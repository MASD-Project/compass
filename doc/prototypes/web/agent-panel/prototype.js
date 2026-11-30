'use strict';

const READER = '../shell-and-reader/';
const GRAPH = '../link-graph/';

const MODELS = {
    'lfm3-1.7b': 'LFM3 1.7B',
    'qwen2.5-7b': 'Qwen2.5 7B',
};

const SPEEDS = { recorded: 1, fast: 4, instant: Infinity };

const ICONS = {
    search: '<circle cx="11" cy="11" r="7"/><path d="m20 20-4-4"/>',
    documents: '<path d="M14 3H6v18h12V7z"/><path d="M14 3v4h4M9 12h6M9 16h6"/>',
    sprint: '<rect x="3" y="4" width="5" height="16" rx="1"/><rect x="10" y="4" width="5" height="10" rx="1"/><rect x="17" y="4" width="4" height="13" rx="1"/>',
    testing: '<path d="M9 3h6M10 3v6l-5 9a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-9V3"/>',
    graph: '<circle cx="6" cy="6" r="2.5"/><circle cx="18" cy="8" r="2.5"/><circle cx="10" cy="18" r="2.5"/><path d="m8.2 7.2 7.5.6M7 8.4l2.2 7.2M16.5 10l-5 6"/>',
    agent: '<path d="M4 5h16v11H9l-5 4z"/><path d="M9 10h.01M12 10h.01M15 10h.01"/>',
};

const SCREENS = [
    { key: 'search', label: 'Search', href: READER },
    { key: 'documents', label: 'Documents', href: `${READER}?screen=documents` },
    { key: 'sprint', label: 'Sprint', href: `${READER}?screen=sprint`, later: true },
    { key: 'testing', label: 'Testing', href: `${READER}?screen=testing`, later: true },
    { key: 'graph', label: 'Graph', href: GRAPH },
    { key: 'agent', label: 'Agent' },
];

const params = new URLSearchParams(location.search);
const state = {
    view: params.get('view') === 'decision9' ? 'decision9' : 'questions',
    model: MODELS[params.get('model')] ? params.get('model') : 'lfm3-1.7b',
    q: params.get('q') || '',
    speed: SPEEDS[params.get('speed')] ? params.get('speed') : 'recorded',
    theme: params.get('theme') === 'light' ? 'light' : 'dark',
};

/* What the browser check reads: every paint of an answer, and when the replay finished. */
const app = { state, paints: [], done: false };
window.agentPanel = app;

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
const seconds = (ms) => `${(ms / 1000).toFixed(ms < 10000 ? 1 : 0)} s`;

function query(changes = {}) {
    const next = { ...state, ...changes };
    const out = new URLSearchParams();
    if (next.view !== 'questions') out.set('view', next.view);
    if (next.model !== 'lfm3-1.7b') out.set('model', next.model);
    if (next.q) out.set('q', next.q);
    if (next.speed !== 'recorded') out.set('speed', next.speed);
    if (next.theme !== 'dark') out.set('theme', next.theme);
    return `?${out}`;
}

async function loadJson(path) {
    const response = await fetch(path);
    if (!response.ok) throw new Error(`${response.status} ${path}`);
    return response.json();
}

/* The reader prototype's snapshot index: which documents it opens, and through which view. */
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

function readerUrl(passage, views) {
    const out = new URLSearchParams({ screen: 'doc', id: passage.org_id });
    const view = views.get(passage.org_id);
    if (view && view !== 'team') out.set('view', view);
    if (state.theme !== 'dark') out.set('theme', state.theme);
    return `${READER}?${out}${passage.anchor ? `#${encodeURIComponent(passage.anchor)}` : ''}`;
}

function rail() {
    $('rail').innerHTML = SCREENS.map((s) => html`<a href="${s.key === 'agent' ? query({ q: '' }) : s.href}" ${raw(s.key === 'agent' ? 'aria-current="page"' : '')}>
          <svg viewBox="0 0 24 24" aria-hidden="true">${raw(ICONS[s.key])}</svg>${s.label}
          ${raw(s.later ? '<span class="later">later</span>' : '')}</a>`).join('');
}

/* A passage's place in the prompt, as a link the reader opens at its heading, or a link out for ORE Studio's help. */
function citeChip(n, passages, views) {
    const p = passages[n - 1];
    if (!p) return html`<s class="cite dropped" title="No passage ${n} was given, so the loop dropped this citation">${n}</s>`;
    if (p.source === 'ore') {
        return html`<a class="cite ore" href="${p.url}" target="_blank" rel="noopener noreferrer" title="ORE Studio help › ${p.title}">${n}</a>`;
    }
    const where = [p.title, ...p.heading_path].join(' › ');
    if (!views.has(p.org_id)) return html`<span class="cite" title="${where} (not in the reader's snapshot)">${n}</span>`;
    return html`<a class="cite" href="${readerUrl(p, views)}" title="${where}">${n}</a>`;
}

/* Enough Markdown for a small model's answer: paragraphs, lists, bold, code, links and [n] citations. */
function render(text, passages, views) {
    const inline = (line) => escapeHtml(line)
        .replace(/`([^`]+)`/g, '<code>$1</code>')
        .replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>')
        .replace(/\[([^\]]+)\]\((https:\/\/[^)\s]+)\)/g, (_, label, href) =>
            `<a href="${href}" target="_blank" rel="noopener noreferrer">${label}</a>`)
        .replace(/\[(\d+(?:\s*,\s*\d+)*)\]/g, (_, group) =>
            group.split(/\s*,\s*/).map((n) => citeChip(Number(n), passages, views)).join(''));
    const blocks = [];
    let list = null;
    for (const line of text.split('\n')) {
        const item = /^\s*(?:([-*])|(\d+)\.)\s+(.*)$/.exec(line);
        if (item) {
            const tag = item[1] ? 'ul' : 'ol';
            if (!list || list.tag !== tag) blocks.push(list = { tag, items: [] });
            list.items.push(inline(item[3]));
        } else if (line.trim()) {
            list = null;
            const last = blocks[blocks.length - 1];
            if (last && last.tag === 'p' && !last.closed) last.lines.push(inline(line));
            else blocks.push({ tag: 'p', lines: [inline(line)] });
        } else {
            list = null;
            const last = blocks[blocks.length - 1];
            if (last) last.closed = true;
        }
    }
    return blocks.map((b) => b.tag === 'p'
        ? `<p>${b.lines.join('<br>')}</p>`
        : `<${b.tag}>${b.items.map((i) => `<li>${i}</li>`).join('')}</${b.tag}>`).join('');
}

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

/* Plays one recorded stream into an element: the wait before the first token, then each token at its time. */
async function play({ answerEl, statusEl, startMs, tokens, passages, views, label, phases }) {
    const speed = SPEEDS[state.speed];
    const t0 = performance.now();
    const at = (ms) => (speed === Infinity ? 0 : ms / speed);
    const tick = setInterval(() => {
        const elapsed = (performance.now() - t0) * (speed === Infinity ? 1 : speed);
        const phase = phases.filter((p) => elapsed >= p.from).pop();
        if (phase && statusEl.dataset.phase !== 'streaming') statusEl.querySelector('.text').textContent = `${phase.text} · ${seconds(elapsed)}`;
    }, 100);
    let text = '';
    for (const [ms, piece] of tokens) {
        const due = t0 + at(startMs + ms);
        const now = performance.now();
        if (due > now) await wait(due - now);
        if (!text) {
            statusEl.dataset.phase = 'streaming';
            statusEl.querySelector('.text').textContent = `Writing · ${label}`;
        }
        text += piece;
        answerEl.innerHTML = render(text, passages, views).replace(/<\/(p|ul|ol)>$/, '<span class="caret"></span></$1>');
        app.paints.push({ at: performance.now(), length: text.length, target: answerEl.id });
    }
    clearInterval(tick);
    answerEl.innerHTML = render(text, passages, views);
    statusEl.classList.add('done');
    return text;
}

function statusLine(id) {
    return html`<div class="status" id="${id}"><span class="dot"></span><span class="text">Searching compass</span></div>`;
}

function sourcesList(citations, passages, views) {
    if (!citations.length) return '<p class="hint">The answer cites no passage.</p>';
    return `<div class="sources">${citations.map((n) => {
        const p = passages[n - 1];
        if (p.source === 'ore') {
            return html`<div class="source"><span class="n">${raw(citeChip(n, passages, views))}</span>
              <a class="title" href="${p.url}" target="_blank" rel="noopener noreferrer">${p.title}</a>
              <span class="where">ORE Studio help, from ores.agent's search_help</span>
              <span class="path">${p.url}</span></div>`;
        }
        const heading = p.heading_path.length ? p.heading_path.join(' › ') : 'top of the page';
        const title = views.has(p.org_id)
            ? html`<a class="title" href="${readerUrl(p, views)}">${p.title}</a>`
            : html`<span class="title">${p.title}</span>`;
        return html`<div class="source"><span class="n">${raw(citeChip(n, passages, views))}</span>
          ${raw(title)}
          <span class="where"><span class="chip type">${p.type}</span> ${heading}</span>
          <span class="path">${p.path}${raw(views.has(p.org_id) ? '' : ' <span class="offline">· not in the reader\'s snapshot</span>')}</span></div>`;
    }).join('')}</div>`;
}

function given(passages, queries) {
    return html`<details class="given"><summary>What the loop searched and handed the model</summary>
      <p class="hint">Searched compass.http for ${raw(queries.map((q) => html`<code>${q}</code>`).join(', '))}.</p>
      <ol>${raw(passages.map((p) => html`<li><b>${p.source === 'ore' ? `ORE Studio help › ${p.title}` : [p.title, ...p.heading_path].join(' › ')}</b>${raw(p.moved_from_weak_section ? ' <span class="faint">(the match was an empty or link-only section; the loop gave the page\'s first section with text)</span>' : '')}<pre>${p.text}</pre></li>`).join(''))}</ol>
    </details>`;
}

function verdict(score) {
    return score.any
        ? html`<span class="verdict right" title="Expected: ${score.expected.join(', ')}">cites an expected document</span>`
        : html`<span class="verdict wrong" title="Expected: ${score.expected.join(', ')}">misses the expected documents</span>`;
}

function home(rec) {
    $('pane').innerHTML = html`<div class="agent-home">
        <img class="logo" src="compass_rose.svg" alt="">
        <h1>Ask about compass's documents</h1>
        <form class="ask" id="ask"><input id="ask-input" placeholder="Ask a question, or pick a recorded one below" autocomplete="off"><button>Ask</button></form>
        <p class="hint" id="ask-hint">This prototype has no model and no server: it replays the answers ${MODELS[state.model]} gave on ${rec.recorded_at.slice(0, 10)}.</p>
        <div class="suggest">${raw(rec.questions.map((q) => html`<a href="${query({ q: q.id })}">${q.question}</a>`).join(''))}</div>
      </div>`;
    $('ask').addEventListener('submit', (event) => {
        event.preventDefault();
        const typed = $('ask-input').value.trim().toLowerCase();
        const match = rec.questions.find((q) => q.question.toLowerCase() === typed);
        if (match) location.href = query({ q: match.id });
        else $('ask-hint').textContent = 'Only the recorded questions have answers here. Pick one below.';
    });
}

async function questionView(rec, views) {
    const q = rec.questions.find((x) => x.id === state.q);
    if (!q) return home(rec);
    const a = q.answer;
    const passages = q.retrieval.passages;
    $('pane').innerHTML = html`<div class="thread">
        <div class="picker">${raw(rec.questions.map((x) => html`<a href="${query({ q: x.id })}" aria-current="${String(x.id === q.id)}" title="${x.question}">${x.id.replace('q', '')}</a>`).join(''))}</div>
        <div class="asked">${q.question}</div>
        <section class="turn">
          <div class="who-row"><img src="compass_rose.svg" alt=""><span class="name">compass agent</span><span class="chip">${MODELS[state.model]}</span></div>
          ${raw(statusLine('status'))}
          <div class="answer" id="answer"></div>
          <div id="after" hidden></div>
        </section>
      </div>`;
    const phases = [
        { from: 0, text: 'Searching compass' },
        { from: q.retrieval.ms, text: `Reading ${passages.length} sections` },
    ];
    await play({ answerEl: $('answer'), statusEl: $('status'), startMs: q.retrieval.ms, tokens: a.tokens, passages, views, label: MODELS[state.model], phases });
    $('status').querySelector('.text').textContent = `Answered in ${seconds(q.retrieval.ms + a.total_ms)}`;
    const after = $('after');
    after.innerHTML = html`<div class="turn">
        <span class="micro">Sources</span>
        ${raw(sourcesList(a.citations, passages, views))}
        <div class="meta-row">
          <span>first token <b>${seconds(a.first_token_after_question_ms)}</b> after asking</span>
          <span><b>${a.tokens_per_second}</b> tokens a second</span>
          <span><b>${a.prompt_tokens}</b> prompt tokens</span>
          <span><b>${a.generated_tokens}</b> generated</span>
          ${raw(verdict(q.score))}
          ${raw(a.dropped_citations.length ? html`<span>dropped citations: ${a.dropped_citations.join(', ')}</span>` : '')}
        </div>
        ${raw(given(passages, q.retrieval.queries))}
      </div>`;
    after.hidden = false;
}

function calls(list, rephraseMs) {
    return `<ul class="calls">${list.map((c, i) => html`<li><span class="tool">search_help</span><code>${c.query}</code>
        <span class="${c.result.matches.length ? 'hit' : 'miss'}">${c.result.matches.length ? c.result.matches.map((m) => m.title).join('; ') : 'not found'}</span>
        ${raw(i === 1 ? html`<span class="faint">query proposed by the model in ${seconds(rephraseMs)}</span>` : '')}</li>`).join('')}
        ${list.length === 1 && rephraseMs != null ? html`<li class="faint">The model proposed no other query (${seconds(rephraseMs)}).</li>` : ''}</ul>`;
}

async function decision9(rec, views) {
    const q = rec.mixed.find((x) => x.id === state.q) || rec.mixed[0];
    const two = q.two_agents;
    const one = q.one_agent;
    const c = two.compass;
    const mcpSearches = one.retrieval.mcp_requests.filter(([, what]) => what.includes('search_documents')).length;
    const mcpReads = one.retrieval.mcp_requests.filter(([, what]) => what.includes('get_document')).length;
    $('pane').innerHTML = html`<div class="compare-head">
        <span class="micro">Open decision 9 · how ORE Studio's agent reaches compass</span>
        <div class="picker">${raw(rec.mixed.map((x) => html`<a href="${query({ q: x.id })}" aria-current="${String(x.id === q.id)}">${x.id}</a>`).join(''))}</div>
        <h1>${q.question}</h1>
        <p class="hint">Both sides run the same model, ${MODELS[state.model]}, on one llama-server. ORE Studio's MCP is a recording of ores.agent's search_help and its help index, from ORE Studio's committed help.ts; compass's side is the live compass.http.</p>
      </div>
      <div class="compare">
        <section class="lane">
          <h2>(a) Two agents <span class="faint">compass's agent for the documents, ORE Studio's for the system</span></h2>
          <div class="agent-card">
            <div class="who-row"><img src="compass_rose.svg" alt=""><span class="name">compass agent</span><span class="chip">compass.http search</span></div>
            ${raw(statusLine('status-a'))}
            <div class="answer" id="answer-a"></div>
            <div id="after-a" hidden></div>
          </div>
          <div class="agent-card ore">
            <div class="who-row"><span class="name">ORE Studio agent</span><span class="chip">ores.agent help path</span></div>
            ${raw(statusLine('status-o'))}
            <div class="answer" id="answer-o"></div>
            <div id="after-o" hidden></div>
          </div>
        </section>
        <section class="lane">
          <h2>(b) One ORE Studio agent with both MCP servers <span class="faint">compass's /mcp and ORE Studio's</span></h2>
          <div class="agent-card">
            <div class="who-row"><span class="name">ORE Studio agent</span><span class="chip">compass /mcp + search_help</span></div>
            ${raw(statusLine('status-b'))}
            <div class="answer" id="answer-b"></div>
            <div id="after-b" hidden></div>
          </div>
        </section>
      </div>
      <table class="times" id="times">
        <thead><tr><th></th><th>Answers</th><th>First token after asking</th><th>Total</th><th>Cites the compass document</th><th>Cites the ORE Studio page</th></tr></thead>
        <tbody>
          <tr><td>(a) Two agents</td><td>two, one from each agent</td><td class="num">${seconds(c.answer.first_token_after_question_ms)}</td><td class="num">${seconds(two.ms)}</td><td>${c.score.any ? 'yes' : 'no'}</td><td>${two.ore.score.any ? 'yes' : 'no'}</td></tr>
          <tr><td>(b) One agent, both MCP servers</td><td>one</td><td class="num">${seconds(one.answer.first_token_after_question_ms)}</td><td class="num">${seconds(one.ms)}</td><td>${one.score.hit.some((h) => !h.startsWith('https://')) ? 'yes' : 'no'}</td><td>${one.score.hit.some((h) => h.startsWith('https://')) ? 'yes' : 'no'}</td></tr>
        </tbody>
      </table>`;

    const runA = (async () => {
        await play({ answerEl: $('answer-a'), statusEl: $('status-a'), startMs: c.retrieval.ms, tokens: c.answer.tokens, passages: c.retrieval.passages, views, label: MODELS[state.model],
            phases: [{ from: 0, text: 'Searching compass' }, { from: c.retrieval.ms, text: `Reading ${c.retrieval.passages.length} sections` }] });
        $('status-a').querySelector('.text').textContent = `Answered in ${seconds(c.retrieval.ms + c.answer.total_ms)}`;
        $('after-a').innerHTML = html`<span class="micro">Sources</span>${raw(sourcesList(c.answer.citations, c.retrieval.passages, views))}${raw(given(c.retrieval.passages, c.retrieval.queries))}`;
        $('after-a').hidden = false;
        const ore = two.ore;
        const oreMs = Math.max(0, two.ms - c.retrieval.ms - c.answer.total_ms);
        const speed = SPEEDS[state.speed];
        $('status-o').querySelector('.text').textContent = ore.rephrase_ms != null ? 'Searching the help, then asking the model for a shorter query' : 'Searching the help';
        if (speed !== Infinity) await wait(oreMs / speed);
        $('answer-o').innerHTML = render(ore.answer, [], views);
        app.paints.push({ at: performance.now(), length: ore.answer.length, target: 'answer-o' });
        $('status-o').classList.add('done');
        $('status-o').querySelector('.text').textContent = `Answered in ${seconds(oreMs)}, from the help index as written, with no model writing`;
        $('after-o').innerHTML = html`${raw(calls(ore.calls, ore.rephrase_ms))}${raw(ore.routed_to_help ? '' : '<p class="hint">ores.agent\'s helpQuery would not send this question down the help path at all; the run asked the help anyway.</p>')}`;
        $('after-o').hidden = false;
    })();

    const ore = one.retrieval.ore;
    const runB = (async () => {
        await play({ answerEl: $('answer-b'), statusEl: $('status-b'), startMs: one.ms - one.answer.total_ms, tokens: one.answer.tokens, passages: one.passages, views, label: MODELS[state.model],
            phases: [{ from: 0, text: `Searching compass's /mcp (${mcpSearches} search_documents, ${mcpReads} get_document)` },
                { from: one.retrieval.compass_mcp.ms, text: ore.rephrase_ms != null ? 'Searching ORE Studio\'s help, then asking the model for a shorter query' : 'Searching ORE Studio\'s help' },
                { from: one.ms - one.answer.total_ms, text: `Reading ${one.passages.length} passages` }] });
        $('status-b').querySelector('.text').textContent = `Answered in ${seconds(one.ms)}`;
        $('after-b').innerHTML = html`<span class="micro">Sources</span>${raw(sourcesList(one.answer.citations, one.passages, views))}
          ${raw(calls(ore.calls, ore.rephrase_ms))}
          ${raw(given(one.passages, one.retrieval.compass_mcp.queries))}`;
        $('after-b').hidden = false;
    })();
    await Promise.all([runA, runB]);
}

function protoBar(rec) {
    const parts = [html`<span class="who">Prototype</span>`];
    const seg = (label, key, options, extra = {}) => html`<span class="seg"><span>${label}</span>${raw(options.map(([value, name]) =>
        html`<a href="${query({ [key]: value, ...extra })}" aria-pressed="${String(state[key] === value)}">${name}</a>`).join(''))}</span>`;
    parts.push(seg('View', 'view', [['questions', 'ten questions'], ['decision9', 'decision 9']], { q: '' }));
    parts.push(seg('Model', 'model', Object.entries(MODELS)));
    parts.push(seg('Speed', 'speed', [['recorded', 'as recorded'], ['fast', '4×'], ['instant', 'instant']]));
    parts.push(seg('Theme', 'theme', [['dark', 'dark'], ['light', 'light']]));
    if (rec) parts.push(html`<span class="note">Replaying ${rec.model.label} on llama.cpp b12172, CPU only (${rec.machine.cpu}), recorded ${rec.recorded_at}</span>`);
    $('proto-bar').innerHTML = parts.join('');
}

async function main() {
    document.documentElement.dataset.theme = state.theme;
    rail();
    protoBar(null);
    let rec;
    try {
        rec = await loadJson(`recordings/${state.model}.json`);
    } catch (error) {
        const fromFile = location.protocol === 'file:';
        $('pane').innerHTML = html`<div class="error"><h1>No recording</h1>
          <p class="muted">${fromFile ? 'A browser does not let a page opened from a file read its recordings. Serve the folder above this one:' : String(error)}</p>
          ${raw(fromFile ? '<pre class="mono">python3 -m http.server -d doc/prototypes/web 8000</pre>' : '')}</div>`;
        app.done = true;
        return;
    }
    protoBar(rec);
    $('synced').textContent = `synced ${rec.compass.synced_at}`;
    const views = await readerIndex();
    if (state.view === 'decision9') await decision9(rec, views);
    else await questionView(rec, views);
    app.done = true;
}

main();
