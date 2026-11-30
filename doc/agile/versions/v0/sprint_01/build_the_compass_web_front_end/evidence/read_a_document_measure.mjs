#!/usr/bin/env node
/*
 * Renders every document of an environment as compass.web's document view
 * does, from a running compass serve, and checks the response against the
 * org it renders.
 *
 * For each document with an :ID:, it asks GET /v1/{environment}/documents/{id}
 * through a view, renders the org with @compass/pages' renderOrg, and counts:
 * the documents whose parsed headings number the anchors compass sent; each
 * id:, file: and proj: link and image uniorg finds, and whether the response
 * lists it under the key the page looks it up by; the links resolved and not;
 * the images with an address, and that each address answers an image. It
 * prints one line per mismatch and then the totals.
 *
 *   node read_a_document_measure.mjs <compass.web directory> [--base URL]
 *        [--environment NAME] [--view NAME]
 *
 * The compass.web directory is projects/compass.web of a checkout whose
 * @compass/pages is built (npm run build there).
 */

import { createRequire } from 'node:module';
import { performance } from 'node:perf_hooks';
import { resolve as resolvePath } from 'node:path';
import { pathToFileURL } from 'node:url';
import { parseArgs } from 'node:util';

const { values, positionals } = parseArgs({
    allowPositionals: true,
    options: {
        base: { type: 'string', default: 'http://127.0.0.1:8433' },
        environment: { type: 'string', default: 'compass' },
        view: { type: 'string', default: 'team' },
    },
});
const web = positionals[0] === undefined ? undefined : resolvePath(positionals[0]);
if (web === undefined) {
    console.error('usage: read_a_document_measure.mjs <compass.web directory> [--base URL]');
    process.exit(2);
}
const pages = `${web}/packages/pages`;
const resolve = createRequire(`${pages}/package.json`).resolve;
const load = (path) => import(pathToFileURL(path).href);
const { renderOrg, linkKey, stripHeader } = await load(`${pages}/dist/org.js`);
const { unified } = await load(resolve('unified'));
const { default: uniorgParse } = await load(resolve('uniorg-parse'));
const { default: uniorg2rehype } = await load(resolve('uniorg-rehype'));

const environment = encodeURIComponent(values.environment);
async function get(path) {
    const response = await fetch(`${values.base}/${path}`, {
        headers: { Accept: 'application/json', 'Compass-View': values.view },
    });
    if (!response.ok) throw new Error(`GET ${path} answered ${response.status}`);
    return response.json();
}

/** Each href and src uniorg gives the org, before compass.web resolves any. */
function written(body) {
    const processor = unified().use(uniorgParse).use(uniorg2rehype);
    const org = processor.parse(stripHeader(body));
    let headings = 0;
    const count = (node) => {
        if (node.type === 'section') headings += 1;
        for (const child of node.children ?? []) count(child);
    };
    count(org);
    const tree = processor.runSync(org);
    const links = [];
    const images = [];
    const walk = (node) => {
        if (node.type === 'element') {
            if (node.tagName === 'a' && typeof node.properties.href === 'string')
                links.push(node.properties.href);
            if (node.tagName === 'img' && typeof node.properties.src === 'string')
                images.push(node.properties.src);
        }
        for (const child of node.children ?? []) walk(child);
    };
    walk(tree);
    return { headings, links, images };
}

function slug(text) {
    const bytes = new TextEncoder().encode(text.toLowerCase());
    let out = '';
    let hyphen = false;
    for (const b of bytes) {
        const keep = (b >= 0x61 && b <= 0x7a) || (b >= 0x30 && b <= 0x39) || b >= 0x80;
        if (!keep) {
            hyphen = out.length > 0;
            continue;
        }
        if (hyphen) out += '-';
        hyphen = false;
        out += String.fromCharCode(b);
    }
    return out;
}

const ID_ANCHOR = /^[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}$/i;

/** @p text's UTF-8 bytes, one character each, as slug writes them. */
function bytes(text) {
    return String.fromCharCode(...new TextEncoder().encode(text));
}

