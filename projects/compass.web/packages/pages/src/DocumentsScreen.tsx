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
import type { ReactNode } from 'react';
import { Link, useSearchParams } from 'react-router';
import { retryable } from './client.js';
import { useCompass } from './context.js';
import { useTranslation } from './i18n/Provider.js';

export const DOCUMENTS_PAGE_SIZE = 50;

/** The list the address names: ?type= and ?page=, from 1. */
export function readList(params: URLSearchParams): {
    readonly type?: string;
    readonly page: number;
} {
    const type = params.get('type') ?? '';
    const page = Number.parseInt(params.get('page') ?? '1', 10);
    return {
        ...(type === '' ? {} : { type }),
        page: Number.isFinite(page) && page > 1 ? page : 1,
    };
}

/**
 * The documents of an environment by path, a page at a time with the server's
 * total, filtered by type; each opens in the document view by its :ID:.
 */
export function DocumentsScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const [params, setParams] = useSearchParams();
    const list = readList(params);
    const documents = useQuery({
        queryKey: ['compass', inputs.httpBase, 'documents', environment, list],
        queryFn: ({ signal }) =>
            client.documents(
                {
                    environment,
                    ...(list.type === undefined ? {} : { type: list.type }),
                    limit: DOCUMENTS_PAGE_SIZE,
                    offset: (list.page - 1) * DOCUMENTS_PAGE_SIZE,
                },
                signal,
            ),
        placeholderData: keepPreviousData,
        retry: retryable,
    });
    const types = useQuery({
        queryKey: ['compass', inputs.httpBase, 'facets', environment, '', {}],
        queryFn: ({ signal }) =>
            client.facets({ environment, q: '', filter: { tags: [] } }, signal),
        retry: retryable,
    });
    const total = documents.data?.total ?? 0;
    const pages = Math.max(1, Math.ceil(total / DOCUMENTS_PAGE_SIZE));
    const show = (next: { readonly type?: string; readonly page: number }) => {
        const out = new URLSearchParams();
        if (next.type !== undefined) out.set('type', next.type);
        if (next.page > 1) out.set('page', String(next.page));
        setParams(out);
    };

    return (
        <div className="grid max-w-240 gap-3">
            <div className="flex flex-wrap items-center gap-3 text-xs">
                <label className="flex items-center gap-1 text-ink-faint">
                    <span>{t('search.facet.type')}</span>
                    <select
                        aria-label={t('search.facet.type')}
                        className="max-w-48 rounded-chip border border-line bg-bg-primary px-1.5 py-0.5 text-ink"
                        value={list.type ?? ''}
                        onChange={(event) => {
                            const type = event.target.value;
                            show({ ...(type === '' ? {} : { type }), page: 1 });
                        }}
                    >
                        <option value="">{t('search.any')}</option>
                        {(types.data?.types ?? []).map((c) => (
                            <option key={c.value} value={c.value}>
                                {t('search.option', { value: c.value, count: c.count })}
                            </option>
                        ))}
                    </select>
                </label>
                <span className="text-ink-faint" data-testid="documents-count">
                    {plural('documents.count', total)}
                </span>
            </div>
            {documents.isPending ? (
                <p className="text-xs text-ink-faint">{t('documents.loading')}</p>
            ) : documents.isError ? (
                <p role="alert">{t('documents.failed', { reason: documents.error.message })}</p>
            ) : (
                <ul className="grid divide-y divide-line-subtle" data-testid="documents">
                    {documents.data.documents.map((d) => (
                        <li key={d.path} className="grid gap-0.5 py-2">
                            <div className="flex min-w-0 items-center gap-2 text-xs text-ink-faint">
                                <span className="shrink-0 rounded-chip border border-line px-1.5">
                                    {d.type === '' ? '-' : d.type}
                                </span>
                                <span className="truncate font-mono">{d.path}</span>
                            </div>
                            {d.org_id === '' ? (
                                <span className="text-ink-muted" title={t('search.noId')}>
                                    {d.title === '' ? d.path : d.title}
                                </span>
                            ) : (
                                <Link
                                    className="text-accent hover:underline"
                                    to={inputs.linkTo({
                                        environment,
                                        screen: 'documents',
                                        document: d.org_id,
                                    })}
                                >
                                    {d.title === '' ? d.path : d.title}
                                </Link>
                            )}
                            {d.excerpt === '' ? null : (
                                <p className="line-clamp-2 text-xs text-ink-muted">{d.excerpt}</p>
                            )}
                        </li>
                    ))}
                </ul>
            )}
            {pages > 1 ? (
                <nav aria-label={t('documents.pages')} className="flex items-center gap-3 text-xs">
                    <button
                        type="button"
                        className="text-accent disabled:text-ink-faint"
                        disabled={list.page <= 1}
                        onClick={() => show({ ...list, page: list.page - 1 })}
                    >
                        {t('search.previous')}
                    </button>
                    <span className="text-ink-faint">
                        {t('search.page', { page: list.page, pages })}
                    </span>
                    <button
                        type="button"
                        className="text-accent disabled:text-ink-faint"
                        disabled={list.page >= pages}
                        onClick={() => show({ ...list, page: list.page + 1 })}
                    >
                        {t('search.next')}
                    </button>
                </nav>
            ) : null}
        </div>
    );
}
