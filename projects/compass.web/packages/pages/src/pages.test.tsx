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
import { CompassRequestError, UNREADABLE, type CompassInputs, type Environment } from './client.js';
import { CompassPagesProvider } from './context.js';
import { environmentsKey } from './environments.js';
import { enFlat } from './i18n/en.js';
import { compassRoutes } from './pages.js';
import { SCREEN_KEYS } from './screens.js';

const inputs: CompassInputs = {
    httpBase: '/gateway/compass/',
    linkTo: (place) => `/docs/${place.environment}/${place.screen ?? ''}`,
    onDenied: () => undefined,
};

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:00:00Z', documents: 742 },
];

/**
 * The pages mounted under /docs, as a host would, at @p address, with the
 * environments read, or failed with @p failure.
 */
function draw(address: string, failure?: Error): string {
    const queries = new QueryClient();
    if (failure === undefined) {
        queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    } else {
        const queryKey = environmentsKey(inputs.httpBase);
        queries.setQueryDefaults(queryKey, { retryOnMount: false });
        queries
            .getQueryCache()
            .build(queries, { queryKey })
            .setState({ status: 'error', error: failure, fetchStatus: 'idle' });
    }
    const router = createMemoryRouter([{ path: '/docs', children: compassRoutes() }], {
        initialEntries: [address],
    });
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

describe('the pages', () => {
    it.each(SCREEN_KEYS)(
        'name the environment on the %s screen, and the task that builds it',
        (screen) => {
            const html = draw(`/docs/compass/${screen}`);
            expect(html).toContain('Environment compass');
            expect(html).toContain(enFlat[`screens.${screen}.title`]);
            expect(html).toContain(`${enFlat[`screens.${screen}.task`]} builds`);
        },
    );

    it('say so when the address names an environment compass.http does not hold', () => {
        const html = draw('/docs/elsewhere/search');
        expect(html).toContain('compass.http holds no environment named elsewhere.');
        expect(html).toContain('href="/docs/compass/"');
    });

    it('say in a sentence of the catalogue that the environments are unreadable', () => {
        const html = draw('/docs', new CompassRequestError(200, UNREADABLE, 'expected string'));
        expect(html).toContain('role="alert"');
        expect(html).toContain(enFlat['environments.unreadable']);
        expect(html).not.toContain('expected string');
    });

    it("give compass.http's reason when it refuses", () => {
        const html = draw('/docs', new CompassRequestError(403, 'forbidden', 'No secret.'));
        expect(html).toContain('compass.http did not answer the environments: No secret.');
    });

    it('say so when the address names no screen compass.web has', () => {
        expect(draw('/docs/compass/kanban')).toContain('compass.web has no screen named kanban.');
    });
});

describe('the catalogue', () => {
    it('has a title, a task and what it builds for every screen', () => {
        for (const screen of SCREEN_KEYS) {
            for (const part of ['title', 'task', 'what']) {
                expect(enFlat[`screens.${screen}.${part}`], `${screen}.${part}`).toBeTruthy();
            }
        }
    });
});
