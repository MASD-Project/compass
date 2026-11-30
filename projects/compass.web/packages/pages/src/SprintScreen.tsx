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

import { useQuery } from '@tanstack/react-query';
import type { ReactNode } from 'react';
import { Link, useSearchParams } from 'react-router';
import {
    CompassRequestError,
    retryable,
    type BacklogResponse,
    type SprintStateResponse,
    type SprintSummary,
    type StoryTesting,
} from './client.js';
import { useCompass } from './context.js';
import { SprintCharts } from './SprintCharts.js';
import { useTranslation } from './i18n/Provider.js';
import { boardColumns, percent, progress, shortTitle, sprintDay, type Progress } from './sprint.js';

const STATE_TONES: Readonly<Record<string, string>> = {
    DISCOVERED: 'border-roadmap-line text-roadmap',
    BACKLOG: 'border-line text-ink-muted',
    STARTED: 'border-accent-line text-accent',
    BLOCKED: 'border-warn text-warn',
    DONE: 'border-up text-up',
    ABANDONED: 'border-line text-ink-faint line-through',
    untested: 'border-line text-ink-muted',
    failed: 'border-down text-down',
    passed: 'border-up text-up',
    changed: 'border-warn text-warn',
};

export function StateTag({ state }: { readonly state: string }): ReactNode {
    return (
        <span
            className={`inline-block shrink-0 rounded-full border px-2 text-micro font-semibold uppercase tracking-label ${STATE_TONES[state] ?? 'border-line text-ink-muted'}`}
        >
            {state === '' ? '?' : state}
        </span>
    );
}

export function ProgressBar({
    value,
    label,
}: {
    readonly value: Progress;
    readonly label: string;
}): ReactNode {
    return (
        <div
            className="h-1 overflow-hidden rounded-full bg-surface-overlay"
            role="img"
            aria-label={label}
        >
            <div className="h-full bg-up" style={{ width: `${percent(value)}%` }} />
        </div>
    );
}

const VIEWS = ['board', 'charts', 'backlog'] as const;
type SprintView = (typeof VIEWS)[number];

/** The sprint screen the address names: ?sprint= (else the present one), ?view= (board, charts or backlog) and ?q=. */
export function readSprintPlace(params: URLSearchParams): {
    readonly sprint?: string;
    readonly view: SprintView;
    readonly q: string;
} {
    const sprint = params.get('sprint') ?? '';
    const view = VIEWS.find((v) => v === params.get('view')) ?? 'board';
    return {
        ...(sprint === '' ? {} : { sprint }),
        view,
        q: params.get('q') ?? '',
    };
}

