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
import type { CompassInputs } from './context.js';
import { CompassPagesProvider } from './context.js';
import type { Environment } from './environments.js';
import { environmentsKey } from './environments.js';
import { compassRoutes } from './pages.js';

const inputs: CompassInputs = {
    httpBase: '/',
    linkTo: (place) =>
        'document' in place
            ? `/${place.environment}/docs/${place.document}`
            : `/${place.environment}/${place.screen ?? ''}`,
    onDenied: () => undefined,
};

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-12-05T09:00:00Z', documents: 3 },
];

const report = (id: string, title: string, state: string, sprint: string, path: string) => ({
    org_id: id,
    title,
    type: 'blame_report',
    description: '',
    path,
    tags: [],
    updated: '2026-12-05',
    excerpt: 'The suite asserts the old route.',
    state,
    sprint,
    owner: id === 'B1' ? 'eager_maxwell' : 'solid_dirac',
    created: '2026-11-29',
    found_by: id === 'B2' ? 'bright_faraday' : 'brave_hopper',
    answered: id !== 'B0',
});

const documents = {
    documents: [
        report('B1', 'Blame: the first', 'STARTED', 'sprint_31', 'doc/sprint_31/blame/a.org'),
        report('B2', 'Blame: the second', 'DONE', 'sprint_31', 'doc/sprint_31/blame/b.org'),
        report('B0', 'Blame: the earlier', 'STARTED', 'sprint_30', 'doc/sprint_30/blame/c.org'),
    ],
    total: 3,
    synced_at: '2026-12-05T09:00:00Z',
};

function draw(address: string, state: string): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    queries.setQueryData(
        ['compass', '/', 'documents', 'compass', { type: 'blame_report', state, limit: 100 }],
        documents,
    );
    const router = createMemoryRouter(compassRoutes(), { initialEntries: [address] });
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

describe('the blames screen', () => {
    it('puts the counts first, then the three views', () => {
        const html = draw('/compass/blames?state=all', 'all');
        expect(html).toContain('data-testid="blames-tile-total"');
        expect(html).toMatch(/data-testid="blames-tile-total"[^>]*>\s*3\s*</);
        expect(html).toMatch(/data-testid="blames-tile-open"[^>]*>\s*2\s*</);
        expect(html).toMatch(/data-testid="blames-tile-addressed"[^>]*>\s*1\s*</);
        expect(html).toContain(
            'href="/compass/blames?type=blame_report&amp;state=all&amp;view=outstanding"',
        );
        expect(html).toContain('view=analysis');
    });

    it('groups the reports by sprint, newest sprint first, each opening by its :ID:', () => {
        const html = draw('/compass/blames?state=all', 'all');
        expect(html).toContain('sprint 31');
        expect(html).toContain('sprint 30');
        expect(html.indexOf('sprint 31')).toBeLessThan(html.indexOf('sprint 30'));
        expect(html).toMatch(/href="\/compass\/docs\/B1"[^>]*>Blame: the first<\/a>/);
        expect(html).toContain('3 reports');
        expect(html).toContain('owner eager_maxwell');
        expect(html).toContain('found by brave_hopper');
        expect(html).toContain('no response');
    });

    it('shows only the open reports until the filter says otherwise', () => {
        const html = draw('/compass/blames', 'open');
        expect(html).toContain('Blame: the first');
        expect(html).toContain('Blame: the earlier');
        expect(html).not.toContain('Blame: the second');
        expect(html).toContain('2 reports');
        expect(html).toContain('state=all&amp;view=sprint');
    });

    it('groups the outstanding by the owner that owes the answer', () => {
        const html = draw('/compass/blames?state=open&view=outstanding', 'open');
        expect(html).toContain('eager_maxwell');
        expect(html).toContain('Blame: the first');
        expect(html).not.toContain('Blame: the second');
    });

    it('counts the loads and the states in the analysis view', () => {
        const html = draw('/compass/blames?state=all&view=analysis', 'all');
        expect(html).toContain('data-testid="blames-analysis"');
        expect(html).toContain('Who owes what');
        expect(html).toContain('Filed by day');
    });
});
