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

    const linker = page
        .getByTestId('backlink-group')
        .filter({ has: page.getByRole('link', { name: 'Story: Keep the light', exact: true }) });
    const fold = linker.getByRole('button', { name: 'Links from Story: Keep the light' });
    await expect(fold).toHaveAttribute('aria-expanded', 'false');
    await expect(linker).toContainText('1 link');
    await expect(linker.getByTestId('crumbs')).toHaveCount(0);
    await expect(linker.getByTestId('excerpt')).toHaveCount(0);
    await fold.press('Enter');
    await expect(fold).toHaveAttribute('aria-expanded', 'true');
    await expect(linker.getByTestId('crumbs').getByRole('link')).toHaveText(['Tasks']);
    await expect(linker.getByTestId('excerpt')).toContainText('Light the lamp');
    await expect(linker.getByTestId('excerpt').locator('a[href]')).toHaveText('Light the lamp');
    await linker.getByTestId('crumbs').getByRole('link', { name: 'Tasks' }).click();
    await expect(page).toHaveURL(new RegExp(`/docs/${STORY}#tasks$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Story: Keep the light');
    await expect(page.locator('#tasks')).toHaveAttribute('data-landed', '');
});

test('the backlinks card opens and folds every linking document at once', async ({ page }) => {
    await page.goto(`/docs/${TASK}`);
    const fold = page.getByRole('button', { name: 'Links from Story: Keep the light' });
    await expect(fold).toHaveAttribute('aria-expanded', 'false');
    await page.getByRole('button', { name: 'Expand all' }).click();
    await expect(fold).toHaveAttribute('aria-expanded', 'true');
    await expect(page.getByTestId('excerpt')).toContainText('Light the lamp');
    await page.getByRole('button', { name: 'Collapse all' }).click();
    await expect(fold).toHaveAttribute('aria-expanded', 'false');
    await expect(page.getByTestId('excerpt')).toHaveCount(0);
});

for (const width of [1920, 1280]) {
    test(`at ${width}px reading past headings leaves the links column where the reader put it`, async ({
        page,
    }) => {
        await page.setViewportSize({ width, height: 900 });
        await page.goto(`/docs/${STORY}`);
        await expect(page.getByTestId('unresolved-link')).toHaveCount(40);
        const links = page.getByTestId('links');
        await expect
            .poll(() => links.evaluate((e) => e.scrollHeight - e.clientHeight))
            .toBeGreaterThan(100);
        const put = await links.evaluate((e) => {
            e.scrollTop = e.scrollHeight;
            return e.scrollTop;
        });
        const outline = page.locator('[data-testid="outline"]:visible');
        for (const anchor of ['watches-middle-watch', 'charts']) {
            await page.locator(`#${anchor}`).evaluate((e) => e.scrollIntoView({ block: 'start' }));
            await expect(outline.locator('[aria-current]')).toHaveAttribute('href', `#${anchor}`);
        }
        expect(await links.evaluate((e) => e.scrollTop)).toBe(put);
    });

    test(`at ${width}px a heading near the foot of the page is marked when the reader opens it`, async ({
        page,
    }) => {
        await page.setViewportSize({ width, height: 600 });
        await page.goto(`/docs/${STORY}`);
        const outline = page.locator('[data-testid="outline"]:visible');
        await outline.getByRole('link', { name: 'Stores' }).click();
        await expect(outline.locator('[aria-current]')).toHaveText('Stores');
        await outline.getByRole('link', { name: 'Relief' }).click();
        await expect(outline.locator('[aria-current]')).toHaveText('Relief');
    });
}

for (const [width, id] of [375, 1024, 1690].flatMap(
    (w) =>
        [
            [w, STORY],
            [w, TASK],
        ] as const,
)) {
    test(`at ${width}px ${id === STORY ? 'a story' : 'a task'} scrolls only down and the header clips nothing`, async ({
        page,
    }) => {
        await page.setViewportSize({ width, height: 800 });
        await page.goto(`/docs/${id}`);
        await expect(page.getByTestId('last-sync')).toBeVisible();
        const fit = await page.evaluate(() => {
            const viewport = document.documentElement.clientWidth;
            const header = document.querySelector('body header')!;
            const scrolls = (e: Element): boolean =>
                ['auto', 'scroll'].includes(getComputedStyle(e).overflowX);
            const clipped = [...header.querySelectorAll('*')].filter((e) => {
                for (let up: Element | null = e; up !== header; up = up!.parentElement) {
                    if (scrolls(up!)) return false;
                }
                const r = e.getBoundingClientRect();
                return (
                    r.width > 0 && (r.right > viewport + 0.5 || e.scrollWidth > e.clientWidth + 1)
                );
            });
            return {
                viewport,
                scrollWidth: document.documentElement.scrollWidth,
                clipped: clipped.map((e) => e.outerHTML.slice(0, 80)),
            };
        });
        expect(fit.scrollWidth).toBeLessThanOrEqual(fit.viewport);
        expect(fit.clipped).toEqual([]);
    });
}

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

test('a described image downloads only when the reader asks, from the keyboard too', async ({
    page,
}) => {
    const images: string[] = [];
    page.on('request', (request) => {
        if (request.url().includes('/images/')) images.push(request.url());
    });
    await page.goto(`/docs/${HELLO}`);
    const body = page.getByTestId('document-body');
    await expect(body.getByRole('img', { name: 'file:lamp.png' })).toBeVisible();
    expect(images).toHaveLength(1);

    const chart = body.getByRole('button', { name: 'the chart' });
    await chart.focus();
    await expect(chart).toBeFocused();
    const download = page.waitForEvent('download');
    await page.keyboard.press('Enter');
    const saved = await download;
    expect(saved.suggestedFilename()).toBe('chart.svg');
    expect(images).toHaveLength(2);
    expect(page.context().pages()).toHaveLength(1);
    expect(await page.evaluate(() => 'chartRan' in window)).toBe(false);
});

test("an anchor that is also the page's own id lands on the document's heading", async ({
    page,
}) => {
    await page.goto(`/docs/${HELLO}#document-title`);
    await expect(
        page.getByTestId('document-body').locator('[id="document-title"]'),
    ).toHaveAttribute('data-landed', '');
});

test('an image that loads after the reader scrolls leaves the reader where they are', async ({
    page,
}) => {
    await page.setViewportSize({ width: 600, height: 300 });
    let release = (): void => undefined;
    const held = new Promise<void>((resolve) => {
        release = resolve;
    });
    await page.route('**/images/**', async (route) => {
        await held;
        await route.continue();
    });
    await page.goto(`/docs/${HELLO}#the-log`);
    const log = page.locator('#the-log');
    await expect(log).toHaveAttribute('data-landed', '');
    const top = (): Promise<number> => log.evaluate((e) => e.getBoundingClientRect().top);
    const landed = await top();

    await page.mouse.move(300, 200);
    await page.mouse.wheel(0, 100);
    await expect.poll(top).toBeLessThan(landed - 50);
    const scrolled = await top();

    release();
    const lamp = page.getByTestId('document-body').getByRole('img', { name: 'file:lamp.png' });
    await expect(lamp).toHaveJSProperty('complete', true);
    await page.evaluate(() => new Promise((resolve) => requestAnimationFrame(resolve)));
    expect(await top()).toBe(scrolled);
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