function Headline({
    environment,
    sprint,
    chosen,
    onChoose,
}: {
    readonly environment: string;
    readonly sprint: SprintSummary | undefined;
    readonly chosen: string | undefined;
    readonly onChoose: (sprint: string) => void;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const sprints = useQuery({
        queryKey: ['compass', inputs.httpBase, 'sprints', environment],
        queryFn: ({ signal }) =>
            client.documents({ environment, type: 'sprint', limit: 100, offset: 0 }, signal),
        retry: retryable,
    });
    const day = sprint === undefined ? undefined : sprintDay(sprint, new Date());
    const facts = [
        ...(day === undefined ? [] : [t('sprint.day', { day })]),
        ...(sprint === undefined || sprint.start_date === ''
            ? []
            : [t('sprint.started', { date: sprint.start_date })]),
        ...(sprint === undefined
            ? []
            : [
                  sprint.end_date === ''
                      ? t('sprint.noEnd')
                      : t('sprint.ends', { date: sprint.end_date }),
              ]),
    ];
    const selected = sprint?.org_id ?? chosen ?? '';
    const listed = sprints.data?.documents.filter((d) => d.org_id !== '') ?? [];
    return (
        <div className="flex flex-wrap items-center gap-x-3 gap-y-2">
            <select
                aria-label={t('sprint.picker')}
                className="max-w-56 rounded-chip border border-line bg-bg-primary px-1.5 py-0.5 text-xs text-ink"
                value={selected}
                onChange={(event) => onChoose(event.target.value)}
            >
                {listed.some((d) => d.org_id === selected) ? null : (
                    <option value={selected}>
                        {sprint?.title ?? (selected === '' ? t('sprint.picker') : selected)}
                    </option>
                )}
                {listed.map((d) => (
                    <option key={d.org_id} value={d.org_id}>
                        {d.title === '' ? d.path : d.title}
                    </option>
                ))}
            </select>
            {sprint === undefined ? null : (
                <>
                    <h2 className="text-lg font-semibold" data-testid="sprint-title">
                        {sprint.title}
                    </h2>
                    <StateTag state={sprint.state} />
                    <span className="text-xs text-ink-muted">{facts.join(', ')}</span>
                    <Link
                        className="text-xs text-ink-faint hover:text-ink"
                        to={inputs.linkTo({
                            environment,
                            screen: 'documents',
                            document: sprint.org_id,
                        })}
                    >
                        {t('sprint.openPage')}
                    </Link>
                </>
            )}
        </div>
    );
}

function Tile({
    label,
    value,
    sub,
}: {
    readonly label: string;
    readonly value: string;
    readonly sub?: string;
}): ReactNode {
    return (
        <div className="grid gap-1 rounded-tile border border-line bg-surface-raised px-4 py-3">
            <span className="text-micro font-semibold uppercase tracking-label text-ink-faint">
                {label}
            </span>
            <span className="text-2xl font-semibold">{value}</span>
            {sub === undefined ? null : <span className="text-micro text-ink-faint">{sub}</span>}
        </div>
    );
}

function StoryCard({
    environment,
    story,
    testing,
}: {
    readonly environment: string;
    readonly story: SprintStateResponse['stories'][number];
    readonly testing: StoryTesting | undefined;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs } = useCompass();
    const tasks = progress(story.tasks);
    const scenarios = testing?.scenarios ?? [];
    const toTest = scenarios.filter((s) => s.state !== 'passed').length;
    return (
        <Link
            className="grid gap-2 rounded-card border border-line bg-surface-raised p-3 hover:border-line-strong hover:bg-surface-hover"
            data-testid="story-card"
            to={inputs.linkTo({ environment, screen: 'documents', document: story.story.org_id })}
        >
            <span className="font-semibold leading-snug">{shortTitle(story.story.title)}</span>
            <ProgressBar value={tasks} label={t('sprint.progress', { ...tasks })} />
            <span className="flex flex-wrap items-center gap-1.5 text-xs text-ink-faint">
                <span>{plural('sprint.tasks', tasks.count, { done: tasks.done })}</span>
                {scenarios.length === 0 ? null : (
                    <span className="rounded-chip border border-line px-1.5">
                        {plural('sprint.scenarios', scenarios.length)},{' '}
                        {toTest === 0 ? t('sprint.tested') : t('sprint.toTest', { count: toTest })}
                    </span>
                )}
                {testing === undefined || testing.open_notes === 0 ? null : (
                    <span className="rounded-chip border border-line px-1.5">
                        {plural('sprint.openNotes', testing.open_notes)}
                    </span>
                )}
            </span>
        </Link>
    );
}

function Board({
    environment,
    state,
    needle,
    onFilter,
}: {
    readonly environment: string;
    readonly state: SprintStateResponse;
    readonly needle: string;
    readonly onFilter: (q: string) => void;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const testing = useQuery({
        queryKey: ['compass', inputs.httpBase, 'testing', environment, state.sprint.org_id],
        queryFn: () => client.testing(environment, state.sprint.org_id),
        retry: retryable,
    });
    const byStory = new Map((testing.data?.stories ?? []).map((s) => [s.org_id, s]));
    const tasks = progress(state.stories.flatMap((s) => s.tasks));
    const count = (st: string) => state.stories.filter((s) => s.story.state === st).length;
    const columns = boardColumns(state.stories, needle);
    const shown = columns.reduce((n, c) => n + c.stories.length, 0);
    return (
        <div className="grid gap-4">
            <div className="grid grid-cols-2 gap-3 md:grid-cols-4">
                <Tile label={t('sprint.stories')} value={String(state.stories.length)} />
                <Tile label={t('sprint.inFlight')} value={String(count('STARTED'))} />
                <Tile label={t('sprint.blocked')} value={String(count('BLOCKED'))} />
                <Tile
                    label={t('sprint.tasksDone')}
                    value={`${tasks.done}/${tasks.count}`}
                    sub={`${percent(tasks)}%`}
                />
            </div>
            <div className="flex flex-wrap items-center gap-3 text-xs">
                <input
                    type="search"
                    className="w-full max-w-112 rounded-chip border border-line bg-bg-primary px-2 py-1.5 text-sm text-ink"
                    placeholder={t('sprint.filter')}
                    aria-label={t('sprint.filterLabel')}
                    value={needle}
                    onChange={(event) => onFilter(event.target.value)}
                />
                {needle === '' ? null : (
                    <>
                        <button type="button" className="text-accent" onClick={() => onFilter('')}>
                            {t('sprint.clear')}
                        </button>
                        <span className="text-ink-faint" data-testid="board-shown">
                            {t('sprint.shown', { shown, total: state.stories.length })}
                        </span>
                    </>
                )}
            </div>
            {testing.isError ? (
                <p role="alert" className="text-xs">
                    {t('workItem.testingFailed', { reason: testing.error.message })}
                </p>
            ) : null}
            <div className="grid grid-cols-[repeat(auto-fit,minmax(13rem,1fr))] items-start gap-3">
                {columns.map((column) => (
                    <section
                        key={column.state}
                        aria-label={column.state}
                        className="grid gap-2"
                        data-testid="board-column"
                    >
                        <header className="flex items-center gap-2">
                            <StateTag state={column.state} />
                            <span className="text-xs text-ink-faint">{column.stories.length}</span>
                        </header>
                        {column.stories.length === 0 ? (
                            <div className="rounded-card border border-dashed border-line p-3 text-center text-xs text-ink-faint">
                                {t('sprint.empty')}
                            </div>
                        ) : (
                            column.stories.map((s) => (
                                <StoryCard
                                    key={s.story.org_id}
                                    environment={environment}
                                    story={s}
                                    testing={byStory.get(s.story.org_id)}
                                />
                            ))
                        )}
                    </section>
                ))}
            </div>
        </div>
    );
}

function BacklogBuckets({
    environment,
    backlog,
}: {
    readonly environment: string;
    readonly backlog: BacklogResponse;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs } = useCompass();
    return (
        <div className="grid gap-4">
            {backlog.buckets.map((bucket) => (
                <section
                    key={bucket.name}
                    aria-labelledby={`bucket-${bucket.name}`}
                    className="grid gap-2 rounded-card border border-line bg-surface-raised p-4"
                    data-testid="backlog-bucket"
                >
                    <h3
                        id={`bucket-${bucket.name}`}
                        className="flex items-center gap-2 font-semibold"
                    >
                        {t(`backlog.bucket.${bucket.name}`)}
                        <span className="rounded-chip border border-line px-1.5 text-xs font-normal text-ink-faint">
                            {bucket.items.length}
                        </span>
                    </h3>
                    {bucket.items.length === 0 ? (
                        <p className="text-xs text-ink-faint">{t('backlog.emptyBucket')}</p>
                    ) : (
                        <div className="overflow-x-auto">
                            <table className="w-full text-left text-sm">
                                <thead className="text-micro uppercase tracking-label text-ink-faint">
                                    <tr>
                                        <th className="py-1 pr-3 font-semibold">
                                            {t('backlog.item')}
                                        </th>
                                        <th className="py-1 pr-3 font-semibold">
                                            {t('backlog.kind')}
                                        </th>
                                        <th className="hidden py-1 pr-3 font-semibold md:table-cell">
                                            {t('backlog.description')}
                                        </th>
                                        <th className="py-1 font-semibold">
                                            {t('backlog.updated')}
                                        </th>
                                    </tr>
                                </thead>
                                <tbody className="divide-y divide-line-subtle">
                                    {bucket.items.map((item) => (
                                        <tr key={item.org_id}>
                                            <td className="py-1.5 pr-3">
                                                <Link
                                                    className="text-accent hover:underline"
                                                    to={inputs.linkTo({
                                                        environment,
                                                        screen: 'documents',
                                                        document: item.org_id,
                                                    })}
                                                >
                                                    {shortTitle(item.title)}
                                                </Link>
                                            </td>
                                            <td className="py-1.5 pr-3 text-ink-muted">
                                                {item.type === 'story'
                                                    ? plural('backlog.story', item.tasks)
                                                    : t('backlog.capture')}
                                            </td>
                                            <td className="hidden py-1.5 pr-3 text-ink-muted md:table-cell">
                                                {item.description}
                                            </td>
                                            <td className="py-1.5 font-mono text-xs">
                                                {item.updated}
                                            </td>
                                        </tr>
                                    ))}
                                </tbody>
                            </table>
                        </div>
                    )}
                </section>
            ))}
        </div>
    );
}

function Backlog({ environment }: { readonly environment: string }): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const backlog = useQuery({
        queryKey: ['compass', inputs.httpBase, 'backlog', environment],
        queryFn: () => client.backlog(environment),
        retry: retryable,
    });
    if (backlog.isPending) return <p className="text-xs text-ink-faint">{t('backlog.loading')}</p>;
    if (backlog.isError) {
        return <p role="alert">{t('backlog.failed', { reason: backlog.error.message })}</p>;
    }
    return <BacklogBuckets environment={environment} backlog={backlog.data} />;
}

/**
 * The sprint screen: a sprint of the environment, the present one unless
 * the address names another, as a board of its stories by state and as its
 * four charts, and the product backlog. It only reads.
 */
export function SprintScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const [params, setParams] = useSearchParams();
    const place = readSprintPlace(params);
    const state = useQuery({
        queryKey: ['compass', inputs.httpBase, 'sprint', environment, place.sprint ?? ''],
        queryFn: () => client.sprint(environment, place.sprint),
        retry: retryable,
    });
    const change = (key: string, value: string, replace = false) => {
        const next = new URLSearchParams(params);
        if (value === '') next.delete(key);
        else next.set(key, value);
        setParams(next, { replace });
    };
    const tabTo = (view: SprintView) => {
        const next = new URLSearchParams(params);
        if (view === 'board') next.delete('view');
        else next.set('view', view);
        return `?${next}`;
    };
    const noneStarted =
        place.sprint === undefined &&
        state.error instanceof CompassRequestError &&
        state.error.code === 'unknown_sprint';

    return (
        <div className="grid gap-4">
            <Headline
                environment={environment}
                sprint={state.data?.sprint}
                chosen={place.sprint}
                onChoose={(sprint) => change('sprint', sprint)}
            />
            <nav aria-label={t('sprint.views')} className="flex gap-1 border-b border-line">
                {VIEWS.map((view) => (
                    <Link
                        key={view}
                        to={tabTo(view)}
                        aria-current={place.view === view ? 'page' : undefined}
                        className="-mb-px border-b-2 border-transparent px-3 py-1.5 text-sm text-ink-muted hover:text-ink aria-[current=page]:border-accent aria-[current=page]:text-ink"
                    >
                        {t(`sprint.${view}`)}
                    </Link>
                ))}
            </nav>
            {place.view === 'backlog' ? (
                <Backlog environment={environment} />
            ) : state.isPending ? (
                <p className="text-xs text-ink-faint">{t('sprint.loading')}</p>
            ) : state.isError ? (
                <p role="alert">
                    {noneStarted
                        ? t('sprint.noneStarted', { environment })
                        : t('sprint.failed', { reason: state.error.message })}
                </p>
            ) : place.view === 'charts' ? (
                <SprintCharts environment={environment} sprint={state.data.sprint.org_id} />
            ) : (
                <Board
                    environment={environment}
                    state={state.data}
                    needle={place.q}
                    onFilter={(q) => change('q', q, true)}
                />
            )}
        </div>
    );
}
