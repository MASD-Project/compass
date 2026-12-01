#!/usr/bin/env node
/*
 * Drives compass.web's agent panel in Chrome against a running compass serve
 * of this repository whose agent asks a real llama-server.
 *
 * Opens the Agent screen and reads the model and its health; asks how to
 * build and run compass and photographs the panel while it waits and once it
 * has answered; follows the first citation into the document view; asks a
 * question no document matches; opens the panel beside the search screen and
 * asks there. Saves a screenshot of each under talk_to_the_agent/, prints
 * what it saw, one fact a line, and exits 1 on the first that does not hold.
 *
 *   node talk_to_the_agent_browser_check.mjs <compass.web directory>
 *        [--base URL] [--environment NAME] [--chrome PATH]
 */

import { mkdirSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';

const { values, positionals } = parseArgs({
    allowPositionals: true,
    options: {
        base: { type: 'string', default: 'http://127.0.0.1:8430' },
        environment: { type: 'string', default: 'compass' },
        chrome: { type: 'string', default: '/opt/google/chrome/chrome' },
    },
});
if (positionals[0] === undefined) {
    console.error('usage: talk_to_the_agent_browser_check.mjs <compass.web directory> [--base URL]');
    process.exit(2);
}
const require = createRequire(`${resolve(positionals[0])}/packages/web/package.json`);
const { chromium } = require('@playwright/test');

const SHOTS = resolve(dirname(fileURLToPath(import.meta.url)), 'talk_to_the_agent');
mkdirSync(SHOTS, { recursive: true });
const ANSWER_MS = 300_000;

function holds(fact, ok) {
    console.log(`${ok ? 'ok  ' : 'FAIL'} ${fact}`);
    if (!ok) process.exit(1);
}

async function ask(page, question) {
    const box = page.getByRole('textbox', { name: 'Ask the compass agent' });
    await box.fill(question);
    await box.press('Enter');
}

const browser = await chromium.launch({ executablePath: values.chrome });
const page = await browser.newPage({ viewport: { width: 1440, height: 1000 } });
const requests = new Set();
page.on('request', (r) => requests.add(new URL(r.url()).host));
const env = values.environment;

await page.goto(`${values.base}/${env}/agent`);
const health = page.getByTestId('agent-health');
await health.waitFor();
await page.waitForFunction(
    () => document.querySelector('[data-testid="agent-health"]')?.dataset.health !== undefined,
);
holds(`the model is named: ${await page.getByTestId('agent-model').textContent()}`,
    (await page.getByTestId('agent-model').textContent()).includes('Qwen2.5-7B'));
holds('llama-server is ready', (await health.getAttribute('data-health')) === 'ready');

const asked = Date.now();
await ask(page, 'How do I build and run compass?');
const turn = page.getByTestId('agent-turn').last();
await turn.getByTestId('agent-status').filter({ hasText: /Reading \d+ sections?/ }).waitFor();
await page.waitForTimeout(3000);
await page.screenshot({ path: `${SHOTS}/01_waiting.png` });
holds(`while the model reads, the status says: ${await turn.getByTestId('agent-status').textContent()}`, true);
await turn.getByTestId('agent-answer').filter({ hasText: /\w/ }).waitFor({ timeout: ANSWER_MS });
holds(`the first piece showed ${((Date.now() - asked) / 1000).toFixed(1)} s after asking`, true);
await page.screenshot({ path: `${SHOTS}/02_streaming.png` });
await turn.getByTestId('agent-status').filter({ hasText: 'Answered in' }).waitFor({ timeout: ANSWER_MS });
await page.screenshot({ path: `${SHOTS}/03_answered.png` });
holds(`the answer: ${(await turn.getByTestId('agent-answer').textContent()).slice(0, 200)}`, true);
holds(`the times: ${await turn.getByTestId('agent-times').textContent()}`, true);
const cites = turn.locator('a[data-testid="cite"]');
holds(`the answer cites ${await cites.count()} passages`, (await cites.count()) > 0);

const href = await cites.first().getAttribute('href');
await cites.first().click();
await page.getByRole('heading', { level: 1 }).waitFor();
holds(`a citation opens ${new URL(page.url()).pathname}${new URL(page.url()).hash}`,
    href !== null && page.url().endsWith(href));
await page.screenshot({ path: `${SHOTS}/04_citation_opened.png` });

await page.goto(`${values.base}/${env}/agent`);
await ask(page, 'How do I bake sourdough bread?');
const none = page.getByTestId('agent-turn').last();
await none.getByTestId('agent-status').filter({ hasText: 'Answered in' }).waitFor({ timeout: ANSWER_MS });
holds(`no match: ${await none.getByTestId('agent-answer').textContent()}`,
    (await none.locator('[data-testid="cite"]').count()) === 0);
await page.screenshot({ path: `${SHOTS}/05_no_match.png` });

await page.goto(`${values.base}/${env}/search`);
await page.getByTestId('agent-toggle').click();
const side = page.getByTestId('agent-side');
await ask(page, 'Why are C++ builds capped at -j2?');
await side.getByTestId('agent-status').filter({ hasText: 'Answered in' }).last()
    .waitFor({ timeout: ANSWER_MS });
await page.screenshot({ path: `${SHOTS}/06_beside_search.png` });
holds('the panel answers beside the search screen', page.url().endsWith(`/${env}/search`));

const base = new URL(values.base).host;
holds(`every request went to compass (${[...requests].join(', ')})`,
    [...requests].every((h) => h === base));
await browser.close();