/**
 * Whether the anchor a drawn heading got is the one compass made for that
 * heading: an :ID:, or a slug whose last word is in the slug of the
 * heading's text. uniorg's text may carry a TODO keyword or tags, and
 * compass's slug reads A_B as a subscript, dropping the underscore.
 */
function anchorFits(heading) {
    if (ID_ANCHOR.test(heading.anchor) || heading.text.trim() === '') return true;
    const last = bytes(heading.anchor.replace(/-\d+$/, '')).split('-').at(-1) ?? '';
    return [heading.text, heading.text.replace(/[_^]/g, '')].some((t) => slug(t).includes(last));
}

const ids = [];
for (let offset = 0; ; offset += 100) {
    const page = await get(`v1/${environment}/documents?limit=100&offset=${offset}`);
    for (const d of page.documents) if (d.org_id !== '') ids.push(d.org_id);
    if (page.documents.length === 0 || offset + 100 >= page.total) break;
}

const totals = {
    documents: ids.length,
    headingsCounted: 0,
    headingsDrawn: 0,
    headingsFit: 0,
    links: 0,
    linksListed: 0,
    linksResolved: 0,
    linksToImages: 0,
    images: 0,
    imagesListed: 0,
    imagesAddressed: 0,
    imagesRead: 0,
};
const renderMs = [];
let slowest = { ms: 0, path: '' };
const labels = {
    unresolved: (w) => w,
    noImage: (w) => w,
    imageLink: (w) => w,
    headingLink: '#',
};
for (const id of ids) {
    const response = await get(`v1/${environment}/documents/${encodeURIComponent(id)}?format=org`);
    const started = performance.now();
    const rendered = renderOrg(response, (t) => `/docs/${t.org_id}`, labels);
    const ms = performance.now() - started;
    renderMs.push(ms);
    if (ms > slowest.ms) slowest = { ms, path: response.document.path };
    const found = written(response.body);
    if (found.headings === response.anchors.length) totals.headingsCounted += 1;
    else
        console.log(
            `headings ${id} ${response.document.path}: ${found.headings} written, ${response.anchors.length} anchors`,
        );
    for (const h of rendered.headings) {
        totals.headingsDrawn += 1;
        if (anchorFits(h)) totals.headingsFit += 1;
        else console.log(`anchor ${id} ${response.document.path}: "${h.text}" got ${h.anchor}`);
    }
    const links = new Map(response.links.map((l) => [l.written, l.target]));
    const images = new Map(response.images.map((i) => [i.written, i.address]));
    for (const href of found.links) {
        const key = linkKey(href);
        if (key === undefined) continue;
        totals.links += 1;
        if (!links.has(key)) {
            if (images.has(key)) totals.linksToImages += 1;
            else console.log(`unlisted link ${id} ${response.document.path}: ${href}`);
            continue;
        }
        totals.linksListed += 1;
        if (links.get(key) !== null) totals.linksResolved += 1;
    }
    for (const src of found.images) {
        const key = linkKey(src);
        if (key === undefined) continue;
        totals.images += 1;
        if (!images.has(key)) {
            console.log(`unlisted image ${id} ${response.document.path}: ${src}`);
            continue;
        }
        totals.imagesListed += 1;
        const address = images.get(key);
        if (address === null) {
            console.log(`no address ${id} ${response.document.path}: ${src}`);
            continue;
        }
        totals.imagesAddressed += 1;
        const image = await get(address.replace(/^\/+/, ''));
        if (image.media_type.startsWith('image/') && image.bytes.length > 0) totals.imagesRead += 1;
    }
}
renderMs.sort((a, b) => a - b);
const at = (q) => renderMs[Math.min(renderMs.length - 1, Math.floor(q * renderMs.length))] ?? 0;
console.log(JSON.stringify(totals));
console.log(
    `render ms: median ${at(0.5).toFixed(1)}, p95 ${at(0.95).toFixed(1)}, max ${at(1).toFixed(1)} (${slowest.path})`,
);
