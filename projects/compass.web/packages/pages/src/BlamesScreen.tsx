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

/** The reports a project keeps open, by the type its pages carry. */
export const BLAME_TYPE = 'blame_report';
const OWNER_FIELD = 'Owner';
/** A page is closed when its State is one a lifecycle ends in. */
const CLOSED = new Set(['DONE', 'ABANDONED']);
const closed = (state: string): boolean => CLOSED.has(state.toUpperCase());
const LIMIT = 100;

/**
 * The reports of one type, grouped by the sprint their path sits in, the
 * open ones first, each opening in the document view by its :ID:.
 */
export function BlamesScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const [params] = useSearchParams();
    const type = params.get('type') ?? BLAME_TYPE;
    const state = params.get('state') ?? 'open';
    const reports = useQuery({
        queryKey: ['compass', inputs.httpBase, 'documents', environment, { type, owner: OWNER_FIELD, state, limit: LIMIT }],
        queryFn: ({ signal }) =>
            client.documents(
                { environment, type, owner_field: OWNER_FIELD, limit: LIMIT, offset: 0 },
                signal,
            ),
        placeholderData: keepPreviousData,
        retry: retryable,
    });
    const all = reports.data?.documents ?? [];
    const visible =
        state === 'all'
            ? all
            : state === 'addressed'
              ? all.filter((d) => closed(d.state))
              : all.filter((d) => !closed(d.state));
    const groups = new Map<string, typeof visible>();
    for (const d of visible) {
        const key = d.sprint === '' ? '' : d.sprint;
        const list = groups.get(key) ?? [];
        list.push(d);
        groups.set(key, list);
    }
    const ordered = [...groups.entries()].sort((a, b) => b[0].localeCompare(a[0], 'en', { numeric: true }));
    const shown = (next: string) => {
        const out = new URLSearchParams();
        out.set('type', type);
        out.set('state', next);
        return { search: `?${out.toString()}` };
    };

    return (
        <div className="grid max-w-240 gap-4">
            <div className="flex flex-wrap items-center gap-2" role="group" aria-label={t('blames.filter')}>
                {(['open', 'addressed', 'all'] as const).map((key) => (
                    <Link
                        key={key}
                        to={shown(key)}
                        aria-pressed={state === key}
                        data-testid={`blames-filter-${key}`}
                        className={
                            state === key
                                ? 'rounded-chip border border-accent px-2 py-0.5 text-xs text-accent'
                                : 'rounded-chip border border-line px-2 py-0.5 text-xs text-ink-muted hover:text-ink'
                        }
                    >
                        {t(`blames.filter.${key}`)}
                    </Link>
                ))}
                <span className="text-xs text-ink-faint" data-testid="blames-count">
                    {plural('blames.count', visible.length)}
                </span>
            </div>
            {reports.isPending ? (
                <p className="text-xs text-ink-faint">{t('blames.loading')}</p>
            ) : reports.isError ? (
                <p role="alert">{t('blames.failed', { reason: reports.error.message })}</p>
            ) : visible.length === 0 ? (
                <p className="text-xs text-ink-faint" data-testid="blames-empty">
                    {t('blames.empty')}
                </p>
            ) : (
                <div className="grid gap-5" data-testid="blames">
                    {ordered.map(([sprint, rows]) => (
                        <section key={sprint === '' ? 'none' : sprint} className="grid gap-1.5">
                            <h2 className="text-xs font-medium uppercase tracking-wide text-ink-faint">
                                {sprint === '' ? t('blames.noSprint') : sprint.replace(/_/g, ' ')}
                                <span className="ml-2 normal-case text-ink-faint">{rows.length}</span>
                            </h2>
                            <ul className="grid divide-y divide-line-subtle">
                                {rows.map((d) => (
                                    <li key={d.path} className="grid gap-0.5 py-2" data-testid="blames-report">
                                        <div className="flex min-w-0 items-center gap-2 text-xs">
                                            <span
                                                className={
                                                    closed(d.state)
                                                        ? 'shrink-0 rounded-chip bg-bg-raised px-1.5 text-ink-faint'
                                                        : 'shrink-0 rounded-chip border border-accent px-1.5 text-accent'
                                                }
                                                data-testid="blames-state"
                                            >
                                                {d.state === '' ? '—' : d.state}
                                            </span>
                                            {d.org_id === '' ? (
                                                <span className="truncate text-ink">{d.title}</span>
                                            ) : (
                                                <Link
                                                    className="truncate text-accent hover:underline"
                                                    to={inputs.linkTo({
                                                        environment,
                                                        screen: 'documents',
                                                        document: d.org_id,
                                                    })}
                                                >
                                                    {d.title}
                                                </Link>
                                            )}
                                        </div>
                                        <div className="flex flex-wrap gap-x-3 text-xs text-ink-faint">
                                            <span className="truncate font-mono">{d.path}</span>
                                            {d.owner === '' ? null : (
                                                <span data-testid="blames-owner">owner {d.owner}</span>
                                            )}
                                        </div>
                                        {d.excerpt === '' ? null : (
                                            <p className="line-clamp-1 text-xs text-ink-muted">{d.excerpt}</p>
                                        )}
                                    </li>
                                ))}
                            </ul>
                        </section>
                    ))}
                </div>
            )}
        </div>
    );
}
