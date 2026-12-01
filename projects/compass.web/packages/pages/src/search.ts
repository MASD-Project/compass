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

import type { SearchFilter, SearchHit } from './client.js';

/** How many sections a page of results holds. */
export const PAGE_SIZE = 20;

/** How many documents the search box suggests while the person types. */
export const SUGGESTION_LIMIT = 6;

/** The filters of the search page, in the order it draws them, by compass.http's names. */
export const SINGLE_FILTERS = ['type', 'state', 'sprint', 'level', 'audience'] as const;

export type SingleFilter = (typeof SINGLE_FILTERS)[number];

/** A search as the address holds it, so a search is a link. */
export interface SearchAddress {
    readonly q: string;
    readonly filter: SearchFilter;
    /** The page of results, from 1. */
    readonly page: number;
}

/** The search an address's query string names: q, the filters, and page. */
export function readSearch(params: URLSearchParams): SearchAddress {
    const filter: { -readonly [K in SingleFilter]?: string } = {};
    for (const name of SINGLE_FILTERS) {
        const value = params.get(name);
        if (value !== null && value !== '') {
            filter[name] = value;
        }
    }
    const page = Number.parseInt(params.get('page') ?? '1', 10);
    return {
        q: params.get('q') ?? '',
        filter: { ...filter, tags: params.getAll('tag').filter((t) => t !== '') },
        page: Number.isFinite(page) && page > 1 ? page : 1,
    };
}

/** The query string of @p search, leaving out what is empty or the first page. */
export function writeSearch(search: SearchAddress): URLSearchParams {
    const params = new URLSearchParams();
    if (search.q !== '') {
        params.set('q', search.q);
    }
    for (const name of SINGLE_FILTERS) {
        const value = search.filter[name];
        if (value !== undefined) {
            params.set(name, value);
        }
    }
    for (const tag of search.filter.tags) {
        params.append('tag', tag);
    }
    if (search.page > 1) {
        params.set('page', String(search.page));
    }
    return params;
}

/** The query key of a page of results, by the HTTP base and environment it was asked of. */
export function searchKey(
    httpBase: string,
    environment: string,
    search: SearchAddress,
): readonly unknown[] {
    return ['compass', httpBase, 'search', environment, search.q, search.filter, search.page];
}

/** The query key of the facets of a search, which do not change with its page. */
export function facetsKey(
    httpBase: string,
    environment: string,
    search: SearchAddress,
): readonly unknown[] {
    return ['compass', httpBase, 'facets', environment, search.q, search.filter];
}

/** The query key of the documents suggested under the search box, by the query typed. */
export function suggestionsKey(
    httpBase: string,
    environment: string,
    q: string,
): readonly unknown[] {
    return ['compass', httpBase, 'suggestions', environment, q];
}

/** @p filter with @p name set to @p value, or cleared when it is empty. */
export function withFilter(filter: SearchFilter, name: SingleFilter, value: string): SearchFilter {
    const { [name]: _dropped, ...rest } = filter;
    return value === '' ? rest : { ...rest, [name]: value };
}

/** A run of a snippet's text, and whether it is a word that matched. */
export interface SnippetPart {
    readonly text: string;
    readonly matched: boolean;
}

/**
 * The parts of a snippet compass.http marks with <b> and </b> around each
 * match. The page draws them as text, so nothing of the snippet runs as markup.
 */
export function snippetParts(snippet: string): SnippetPart[] {
    const parts: SnippetPart[] = [];
    let matched = false;
    for (const piece of snippet.split(/(<\/?b>)/)) {
        if (piece === '<b>' || piece === '</b>') {
            matched = piece === '<b>';
        } else if (piece !== '') {
            parts.push({ text: piece, matched });
        }
    }
    return parts;
}

/** The hits of one document, its best section first, in the order compass.http ranked them. */
export interface DocumentHits {
    readonly best: SearchHit;
    readonly others: readonly SearchHit[];
}

/**
 * The hits grouped by document, each document placed by its best section, as
 * a web search engine shows a site's other pages beneath its first.
 */
export function byDocument(hits: readonly SearchHit[]): DocumentHits[] {
    const groups = new Map<string, SearchHit[]>();
    for (const hit of hits) {
        const group = groups.get(hit.path);
        if (group === undefined) {
            groups.set(hit.path, [hit]);
        } else {
            group.push(hit);
        }
    }
    return [...groups.values()].map(([best, ...others]) => ({ best: best!, others }));
}
