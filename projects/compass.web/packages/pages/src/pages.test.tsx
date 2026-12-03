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
import { createMemoryRouter, Outlet, Route, RouterProvider, Routes, useRoutes } from 'react-router';
import { describe, expect, it } from 'vitest';
import {
    CompassRequestError,
    UNREADABLE,
    type CompassInputs,
    type Environment,
    type SearchHit,
    type SearchResponse,
} from './client.js';
import { CompassPagesProvider } from './context.js';
import { EnvironmentPicker, LastSync } from './EnvironmentPicker.js';
import { environmentsKey } from './environments.js';
import { enFlat } from './i18n/en.js';
import { frFlat } from './i18n/fr.js';
import type { Language } from './i18n/languages.js';
import { useTranslation } from './i18n/Provider.js';
import { ptFlat } from './i18n/pt.js';
import { catalogueSchema, createTranslator } from './i18n/translate.js';
import { compassRoutes, linkTo } from './pages.js';
import { isPlaceholder, SCREEN_KEYS } from './screens.js';
import { SuggestionList } from './SearchScreen.js';
import { byDocument, facetsKey, readSearch, searchKey } from './search.js';

const inputs: CompassInputs = {
    httpBase: '/gateway/compass/',
    linkTo: (place) =>
        'document' in place
            ? `/docs/${place.environment}/documents/${place.document}#${place.anchor ?? ''}`
            : `/docs/${place.environment}/${place.screen ?? ''}`,
    onDenied: () => undefined,
};

const hit = (overrides: Partial<SearchHit>): SearchHit => ({
    org_id: 'KNOW-1',
    title: 'Lanterns',
    type: 'knowledge',
    description: '',
    path: 'doc/knowledge/lanterns.org',
    heading_path: ['Detail'],
    anchor: 'detail',
    snippet: 'Light the <b>lantern</b> at dusk.',
    rank: 0.5,
    kind: 'knowledge',
    ...overrides,
});

const answer: SearchResponse = {
    hits: [
        hit({}),
        hit({ heading_path: ['See also'], anchor: 'see-also', snippet: 'More <b>lanterns</b>' }),
        hit({
            org_id: 'TASK-1',
            title: 'Task: Polish the lantern',
            type: 'task',
            path: 'doc/agile/task_polish.org',
            heading_path: [],
            anchor: '',
            snippet: '<script>alert(1)</script> the <b>lantern</b>',
            kind: 'work_history',
        }),
    ],
    total: 3,
    synced_at: '2026-11-30T09:00:00Z',
};

/** Seeds the answers of the search of @p address, so the page draws them at once. */
function answered(address: string): (queries: QueryClient) => void {
    const search = readSearch(new URL(address, 'http://test').searchParams);
    return (queries) => {
        queries.setQueryData(searchKey(inputs.httpBase, 'compass', search), answer);
        queries.setQueryData(facetsKey(inputs.httpBase, 'compass', search), {
            documents: 2,
            types: [
                { value: 'knowledge', label: '', count: 1 },
                { value: 'task', label: '', count: 1 },
            ],
            tags: [],
            states: [],
            sprints: [{ value: 'SPRINT-1', label: 'Sprint 1', count: 1 }],
            levels: [],
            audiences: [],
        });
    };
}

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:00:00Z', documents: 742 },
];

