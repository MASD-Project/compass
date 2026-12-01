/** -*- mode: js; tab-width: 4; indent-tabs-mode: nil -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation; either version 3 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program; if not, write to the Free Software Foundation, Inc., 51
 * Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */

/**
 * Opens compass.web's pages mounted by the stand-in ores.web page, behind the
 * stand-in gateway at http://127.0.0.1:8412, as the reader (knowledge view),
 * the developer (team view) and no one, and saves a screenshot of each into
 * the directory named by the first argument. Run from projects/compass.web/
 * packages/web, so @playwright/test resolves.
 */
import { chromium } from '@playwright/test';
const out = process.argv[2];
const base = 'http://127.0.0.1:8412';
const browser = await chromium.launch({ executablePath: '/opt/google/chrome/chrome' });
const results = [];
async function run(name, as, path, wait) {
    const context = await browser.newContext({ viewport: { width: 1280, height: 900 } });
    const page = await context.newPage();
    const headers = [];
    page.on('request', (r) => { if (r.url().includes('/api/compass/')) headers.push(Object.keys(r.headers())); });
    if (as) await page.goto(`${base}/sign-in?as=${as}`);
    await page.goto(base + path);
    await page.waitForSelector(wait, { timeout: 15000 });
    await page.waitForTimeout(800);
    await page.screenshot({ path: `${out}/${name}.png`, fullPage: false });
    const text = await page.locator('body').innerText();
    results.push({ name, as, path, requests: headers.length, callerHeaders: headers.flat().filter((h) => /^(compass-|authorization)/.test(h)), excerpt: text.slice(0, 400).replace(/\s+/g, ' ') });
    await context.close();
}
await run('reader_search_sprint', 'reader', '/compass/behind-gateway/search?q=sprint', '[data-testid="result"], [role="alert"]');
await run('developer_search_sprint', 'developer', '/compass/behind-gateway/search?q=sprint', '[data-testid="result"]');
await run('reader_reads_story', 'reader', '/compass/behind-gateway/docs/D8019709-7EF9-43E0-AC64-85DB34A078BE', '[role="alert"]');
await run('signed_out', undefined, '/compass/behind-gateway/search?q=sprint', '[data-testid="host-denied"]');
console.log(JSON.stringify(results, null, 1));
await browser.close();
