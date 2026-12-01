#!/usr/bin/env node
/*
 * Drives compass.web's sprint board, backlog and work-item views in Chrome
 * against a running compass serve of this repository.
 *
 * First asks compass.http for the sprint and every story's and task's work
 * item, and checks each answer against the sprint's. Then opens the board of
 * the present sprint, checks its columns and cards against the route,
 * filters it, opens a story and one of its tasks, goes back to the board
 * through the panel, opens the backlog, switches to the light theme and
 * narrows to a phone's width. Saves a screenshot of each under
 * sprint_board/, prints what it saw, one fact a line, and exits 1 on the
 * first that does not hold.
 *
 *   node sprint_board_browser_check.mjs <compass.web directory>
 *        --environment NAME [--base URL] [--chrome PATH]
 */

import { mkdirSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';

const { values, positionals } = parseArgs({
    allowPositionals: true,
    options: {
        base: { type: 'string', default: 'http://127.0.0.1:8453' },
        chrome: { type: 'string', default: '/opt/google/chrome/chrome' },
        environment: { type: 'string' },
    },
});
if (positionals[0] === undefined || values.environment === undefined) {
    console.error(
        'usage: sprint_board_browser_check.mjs <compass.web directory> --environment NAME [--base URL]',
    );
    process.exit(2);
}
const web = resolve(positionals[0]);
const env = values.environment;
const require = createRequire(`${web}/packages/web/package.json`);
const { chromium } = require('@playwright/test');

const SHOTS = resolve(dirname(fileURLToPath(import.meta.url)), 'sprint_board');
mkdirSync(SHOTS, { recursive: true });

const STORY = 'D8019709-7EF9-43E0-AC64-85DB34A078BE';
const TASK = '2733BFA3-FD64-49F9-838F-47F85A4125CA';

function check(fact, holds, detail = '') {
    console.log(`${holds ? 'ok  ' : 'FAIL'} ${fact}`);
    if (detail !== '') console.log(`     ${detail}`);
    if (!holds) process.exit(1);
}

const api = async (path) => {
    const r = await fetch(`${values.base}/v1/${encodeURIComponent(env)}/${path}`);
    return { status: r.status, body: await r.json() };
};

const sprint = (await api('sprint')).body;
const tasks = sprint.stories.flatMap((s) => s.tasks);
const done = tasks.filter((t) => t.state === 'DONE');
check(
    `GET /sprint answers ${sprint.sprint.title}, ${sprint.sprint.state}, started ${sprint.sprint.start_date || 'never'}, ending ${sprint.sprint.end_date || 'never'}`,
    sprint.sprint.start_date !== '',
    `${sprint.stories.length} stories, ${tasks.length} tasks, ${done.length} done`,
);
check(
    'every DONE task has an end date read from its row in its story\'s table',
    done.every((t) => t.end_date !== ''),
    `${done.filter((t) => t.end_date !== '').length} of ${done.length}; ` +
        `stories with a start date: ${sprint.stories.filter((s) => s.story.start_date !== '').length} of ${sprint.stories.length}`,
);
const items = [
    ...sprint.stories.map((s) => ({ id: s.story.org_id, story: s })),
    ...sprint.stories.flatMap((s) => s.tasks.map((t) => ({ id: t.org_id, story: s }))),
];
let agree = 0;
const disagree = [];
for (const item of items) {
    const answer = await api(`work_items/${item.id}`);
    const same =
        answer.status === 200 &&
        answer.body.sprint?.org_id === sprint.sprint.org_id &&
        JSON.stringify(answer.body.story) === JSON.stringify(item.story);
    if (same) agree += 1;
    else disagree.push(item.id);
}
check(
    'GET /work_items/{id} answers every story and task of the sprint with its sprint and the same story as GET /sprint',
    disagree.length === 0,
    `${agree} of ${items.length}${disagree.length ? `; differ: ${disagree.join(' ')}` : ''}`,
);
const backlog = (await api('backlog')).body;
check(
    'GET /backlog answers the four buckets in order',
    backlog.buckets.map((b) => b.name).join(' ') === 'inbox next deferred discarded',
    backlog.buckets.map((b) => `${b.name} ${b.items.length}`).join(', '),
);

const browser = await chromium.launch({ executablePath: values.chrome });
const offOrigin = [];
const sent = [];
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
        if (r.method() !== 'GET') sent.push(`${r.method()} ${r.url()}`);
    });
    return page;
};
const shot = (page, name, fullPage = false) =>
    page.screenshot({ path: `${SHOTS}/${name}.png`, fullPage });
