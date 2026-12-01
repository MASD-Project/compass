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

const STORY = '05FB229B-937C-4934-9644-A21C3726D4A4';
const TASK = '8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58';

interface Graph {
    readonly nodes: readonly {
        readonly id: string;
        readonly x: number | null;
        readonly y: number | null;
    }[];
    readonly edges: readonly unknown[];
    readonly total: number;
    readonly truncated: boolean;
}

interface Hook {
    readonly sigma: {
        graphToViewport(p: { x: number; y: number }): { x: number; y: number };
        getContainer(): HTMLElement;
    };
    readonly graph: { getNodeAttributes(key: string): { x: number; y: number } };
    readonly metrics?: { readonly firstFrameMs: number };
}

declare global {
    interface Window {
        compassGraph?: Hook;
    }
}

async function nodePoint(page: Page, id: string): Promise<{ x: number; y: number }> {
    await page.waitForFunction(() => (window.compassGraph?.metrics?.firstFrameMs ?? 0) > 0);
    return page.evaluate((key) => {
        const hook = window.compassGraph;
        if (hook === undefined) throw new Error('no window.compassGraph');
        const { x, y } = hook.graph.getNodeAttributes(key);
        const p = hook.sigma.graphToViewport({ x, y });
        const box = hook.sigma.getContainer().getBoundingClientRect();
        return { x: box.left + p.x, y: box.top + p.y };
    }, id);
}

test('the graph opens a document by a click on its node and the link of its card', async ({
    page,
}) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1] ?? '';

    const answer = await page.request.get(`/v1/${environment}/graph?limit=20000`);
    expect(answer.ok()).toBe(true);
    const graph = (await answer.json()) as Graph;
    expect(graph.truncated).toBe(false);
    expect(graph.total).toBe(graph.nodes.length);
    expect(graph.nodes.map((n) => n.id)).toContain(STORY);
    expect(graph.nodes.every((n) => typeof n.x === 'number' && typeof n.y === 'number')).toBe(true);

    await page.goto(`/${environment}/graph`);
    await expect(page.getByTestId('graph-footer')).toContainText(
        `${graph.nodes.length} nodes, ${graph.edges.length} edge`,
    );
    const point = await nodePoint(page, STORY);
    await page.mouse.click(point.x, point.y);
    const card = page.getByTestId('graph-card');
    await expect(card).toContainText('Story: Keep the light');
    await expect(card).toContainText(`:ID: ${STORY}`);
    await expect(page).toHaveURL(new RegExp(`focus=${STORY}`));

    await card.getByRole('link', { name: 'Open the document' }).click();
    await expect(page).toHaveURL(new RegExp(`/${environment}/docs/${STORY}$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Story: Keep the light');
    expect(await page.evaluate(() => window.compassGraph)).toBeUndefined();
});

test("the document view draws the open document's local graph, whose nodes open documents", async ({
    page,
}) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1] ?? '';
    const around = await page.request.get(`/v1/${environment}/graph?around=${STORY}&hops=1`);
    expect(around.ok()).toBe(true);
    const local = (await around.json()) as Graph;
    expect(local.nodes.map((n) => n.id)).toContain(TASK);
    expect(local.nodes.every((n) => typeof n.x === 'number' && typeof n.y === 'number')).toBe(true);

    await page.goto(`/${environment}/docs/${STORY}`);
    const picture = page.getByTestId('local-graph');
    await expect(picture.locator('circle')).toHaveCount(local.nodes.length);
    await picture.locator(`[data-node="${TASK}"]`).click();
    await expect(page).toHaveURL(new RegExp(`/${environment}/docs/${TASK}$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Task: Light the lamp');
});

test('the graph opens a document by a double-click on its node', async ({ page }) => {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    const environment = new URL(page.url()).pathname.split('/')[1] ?? '';

    await page.goto(`/${environment}/graph`);
    const point = await nodePoint(page, STORY);
    await page.mouse.dblclick(point.x, point.y);
    await expect(page).toHaveURL(new RegExp(`/${environment}/docs/${STORY}$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Story: Keep the light');
    expect(await page.evaluate(() => window.compassGraph)).toBeUndefined();
});
