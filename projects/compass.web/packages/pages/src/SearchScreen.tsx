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

import { keepPreviousData, useQuery } from '@tanstack/react-query';
import { useEffect, useRef, useState, type ReactNode } from 'react';
import { Link, useSearchParams } from 'react-router';
import {
    CompassRequestError,
    retryable,
    UNREADABLE,
    type FacetCount,
    type FacetsResponse,
    type SearchFilter,
    type SearchHit,
} from './client.js';
import { useCompass } from './context.js';
import { useTranslation } from './i18n/Provider.js';
import {
    byDocument,
    facetsKey,
    PAGE_SIZE,
    readSearch,
    searchKey,
    SINGLE_FILTERS,
    snippetParts,
    withFilter,
    writeSearch,
    type SearchAddress,
    type SingleFilter,
} from './search.js';

/** How long typing pauses before the search follows it. */
const TYPING_PAUSE_MS = 200;

/**
 * How a change of the search reaches the address. `push` adds a history entry,
 * as Enter, a filter and a page do. `type` is a pause in typing: the first adds
 * an entry, and the next ones replace it, so Back leaves the query being typed
 * rather than each letter of it, and returns to the page or filter typing
 * started from. `replace` corrects the address in place.
 */
type Move = 'push' | 'type' | 'replace';

type Go = (next: SearchAddress, move: Move) => void;

const FACET_OF: Readonly<Record<SingleFilter, keyof Omit<FacetsResponse, 'documents'>>> = {
    type: 'types',
    state: 'states',
    sprint: 'sprints',
    level: 'levels',
    audience: 'audiences',
};

/**
 * The search screen signed off in the shell prototype: one query box in the
 * style of a web search engine, the documents below it closest first, each with
 * the section that matched. The address holds the query, the filters and the
 * page, so a search is a link; the results follow the box as the person types.
 */
export function SearchScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t } = useTranslation();
    const [params, setParams] = useSearchParams();
    const search = readSearch(params);
    const [draft, setDraft] = useState(search.q);
    const typed = useRef(search.q);
    const written = useRef<string | null>(null);
    const typingEntry = useRef(false);

    const go: Go = (next, move) => {
        const replace = move === 'replace' || (move === 'type' && typingEntry.current);
        if (move !== 'replace') {
            typingEntry.current = move === 'type';
        }
        typed.current = next.q;
        const address = writeSearch(next);
        written.current = address.toString();
        setParams(address, { replace });
    };

    // An address the page did not write, by Back or a link, is an entry typing
    // must not overwrite.
    useEffect(() => {
        if (params.toString() !== written.current) {
            typingEntry.current = false;
        }
    }, [params]);

    // The address changed under the box, by Back or a link: the box follows it.
    // A query the box wrote itself is left alone, so typing is never undone.
    useEffect(() => {
        if (search.q !== typed.current) {
            typed.current = search.q;
            setDraft(search.q);
        }
    }, [search.q]);

    useEffect(() => {
        if (draft === search.q) {
            return undefined;
        }
        const timer = setTimeout(() => {
            go({ ...search, q: draft, page: 1 }, 'type');
        }, TYPING_PAUSE_MS);
        return () => {
            clearTimeout(timer);
        };
    }, [draft, params]);

    const box = (
        <form
            role="search"
            className="flex w-full max-w-160 items-center gap-2 rounded-full border border-line bg-surface-raised px-4 py-2 focus-within:border-accent-line focus-within:shadow-glow"
            onSubmit={(event) => {
                event.preventDefault();
                go({ ...search, q: draft, page: 1 }, 'push');
            }}
        >
            <svg
                viewBox="0 0 24 24"
                aria-hidden="true"
                className="size-4.5 flex-none fill-none stroke-ink-faint"
                strokeWidth={2}
            >
                <circle cx="11" cy="11" r="7" />
                <path d="m20 20-4-4" />
            </svg>
            <input
                type="search"
                name="q"
                value={draft}
                aria-label={t('search.label')}
                placeholder={t('search.label')}
                autoFocus
                autoComplete="off"
                className="min-w-0 flex-1 bg-transparent text-[15px] outline-none placeholder:text-ink-faint"
                onChange={(event) => {
                    setDraft(event.target.value);
                }}
            />
        </form>
    );

    if (search.q.trim() === '') {
        return (
            <div className="grid justify-items-center gap-5 pt-[12vh]" data-testid="search-home">
                <div className="text-4xl font-bold tracking-tight">
                    com<span className="text-accent">pass</span>
                </div>
                {box}
                <p className="text-xs text-ink-faint">{t('search.hint')}</p>
            </div>
        );
    }

    return (
        <div className="grid max-w-184 gap-4">
            {box}
            <Facets environment={environment} search={search} go={go} />
            <Results environment={environment} search={search} go={go} />
        </div>
    );
}

function failure(error: Error, unreadable: string, failed: (reason: string) => string): string {
    return error instanceof CompassRequestError && error.code === UNREADABLE
        ? unreadable
        : failed(error.message);
}