const board = `${values.base}/${encodeURIComponent(env)}/sprint`;

const page = await open();
let started = Date.now();
await page.goto(board);
await page.getByTestId('story-card').first().waitFor();
check(
    `the board of ${env} draws ${sprint.sprint.title}'s cards`,
    (await page.getByTestId('sprint-title').textContent()) === sprint.sprint.title,
    `first card ${Date.now() - started} ms after navigation`,
);
check(
    'the board names its environment',
    (await page.getByTestId('screen-environment').textContent()) === `Environment ${env}`,
);
const cards = await page.getByTestId('story-card').count();
check('the board has one card per story of the route', cards === sprint.stories.length, `${cards}`);
for (const column of await page.getByTestId('board-column').all()) {
    const state = await column.getAttribute('aria-label');
    const want = sprint.stories.filter(
        (s) => (s.story.state === 'DISCOVERED' ? 'BACKLOG' : s.story.state) === state,
    ).length;
    const have = await column.getByTestId('story-card').count();
    check(`the ${state} column holds the route's ${want} stories`, have === want, `${have}`);
}
await shot(page, '01_board', true);

await page.getByRole('searchbox', { name: 'Search the board' }).fill('compass web front');
await page.getByTestId('board-shown').waitFor();
check(
    'the filter leaves the cards whose story or task titles match',
    (await page.getByTestId('story-card').count()) === 1,
    await page.getByTestId('board-shown').textContent(),
);
await shot(page, '02_board_filtered');

started = Date.now();
await page.getByTestId('story-card').first().click();
await page.getByTestId('work-item-tasks').waitFor();
const story = sprint.stories.find((s) => s.story.org_id === STORY);
const rows = await page.getByTestId('work-item-tasks').locator('tbody tr').count();
check(
    'a card opens its story in the document view with a row per task',
    page.url().endsWith(`/docs/${STORY}`) && rows === story.tasks.length,
    `${rows} rows, ${Date.now() - started} ms`,
);
check(
    'the story view still renders the document below the panel',
    (await page.getByTestId('document-body').textContent()).includes('A developer follows one link'),
);
await shot(page, '03_story');

await page
    .getByTestId('work-item-tasks')
    .getByRole('link', { name: 'Show the sprint board, its stories and its tasks' })
    .click();
await page.getByTestId('work-item-facts').waitFor();
const facts = await page.getByTestId('work-item-facts').textContent();
check(
    "a task view shows its story and its branch",
    page.url().endsWith(`/docs/${TASK}`) && facts.includes('feature/show-the-sprint-board'),
    facts,
);
await shot(page, '04_task');

await page.getByTestId('work-item').getByRole('link', { name: sprint.sprint.title }).click();
await page.getByTestId('story-card').first().waitFor();
check(
    "the panel's sprint link opens that sprint's board",
    new URL(page.url()).searchParams.get('sprint') === sprint.sprint.org_id,
    page.url(),
);

await page.getByRole('link', { name: 'Backlog' }).click();
await page.getByTestId('backlog-bucket').first().waitFor();
const inbox = await page.getByTestId('backlog-bucket').first().locator('tbody tr').count();
check(
    'the backlog tab lists the inbox as the route does',
    inbox === backlog.buckets[0].items.length,
    `${inbox} items`,
);
await shot(page, '05_backlog', true);

const light = await open({ colorScheme: 'light' });
await light.goto(board);
await light.getByTestId('story-card').first().waitFor();
await shot(light, '06_board_light');
await light.goto(`${values.base}/${encodeURIComponent(env)}/docs/${STORY}`);
await light.getByTestId('work-item-tasks').waitFor();
await shot(light, '07_story_light');

const phone = await open({ viewport: { width: 375, height: 760 } });
for (const [name, address, ready] of [
    ['08_board_phone', board, 'story-card'],
    ['09_story_phone', `${values.base}/${encodeURIComponent(env)}/docs/${STORY}`, 'work-item-tasks'],
    ['10_backlog_phone', `${board}?view=backlog`, 'backlog-bucket'],
]) {
    await phone.goto(address);
    await phone.getByTestId(ready).first().waitFor();
    const [scrolled, width] = await phone.evaluate(() => [
        document.documentElement.scrollWidth,
        window.innerWidth,
    ]);
    check(`${name} fits a phone's width`, scrolled === width, `${scrolled} of ${width}`);
    await shot(phone, name);
}

check('no request left the origin', offOrigin.length === 0, offOrigin.join(' '));
check('every request was a read', sent.length === 0, sent.join(' '));
await browser.close();
