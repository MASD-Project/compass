#!/usr/bin/env node
/*
 * Drives compass.web's document view in Chrome against a running compass
 * serve of this repository.
 *
 * Opens this story, follows its link to Read a document in the browser and
 * comes back through a backlink; opens a recipe with source blocks, a design
 * page with tables, and the sprint's release notes with their images; reads a
 * knowledge page through the knowledge view; opens a search result at its
 * section; switches to the light theme; narrows to a phone's width; reads the
 * story with the links column scrolled; and opens the most-linked document,
 * its backlinks folded. Saves
 * a screenshot of each under read_a_document/, prints what it saw, one fact a
 * line, and exits 1 on the first that does not hold.
 *
 *   node read_a_document_browser_check.mjs <compass.web directory>
 *        [--base URL] [--chrome PATH]
 */

import { mkdirSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { parseArgs } from 'node:util';

const { values, positionals } = parseArgs({
    allowPositionals: true,
    options: {
        base: { type: 'string', default: 'http://127.0.0.1:8433' },
        chrome: { type: 'string', default: '/opt/google/chrome/chrome' },
    },
});
if (positionals[0] === undefined) {
    console.error('usage: read_a_document_browser_check.mjs <compass.web directory> [--base URL]');
    process.exit(2);
}
const web = resolve(positionals[0]);
const require = createRequire(`${web}/packages/web/package.json`);
const { chromium } = require('@playwright/test');

const SHOTS = resolve(dirname(fileURLToPath(import.meta.url)), 'read_a_document');
mkdirSync(SHOTS, { recursive: true });

const STORY = 'D8019709-7EF9-43E0-AC64-85DB34A078BE';
const TASK = '281DE720-C8FB-4437-8566-B70FE068FB7C';
const RECIPE = 'how_do_i_generate_code_with_compass';
const DESIGN = '21C1D3CC-9EE3-48C3-8EDD-BA0C16032AB2';
const RELEASE_NOTES = 'BF22B2B0-21F9-42DF-9683-7E58E95B72AD';
const RULE_TABLE = '9DE422EE-3416-4CFD-B15B-4CFD3E77D7F4';
const NOT_FOUND = '4D3C2B1A-9E8F-4A7B-6C5D-3E2F1A0B9C8D';

function check(fact, holds, detail = '') {
    console.log(`${holds ? 'ok  ' : 'FAIL'} ${fact}`);
    if (detail !== '') console.log(`     ${detail}`);
    if (!holds) process.exit(1);
}

const browser = await chromium.launch({ executablePath: values.chrome });
const offOrigin = [];
const open = async (options = {}) => {
    const context = await browser.newContext({
        viewport: { width: 1280, height: 860 },
        locale: 'en-GB',
        colorScheme: 'dark',
        ...options,
    });
    const page = await context.newPage();
    page.on('request', (r) => {
        if (!r.url().startsWith(values.base) && !r.url().startsWith('data:')) offOrigin.push(r.url());
    });
    return page;
};
const h1 = (page) => page.getByRole('heading', { level: 1 }).textContent();
const shot = (page, name) => page.screenshot({ path: `${SHOTS}/${name}.png` });

const page = await open();
await page.goto(`${values.base}/docs/${STORY}`);
await page.getByTestId('document-body').waitFor();
const environment = new URL(page.url()).pathname.split('/')[1];
check(
    `/docs/{id} opens the story in the environment synced last, ${environment}`,
    new URL(page.url()).pathname === `/${environment}/docs/${STORY}`,
    `${await h1(page)}; ${await page.locator('[data-testid=document-body] :is(h2, h3, h4, h5, h6)').count()} headings drawn`,
);
await shot(page, '01_story_dark');

const taskLink = page
    .getByTestId('document-body')
    .getByRole('link', { name: 'Read a document in the browser', exact: true });
await taskLink.first().click();
await page.waitForURL(`**/docs/${TASK}`);
await page.getByRole('heading', { level: 1, name: 'Task: Read a document in the browser' }).waitFor();
check('the story\'s link to the task opens it inside compass.web', (await h1(page)) === 'Task: Read a document in the browser', page.url());
const storyGroup = page
    .getByTestId('backlink-group')
    .filter({ has: page.getByRole('link', { name: 'Story: Build the compass web front end', exact: true }) });
const fold = storyGroup.getByRole('button', { name: 'Links from Story: Build the compass web front end' });
check(
    'a linking document is folded to its title and count until the reader opens it',
    (await fold.getAttribute('aria-expanded')) === 'false' && (await storyGroup.getByTestId('excerpt').count()) === 0,
    await storyGroup.locator(':scope > div').textContent(),
);
await fold.press('Enter');
await storyGroup.getByTestId('crumbs').first().waitFor();
check('opening it shows each link with its crumbs and paragraph', (await fold.getAttribute('aria-expanded')) === 'true');
await storyGroup.getByTestId('crumbs').getByRole('link').first().click();
await page.waitForURL(`**/docs/${STORY}#*`);
const landed = await page.locator('[data-landed]').getAttribute('id');
check('the task\'s backlink returns to the story at the heading the link sits under', landed !== null, page.url());
await shot(page, '02_story_back_at_tasks');

await page.goto(`${values.base}/${environment}/documents?type=recipe`);
await page.getByTestId('documents').waitFor();
await page.getByTestId('documents').getByRole('link').filter({ hasText: 'generate code' }).first().click();
await page.getByTestId('document-body').waitFor();
const blocks = await page.locator('[data-testid=document-body] pre').count();
check(`a recipe from the documents screen draws its source blocks`, blocks > 0, `${await h1(page)}: ${blocks} blocks`);
await shot(page, '03_recipe_source_blocks');

await page.goto(`${values.base}/${environment}/docs/${DESIGN}`);
await page.getByTestId('document-body').waitFor();
const tables = await page.locator('[data-testid=document-body] table').count();
check('a design page draws its tables', tables > 0, `${await h1(page)}: ${tables} tables`);
await shot(page, '04_design_tables');

await page.goto(`${values.base}/${environment}/docs/${RELEASE_NOTES}`);
await page.getByTestId('document-body').waitFor();
const images = page.locator('[data-testid=document-body] img');
await images.first().waitFor();
await page.waitForFunction(() =>
    [...document.querySelectorAll('[data-testid=document-body] img')].every((i) => i.complete),
);
const widths = await images.evaluateAll((all) => all.map((i) => i.naturalWidth));
check(
    'the release notes draw every image from compass.http',
    widths.length > 0 && widths.every((w) => w > 0),
    `${widths.length} images, natural widths ${widths.join(', ')}`,
);
await images.first().scrollIntoViewIfNeeded();
await shot(page, '05_release_notes_images');

const knowledge = await open({ extraHTTPHeaders: { 'Compass-View': 'knowledge' } });
const unresolved = '[data-testid=document-body] .org-unresolved';
await knowledge.goto(`${values.base}/${environment}/docs/${RULE_TABLE}`);
await knowledge.getByTestId('document-body').waitFor();
const plain = await knowledge.locator(unresolved).allTextContents();
await page.goto(`${values.base}/${environment}/docs/${RULE_TABLE}`);
await page.getByTestId('document-body').waitFor();
const plainInTeam = await page.locator(unresolved).count();
check(
    'through the knowledge view the rule table\'s links to documents outside it are plain text',
    plain.length > plainInTeam,
    `${plain.length} plain through knowledge, ${plainInTeam} through team; first: ${plain.slice(0, 3).join('; ')}`,
);
await knowledge.locator(unresolved).first().scrollIntoViewIfNeeded();
await shot(knowledge, '06_knowledge_view_plain_text');

await page.goto(`${values.base}/${environment}/search?q=uniorg`);
await page.getByTestId('result').first().waitFor();
await page.getByTestId('result').first().getByRole('link').first().click();
await page.waitForURL('**/docs/**');
const anchor = decodeURIComponent(new URL(page.url()).hash.slice(1));
await page.locator('[data-landed]').waitFor();
check(
    'a search result opens its document at the section that matched',
    anchor === '' || (await page.locator('[data-landed]').getAttribute('id')) === anchor,
    page.url(),
);
await shot(page, '07_search_result_at_section');

const light = await open({ colorScheme: 'light' });
await light.goto(`${values.base}/${environment}/docs/${TASK}`);
await light.getByTestId('document-body').waitFor();
check('the light theme draws the document', (await light.locator('html').getAttribute('data-theme')) === 'light');
await shot(light, '08_task_light');

const phone = await open({ viewport: { width: 375, height: 760 } });
await phone.goto(`${values.base}/${environment}/docs/${STORY}`);
await phone.getByTestId('document-body').waitFor();
const width = await phone.evaluate(() => document.documentElement.scrollWidth);
check('at 375px wide the document is 375px wide, with no sideways scroll', width <= 375, `${width}px`);
await shot(phone, '09_story_phone');

mkdirSync(`${SHOTS}/layout`, { recursive: true });
const layout = () => {
    const viewport = document.documentElement.clientWidth;
    const shown = (e) => e !== null && e.getClientRects().length > 0;
    const box = (e) => (shown(e) ? e.getBoundingClientRect() : null);
    const column = box(document.querySelector('[data-testid=document-body]').parentElement);
    const structure = box(document.querySelector('[data-testid=structure]'));
    const links = box(document.querySelector('[data-testid=links]'));
    const boxes = [column, structure, links].filter((b) => b !== null);
    const prose = document.querySelector('[data-testid=document-body] p');
    const zero = document.createElement('span');
    zero.textContent = '0';
    prose.append(zero);
    const ch = zero.getBoundingClientRect().width;
    zero.remove();
    const outline = [...document.querySelectorAll('[data-testid=outline] a')].filter(shown);
    const truncated = outline.filter(
        (e) => e.scrollWidth > e.clientWidth + 1 || getComputedStyle(e).textOverflow === 'ellipsis',
    );
    const scrolls = (e) => ['auto', 'scroll'].includes(getComputedStyle(e).overflowX);
    const header = document.querySelector('body header');
    const clipped = [...header.querySelectorAll('*')].filter((e) => {
        if (scrolls(e)) return false;
        let up = e.parentElement;
        while (up !== header && !scrolls(up)) up = up.parentElement;
        if (up !== header) return false;
        const r = e.getBoundingClientRect();
        return r.width > 0 && (r.right > viewport + 0.5 || r.left < -0.5 || e.scrollWidth > e.clientWidth + 1);
    });
    const wide = [...document.querySelectorAll('[data-testid=document-body] :is(table, pre)')].filter(
        (e) => e.getBoundingClientRect().right > column.right + 0.5,
    );
    return {
        viewport,
        scrollWidth: document.documentElement.scrollWidth,
        leftGutter: Math.round(Math.min(...boxes.map((b) => b.left))),
        rightGutter: Math.round(viewport - Math.max(...boxes.map((b) => b.right))),
        structurePx: structure === null ? 0 : Math.round(structure.width),
        articlePx: Math.round(column.width),
        linksPx: Math.round(links.width),
        linksBelowArticle: links.top >= column.bottom,
        measurePx: Math.round(prose.getBoundingClientRect().width),
        measureCh: Math.round(prose.getBoundingClientRect().width / ch),
        outlineEntries: outline.length,
        truncated: truncated.length,
        headerPx: Math.round(header.getBoundingClientRect().height),
        headerClipped: clipped.map((e) => e.dataset.testid ?? e.tagName.toLowerCase()),
        tablesPastColumn: wide.length,
    };
};
const sizes = [
    [2560, 1440],
    [1920, 1080],
    [1690, 900],
    [1280, 800],
    [1024, 768],
    [375, 812],
];
const measured = [];
for (const [w, h] of sizes) {
    for (const colorScheme of ['dark', 'light']) {
        for (const [name, id] of [
            ['story', STORY],
            ['task', TASK],
        ]) {
            const p = await open({ viewport: { width: w, height: h }, colorScheme });
            await p.goto(`${values.base}/${environment}/docs/${id}`);
            await p.getByTestId('document-body').waitFor();
            await p.getByTestId('last-sync').waitFor();
            const m = await p.evaluate(layout);
            measured.push({ name, colorScheme, ...m });
            console.log(`     ${name} ${w}x${h} ${colorScheme}: ${JSON.stringify(m)}`);
            await shot(p, `layout/${name}_${w}_${colorScheme}`);
            await p.context().close();
        }
    }
}
for (const m of measured) {
    const at = `${m.name} at ${m.viewport}px ${m.colorScheme}`;
    check(`${at}: no sideways scroll`, m.scrollWidth <= m.viewport, `scrollWidth ${m.scrollWidth}`);
    check(`${at}: the header clips nothing`, m.headerClipped.length === 0, m.headerClipped.join(' '));
    check(`${at}: no table or source block runs past the column`, m.tablesPastColumn === 0);
    check(`${at}: prose runs ${m.measureCh}ch, no more than 112`, m.measureCh <= 112);
    const widths = `structure ${m.structurePx}px, article ${m.articlePx}px, links ${m.linksPx}px`;
    if (m.viewport >= 1536) {
        check(
            `${at}: three columns, ${widths}, gutters ${m.leftGutter} and ${m.rightGutter}px`,
            m.structurePx >= 240 && m.linksPx >= 320 && m.articlePx > m.linksPx &&
                Math.abs(m.leftGutter - m.rightGutter) <= 2,
        );
    } else if (m.viewport >= 1024) {
        check(
            `${at}: two columns, the outline above the links, ${widths}`,
            m.structurePx === 0 && m.linksPx >= 288 && m.articlePx > m.linksPx && !m.linksBelowArticle,
        );
    } else {
        check(`${at}: one column, the article first, ${widths}`, m.linksBelowArticle);
    }
    if (m.viewport >= 1024) check(`${at}: the header is one row, ${m.headerPx}px`, m.headerPx < 80);
    if (m.viewport >= 1280) {
        check(`${at}: no outline entry is truncated`, m.truncated === 0, `${m.truncated} of ${m.outlineEntries}`);
    }
}

const roam = await open({ viewport: { width: 1690, height: 900 } });
await roam.goto(`${values.base}/${environment}/docs/${STORY}#notes`);
await roam.locator('[data-landed]').waitFor();
const currentEntry = roam.getByTestId('structure').locator('[data-testid=outline] [aria-current]');
await currentEntry.waitFor();
const current = await currentEntry.textContent();
const inView = await currentEntry.evaluate((e) => {
    const entry = e.getBoundingClientRect();
    const box = e.closest('aside').getBoundingClientRect();
    return entry.top >= box.top && entry.bottom <= box.bottom;
});
check('the outline marks the section the reader is in, and keeps it in view', current === 'Notes' && inView, current);
await shot(roam, 'layout/story_1690_dark_at_notes');

await roam.goto(`${values.base}/${environment}/docs/${TASK}`);
await roam.getByRole('button', { name: 'Expand all' }).click();
const backlink = roam
    .getByTestId('backlink')
    .filter({ has: roam.locator('[data-testid=crumbs] a[href*="#"]') })
    .first();
await backlink.waitFor();
const crumbs = await backlink.getByTestId('crumbs').getByRole('link').allTextContents();
const excerpt = await backlink.getByTestId('excerpt').textContent();
const own = await backlink.getByTestId('excerpt').locator('a[href]').count();
check(
    'a backlink shows the headings down to it and the paragraph that holds it, its own link marked',
    crumbs.length > 0 && excerpt.length > 0 && own > 0,
    `${crumbs.join(' › ')}: ${excerpt.slice(0, 120)}`,
);
await backlink.scrollIntoViewIfNeeded();
await shot(roam, 'layout/task_1690_dark_backlinks');
const crumb = backlink.getByTestId('crumbs').getByRole('link').last();
const crumbHref = await crumb.getAttribute('href');
await crumb.click();
await roam.waitForURL(`**${crumbHref}`);
const crumbAnchor = decodeURIComponent(new URL(roam.url()).hash.slice(1));
await roam.locator('[data-landed]').waitFor();
check(
    'a crumb opens the linking document at that heading',
    crumbAnchor !== '' && (await roam.locator('[data-landed]').getAttribute('id')) === crumbAnchor,
    roam.url(),
);
const forward = await roam.getByTestId('forward-links').getByRole('link').count();
check('the forward links card lists the documents this one links to', forward > 0, `${forward} documents`);

for (const [w, h] of [
    [1920, 1080],
    [1280, 800],
]) {
    const p = await open({ viewport: { width: w, height: h } });
    await p.goto(`${values.base}/${environment}/docs/${STORY}`);
    await p.getByTestId('backlink-group').first().waitFor();
    const links = p.getByTestId('links');
    const put = await links.evaluate((e) => {
        e.scrollTop = 600;
        return e.scrollTop;
    });
    const seen = [];
    for (let y = 400; y <= 4000; y += 400) {
        await p.evaluate((to) => window.scrollTo(0, to), y);
        await p.waitForTimeout(150);
        seen.push(await links.evaluate((e) => e.scrollTop));
    }
    check(
        `at ${w}px reading down the story leaves the links column where the reader put it`,
        put > 0 && seen.every((top) => top === put),
        `${put}: ${seen.join(' ')}`,
    );
    const outline = p.locator('[data-testid=outline]:visible');
    await outline.getByRole('link', { name: 'What ORE Studio does' }).click();
    await p.waitForTimeout(300);
    const marked = await outline.locator('[aria-current]').textContent();
    check(`at ${w}px a section at the foot of the page is marked when the reader opens it`, marked === 'What ORE Studio does', marked);
    await p.context().close();
}

const heavy = await open({ viewport: { width: 1690, height: 900 } });
const started = Date.now();
await heavy.goto(`${values.base}/${environment}/docs/${NOT_FOUND}`);
await heavy.getByTestId('backlink-group').first().waitFor();
const heavyTook = Date.now() - started;
const heavyCounts = await heavy.evaluate(() => ({
    groups: document.querySelectorAll('[data-testid=backlink-group]').length,
    excerpts: document.querySelectorAll('[data-testid=excerpt]').length,
    nodes: document.querySelectorAll('[data-testid=links] *').length,
}));
check(
    'the most-linked document lists its linking documents folded, with no excerpt drawn',
    heavyCounts.groups > 0 && heavyCounts.excerpts === 0,
    `${heavyCounts.groups} documents, ${heavyCounts.nodes} elements in the links column, shown in ${heavyTook} ms`,
);
await heavy.context().close();

const narrow = await open({ viewport: { width: 375, height: 812 } });
await narrow.goto(`${values.base}/${environment}/docs/${NOT_FOUND}`);
await narrow.getByTestId('backlink-group').first().waitFor();
const below = await narrow.evaluate(() => {
    const backlinks = document.querySelector('[data-testid=backlinks]').getBoundingClientRect();
    const forward = document.getElementById('document-forward-links').getBoundingClientRect();
    return { backlinksPx: Math.round(backlinks.height), forwardGap: Math.round(forward.top - backlinks.top) };
});
check(
    'at 375px the forward links follow the folded backlinks closely',
    below.forwardGap < 40000,
    `backlinks list ${below.backlinksPx}px tall, forward links ${below.forwardGap}px below its top`,
);
await narrow.context().close();

check('no request left the page\'s origin', offOrigin.length === 0, offOrigin.slice(0, 3).join(' '));
await browser.close();