function draw(
    address: string,
    failure?: Error,
    seed: (queries: QueryClient) => void = () => undefined,
    language?: Language,
): string {
    const queries = new QueryClient();
    seed(queries);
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
            <CompassPagesProvider inputs={inputs} language={language}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

function drawInADescendantTable(address: string): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    function Area() {
        const pages = useRoutes(compassRoutes());
        return (
            <>
                <EnvironmentPicker />
                <LastSync />
                {pages}
            </>
        );
    }
    const router = createMemoryRouter(
        [
            {
                path: '*',
                element: (
                    <Routes>
                        <Route path="/docs/*" element={<Area />} />
                    </Routes>
                ),
            },
        ],
        { initialEntries: [address] },
    );
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

function drawInAFrame(address: string): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    const router = createMemoryRouter(
        [
            {
                path: '/docs',
                element: (
                    <>
                        <EnvironmentPicker />
                        <LastSync />
                        <Outlet />
                    </>
                ),
                children: compassRoutes(),
            },
        ],
        { initialEntries: [address] },
    );
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

describe('the pages', () => {
    it('tell a frame that mounts them in a route table of its own where the address is', () => {
        const search = drawInADescendantTable('/docs/compass/search');
        expect(search).toContain('<option value="compass" selected="">compass</option>');
        expect(search).toContain('synced 2026-11-30 09:00 · 742 documents');
        expect(drawInADescendantTable('/docs/compass/docs/KNOW-1')).toContain(
            'data-testid="last-sync"',
        );
    });

    it('decode an environment name in a route table of their own once', () => {
        expect(drawInADescendantTable('/docs/x%2541/search')).toContain(
            '<option value="x%41" selected="">x%41</option>',
        );
    });

    it('tell a frame that mounts them as its children where the address is', () => {
        const search = drawInAFrame('/docs/compass/search');
        expect(search).toContain('<option value="compass" selected="">compass</option>');
        expect(search).toContain('synced 2026-11-30 09:00 · 742 documents');
        expect(drawInAFrame('/docs/x%2541/search')).toContain(
            '<option value="x%41" selected="">x%41</option>',
        );
    });

    it.each(SCREEN_KEYS.filter(isPlaceholder))(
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

    it("speak the host's language when the host gives one", () => {
        expect(draw('/docs/compass/search')).toContain(`>${enFlat['screens.search.title']}</h1>`);
        expect(draw('/docs/compass/search', undefined, undefined, 'fr')).toContain(
            `>${frFlat['screens.search.title']}</h1>`,
        );
    });

    it('leave the choice of language to a host that gives one', () => {
        function Speaking() {
            const { language, setLanguage } = useTranslation();
            return `${language} ${setLanguage === undefined ? 'follows' : 'chooses'}`;
        }
        const speaking = (language?: Language) =>
            renderToStaticMarkup(
                <QueryClientProvider client={new QueryClient()}>
                    <CompassPagesProvider inputs={inputs} language={language}>
                        <Speaking />
                    </CompassPagesProvider>
                </QueryClientProvider>,
            );
        expect(speaking()).toBe('en chooses');
        expect(speaking('fr')).toBe('fr follows');
        expect(speaking('pt')).toBe('pt follows');
    });

    it("give compass.http's reason when it refuses", () => {
        const html = draw('/docs', new CompassRequestError(403, 'forbidden', 'No secret.'));
        expect(html).toContain('compass.http did not answer the environments: No secret.');
    });

    it('say so when the address names no screen compass.web has', () => {
        expect(draw('/docs/compass/kanban')).toContain('compass.web has no screen named kanban.');
    });
});

describe("the pages' addresses", () => {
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

    it('name a conversation with the agent in the query', () => {
        expect(linkTo({ environment: 'compass', screen: 'agent', session: 7 })).toBe(
            '/compass/agent?session=7',
        );
        expect(linkTo({ environment: 'compass', screen: 'agent' })).toBe('/compass/agent');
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

describe('the search screen', () => {
    const drawSuggestions = (active: number): string =>
        renderToStaticMarkup(
            <QueryClientProvider client={new QueryClient()}>
                <CompassPagesProvider inputs={inputs}>
                    <SuggestionList
                        query="lantern"
                        documents={byDocument(answer.hits)}
                        active={active}
                        onOpen={() => undefined}
                    />
                </CompassPagesProvider>
            </QueryClientProvider>,
        );

    it('opens on a combo box that suggests documents, and on the AI mode', () => {
        const html = draw('/docs/compass/search');
        expect(html).toContain('data-testid="search-home"');
        expect(html).toContain('role="search"');
        expect(html).toContain('role="combobox"');
        expect(html).toContain('aria-autocomplete="list"');
        expect(html).toContain('aria-expanded="false"');
        expect(html).toContain(`aria-label="${enFlat['search.label']}"`);
        expect(html).toContain('data-testid="ai-mode"');
        expect(html).toContain('href="/docs/compass/agent"');
        expect(html).toContain(enFlat['search.aiMode']);
        expect(html).not.toContain(enFlat['screen.notBuilt']);
    });

    it('suggests the closest documents under the box, one row a document', () => {
        const html = drawSuggestions(-1);
        expect(html).toContain('role="listbox"');
        expect(html).toContain(`aria-label="${enFlat['search.suggestions']}"`);
        expect(html.match(/role="option"/g)).toHaveLength(3);
        expect(html).toContain('id="search-suggestion-query"');
        expect(html).toContain('>lantern</span>');
        expect(html).toContain('Lanterns');
        expect(html).toContain('doc/knowledge/lanterns.org');
        expect(html).toContain('Task: Polish the lantern');
        expect(html).toContain('doc/agile/task_polish.org');
    });

    it('marks the active suggestion row, and the query row is the first', () => {
        expect(drawSuggestions(-1).match(/aria-selected="true"/g)).toHaveLength(1);
        expect(drawSuggestions(-1)).toMatch(
            /id="search-suggestion-query"[^>]*aria-selected="true"/,
        );
        expect(drawSuggestions(1)).toMatch(/id="search-suggestion-1"[^>]*aria-selected="true"/);
    });

    it('draws the documents closest first, each opening at the section that matched', () => {
        const address = '/docs/compass/search?q=lantern';
        const html = draw(address, undefined, answered(address));
        expect(html).toContain('3 sections match · showing 1 to 3, closest first');
        const knowledge = html.indexOf('href="/docs/compass/documents/KNOW-1#detail"');
        const task = html.indexOf('href="/docs/compass/documents/TASK-1"');
        expect(knowledge).toBeGreaterThan(0);
        expect(task).toBeGreaterThan(knowledge);
        expect(html).toContain('href="/docs/compass/documents/KNOW-1#see-also"');
        expect(html.match(/data-testid="result"/g)).toHaveLength(2);
        expect(html).toContain('data-kind="knowledge"');
        expect(html).toContain('data-kind="work_history"');
        expect(html).toContain('>Work history</span>');
        expect(html).toContain(enFlat['search.top']);
    });

    it('marks the matched words and runs nothing else of a snippet', () => {
        const address = '/docs/compass/search?q=lantern';
        const html = draw(address, undefined, answered(address));
        expect(html).toMatch(/<b class="[^"]*">lantern<\/b>/);
        expect(html).not.toContain('<script>');
        expect(html).toContain('&lt;script&gt;alert(1)&lt;/script&gt;');
    });

    it('draws no page past the last while it moves to the last', () => {
        const address = '/docs/compass/search?q=lantern&page=999';
        const html = draw(address, undefined, (queries) => {
            queries.setQueryData(
                searchKey(
                    inputs.httpBase,
                    'compass',
                    readSearch(new URL(address, 'http://t').searchParams),
                ),
                { hits: [], total: 712, synced_at: '' },
            );
        });
        expect(html).toContain(enFlat['search.searching']);
        expect(html).not.toContain('19961');
        expect(html).not.toContain('Page 999');
        expect(html).not.toContain('data-testid="no-results"');
    });

    it('offers each facet with its counts, the filter of the address chosen', () => {
        const address = '/docs/compass/search?q=lantern&type=task';
        const html = draw(address, undefined, answered(address));
        expect(html).toContain('<option value="task" selected="">task (1)</option>');
        expect(html).toContain('<option value="SPRINT-1">Sprint 1 (1)</option>');
        expect(html).toContain(enFlat['search.clear']);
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

    it('holds every English key, and no other, in every language', () => {
        const english = Object.keys(enFlat).sort();
        for (const [language, flat] of Object.entries({ pt: ptFlat, fr: frFlat })) {
            expect({ language, keys: Object.keys(flat).sort() }).toEqual({
                language,
                keys: english,
            });
        }
    });

    it('refuses a translation that lost a key or kept a renamed one', () => {
        const schema = catalogueSchema({ 'a.b': 'A', 'a.c': 'C' });
        expect(schema.safeParse({ 'a.b': 'x', 'a.c': 'y' }).success).toBe(true);
        expect(schema.safeParse({ 'a.b': 'x' }).success).toBe(false);
        expect(schema.safeParse({ 'a.b': 'x', 'a.c': 'y', 'a.d': 'z' }).success).toBe(false);
    });

    it('speaks a language, and falls back to English for a key it lacks', () => {
        const french = createTranslator('fr', enFlat, frFlat);
        expect(french.plural('search.count', 2)).toBe('2 sections correspondent');
        const partial = createTranslator('pt', enFlat, { 'search.label': 'Pesquisar' });
        expect(partial.t('search.label')).toBe('Pesquisar');
        expect(partial.t('search.next')).toBe('Next');
    });
});
