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

import { expect, test } from '@playwright/test';
import { join } from 'node:path';

/*
 * scripts/shell_test.sh syncs a repository holding doc/hello.org, a knowledge
 * page whose body says "a lighthouse keeper's log", and
 * doc/agile/task_light_the_lamp.org, a task that mentions the lighthouse too.
 */
const HELLO = '5A0C1F3E-2B47-4D8E-9C61-7E3F0A9B2D14';

/** Where to keep screenshots for the task's evidence, when asked. */
const screenshots = process.env['COMPASS_WEB_SCREENSHOTS'];

test('typing on the landing page suggests documents without changing the address', async ({
    page,
}) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1];
    const box = page.getByRole('combobox', { name: 'Search the documents' });
    const before = await box.boundingBox();

    await box.fill('lighthouse keeper');
    const after = await box.boundingBox();
    expect(after?.x).toBe(before?.x);
    expect(after?.y).toBe(before?.y);
    await expect(page).toHaveURL(`/${environment}/search`);

    const suggestions = page.getByRole('listbox', { name: 'Document suggestions' });
    await expect(suggestions).toBeVisible();
    const options = suggestions.getByRole('option');
    await expect(options.first()).toContainText('lighthouse keeper');
    expect(await options.count()).toBeLessThanOrEqual(7);
    const hello = suggestions.getByRole('option', { name: /Hello/ });
    await expect(hello).toContainText('knowledge');
    await expect(hello).toContainText('doc/hello.org');
    if (screenshots !== undefined) {
        await page.screenshot({ path: join(screenshots, 'search_suggestions.png') });
    }

    await box.press('ArrowDown');
    await expect(options.nth(1)).toHaveAttribute('aria-selected', 'true');
    await box.press('Escape');
    await expect(suggestions).toHaveCount(0);

    await box.press('Enter');
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse+keeper`);
    const results = page.getByTestId('result');
    await expect(results.first()).toContainText('Hello');
    await expect(results.first()).toHaveAttribute('data-kind', 'knowledge');
    await expect(results.first().getByTestId('result-kind')).toHaveText('Knowledge');
    await expect(page.getByTestId('result-count')).toContainText('closest first');

    await results.first().getByRole('link', { name: 'Hello' }).click();
    await expect(page).toHaveURL(new RegExp(`/docs/${HELLO}#the-log$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Hello');
    await expect(page.locator('#the-log')).toHaveAttribute('data-landed', '');

    await page.goBack();
    await expect(page.getByRole('combobox', { name: 'Search the documents' })).toHaveValue(
        'lighthouse keeper',
    );
});

test('a suggested document opens at the section that matched', async ({ page }) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const box = page.getByRole('combobox', { name: 'Search the documents' });
    await box.fill('lighthouse keeper');
    const suggestions = page.getByRole('listbox', { name: 'Document suggestions' });
    await expect(suggestions).toBeVisible();

    await suggestions.getByRole('option', { name: /Hello/ }).click();
    await expect(page).toHaveURL(new RegExp(`/docs/${HELLO}#the-log$`));
    await expect(page.locator('#the-log')).toHaveAttribute('data-landed', '');
});

test('the arrow keys choose a suggestion and Enter opens it', async ({ page }) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const box = page.getByRole('combobox', { name: 'Search the documents' });
    await box.fill('lighthouse keeper');
    const suggestions = page.getByRole('listbox', { name: 'Document suggestions' });
    await expect(suggestions).toBeVisible();

    await box.press('ArrowDown');
    await expect(suggestions.getByRole('option').nth(1)).toHaveAttribute('aria-selected', 'true');
    await box.press('Enter');
    await expect(page).toHaveURL(new RegExp(`/docs/${HELLO}#the-log$`));
    await expect(page.locator('#the-log')).toHaveAttribute('data-landed', '');
});

