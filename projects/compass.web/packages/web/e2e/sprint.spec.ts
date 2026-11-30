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

import { expect, test, type Page } from '@playwright/test';

const ENVIRONMENT = process.env['COMPASS_WEB_REPOSITORY'] ?? 'compass';
const SPRINT_1 = '850C1BC8-FE02-4EE0-A5D6-6085DC34CE27';
const STORY = 'D8019709-7EF9-43E0-AC64-85DB34A078BE';
const TASK = '2733BFA3-FD64-49F9-838F-47F85A4125CA';

function writes(page: Page): string[] {
    const out: string[] = [];
    page.on('request', (r) => {
        if (r.method() !== 'GET') out.push(`${r.method()} ${r.url()}`);
    });
    return out;
}

test("this repository's board of Sprint 1 opens a story, its task and the board again", async ({
    page,
}) => {
    const sent = writes(page);
    await page.goto(`/${ENVIRONMENT}/sprint?sprint=${SPRINT_1}`);
    await expect(page.getByTestId('sprint-title')).toHaveText('Sprint 1');
    await expect(page.getByTestId('screen-environment')).toHaveText(`Environment ${ENVIRONMENT}`);
    await expect(page.getByTestId('board-column')).toHaveCount(5);

    const card = page
        .getByTestId('story-card')
        .filter({ hasText: 'Build the compass web front end' });
    await expect(card).toContainText('tasks');
    await card.click();
    await expect(page).toHaveURL(`/${ENVIRONMENT}/docs/${STORY}`);
    await expect(page.getByRole('heading', { level: 1 })).toHaveText(
        'Story: Build the compass web front end',
    );
    await expect(page.getByTestId('document-body')).toContainText('A developer follows one link');

    await page
        .getByTestId('work-item-tasks')
        .getByRole('link', { name: 'Show the sprint board, its stories and its tasks' })
        .click();
    await expect(page).toHaveURL(`/${ENVIRONMENT}/docs/${TASK}`);
    const facts = page.getByTestId('work-item-facts');
    await expect(
        facts.getByRole('link', { name: 'Build the compass web front end' }),
    ).toBeVisible();

    await page.getByTestId('work-item').getByRole('link', { name: 'Sprint 1' }).click();
    await expect(page).toHaveURL(`/${ENVIRONMENT}/sprint?sprint=${SPRINT_1}`);
    await expect(page.getByTestId('sprint-title')).toHaveText('Sprint 1');
    expect(sent).toEqual([]);
});

/** The fixture repository's environment, the one the shell opens first. */
async function fixture(page: Page): Promise<string> {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    return new URL(page.url()).pathname.split('/')[1] ?? '';
}

test("the menu opens the present sprint, whose card opens its story's task rows", async ({
    page,
}) => {
    const environment = await fixture(page);
    await page.goto(`/${environment}/sprint`);
    await expect(page.getByTestId('sprint-title')).toHaveText('Sprint 1');
    await expect(page.getByRole('combobox', { name: 'Sprint' })).toContainText('Sprint 1');
    await expect(page.getByTestId('screen-environment')).toHaveText(`Environment ${environment}`);

    const card = page.getByTestId('story-card');
    await expect(card).toHaveCount(1);
    await expect(card).toContainText('Keep the light');
    await expect(card).toContainText('1 task, 0 done');
    await card.click();
    const tasks = page.getByTestId('work-item-tasks');
    await expect(tasks.getByRole('link', { name: 'Light the lamp' })).toBeVisible();
    await expect(tasks).toContainText('2026-11-02');
});

test('the board filters its stories by their tasks, and the backlog lists its buckets', async ({
    page,
}) => {
    const environment = await fixture(page);
    await page.goto(`/${environment}/sprint`);
    const search = page.getByRole('searchbox', { name: 'Search the board' });
    await search.fill('lamp');
    await expect(page.getByTestId('story-card')).toHaveCount(1);
    await expect(page.getByTestId('board-shown')).toHaveText('1 of 1 stories');
    await search.fill('kraken');
    await expect(page.getByTestId('story-card')).toHaveCount(0);
    await expect(page.getByTestId('board-shown')).toHaveText('0 of 1 stories');

    await page.getByRole('link', { name: 'Backlog' }).click();
    await expect(page).toHaveURL(/view=backlog/);
    await expect(page.getByTestId('backlog-bucket')).toHaveCount(4);
    await expect(page.getByRole('heading', { name: /Inbox/ })).toBeVisible();
});
