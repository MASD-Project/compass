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

import { z } from 'zod';
import type { ScreenKey } from './screens.js';

/**
 * compass.http's answers, as zod schemas of the JSON its operation models
 * generate. Every response is parsed here, so a page holds only what passed.
 */
export const environmentSchema = z.object({
    name: z.string().min(1),
    kind: z.enum(['worktree', 'branch', 'release']),
    synced_at: z.string(),
    documents: z.number().int().nonnegative(),
});

export const environmentsSchema = z.object({
    environments: z.array(environmentSchema),
});

/** A refusal: a code a page can act on and a sentence it can show. */
export const refusalSchema = z.object({
    code: z.string(),
    message: z.string(),
});

export type Environment = z.infer<typeof environmentSchema>;

/**
 * Whether a hit is the history of the work (a page under doc/agile/) or the
 * knowledge base (every other page), as compass.http ranks and labels it.
 */
export const HIT_KINDS = ['knowledge', 'work_history'] as const;

export const searchHitSchema = z.object({
    org_id: z.string(),
    title: z.string(),
    type: z.string(),
    description: z.string(),
    path: z.string(),
    heading_path: z.array(z.string()),
    anchor: z.string(),
    snippet: z.string(),
    rank: z.number(),
    kind: z.enum(HIT_KINDS),
});

export const searchResponseSchema = z.object({
    hits: z.array(searchHitSchema),
    total: z.number().int().nonnegative(),
    synced_at: z.string(),
});

const facetCountSchema = z.object({
    value: z.string(),
    label: z.string(),
    count: z.number().int().nonnegative(),
});

export const facetsResponseSchema = z.object({
    documents: z.number().int().nonnegative(),
    types: z.array(facetCountSchema),
    tags: z.array(facetCountSchema),
    states: z.array(facetCountSchema),
    sprints: z.array(facetCountSchema),
    levels: z.array(facetCountSchema),
    audiences: z.array(facetCountSchema),
});

export const documentSummarySchema = z.object({
    org_id: z.string(),
    title: z.string(),
    type: z.string(),
    description: z.string(),
    path: z.string(),
    tags: z.array(z.string()),
    updated: z.string(),
});

/** The document a link opens, as compass.http resolved it under the caller's view. */
const linkTargetSchema = z.object({
    org_id: z.string(),
    anchor: z.string(),
    title: z.string(),
});

/**
 * A document read for a reader that renders its org: the org source and what
 * only the server knows, each heading's stored anchor in document order, each
 * id:, file: and proj: link with its target (null when the view holds none)
 * and each image with its address (null when there is no such file).
 */
export const documentResponseSchema = z.object({
    document: documentSummarySchema,
    format: z.literal('org'),
    body: z.string(),
    anchors: z.array(z.string()),
    links: z.array(z.object({ written: z.string(), target: linkTargetSchema.nullable() })),
    images: z.array(z.object({ written: z.string(), address: z.string().nullable() })),
    synced_at: z.string(),
});

export const listDocumentsResponseSchema = z.object({
    documents: z.array(documentSummarySchema),
    total: z.number().int().nonnegative(),
    synced_at: z.string(),
});

export const backlinksResponseSchema = z.object({
    backlinks: z.array(
        z.object({
            document: documentSummarySchema,
            anchor: z.string(),
            text: z.string(),
            headings: z.array(z.object({ title: z.string(), anchor: z.string() })),
            excerpt: z.string(),
        }),
    ),
    synced_at: z.string(),
});

