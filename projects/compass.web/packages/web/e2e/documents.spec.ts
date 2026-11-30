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

const HELLO = '5A0C1F3E-2B47-4D8E-9C61-7E3F0A9B2D14';
const STORY = '05FB229B-937C-4934-9644-A21C3726D4A4';
const TASK = '8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58';

test('a story opens its task through a link, and the task leads back through a backlink', async ({
    page,
}) => {
    await page.goto(`/docs/${STORY}`);
    await expect(page).toHaveURL(new RegExp(`/[^/]+/docs/${STORY}$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Story: Keep the light');

    await page.getByTestId('document-body').getByRole('link', { name: 'Light the lamp' }).click();
    await expect(page).toHaveURL(new RegExp(`/docs/${TASK}$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Task: Light the lamp');

    const back = page.getByTestId('backlinks').getByRole('link', { name: 'Story: Keep the light' });
    await back.click();
    await expect(page).toHaveURL(new RegExp(`/docs/${STORY}#tasks$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Story: Keep the light');
    await expect(page.locator('#tasks')).toHaveAttribute('data-landed', '');
});

test('a document read through the knowledge view shows a link to a sprint as plain text', async ({
    page,
}) => {
    await page.setExtraHTTPHeaders({ 'Compass-View': 'knowledge' });
    await page.goto(`/docs/${HELLO}`);
    const body = page.getByTestId('document-body');
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Hello');
    await expect(body.locator('.org-unresolved', { hasText: 'Sprint 1' })).toBeVisible();
    await expect(body.getByRole('link', { name: 'Sprint 1' })).toHaveCount(0);
});

test('a document draws its image, shows raw HTML as text and opens at an anchor', async ({
    page,
}) => {
    await page.goto(`/docs/${HELLO}#the-lamp`);
    const body = page.getByTestId('document-body');
    await expect(page.locator('#the-lamp')).toHaveAttribute('data-landed', '');
    await expect(body.getByRole('link', { name: 'Sprint 1' })).toBeVisible();

    const lamp = body.getByRole('img', { name: 'file:lamp.png' });
    await expect(lamp).toBeVisible();
    expect(await lamp.evaluate((img: HTMLImageElement) => img.naturalWidth)).toBe(1);

    await expect(body.locator('pre.org-raw-html')).toContainText(
        '<script>window.rawHtmlRan = true</script>',
    );
    expect(await page.evaluate(() => 'rawHtmlRan' in window)).toBe(false);
});

test('the documents screen lists the documents by type and opens one by its :ID:', async ({
    page,
}) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1];

    await page.goto(`/${environment}/documents`);
    await expect(page.getByTestId('documents-count')).toHaveText('4 documents, by path');
    await page.getByRole('combobox', { name: 'Type' }).selectOption('story');
    await expect(page).toHaveURL(`/${environment}/documents?type=story`);
    await expect(page.getByTestId('documents-count')).toHaveText('1 document, by path');

    await page
        .getByTestId('documents')
        .getByRole('link', { name: 'Story: Keep the light' })
        .click();
    await expect(page).toHaveURL(`/${environment}/docs/${STORY}`);
});
