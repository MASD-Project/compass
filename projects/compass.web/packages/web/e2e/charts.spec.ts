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

const ENVIRONMENT = process.env['COMPASS_WEB_REPOSITORY'] ?? 'compass';
const SPRINT_1 = '850C1BC8-FE02-4EE0-A5D6-6085DC34CE27';

interface Charts {
    readonly velocity: readonly { readonly title: string; readonly done: number }[];
    readonly burnup: readonly { readonly date: string; readonly done: number }[];
    readonly scope: number;
    readonly per_day: readonly { readonly date: string; readonly done: number }[];
    readonly by_state: readonly { readonly state: string; readonly count: number }[];
    readonly disagreements: readonly unknown[];
}

test("this repository's Sprint 1 draws the four charts with the series the route answers", async ({
    page,
    baseURL,
}) => {
    const origin = new URL(baseURL ?? '').origin;
    const elsewhere: string[] = [];
    page.on('request', (r) => {
        if (new URL(r.url()).origin !== origin && !r.url().startsWith('data:')) {
            elsewhere.push(r.url());
        }
    });
    const answer = await page.request.get(`/v1/${ENVIRONMENT}/sprint/charts?sprint=${SPRINT_1}`);
    expect(answer.ok()).toBe(true);
    const charts = (await answer.json()) as Charts;
    expect(charts.velocity.length).toBeGreaterThan(0);
    expect(charts.scope).toBeGreaterThan(0);

    await page.goto(`/${ENVIRONMENT}/sprint?sprint=${SPRINT_1}`);
    await page.getByRole('link', { name: 'Charts' }).click();
    await expect(page).toHaveURL(/view=charts/);

    const card = (id: string) => page.locator(`[data-chart="${id}"]`);
    for (const id of ['velocity', 'burnup', 'per-day', 'by-state']) {
        await expect(card(id).locator('svg')).toBeVisible();
    }
    await expect(card('velocity').locator('g[data-value]')).toHaveCount(charts.velocity.length);
    await expect(card('per-day').locator('g[data-value]')).toHaveCount(charts.per_day.length);
    await expect(card('by-state').locator('g[data-value]')).toHaveCount(charts.by_state.length);
    const states = await card('by-state')
        .locator('g[data-value]')
        .evaluateAll((gs) => gs.map((g) => Number(g.getAttribute('data-value'))));
    expect(states).toEqual(charts.by_state.map((s) => s.count));
    await expect(card('burnup')).toContainText(`Scope ${charts.scope}`);
    const last = charts.burnup[charts.burnup.length - 1];
    await expect(card('burnup')).toContainText(`${last?.done ?? 0} done`);

    const table = async (id: string): Promise<string[][]> => {
        await card(id).getByRole('button', { name: 'Table' }).click();
        return card(id)
            .getByTestId('chart-table')
            .locator('tbody tr')
            .evaluateAll((rows) =>
                rows.map((r) => [...r.querySelectorAll('td')].map((td) => td.textContent ?? '')),
            );
    };
    expect(await table('velocity')).toEqual(charts.velocity.map((v) => [v.title, String(v.done)]));
    expect(await table('burnup')).toEqual([
        ...charts.burnup.map((p) => [p.date, String(p.done)]),
        ['Scope', String(charts.scope)],
    ]);
    expect((await table('per-day')).map((r) => r[1])).toEqual(charts.per_day.map((d) => d.date));

    if (charts.disagreements.length > 0) {
        await expect(page.getByTestId('chart-disagreements')).toContainText(
            `disagree on ${charts.disagreements.length} task`,
        );
    } else {
        await expect(page.getByTestId('chart-disagreements')).toHaveCount(0);
    }
    expect(elsewhere).toEqual([]);
});