function Results({
    environment,
    search,
    go,
}: {
    readonly environment: string;
    readonly search: SearchAddress;
    readonly go: Go;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const offset = (search.page - 1) * PAGE_SIZE;
    const results = useQuery({
        queryKey: searchKey(inputs.httpBase, environment, search),
        queryFn: ({ signal }) =>
            client.search(
                {
                    environment,
                    q: search.q,
                    filter: search.filter,
                    limit: PAGE_SIZE,
                    offset,
                },
                signal,
            ),
        placeholderData: keepPreviousData,
        retry: retryable,
    });
    const known = results.data?.total;
    const pages = Math.max(1, Math.ceil((known ?? 0) / PAGE_SIZE));
    const beyond = known !== undefined && known > 0 && search.page > pages;
    const settledBeyond = beyond && !results.isPlaceholderData;

    // A page past the last, as an old link or an edited address names, becomes
    // the last page.
    useEffect(() => {
        if (settledBeyond) {
            go({ ...search, page: pages }, 'replace');
        }
    }, [settledBeyond, pages]);

    if (results.isPending || beyond) {
        return <p className="text-xs text-ink-faint">{t('search.searching')}</p>;
    }
    if (results.isError) {
        return (
            <p role="alert">
                {failure(results.error, t('search.unreadable'), (reason) =>
                    t('search.failed', { reason }),
                )}
            </p>
        );
    }
    const { hits, total } = results.data;
    if (total === 0) {
        return (
            <div className="grid gap-1 py-6" data-testid="no-results">
                <p className="font-semibold">{t('search.none', { query: search.q })}</p>
                <p className="text-ink-muted">{t('search.noneFix')}</p>
            </div>
        );
    }
    return (
        <>
            <p className="text-xs text-ink-faint" data-testid="result-count">
                {plural('search.count', total)} ·{' '}
                {t('search.showing', { from: offset + 1, to: offset + hits.length })}
            </p>
            <ol
                className={'grid gap-6' + (results.isPlaceholderData ? ' opacity-60' : '')}
                data-testid="results"
            >
                {byDocument(hits).map(({ best, others }) => (
                    <Result key={best.path} environment={environment} best={best} others={others} />
                ))}
            </ol>
            {pages > 1 ? (
                <nav
                    aria-label={t('search.pages')}
                    className="flex items-center gap-4 py-2 text-sm"
                >
                    <PageLink
                        to={search.page - 1}
                        disabled={search.page <= 1}
                        search={search}
                        go={go}
                    >
                        {t('search.previous')}
                    </PageLink>
                    <span className="text-xs text-ink-faint">
                        {t('search.page', { page: search.page, pages })}
                    </span>
                    <PageLink
                        to={search.page + 1}
                        disabled={search.page >= pages}
                        search={search}
                        go={go}
                    >
                        {t('search.next')}
                    </PageLink>
                </nav>
            ) : null}
        </>
    );
}

function PageLink({
    to,
    disabled,
    search,
    go,
    children,
}: {
    readonly to: number;
    readonly disabled: boolean;
    readonly search: SearchAddress;
    readonly go: Go;
    readonly children: ReactNode;
}): ReactNode {
    return (
        <button
            type="button"
            disabled={disabled}
            className="rounded-md border border-line px-3 py-1 text-ink-muted hover:text-ink disabled:opacity-40"
            onClick={() => {
                go({ ...search, page: to }, 'push');
                globalThis.scrollTo?.({ top: 0 });
            }}
        >
            {children}
        </button>
    );
}

function sectionName(hit: SearchHit, top: string): string {
    return hit.heading_path.length === 0 ? top : hit.heading_path.join(' › ');
}

function Snippet({ text }: { readonly text: string }): ReactNode {
    return (
        <p className="whitespace-pre-line text-[13px] leading-relaxed text-ink-muted [overflow-wrap:anywhere]">
            {snippetParts(text).map((part, i) =>
                part.matched ? (
                    <b key={i} className="font-bold text-ink">
                        {part.text}
                    </b>
                ) : (
                    part.text
                ),
            )}
        </p>
    );
}

function Result({
    environment,
    best,
    others,
}: {
    readonly environment: string;
    readonly best: SearchHit;
    readonly others: readonly SearchHit[];
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const open = (hit: SearchHit): string =>
        inputs.linkTo({
            environment,
            screen: 'documents',
            document: hit.org_id,
            ...(hit.anchor === '' ? {} : { anchor: hit.anchor }),
        });
    const top = t('search.top');
    return (
        <li className="grid gap-0.5" data-testid="result" data-kind={best.kind}>
            <div className="flex min-w-0 items-center gap-2 text-xs text-ink-faint">
                <span
                    title={t(`search.kindTitle.${best.kind}`)}
                    className={
                        'shrink-0 rounded-chip border px-1.5 text-micro font-semibold uppercase tracking-label ' +
                        (best.kind === 'work_history'
                            ? 'border-roadmap-line bg-roadmap-dim text-roadmap'
                            : 'border-flow-line bg-flow-dim text-flow')
                    }
                    data-testid="result-kind"
                >
                    {t(`search.kind.${best.kind}`)}
                </span>
                <span className="shrink-0 rounded-chip border border-line px-1.5">{best.type}</span>
                <span className="truncate font-mono">{best.path}</span>
            </div>
            <h3 className="text-lg leading-snug font-medium">
                {best.org_id === '' ? (
                    <span title={t('search.noId')}>{best.title}</span>
                ) : (
                    <Link className="text-accent-bright hover:underline" to={open(best)}>
                        {best.title}
                    </Link>
                )}
            </h3>
            <p className="text-[13px] text-ink-muted">{sectionName(best, top)}</p>
            <Snippet text={best.snippet} />
            {others.length > 0 && best.org_id !== '' ? (
                <div
                    className="flex flex-wrap gap-x-4 gap-y-1 pt-1 text-[13px]"
                    aria-label={t('search.otherSections')}
                >
                    {others.map((hit) => (
                        <Link
                            key={`${hit.anchor}-${hit.heading_path.join('/')}`}
                            className="text-accent hover:underline"
                            to={open(hit)}
                        >
                            {sectionName(hit, top)}
                        </Link>
                    ))}
                </div>
            ) : null}
        </li>
    );
}

function Facets({
    environment,
    search,
    go,
}: {
    readonly environment: string;
    readonly search: SearchAddress;
    readonly go: Go;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const facets = useQuery({
        queryKey: facetsKey(inputs.httpBase, environment, search),
        queryFn: ({ signal }) =>
            client.facets({ environment, q: search.q, filter: search.filter }, signal),
        placeholderData: keepPreviousData,
        retry: retryable,
    });
    const filter = search.filter;
    const set = (next: SearchFilter): void => {
        go({ ...search, filter: next, page: 1 }, 'push');
    };
    const filtered =
        SINGLE_FILTERS.some((name) => filter[name] !== undefined) || filter.tags.length > 0;
    const options = (counts: readonly FacetCount[], current: string | undefined): FacetCount[] =>
        current === undefined || counts.some((c) => c.value === current)
            ? [...counts]
            : [{ value: current, label: '', count: 0 }, ...counts];

    return (
        <section
            aria-label={t('search.filters')}
            className="flex flex-wrap items-center gap-2 text-xs"
            data-testid="facets"
        >
            {SINGLE_FILTERS.map((name) => {
                const counts = facets.data?.[FACET_OF[name]] ?? [];
                const current = filter[name];
                if (counts.length === 0 && current === undefined) {
                    return null;
                }
                return (
                    <label key={name} className="flex items-center gap-1 text-ink-faint">
                        <span>{t(`search.facet.${name}`)}</span>
                        <select
                            aria-label={t(`search.facet.${name}`)}
                            className="max-w-48 rounded-chip border border-line bg-bg-primary px-1.5 py-0.5 text-ink"
                            value={current ?? ''}
                            onChange={(event) => {
                                set(withFilter(filter, name, event.target.value));
                            }}
                        >
                            <option value="">{t('search.any')}</option>
                            {options(counts, current).map((c) => (
                                <option key={c.value} value={c.value}>
                                    {t('search.option', {
                                        value: c.label === '' ? c.value : c.label,
                                        count: c.count,
                                    })}
                                </option>
                            ))}
                        </select>
                    </label>
                );
            })}
            {(facets.data?.tags.length ?? 0) > 0 ? (
                <label className="flex items-center gap-1 text-ink-faint">
                    <span>{t('search.facet.tag')}</span>
                    <select
                        aria-label={t('search.facet.tag')}
                        className="max-w-48 rounded-chip border border-line bg-bg-primary px-1.5 py-0.5 text-ink"
                        value=""
                        onChange={(event) => {
                            set({ ...filter, tags: [...filter.tags, event.target.value] });
                        }}
                    >
                        <option value="">{t('search.any')}</option>
                        {facets.data?.tags
                            .filter((c) => !filter.tags.includes(c.value))
                            .map((c) => (
                                <option key={c.value} value={c.value}>
                                    {t('search.option', { value: c.value, count: c.count })}
                                </option>
                            ))}
                    </select>
                </label>
            ) : null}
            {filter.tags.map((tag) => (
                <button
                    key={tag}
                    type="button"
                    aria-label={t('search.removeTag', { tag })}
                    className="rounded-full border border-accent-line bg-accent-dim px-2 text-accent-bright"
                    onClick={() => {
                        set({ ...filter, tags: filter.tags.filter((other) => other !== tag) });
                    }}
                >
                    {tag} ×
                </button>
            ))}
            {filtered ? (
                <button
                    type="button"
                    className="text-accent hover:underline"
                    onClick={() => {
                        set({ tags: [] });
                    }}
                >
                    {t('search.clear')}
                </button>
            ) : null}
        </section>
    );
}
