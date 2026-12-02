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
import { Link, useNavigate, useSearchParams } from 'react-router';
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
    suggestionsKey,
    SUGGESTION_LIMIT,
    withFilter,
    writeSearch,
    type DocumentHits,
    type SearchAddress,
    type SingleFilter,
} from './search.js';

/** How long typing pauses before the search follows it. */
const TYPING_PAUSE_MS = 200;

/** How long typing pauses before the landing page asks for suggestions. */
const SUGGESTION_PAUSE_MS = 200;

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
 * the section that matched. The address holds a search, so a search is a link.
 * The landing page keeps the box centered while the person types and suggests
 * documents under it; a submitted search moves the box to the top and the
 * results follow the address.
 */
export function SearchScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const navigate = useNavigate();
    const [params, setParams] = useSearchParams();
    const search = readSearch(params);
    const home = search.q.trim() === '';
    const [draft, setDraft] = useState(search.q);
    const [suggestionQuery, setSuggestionQuery] = useState('');
    const [active, setActive] = useState(-1);
    const [listOpen, setListOpen] = useState(true);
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

    // A submitted search follows the box as the person types. The landing page
    // has no search in its address, so typing there writes none.
    useEffect(() => {
        if (home || draft === search.q) {
            return undefined;
        }
        const timer = setTimeout(() => {
            go({ ...search, q: draft, page: 1 }, 'type');
        }, TYPING_PAUSE_MS);
        return () => {
            clearTimeout(timer);
        };
    }, [draft, params, home]);

    // The landing page asks for suggestions after a pause in typing, so a word
    // being typed is not sent letter by letter.
    useEffect(() => {
        if (!home) {
            setSuggestionQuery('');
            return undefined;
        }
        const query = draft.trim();
        if (query === '') {
            setSuggestionQuery('');
            return undefined;
        }
        const timer = setTimeout(() => {
            setSuggestionQuery(query);
        }, SUGGESTION_PAUSE_MS);
        return () => {
            clearTimeout(timer);
        };
    }, [draft, home]);

    // A new list starts at the query row.
    useEffect(() => {
        setActive(-1);
    }, [suggestionQuery]);

    const suggestions = useQuery({
        queryKey: suggestionsKey(inputs.httpBase, environment, suggestionQuery),
        queryFn: ({ signal }) =>
            client.search(
                {
                    environment,
                    q: suggestionQuery,
                    filter: { tags: [] },
                    limit: SUGGESTION_LIMIT,
                    offset: 0,
                },
                signal,
            ),
        enabled: home && suggestionQuery !== '',
        placeholderData: keepPreviousData,
        retry: retryable,
    });
    const documents = byDocument(suggestions.data?.hits ?? []).slice(0, SUGGESTION_LIMIT);
    const showSuggestions = home && listOpen && suggestionQuery !== '';
    const activeId =
        active >= 0 && active < documents.length
            ? `search-suggestion-${active}`
            : 'search-suggestion-query';

    const openDocument = (hit: SearchHit): void => {
        if (hit.org_id === '') {
            return;
        }
        navigate(
            inputs.linkTo({
                environment,
                screen: 'documents',
                document: hit.org_id,
                ...(hit.anchor === '' ? {} : { anchor: hit.anchor }),
            }),
        );
    };

    const question = draft.trim();
    const agentBase = inputs.linkTo({ environment, screen: 'agent' });
    const agentAddress =
        question === '' ? agentBase : `${agentBase}?${new URLSearchParams({ q: question })}`;

    const box = (
        <div className="relative w-full max-w-160 min-w-0">
            <form
                role="search"
                className="flex w-full items-center gap-2 rounded-full border border-line bg-surface-raised px-4 py-2 focus-within:border-accent-line focus-within:shadow-glow"
                onSubmit={(event) => {
                    event.preventDefault();
                    if (home && draft.trim() === '') {
                        return;
                    }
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
                    role="combobox"
                    aria-label={t('search.label')}
                    aria-autocomplete="list"
                    aria-expanded={showSuggestions}
                    {...(showSuggestions
                        ? {
                              'aria-controls': 'search-suggestions',
                              'aria-activedescendant': activeId,
                          }
                        : {})}
                    placeholder={t('search.label')}
                    autoFocus
                    autoComplete="off"
                    className="min-w-0 flex-1 bg-transparent text-[15px] outline-none placeholder:text-ink-faint"
                    onChange={(event) => {
                        setDraft(event.target.value);
                        setListOpen(true);
                        setActive(-1);
                    }}
                    onKeyDown={(event) => {
                        if (!showSuggestions) {
                            return;
                        }
                        switch (event.key) {
                            case 'ArrowDown':
                                event.preventDefault();
                                setActive((current) => Math.min(documents.length - 1, current + 1));
                                break;
                            case 'ArrowUp':
                                event.preventDefault();
                                setActive((current) => Math.max(-1, current - 1));
                                break;
                            case 'Escape':
                                event.preventDefault();
                                setListOpen(false);
                                setActive(-1);
                                break;
                            case 'Enter': {
                                const hit = active >= 0 ? documents[active]?.best : undefined;
                                if (hit !== undefined && hit.org_id !== '') {
                                    event.preventDefault();
                                    openDocument(hit);
                                }
                                break;
                            }
                        }
                    }}
                />
                <Link
                    to={agentAddress}
                    data-testid="ai-mode"
                    className="flex flex-none items-center gap-1 rounded-full border border-line px-3 py-1 text-xs text-ink-muted hover:border-accent-line hover:text-ink"
                >
                    {t('search.aiMode')}
                    <span aria-hidden="true">→</span>
                </Link>
            </form>
            {showSuggestions ? (
                <SuggestionList
                    query={draft}
                    documents={documents}
                    active={active}
                    onOpen={openDocument}
                />
            ) : null}
        </div>
    );

    if (home) {
        return (
            <div
                className="grid w-full grid-cols-1 justify-items-center gap-5 pt-[12vh]"
                data-testid="search-home"
            >
                <div className="text-4xl font-bold tracking-tight">
                    com<span className="text-accent">pass</span>
                </div>
                {box}
                <p className="text-xs text-ink-faint">{t('search.hint')}</p>
            </div>
        );
    }

    return (
        <div className="grid max-w-184 grid-cols-1 gap-4">
            {box}
            <Facets environment={environment} search={search} go={go} />
            <Results environment={environment} search={search} go={go} />
        </div>
    );
}

/**
 * The combo box under the landing page's query box: first the typed query,
 * which runs as a search, then the closest documents, one row a document. The
 * active row is an index into @p documents, and -1 is the query row.
 */
export function SuggestionList({
    query,
    documents,
    active,
    onOpen,
}: {
    readonly query: string;
    readonly documents: readonly DocumentHits[];
    readonly active: number;
    readonly onOpen: (hit: SearchHit) => void;
}): ReactNode {
    const { t } = useTranslation();
    const row = (isActive: boolean): string =>
        'flex cursor-pointer items-center gap-3 px-4 py-2 text-sm ' +
        (isActive
            ? 'bg-surface-hover text-ink'
            : 'text-ink-muted hover:bg-surface-hover hover:text-ink');
    return (
        <ul
            id="search-suggestions"
            role="listbox"
            aria-label={t('search.suggestions')}
            data-testid="suggestions"
            className="absolute inset-x-0 top-full z-20 mt-2 overflow-hidden rounded-tile border border-line bg-surface-raised py-1 shadow-glow"
        >
            <li
                id="search-suggestion-query"
                role="option"
                aria-selected={active === -1}
                className={row(active === -1)}
            >
                <svg
                    viewBox="0 0 24 24"
                    aria-hidden="true"
                    className="size-4 flex-none fill-none stroke-ink-faint"
                    strokeWidth={2}
                >
                    <circle cx="11" cy="11" r="7" />
                    <path d="m20 20-4-4" />
                </svg>
                <span className="truncate">{query}</span>
            </li>
            {documents.map(({ best }, i) => (
                <li
                    id={`search-suggestion-${i}`}
                    key={best.path}
                    role="option"
                    aria-selected={active === i}
                    aria-disabled={best.org_id === '' ? true : undefined}
                    title={best.org_id === '' ? t('search.noId') : undefined}
                    className={row(active === i)}
                    onMouseDown={(event) => {
                        event.preventDefault();
                    }}
                    onClick={() => {
                        onOpen(best);
                    }}
                >
                    <span className="grid min-w-0 flex-1 gap-0.5">
                        <span className="truncate text-[15px] text-ink">{best.title}</span>
                        <span className="flex min-w-0 items-center gap-2 text-xs text-ink-faint">
                            <span className="shrink-0 rounded-chip border border-line px-1.5 text-micro font-semibold uppercase tracking-label">
                                {best.type}
                            </span>
                            <span className="truncate font-mono">{best.path}</span>
                        </span>
                    </span>
                </li>
            ))}
        </ul>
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