/** An image a document shows: its media type and its bytes as base64. */
export const imageResponseSchema = z.object({
    media_type: z.string().regex(/^image\//),
    bytes: z.string(),
});

export type SearchHit = z.infer<typeof searchHitSchema>;
export type HitKind = SearchHit['kind'];
export type SearchResponse = z.infer<typeof searchResponseSchema>;
export type FacetCount = z.infer<typeof facetCountSchema>;
export type FacetsResponse = z.infer<typeof facetsResponseSchema>;
export type DocumentSummary = z.infer<typeof documentSummarySchema>;
export type LinkTarget = z.infer<typeof linkTargetSchema>;
export type DocumentResponse = z.infer<typeof documentResponseSchema>;
export type ListDocumentsResponse = z.infer<typeof listDocumentsResponseSchema>;
export type Backlink = z.infer<typeof backlinksResponseSchema>['backlinks'][number];
export type ImageResponse = z.infer<typeof imageResponseSchema>;

/** The document filters a search and its facets take, as compass.http names them. */
export interface SearchFilter {
    readonly type?: string;
    readonly tags: readonly string[];
    readonly state?: string;
    readonly sprint?: string;
    readonly level?: string;
    readonly audience?: string;
}

/** A search of an environment: the query, its filters and the page of hits asked for. */
export interface SearchQuery {
    readonly environment: string;
    readonly q: string;
    readonly filter: SearchFilter;
    readonly limit: number;
    readonly offset: number;
}

/**
 * Where a page is: an environment, a screen of it once one is chosen, and on
 * the documents screen a document by its :ID: and the anchor of a heading.
 */
export type Place =
    | { readonly environment: string; readonly screen?: ScreenKey }
    | {
          readonly environment: string;
          readonly screen: 'documents';
          readonly document: string;
          readonly anchor?: string;
      };

/**
 * What the host gives the pages. On its own, compass.web is served by
 * compass.http and asks it at `/`; inside ORE Studio, ores.web mounts the pages
 * and they ask through ores.http's prefix, on ores.web's session.
 */
export interface CompassInputs {
    /** Where compass.http's routes are, ending in a slash: `/`, or a gateway's prefix. */
    readonly httpBase: string;
    /** The address in the host of a place, for links and navigation. */
    readonly linkTo: (place: Place) => string;
    /** Called when compass.http, or the gateway in front of it, refuses the caller. */
    readonly onDenied: (status: 401 | 403) => void;
}

/** The code of a failure whose answer was not the shape compass.http states. */
export const UNREADABLE = 'unreadable';

/** How many times a query asks again after a failure that may pass. */
const RETRIES = 2;

/**
 * Whether a query that failed @p failures times with @p error asks again. A
 * network failure or a 5xx may pass; a refusal or an answer compass.web
 * cannot read will not, so asking again only delays saying so.
 */
export function retryable(failures: number, error: Error): boolean {
    if (error instanceof CompassRequestError && (error.status < 500 || error.code === UNREADABLE)) {
        return false;
    }
    return failures < RETRIES;
}

export class CompassRequestError extends Error {
    readonly status: number;
    readonly code: string;

    constructor(status: number, code: string, message: string) {
        super(message);
        this.name = 'CompassRequestError';
        this.status = status;
        this.code = code;
    }
}

export interface CompassClient {
    readonly environments: () => Promise<Environment[]>;
    /** A search; @p signal abandons it, as when a newer keystroke supersedes it. */
    readonly search: (query: SearchQuery, signal?: AbortSignal) => Promise<SearchResponse>;
    readonly facets: (
        query: Omit<SearchQuery, 'limit' | 'offset'>,
        signal?: AbortSignal,
    ) => Promise<FacetsResponse>;
    /** A page of an environment's documents, by path, of one type or of all. */
    readonly documents: (
        query: {
            readonly environment: string;
            readonly type?: string;
            readonly limit: number;
            readonly offset: number;
        },
        signal?: AbortSignal,
    ) => Promise<ListDocumentsResponse>;
    readonly document: (environment: string, id: string) => Promise<DocumentResponse>;
    readonly backlinks: (environment: string, id: string) => Promise<Backlink[]>;
    /** The image at @p address, a path of compass.http as a document's `images` names it. */
    readonly image: (address: string) => Promise<ImageResponse>;
}

/** The query string of a filter, each member its own parameter as compass.http binds them. */
export function filterParameters(filter: SearchFilter): URLSearchParams {
    const params = new URLSearchParams();
    for (const name of ['type', 'state', 'sprint', 'level', 'audience'] as const) {
        const value = filter[name];
        if (value !== undefined) {
            params.set(name, value);
        }
    }
    for (const tag of filter.tags) {
        params.append('tag', tag);
    }
    return params;
}

function environmentPath(environment: string): string {
    return `v1/${encodeURIComponent(environment)}`;
}

/**
 * The client of compass.http for @p inputs. A 401 or a 403 calls `onDenied`
 * before it is thrown, so the host can send the person to sign in.
 */
export function createClient(
    inputs: Pick<CompassInputs, 'httpBase' | 'onDenied'>,
    fetchImpl: typeof fetch = (input, init) => globalThis.fetch(input, init),
): CompassClient {
    async function read<T>(path: string, schema: z.ZodType<T>, signal?: AbortSignal): Promise<T> {
        const response = await fetchImpl(inputs.httpBase + path, {
            headers: { Accept: 'application/json' },
            ...(signal === undefined ? {} : { signal }),
        });
        const body: unknown = await response.json().catch(() => undefined);
        if (!response.ok) {
            if (response.status === 401 || response.status === 403) {
                inputs.onDenied(response.status);
            }
            const refusal = refusalSchema.safeParse(body);
            throw refusal.success
                ? new CompassRequestError(response.status, refusal.data.code, refusal.data.message)
                : new CompassRequestError(
                      response.status,
                      'unexpected',
                      `GET ${path} answered ${response.status}.`,
                  );
        }
        const parsed = schema.safeParse(body);
        if (!parsed.success) {
            throw new CompassRequestError(
                response.status,
                UNREADABLE,
                `GET ${path} answered a body that is not the shape compass.http states.`,
            );
        }
        return parsed.data;
    }

    return {
        environments: async () => (await read('v1/environments', environmentsSchema)).environments,
        search: (query, signal) => {
            const params = filterParameters(query.filter);
            params.set('q', query.q);
            params.set('limit', String(query.limit));
            params.set('offset', String(query.offset));
            return read(
                `${environmentPath(query.environment)}/search?${params}`,
                searchResponseSchema,
                signal,
            );
        },
        facets: (query, signal) => {
            const params = filterParameters(query.filter);
            params.set('q', query.q);
            return read(
                `${environmentPath(query.environment)}/facets?${params}`,
                facetsResponseSchema,
                signal,
            );
        },
        documents: (query, signal) => {
            const params = new URLSearchParams();
            if (query.type !== undefined) {
                params.set('type', query.type);
            }
            params.set('limit', String(query.limit));
            params.set('offset', String(query.offset));
            return read(
                `${environmentPath(query.environment)}/documents?${params}`,
                listDocumentsResponseSchema,
                signal,
            );
        },
        document: (environment, id) =>
            read(
                `${environmentPath(environment)}/documents/${encodeURIComponent(id)}?format=org`,
                documentResponseSchema,
            ),
        backlinks: async (environment, id) =>
            (
                await read(
                    `${environmentPath(environment)}/documents/${encodeURIComponent(id)}/backlinks`,
                    backlinksResponseSchema,
                )
            ).backlinks,
        image: (address) => read(address.replace(/^\/+/, ''), imageResponseSchema),
    };
}
