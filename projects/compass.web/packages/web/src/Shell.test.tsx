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

import { QueryClient, QueryClientProvider } from '@tanstack/react-query';
import { renderToStaticMarkup } from 'react-dom/server';
import { createMemoryRouter, RouterProvider } from 'react-router';
import { describe, expect, it } from 'vitest';
import { CompassPagesProvider, environmentsKey, type Environment } from '@compass/pages';
import { linkTo, routes, standalone } from './app.js';

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:00:00Z', documents: 742 },
    { name: 'agent-a', kind: 'worktree', synced_at: '2026-11-29T23:00:00Z', documents: 1 },
];

function draw(address: string): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(standalone.httpBase), environments);
    const router = createMemoryRouter(routes(), { initialEntries: [address] });
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={standalone}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

describe('the shell', () => {
    it('carries the logo, the environments compass.http lists and the last sync', () => {
        const html = draw('/compass/search');
        expect(html).toContain('data-testid="logo"');
        expect(html).toContain('<option value="compass" selected="">compass</option>');
        expect(html).toContain('<option value="agent-a">agent-a</option>');
        expect(html).toContain(
            'title="2026-11-30T09:00:00Z">synced 2026-11-30 09:00 · 742 documents<',
        );
    });

    it('links every screen of the menu in the environment the address names', () => {
        const html = draw('/agent-a/graph');
        for (const screen of ['search', 'documents', 'sprint', 'testing', 'graph', 'agent']) {
            expect(html).toContain(`href="/agent-a/${screen}"`);
        }
        expect(html).toMatch(
            /aria-current="page"[^>]*href="\/agent-a\/graph"|href="\/agent-a\/graph"[^>]*aria-current="page"/,
        );
        expect(html).toContain('synced 2026-11-29 23:00 · 1 document<');
    });

    it('offers the agent beside every screen but its own, which draws the panel', () => {
        const search = draw('/compass/search');
        expect(search).toContain('data-testid="agent-toggle"');
        expect(search).not.toContain('data-testid="agent-panel"');

        const agent = draw('/compass/agent');
        expect(agent).not.toContain('data-testid="agent-toggle"');
        expect(agent).toContain('data-testid="agent-panel"');
        expect(agent).not.toContain('Not built yet');
    });
});

describe("compass.web's addresses", () => {
    it('put the environment first, escaped, and the screen after it', () => {
        expect(linkTo({ environment: 'compass', screen: 'sprint' })).toBe('/compass/sprint');
        expect(linkTo({ environment: 'a b' })).toBe('/a%20b');
    });

    it('name a sprint other than the present one in the query', () => {
        expect(linkTo({ environment: 'compass', screen: 'sprint', sprint: 'Sprint 1' })).toBe(
            '/compass/sprint?sprint=Sprint+1',
        );
        expect(linkTo({ environment: 'compass', screen: 'testing', sprint: 'S-1' })).toBe(
            '/compass/testing?sprint=S-1',
        );
    });

    it('open a scenario by its :ID:, with the view of it and the run it shows', () => {
        expect(linkTo({ environment: 'compass', screen: 'testing', scenario: 'SC 1' })).toBe(
            '/compass/scenarios/SC%201',
        );
        expect(
            linkTo({
                environment: 'compass',
                screen: 'testing',
                scenario: 'SC-1',
                tab: 'report',
                run: 7,
            }),
        ).toBe('/compass/scenarios/SC-1?tab=report&run=7');
    });

    it('open a document at the anchor of a heading', () => {
        expect(
            linkTo({
                environment: 'compass',
                screen: 'documents',
                document: 'A-1',
                anchor: 'see also',
            }),
        ).toBe('/compass/docs/A-1#see%20also');
        expect(linkTo({ environment: 'compass', screen: 'documents', document: 'A-1' })).toBe(
            '/compass/docs/A-1',
        );
    });
});
