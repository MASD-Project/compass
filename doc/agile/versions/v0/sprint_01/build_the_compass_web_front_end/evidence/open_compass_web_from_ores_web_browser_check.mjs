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
 * Opens compass.web's pages as ores.web would mount them: a host shaped like
 * ores.web's shell, styled with ores.web's own styles.css plus
 * @import '@compass/pages/styles.css', with @compass/pages installed from
 * its packed tarball, behind the stand-in gateway at the address given as the
 * second argument. Saves a screenshot of each step into the directory named
 * by the first argument and prints what each page showed. Run from
 * projects/compass.web/packages/web, so @playwright/test resolves.
 */
import { chromium } from '@playwright/test';

const [out, base, environment] = process.argv.slice(2);
const browser = await chromium.launch({
    executablePath: '/opt/google/chrome/chrome',
});
const results = [];

async function as(person) {
    const context = await browser.newContext({
        viewport: { width: 1280, height: 900 },
    });
    const page = await context.newPage();
    const callerHeaders = [];
    let requests = 0;
    page.on('request', (r) => {
        if (!new URL(r.url()).pathname.startsWith('/api/compass/')) return;
        requests += 1;
        callerHeaders.push(
            ...Object.keys(r.headers()).filter((h) => /^(compass-|authorization$)/.test(h)),
        );
    });
    if (person !== undefined) await page.goto(`${base}/sign-in?as=${person}`);
    return { context, page, sent: () => ({ requests, callerHeaders }) };
}

async function record(name, person, page, sent, extra = {}) {
    await page.waitForTimeout(600);
    await page.screenshot({ path: `${out}/${name}.png` });
    results.push({
        name,
        person: person ?? 'no one',
        address: new URL(page.url()).pathname + new URL(page.url()).search,
        ...sent(),
        ...extra,
    });
}

{
    const { context, page, sent } = await as('reader');
    await page.goto(`${base}/`);
    await page
        .getByRole('navigation', { name: 'Areas' })
        .getByRole('link', { name: 'Documentation' })
        .click();
    await page.getByTestId('search-home').waitFor();
    await record('reader_opens_documentation', 'reader', page, sent, {
        picker: await page.getByRole('combobox', { name: 'Environment' }).inputValue(),
        lastSync: await page.getByTestId('last-sync').innerText(),
        hostShell: await page.getByTestId('host-shell').isVisible(),
    });

    await page.getByRole('searchbox').fill('component architecture');
    await page.getByTestId('result').first().waitFor();
    await record('reader_searches', 'reader', page, sent, {
        results: await page.getByTestId('result').count(),
        workHistory: await page.locator('[data-kind="work_history"]').count(),
    });

    await page.getByTestId('result').first().getByRole('link').first().click();
    await page.getByTestId('document-body').waitFor();
    const title = page.getByRole('heading', { level: 1 });
    const section = page.getByTestId('document-body').locator('h2').first();
    await record('reader_reads_a_document', 'reader', page, sent, {
        title: await title.innerText(),
        titleFontSize: await title.evaluate((e) => getComputedStyle(e).fontSize),
        section: await section.innerText(),
        sectionFontSize: await section.evaluate((e) => getComputedStyle(e).fontSize),
        sectionRule: await section.evaluate((e) => getComputedStyle(e).borderBottomStyle),
    });
    await context.close();
}

{
    const { context, page, sent } = await as('developer');
    await page.goto(`${base}/compass/${environment}/sprint`);
    await page.locator('[data-testid="board-column"], [role="alert"]').first().waitFor();
    await record('developer_opens_the_board', 'developer', page, sent, {
        columns: await page.getByTestId('board-column').count(),
    });
    await context.close();
}

{
    const { context, page, sent } = await as(undefined);
    await page.goto(`${base}/compass/${environment}/search`);
    await page.getByTestId('host-denied').waitFor();
    await record('no_one_signed_in', undefined, page, sent, {
        host: await page.getByTestId('host-denied').innerText(),
    });
    await context.close();
}

console.log(JSON.stringify(results, null, 1));
await browser.close();
