/** -*- mode: typescript-ts-mode; tab-width: 4; indent-tabs-mode: nil -*-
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

import { execFileSync } from 'node:child_process';
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { expect, test, type Page } from '@playwright/test';

const ENVIRONMENT = process.env['COMPASS_WEB_REPOSITORY'] ?? 'compass';
const COMPASS = process.env['COMPASS_WEB_COMPASS'];
const CHECKOUT = process.env['COMPASS_WEB_CHECKOUT'];
const SPRINT_1 = '850C1BC8-FE02-4EE0-A5D6-6085DC34CE27';
const SCENARIO = '93E7F7AC-FAD4-43E2-9974-01E55A26C471';
const STORY_DIRECTORY = 'doc/agile/versions/v0/sprint_01/build_the_compass_web_front_end';

const ONE_PIXEL_PNG = Buffer.from(
    'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==',
    'base64',
);

function writes(page: Page): string[] {
    const out: string[] = [];
    page.on('request', (r) => {
        if (r.method() !== 'GET') out.push(`${r.method()} ${new URL(r.url()).pathname}`);
    });
    return out;
}

async function mark(page: Page, outcome: 'Pass' | 'Fail' | 'Skip'): Promise<void> {
    await page
        .getByRole('group', { name: 'Outcome' })
        .getByRole('button', { name: outcome, exact: true })
        .click();
    await expect(page.getByTestId('runner-saving')).toHaveText('Every mark is saved.');
}

test('a tester runs a scenario with a screenshot, finishes it, reads its report and the developer exports it', async ({
    page,
}) => {
    const sent = writes(page);
    // The scenario and its story are Sprint 1 fixtures, so ask the view for
    // that sprint rather than whichever one happens to be active.
    await page.goto(`/${ENVIRONMENT}/testing?sprint=${SPRINT_1}`);
    const story = page
        .getByTestId('testing-story')
        .filter({ hasText: 'Build the compass web front end' });
    await story.getByRole('link', { name: 'Run a scenario in the browser' }).click();
    await expect(page).toHaveURL(new RegExp(`/${ENVIRONMENT}/scenarios/${SCENARIO}`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText(
        'Run a scenario in the browser',
    );

    await page.getByRole('button', { name: /Start a (new )?run/ }).click();
    await expect(page).toHaveURL(/tab=steps&run=\d+/);
    const run = Number(new URL(page.url()).searchParams.get('run'));
    const where = page.getByTestId('runner-where');
    await expect(where).toHaveText(/^Step 1 of 6, 0 marked$/);

    await mark(page, 'Pass');
    let refuse = true;
    await page.route(`**/v1/${ENVIRONMENT}/runs/${run}/steps/1`, async (route) => {
        if (!refuse) return route.continue();
        refuse = false;
        return route.fulfill({
            status: 503,
            contentType: 'application/json',
            body: JSON.stringify({ code: 'unavailable', message: 'The database is restarting.' }),
        });
    });
    await page
        .getByRole('group', { name: 'Outcome' })
        .getByRole('button', { name: 'Pass', exact: true })
        .click();
    const failed = page.getByTestId('runner-failed');
    await expect(failed).toContainText('The database is restarting.');
    await expect(failed.getByRole('button', { name: /^Step 2: / })).toBeVisible();
    await expect(page.getByRole('button', { name: /^Step 2: .*, not saved$/ })).toBeVisible();
    await expect(page.getByTestId('runner-saving')).toHaveText('1 step is not saved.');
    await expect(where).toHaveText('Step 3 of 6, 1 marked');
    await failed.getByRole('button', { name: 'Retry' }).click();
    await expect(failed).toHaveCount(0);
    await expect(page.getByTestId('runner-saving')).toHaveText('Every mark is saved.');
    await expect(where).toHaveText('Step 3 of 6, 2 marked');
    await mark(page, 'Skip');

    await mark(page, 'Fail');
    await expect(where).toHaveText('Step 4 of 6, 4 marked');
    const note = page.getByRole('textbox', { name: 'Note' });
    await note.fill('The wick smokes.');
    await note.blur();
    await expect(page.getByTestId('runner-saving')).toHaveText('Every mark is saved.');

    await page.getByRole('link', { name: 'Report' }).click();
    const steps = page.getByTestId('run-report').getByTestId('report-step');
    await expect(steps.nth(1)).toContainText('Pass');
    await expect(steps.nth(3)).toContainText('Fail');
    await expect(steps.nth(3)).toContainText('The wick smokes.');
    await expect(steps.nth(4)).toContainText('Not marked');
    await page.getByRole('link', { name: 'Steps', exact: true }).click();
    await expect(where).toHaveText('Step 5 of 6, 4 marked');
    await page.getByRole('button', { name: 'Back' }).click();
    await expect(note).toHaveValue('The wick smokes.');
    await expect(
        page.getByRole('group', { name: 'Outcome' }).getByRole('button', { name: 'Fail' }),
    ).toHaveAttribute('aria-pressed', 'true');
    await expect(page.getByRole('button', { name: 'Finish the run', exact: true })).toBeDisabled();

    await page
        .getByTestId('drop-zone')
        .locator('input[type=file]')
        .setInputFiles({ name: 'smoke.png', mimeType: 'image/png', buffer: ONE_PIXEL_PNG });
    const shot = page.getByTestId('runner-step').getByTestId('screenshot');
    await expect(shot).toHaveCount(1);
    await expect(shot.locator('img')).toHaveAttribute('src', /^blob:/);

    await page.getByRole('button', { name: 'Next' }).click();
    await note.fill('Typed before marking.');
    await expect(page.getByTestId('note-unsent')).toBeVisible();
    await page.getByRole('link', { name: 'Testing', exact: true }).first().click();
    const leave = page.getByRole('alertdialog', { name: 'Unsaved marks' });
    await expect(leave).toBeVisible();
    await leave.getByRole('button', { name: 'Stay' }).click();
    await expect(page).toHaveURL(new RegExp(`run=${run}`));
    await mark(page, 'Pass');
    await expect(where).toHaveText('Step 6 of 6, 5 marked');
    await page.getByRole('button', { name: 'Back' }).click();
    await expect(note).toHaveValue('Typed before marking.');
    await page.getByRole('button', { name: 'Next' }).click();

    await mark(page, 'Pass');
    await page.getByRole('button', { name: 'Clear' }).click();
    await expect(page.getByTestId('runner-saving')).toHaveText('Every mark is saved.');
    await expect(page.getByRole('button', { name: 'Finish the run', exact: true })).toBeDisabled();
    await mark(page, 'Pass');

    await page.getByRole('button', { name: 'Finish the run', exact: true }).click();
    await expect(page.getByTestId('run-read-only')).toContainText(`Run ${run} finished`);
    await expect(page.getByRole('button', { name: 'Retest' })).toBeVisible();
    await expect(
        page.getByRole('group', { name: 'Outcome' }).getByRole('button', { name: 'Pass' }),
    ).toBeDisabled();

    await page.reload();
    await expect(page.getByTestId('run-read-only')).toBeVisible();
    await expect(page.getByTestId('drop-zone')).toHaveCount(0);

    await page.getByRole('link', { name: 'Report' }).click();
    const report = page.getByTestId('run-report');
    await expect(report).toContainText('The wick smokes.');
    await expect(report.getByTestId('screenshot').locator('img')).toHaveCount(1);
    await expect(report.getByTestId('report-step')).toHaveCount(6);
    const [opened] = await Promise.all([
        page.context().waitForEvent('page'),
        report.getByTestId('screenshot').locator('a').click(),
    ]);
    await opened.waitForLoadState();
    expect(opened.url()).toMatch(/^blob:/);
    expect(await opened.evaluate(() => document.contentType)).toBe('image/png');
    await opened.close();

    const r = `/v1/${ENVIRONMENT}/runs/${run}`;
    expect(sent).toEqual([
        `POST /v1/${ENVIRONMENT}/runs`,
        `PUT ${r}/steps/0`,
        `PUT ${r}/steps/1`,
        `PUT ${r}/steps/1`,
        `PUT ${r}/steps/2`,
        `PUT ${r}/steps/3`,
        `PUT ${r}/steps/3`,
        `POST /v1/${ENVIRONMENT}/attachments`,
        `PUT ${r}/steps/4`,
        `PUT ${r}/steps/5`,
        `DELETE ${r}/steps/5`,
        `PUT ${r}/steps/5`,
        `POST ${r}/finish`,
    ]);

    expect(
        COMPASS !== undefined && CHECKOUT !== undefined,
        'COMPASS_WEB_COMPASS and COMPASS_WEB_CHECKOUT name the compass that exports and the checkout it writes into',
    ).toBe(true);
    if (COMPASS === undefined || CHECKOUT === undefined) return;
    execFileSync(COMPASS, ['test', 'export', '--environment', ENVIRONMENT], { cwd: CHECKOUT });
    const directory = join(CHECKOUT, STORY_DIRECTORY);
    const campaign = readdirSync(directory).find(
        (f) =>
            /^test_campaign_\d+\.org$/.test(f) &&
            readFileSync(join(directory, f), 'utf8').includes(`Run ${run}: failed`),
    );
    expect(campaign).toBeDefined();
    if (campaign === undefined) return;
    const exported = readFileSync(join(directory, campaign), 'utf8');
    expect(exported).toContain('Test Scenario: Run a scenario in the browser');
    expect(exported).toContain('The wick smokes.');
    const shots = join(directory, campaign.replace(/\.org$/, ''));
    expect(existsSync(shots)).toBe(true);
    const files = readdirSync(shots);
    expect(files).toHaveLength(1);
    expect(readFileSync(join(shots, files[0] ?? '')).equals(ONE_PIXEL_PNG)).toBe(true);
});