test('Arrow Up returns to the query row, and Enter runs it while the list is open', async ({
    page,
}) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1];
    const box = page.getByRole('combobox', { name: 'Search the documents' });
    await box.fill('lighthouse keeper');
    const suggestions = page.getByRole('listbox', { name: 'Document suggestions' });
    await expect(suggestions).toBeVisible();

    await box.press('ArrowDown');
    await expect(suggestions.getByRole('option').nth(1)).toHaveAttribute('aria-selected', 'true');
    await box.press('ArrowUp');
    await expect(suggestions.getByRole('option').first()).toHaveAttribute('aria-selected', 'true');
    await box.press('Enter');
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse+keeper`);
    await expect(page.getByTestId('result').first()).toContainText('Hello');
});

test('AI mode asks the typed question in the agent screen', async ({ page }) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1];

    await page.getByRole('link', { name: 'AI mode' }).click();
    await expect(page).toHaveURL(`/${environment}/agent`);
    await expect(page.getByTestId('agent-turn')).toHaveCount(0);

    await page.goBack();
    const box = page.getByRole('combobox', { name: 'Search the documents' });
    await box.fill('lighthouse keeper');
    await page.getByRole('link', { name: 'AI mode' }).click();
    await expect(page).toHaveURL(`/${environment}/agent?q=lighthouse+keeper`);
    await expect(page.getByTestId('agent-turn').last()).toContainText('lighthouse keeper');
});

test('a search is a link, with its filters, and labels work history', async ({ page }) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1];

    await page.goto(`/${environment}/search?q=lighthouse&type=task`);
    const results = page.getByTestId('result');
    await expect(results).toHaveCount(1);
    await expect(results.first()).toHaveAttribute('data-kind', 'work_history');
    await expect(page.getByRole('combobox', { name: 'Type' })).toHaveValue('task');

    await page.getByRole('button', { name: 'Clear the filters' }).click();
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse`);
    await expect(results).toHaveCount(2);
    await expect(results.first()).toHaveAttribute('data-kind', 'knowledge');
});

test('a page past the last opens the last page', async ({ page }) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1];

    await page.goto(`/${environment}/search?q=lighthouse&page=999`);
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse`);
    await expect(page.getByTestId('result-count')).toContainText('showing 1 to 2');
    await expect(page.getByTestId('result')).toHaveCount(2);
});

test('typing keeps one history entry, and a filter adds one', async ({ page }) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1];
    const box = page.getByRole('combobox', { name: 'Search the documents' });

    await page.goto(`/${environment}/search?q=lighthouse&type=task`);
    await expect(page.getByTestId('result')).toHaveCount(1);
    await box.fill('lighthouse lamp');
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse+lamp&type=task`);
    await box.fill('lighthouse lamp dusk');
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse+lamp+dusk&type=task`);

    await page.getByRole('combobox', { name: 'Type' }).selectOption('');
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse+lamp+dusk`);

    await page.goBack();
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse+lamp+dusk&type=task`);
    await page.goBack();
    await expect(page).toHaveURL(`/${environment}/search?q=lighthouse&type=task`);
    await expect(box).toHaveValue('lighthouse');
});

test('the language and the theme switch, and stay switched', async ({ page }) => {
    await page.emulateMedia({ colorScheme: 'light' });
    await page.goto('/');
    await expect(page.locator('html')).toHaveAttribute('data-theme', 'light');

    await page.getByRole('button', { name: 'Switch to the dark theme' }).click();
    await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');

    await page.getByRole('button', { name: 'Language' }).click();
    await page.getByRole('menuitemradio', { name: 'Français' }).click();
    await expect(page.locator('html')).toHaveAttribute('lang', 'fr');
    await expect(
        page.getByRole('combobox', { name: 'Rechercher dans les documents' }),
    ).toBeVisible();

    await page.reload();
    await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Recherche');
    await expect(page.getByRole('button', { name: 'Passer au thème clair' })).toBeVisible();
});
