#!/usr/bin/env node
/*
 * Drives compass.web's document view in Chrome against a running compass
 * serve of this repository.
 *
 * Opens this story, follows its link to Read a document in the browser and
 * comes back through a backlink; opens a recipe with source blocks, a design
 * page with tables, and the sprint's release notes with their images; reads a
 * knowledge page through the knowledge view; opens a search result at its
 * section; switches to the light theme; and narrows to a phone's width. Saves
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
check('the story\'s link to the task opens it inside compass.web', (await h1(page)) === 'Task: Read a document in the browser', page.url());
const back = page.getByTestId('backlinks').getByRole('link', { name: 'Story: Build the compass web front end' });
await back.click();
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

check('no request left the page\'s origin', offOrigin.length === 0, offOrigin.slice(0, 3).join(' '));
await browser.close();
