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

interface Listed {
    readonly environments: readonly { readonly name: string; readonly synced_at: string }[];
}

/** Where to keep screenshots for the task's evidence, when asked. */
const screenshots = process.env['COMPASS_WEB_SCREENSHOTS'];

test('compass serve opens the shell with its environments, its logo and no sign-in', async ({
    page,
    baseURL,
}) => {
    const origin = new URL(baseURL ?? '').origin;
    const elsewhere: string[] = [];
    page.on('request', (request) => {
        if (new URL(request.url()).origin !== origin && !request.url().startsWith('data:')) {
            elsewhere.push(request.url());
        }
    });

    const listed = (await (await page.request.get('/v1/environments')).json()) as Listed;
    const names = listed.environments.map((e) => e.name);
    expect(names.length).toBeGreaterThan(0);
    const latest = [...listed.environments].sort((a, b) =>
        b.synced_at.localeCompare(a.synced_at),
    )[0]!.name;

    await page.goto('/');
    await expect(page).toHaveURL(`/${encodeURIComponent(latest)}/search`);
    await expect(page).toHaveTitle('compass');

    const picker = page.getByLabel('Environment');
    await expect(picker).toHaveValue(latest);
    expect(await picker.locator('option').allTextContents()).toEqual(names);
    await expect(page.getByTestId('last-sync')).toContainText('synced ');

    const logo = page.getByTestId('logo');
    await expect(logo).toBeVisible();
    expect(await logo.evaluate((img: HTMLImageElement) => img.naturalWidth)).toBeGreaterThan(0);
    const icon = await page.locator('link[rel="icon"]').getAttribute('href');
    const served = await page.request.get(icon ?? '');
    expect(served.headers()['content-type']).toBe('image/svg+xml');
    expect(await served.text()).toContain('<title id="title">compass-ng</title>');

    const menu = page.getByRole('navigation', { name: 'Main' });
    await expect(menu.getByRole('link')).toHaveCount(6);
    await expect(page.getByTestId('screen-environment')).toHaveText(`Environment ${latest}`);
    if (screenshots !== undefined) {
        await page.screenshot({ path: join(screenshots, 'shell_search.png') });
    }

    await menu.getByRole('link', { name: /Sprint/ }).click();
    await expect(page).toHaveURL(`/${encodeURIComponent(latest)}/sprint`);
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Sprint');
    await expect(page.getByTestId('screen-environment')).toHaveText(`Environment ${latest}`);
    await expect(
        page.getByText('Show the sprint board, its stories and its tasks builds'),
    ).toBeVisible();

    await page.reload();
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Sprint');

    const other = names.find((n) => n !== latest);
    if (other !== undefined) {
        await picker.selectOption(other);
        await expect(page).toHaveURL(`/${encodeURIComponent(other)}/sprint`);
        await expect(page.getByTestId('screen-environment')).toHaveText(`Environment ${other}`);
        if (screenshots !== undefined) {
            await page.screenshot({ path: join(screenshots, 'shell_other_environment.png') });
        }
    }

    const api = await page.request.get('/v1/nowhere');
    expect(api.status()).toBe(404);
    expect(api.headers()['content-type']).toBe('application/json');
    expect(elsewhere).toEqual([]);
});

test('the shell fits a phone, with every screen still in the menu', async ({ page }) => {
    await page.setViewportSize({ width: 375, height: 740 });
    await page.goto('/');
    await expect(page.getByTestId('last-sync')).toBeVisible();
    const [scrolled, viewport] = await page.evaluate(() => [
        document.documentElement.scrollWidth,
        window.innerWidth,
    ]);
    expect(scrolled).toBe(viewport);
    const menu = page.getByRole('navigation', { name: 'Main' });
    await expect(menu.getByRole('link')).toHaveCount(6);
    await menu.getByRole('link', { name: /Agent/ }).click();
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Agent');
});

test('a link on another site opens the shell', async ({ page, baseURL }) => {
    const target = new URL('/', baseURL).href;
    await page.route('http://other.test/', (route) =>
        route.fulfill({ contentType: 'text/html', body: `<a href="${target}">compass</a>` }),
    );
    await page.goto('http://other.test/');
    await page.getByRole('link', { name: 'compass' }).click();
    await expect(page.getByTestId('last-sync')).toContainText('synced ');
});
