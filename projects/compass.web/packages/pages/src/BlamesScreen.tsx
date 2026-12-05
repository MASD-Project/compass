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
import type { DocumentSummary } from './client.js';
import { retryable } from './client.js';
import { useCompass } from './context.js';
import { useTranslation } from './i18n/Provider.js';

/** The reports a project keeps open, by the type its pages carry. */
export const BLAME_TYPE = 'blame_report';
const OWNER_FIELD = 'Owner';
const FOUND_BY_FIELD = 'Found by';
const ANSWERED_HEADING = 'Response';
const LIMIT = 100;
/** A page is closed when its State is one a lifecycle ends in. */
const CLOSED = new Set(['DONE', 'ABANDONED']);
const closed = (state: string): boolean => CLOSED.has(state.toUpperCase());
const VIEWS = ['sprint', 'outstanding', 'analysis'] as const;
type View = (typeof VIEWS)[number];

function ageOf(d: DocumentSummary): number | null {
    const at = Date.parse(d.created);
    if (Number.isNaN(at)) return null;
    return Math.max(0, Math.floor((Date.now() - at) / 86_400_000));
}

function Tiles({ reports }: { readonly reports: readonly DocumentSummary[] }): ReactNode {
    const { t } = useTranslation();
    const open = reports.filter((d) => !closed(d.state)).length;
    const tiles = [
        { key: 'total', value: reports.length },
        { key: 'open', value: open },
        { key: 'addressed', value: reports.length - open },
        { key: 'unowned', value: reports.filter((d) => d.owner === '').length },
    ];
    return (
        <dl className="grid grid-cols-2 gap-2 sm:grid-cols-4" data-testid="blames-tiles">
            {tiles.map((tile) => (
                <div key={tile.key} className="rounded-chip border border-line px-3 py-2">
                    <dd
                        className="text-2xl tabular-nums text-ink"
                        data-testid={`blames-tile-${tile.key}`}
                    >
                        {tile.value}
                    </dd>
                    <dt className="text-xs text-ink-faint">{t(`blames.tiles.${tile.key}`)}</dt>
                </div>
            ))}
        </dl>
    );
}

function Bars({
    entries,
}: {
    readonly entries: readonly (readonly [string, number])[];
}): ReactNode {
    const top = Math.max(...entries.map(([, n]) => n), 1);
    return (
        <ul className="grid gap-1.5">
            {entries.map(([label, n]) => (
                <li
                    key={label}
                    className="grid grid-cols-[7rem_minmax(0,1fr)_2rem] items-center gap-2 text-xs"
                >
                    <span className="truncate text-ink-muted">{label}</span>
                    <span className="h-2 overflow-hidden rounded-chip bg-bg-raised">
                        <span
                            className="block h-full rounded-chip bg-accent"
                            style={{ width: `${(n / top) * 100}%` }}
                        />
                    </span>
                    <span className="text-right tabular-nums text-ink">{n}</span>
                </li>
            ))}
        </ul>
    );
}

/**
 * The reports a project keeps open: their state, owner and sprint, the open
 * ones first, each opening in the document view by its :ID:. The address
 * names the view, the type and the state filter.
 */
