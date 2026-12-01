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

import { describe, expect, it } from 'vitest';
import { createClient, type SearchHit } from './client.js';
import {
    byDocument,
    readSearch,
    snippetParts,
    suggestionsKey,
    SUGGESTION_LIMIT,
    withFilter,
    writeSearch,
} from './search.js';

describe('a search in the address', () => {
    it('reads back what it wrote: the query, every filter and the page', () => {
        const search = {
            q: 'zettel "a phrase"',
            filter: { type: 'task', state: 'DONE', sprint: 'S-1', tags: ['web', 'ui'] },
            page: 3,
        };
        const written = writeSearch(search);
        expect(written.toString()).toBe(
            'q=zettel+%22a+phrase%22&type=task&state=DONE&sprint=S-1&tag=web&tag=ui&page=3',
        );
        expect(readSearch(written)).toEqual(search);
    });

    it('leaves out the first page and empty filters, and reads a bad page as the first', () => {
        expect(writeSearch({ q: 'x', filter: { tags: [] }, page: 1 }).toString()).toBe('q=x');
        expect(readSearch(new URLSearchParams('q=x&page=zero&type='))).toEqual({
            q: 'x',
            filter: { tags: [] },
            page: 1,
        });
    });

    it('sets a filter, and clears it with an empty value', () => {
        const filter = withFilter({ tags: ['a'] }, 'state', 'DONE');
        expect(filter).toEqual({ tags: ['a'], state: 'DONE' });
        expect(withFilter(filter, 'state', '')).toEqual({ tags: ['a'] });
    });
});

describe('the suggestions under the search box', () => {
    it('are keyed by the HTTP base, the environment and the query typed', () => {
        expect(suggestionsKey('/gw/', 'compass', 'lantern')).toEqual([
            'compass',
            '/gw/',
            'suggestions',
            'compass',
            'lantern',
        ]);
        expect(suggestionsKey('/gw/', 'compass', 'lantern')).not.toEqual(
            suggestionsKey('/gw/', 'compass', 'lamp'),
        );
        expect(SUGGESTION_LIMIT).toBe(6);
    });
});

describe('a snippet', () => {
    it('splits at the marks compass.http puts around each match', () => {
        expect(snippetParts('the <b>lantern</b> and <b>its</b> wick')).toEqual([
            { text: 'the ', matched: false },
            { text: 'lantern', matched: true },
            { text: ' and ', matched: false },
            { text: 'its', matched: true },
            { text: ' wick', matched: false },
        ]);
    });

    it('keeps any other markup as text', () => {
        expect(snippetParts('<i>x</i>')).toEqual([{ text: '<i>x</i>', matched: false }]);
    });
});

const hit = (path: string, anchor: string): SearchHit => ({
    org_id: path,
    title: path,
    type: 'knowledge',
    description: '',
    path,
    heading_path: [anchor],
    anchor,
    snippet: '',
    rank: 1,
    kind: 'knowledge',
});

describe('the hits of a page', () => {
    it('group by document, each placed by its best section', () => {
        const groups = byDocument([hit('a', '1'), hit('b', '1'), hit('a', '2')]);
        expect(
            groups.map((g) => [g.best.path, g.best.anchor, g.others.map((o) => o.anchor)]),
        ).toEqual([
            ['a', '1', ['2']],
            ['b', '1', []],
        ]);
    });
});

describe('the client', () => {
    it('asks compass.http for a page of a search with each filter its own parameter', async () => {
        const asked: string[] = [];
        const client = createClient({ httpBase: '/gw/', onDenied: () => undefined }, (input) => {
            asked.push(String(input));
            return Promise.resolve(
                new Response(JSON.stringify({ hits: [], total: 0, synced_at: '' })),
            );
        });
        await client.search({
            environment: 'a b',
            q: 'lantern',
            filter: { type: 'task', tags: ['x', 'y'] },
            limit: 20,
            offset: 40,
        });
        expect(asked).toEqual([
            '/gw/v1/a%20b/search?type=task&tag=x&tag=y&q=lantern&limit=20&offset=40',
        ]);
    });

    it('hands the signal of a search and of its facets to fetch, so a superseded one is abandoned', async () => {
        const signals: (AbortSignal | null | undefined)[] = [];
        const client = createClient({ httpBase: '/', onDenied: () => undefined }, (_, init) => {
            signals.push(init?.signal);
            return Promise.reject(new DOMException('superseded', 'AbortError'));
        });
        const search = new AbortController();
        const facets = new AbortController();
        const query = { environment: 'e', q: 'q', filter: { tags: [] } };
        await expect(
            client.search({ ...query, limit: 1, offset: 0 }, search.signal),
        ).rejects.toMatchObject({ name: 'AbortError' });
        await expect(client.facets(query, facets.signal)).rejects.toMatchObject({
            name: 'AbortError',
        });
        expect(signals).toEqual([search.signal, facets.signal]);
    });

    it('refuses a hit whose kind compass.http does not state', async () => {
        const client = createClient({ httpBase: '/', onDenied: () => undefined }, () =>
            Promise.resolve(
                new Response(
                    JSON.stringify({
                        hits: [{ ...hit('a', '1'), kind: 'archive' }],
                        total: 1,
                        synced_at: '',
                    }),
                ),
            ),
        );
        await expect(
            client.search({ environment: 'e', q: 'q', filter: { tags: [] }, limit: 1, offset: 0 }),
        ).rejects.toMatchObject({ code: 'unreadable' });
    });
});