export function BlamesScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const [params] = useSearchParams();
    const type = params.get('type') ?? BLAME_TYPE;
    const state = params.get('state') ?? 'open';
    const wanted = params.get('view') ?? 'sprint';
    const view: View = (VIEWS as readonly string[]).includes(wanted) ? (wanted as View) : 'sprint';
    const reports = useQuery({
        queryKey: [
            'compass',
            inputs.httpBase,
            'documents',
            environment,
            { type, state, limit: LIMIT },
        ],
        queryFn: ({ signal }) =>
            client.documents(
                {
                    environment,
                    type,
                    owner_field: OWNER_FIELD,
                    found_by_field: FOUND_BY_FIELD,
                    answered_heading: ANSWERED_HEADING,
                    limit: LIMIT,
                    offset: 0,
                },
                signal,
            ),
        placeholderData: keepPreviousData,
        retry: retryable,
    });
    const all = reports.data?.documents ?? [];
    const open = all.filter((d) => !closed(d.state));
    const visible =
        state === 'all' ? all : state === 'addressed' ? all.filter((d) => closed(d.state)) : open;
    const href = (next: { readonly state?: string; readonly view?: string }) => {
        const out = new URLSearchParams();
        out.set('type', type);
        out.set('state', next.state ?? state);
        out.set('view', next.view ?? view);
        return { search: `?${out.toString()}` };
    };

    if (reports.isPending) {
        return <p className="text-xs text-ink-faint">{t('blames.loading')}</p>;
    }
    if (reports.isError) {
        return <p role="alert">{t('blames.failed', { reason: reports.error.message })}</p>;
    }

    const sprints = new Map<string, DocumentSummary[]>();
    for (const d of visible) {
        const list = sprints.get(d.sprint) ?? [];
        list.push(d);
        sprints.set(d.sprint, list);
    }
    const ordered = [...sprints.entries()].sort((a, b) =>
        b[0].localeCompare(a[0], 'en', { numeric: true }),
    );
    const owners = new Map<string, DocumentSummary[]>();
    for (const d of [...open].sort((a, b) => (ageOf(b) ?? 0) - (ageOf(a) ?? 0))) {
        const owner = d.owner === '' ? t('blames.noOwner') : d.owner;
        const list = owners.get(owner) ?? [];
        list.push(d);
        owners.set(owner, list);
    }
    const ownerLoad = [
        ...all.reduce((m, d) => {
            const key = d.owner === '' ? t('blames.noOwner') : d.owner;
            m.set(key, (m.get(key) ?? 0) + 1);
            return m;
        }, new Map<string, number>()),
    ].sort((a, b) => b[1] - a[1]);
    const filed = [
        ...all.reduce((m, d) => {
            const day = d.created === '' ? '?' : d.created;
            m.set(day, (m.get(day) ?? 0) + 1);
            return m;
        }, new Map<string, number>()),
    ].sort((a, b) => a[0].localeCompare(b[0]));

    return (
        <div className="grid max-w-240 gap-5">
            <Tiles reports={all} />
            <nav
                className="flex flex-wrap gap-1 border-b border-line text-sm"
                aria-label={t('blames.views.label')}
            >
                {VIEWS.map((key) => (
                    <Link
                        key={key}
                        to={href({ view: key })}
                        aria-current={view === key ? 'page' : undefined}
                        data-testid={`blames-view-${key}`}
                        className={
                            view === key
                                ? 'border-b-2 border-accent px-2 py-1 text-accent'
                                : 'border-b-2 border-transparent px-2 py-1 text-ink-muted hover:text-ink'
                        }
                    >
                        {t(`blames.views.${key}`)}
                    </Link>
                ))}
            </nav>

            {view === 'sprint' ? (
                <div className="grid gap-3">
                    <div
                        className="flex flex-wrap items-center gap-2"
                        role="group"
                        aria-label={t('blames.filter')}
                    >
                        {(['open', 'addressed', 'all'] as const).map((key) => (
                            <Link
                                key={key}
                                to={href({ state: key })}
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
                    {visible.length === 0 ? (
                        <p className="text-xs text-ink-faint" data-testid="blames-empty">
                            {t('blames.empty')}
                        </p>
                    ) : (
                        <div className="grid gap-5" data-testid="blames">
                            {ordered.map(([sprint, rows]) => (
                                <section
                                    key={sprint === '' ? 'none' : sprint}
                                    className="grid gap-1.5"
                                >
                                    <h2 className="flex items-baseline gap-2 text-xs font-medium uppercase tracking-wide text-ink-faint">
                                        {sprint === ''
                                            ? t('blames.noSprint')
                                            : sprint.replace(/_/g, ' ')}
                                        <span className="normal-case text-ink-faint">
                                            {rows.length}
                                        </span>
                                    </h2>
                                    <ul className="grid divide-y divide-line-subtle">
                                        {rows.map((d) => (
                                            <ReportRow
                                                key={d.path}
                                                environment={environment}
                                                report={d}
                                            />
                                        ))}
                                    </ul>
                                </section>
                            ))}
                        </div>
                    )}
                </div>
            ) : view === 'outstanding' ? (
                open.length === 0 ? (
                    <p className="text-xs text-ink-faint" data-testid="blames-empty">
                        {t('blames.outstanding.empty')}
                    </p>
                ) : (
                    <div className="grid gap-5" data-testid="blames">
                        {[...owners.entries()].map(([owner, rows]) => (
                            <section key={owner} className="grid gap-1.5">
                                <h2 className="flex items-baseline gap-2 text-xs font-medium uppercase tracking-wide text-ink-faint">
                                    {owner}
                                    <span className="normal-case text-ink-faint">
                                        {rows.length}
                                    </span>
                                </h2>
                                <ul className="grid divide-y divide-line-subtle">
                                    {rows.map((d) => (
                                        <ReportRow
                                            key={d.path}
                                            environment={environment}
                                            report={d}
                                        />
                                    ))}
                                </ul>
                            </section>
                        ))}
                    </div>
                )
            ) : (
                <div className="grid gap-5 sm:grid-cols-2" data-testid="blames-analysis">
                    <section className="grid gap-2">
                        <h2 className="text-xs font-medium uppercase tracking-wide text-ink-faint">
                            {t('blames.analysis.owners')}
                        </h2>
                        <Bars entries={ownerLoad} />
                    </section>
                    <section className="grid gap-2">
                        <h2 className="text-xs font-medium uppercase tracking-wide text-ink-faint">
                            {t('blames.analysis.states')}
                        </h2>
                        <Bars
                            entries={[
                                [t('blames.filter.open'), open.length],
                                [t('blames.filter.addressed'), all.length - open.length],
                            ]}
                        />
                    </section>
                    <section className="col-span-full grid gap-2">
                        <h2 className="text-xs font-medium uppercase tracking-wide text-ink-faint">
                            {t('blames.analysis.filed')}
                        </h2>
                        <Bars entries={filed} />
                    </section>
                </div>
            )}
        </div>
    );
}

function ReportRow({
    environment,
    report: d,
}: {
    readonly environment: string;
    readonly report: DocumentSummary;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const age = ageOf(d);
    return (
        <li className="grid gap-0.5 py-2" data-testid="blames-report">
            <div className="flex min-w-0 flex-wrap items-center gap-2 text-xs">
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
                        to={inputs.linkTo({ environment, screen: 'documents', document: d.org_id })}
                    >
                        {d.title}
                    </Link>
                )}
                {d.owner === '' ? null : (
                    <span className="text-ink-faint" data-testid="blames-owner">
                        {t('blames.owner', { owner: d.owner })}
                    </span>
                )}
                {d.found_by === '' ? null : (
                    <span className="text-ink-faint" data-testid="blames-found-by">
                        {t('blames.foundBy', { name: d.found_by })}
                    </span>
                )}
                {age === null ? null : (
                    <span className="text-ink-faint">{t('blames.age', { days: age })}</span>
                )}
                <span
                    className={d.answered ? 'text-accent' : 'text-ink-faint'}
                    data-testid="blames-answered"
                >
                    {d.answered ? t('blames.answered') : t('blames.awaiting')}
                </span>
            </div>
            <div className="truncate font-mono text-xs text-ink-faint">{d.path}</div>
            {d.excerpt === '' ? null : (
                <p className="line-clamp-1 text-xs text-ink-muted">{d.excerpt}</p>
            )}
        </li>
    );
}
