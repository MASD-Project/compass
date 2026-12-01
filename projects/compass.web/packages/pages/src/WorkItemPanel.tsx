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
import { Link } from 'react-router';
import {
    CompassRequestError,
    retryable,
    type ScenarioStatus,
    type WorkItem,
    type WorkItemResponse,
} from './client.js';
import { useCompass } from './context.js';
import { useTranslation } from './i18n/Provider.js';
import { progress, shortTitle } from './sprint.js';
import { ProgressBar, StateTag } from './SprintScreen.js';

function Heading({ children }: { readonly children: ReactNode }): ReactNode {
    return <h2 className="flex flex-wrap items-baseline gap-2 font-semibold">{children}</h2>;
}

const CELL = 'py-1.5 pr-3 align-top';
const HEAD = 'py-1 pr-3 font-semibold';

/** Test scenarios with their state and last run, each opening its own page. */
export function Scenarios({
    environment,
    scenarios,
    tasks,
}: {
    readonly environment: string;
    readonly scenarios: readonly ScenarioStatus[];
    readonly tasks: readonly WorkItem[];
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const doc = (id: string) => inputs.linkTo({ environment, screen: 'documents', document: id });
    return (
        <div className="overflow-x-auto">
            <table className="w-full text-left text-sm" data-testid="work-item-scenarios">
                <thead className="text-micro uppercase tracking-label text-ink-faint">
                    <tr>
                        <th className={HEAD}>{t('workItem.scenario')}</th>
                        <th className={HEAD}>{t('workItem.state')}</th>
                        <th className={`${HEAD} hidden md:table-cell`}>{t('workItem.verifies')}</th>
                        <th className={HEAD}>{t('workItem.lastRun')}</th>
                        <th className={`${HEAD} text-right`}>{t('workItem.notes')}</th>
                    </tr>
                </thead>
                <tbody className="divide-y divide-line-subtle">
                    {scenarios.map((s) => {
                        const task = tasks.find((x) => x.org_id === s.task_id);
                        const run = s.latest_run;
                        return (
                            <tr key={s.org_id}>
                                <td className={CELL}>
                                    <Link
                                        className="text-accent hover:underline"
                                        to={inputs.linkTo({
                                            environment,
                                            screen: 'testing',
                                            scenario: s.org_id,
                                        })}
                                    >
                                        {shortTitle(s.title)}
                                    </Link>
                                </td>
                                <td className={CELL}>
                                    <StateTag state={s.state} />
                                </td>
                                <td className={`${CELL} hidden md:table-cell`}>
                                    {s.task_id === '' ? null : (
                                        <Link
                                            className="text-accent hover:underline"
                                            to={doc(s.task_id)}
                                        >
                                            {task === undefined
                                                ? s.task_id
                                                : shortTitle(task.title)}
                                        </Link>
                                    )}
                                </td>
                                <td className={CELL}>
                                    {run === null ? (
                                        <span className="text-ink-faint">
                                            {t('workItem.neverRun')}
                                        </span>
                                    ) : (
                                        <>
                                            {t('workItem.run', {
                                                id: run.id,
                                                outcome: run.outcome,
                                            })}{' '}
                                            <span className="text-ink-faint">
                                                {t('workItem.runBy', {
                                                    tester: run.tester,
                                                    when: run.finished_at,
                                                })}
                                                {run.current_definition
                                                    ? ''
                                                    : `, ${t('workItem.changedSince')}`}
                                            </span>
                                        </>
                                    )}
                                </td>
                                <td className={`${CELL} text-right`}>{s.open_notes}</td>
                            </tr>
                        );
                    })}
                </tbody>
            </table>
        </div>
    );
}

function StoryTasks({
    environment,
    tasks,
    scenarios,
}: {
    readonly environment: string;
    readonly tasks: readonly WorkItem[];
    readonly scenarios: readonly ScenarioStatus[];
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const done = progress(tasks);
    return (
        <section className="grid gap-2" aria-labelledby="work-item-tasks">
            <Heading>
                <span id="work-item-tasks">{t('workItem.tasks')}</span>
                <span className="text-sm font-normal text-ink-faint">
                    {t('workItem.done', { ...done })}
                </span>
            </Heading>
            <ProgressBar value={done} label={t('sprint.progress', { ...done })} />
            <div className="overflow-x-auto">
                <table className="w-full text-left text-sm" data-testid="work-item-tasks">
                    <thead className="text-micro uppercase tracking-label text-ink-faint">
                        <tr>
                            <th className={HEAD}>{t('workItem.task')}</th>
                            <th className={HEAD}>{t('workItem.state')}</th>
                            <th className={HEAD}>{t('workItem.start')}</th>
                            <th className={HEAD}>{t('workItem.end')}</th>
                            <th className={`${HEAD} hidden md:table-cell`}>
                                {t('workItem.scenarios')}
                            </th>
                        </tr>
                    </thead>
                    <tbody className="divide-y divide-line-subtle">
                        {tasks.map((task) => (
                            <tr key={task.org_id}>
                                <td className={CELL}>
                                    <Link
                                        className="text-accent hover:underline"
                                        to={inputs.linkTo({
                                            environment,
                                            screen: 'documents',
                                            document: task.org_id,
                                        })}
                                    >
                                        {shortTitle(task.title)}
                                    </Link>
                                </td>
                                <td className={CELL}>
                                    <StateTag state={task.state} />
                                </td>
                                <td className={`${CELL} font-mono text-xs`}>{task.start_date}</td>
                                <td className={`${CELL} font-mono text-xs`}>{task.end_date}</td>
                                <td className={`${CELL} hidden md:table-cell`}>
                                    <span className="flex flex-wrap gap-1">
                                        {scenarios
                                            .filter((s) => s.task_id === task.org_id)
                                            .map((s) => (
                                                <StateTag key={s.org_id} state={s.state} />
                                            ))}
                                    </span>
                                </td>
                            </tr>
                        ))}
                    </tbody>
                </table>
            </div>
        </section>
    );
}

function Fact({
    name,
    children,
}: {
    readonly name: string;
    readonly children: ReactNode;
}): ReactNode {
    return (
        <>
            <dt className="text-ink-faint">{name}</dt>
            <dd className="min-w-0 break-words">{children}</dd>
        </>
    );
}

function TaskFacts({
    environment,
    task,
    story,
}: {
    readonly environment: string;
    readonly task: WorkItem;
    readonly story: WorkItem;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const text = (value: string, mono = false) =>
        value === '' ? (
            <span className="text-ink-faint">{t('workItem.none')}</span>
        ) : (
            <span className={mono ? 'font-mono text-xs' : ''}>{value}</span>
        );
    return (
        <dl
            className="grid grid-cols-[max-content_minmax(0,1fr)] gap-x-4 gap-y-1 text-sm"
            data-testid="work-item-facts"
        >
            <Fact name={t('workItem.story')}>
                <Link
                    className="text-accent hover:underline"
                    to={inputs.linkTo({ environment, screen: 'documents', document: story.org_id })}
                >
                    {shortTitle(story.title)}
                </Link>
            </Fact>
            <Fact name={t('workItem.branch')}>{text(task.branch, true)}</Fact>
            <Fact name={t('workItem.pr')}>{text(task.pr, true)}</Fact>
            <Fact name={t('workItem.blockedOn')}>{text(task.blocked_on)}</Fact>
            <Fact name={t('workItem.start')}>{text(task.start_date, true)}</Fact>
            <Fact name={t('workItem.end')}>{text(task.end_date, true)}</Fact>
        </dl>
    );
}

function Panel({
    environment,
    id,
    item,
}: {
    readonly environment: string;
    readonly id: string;
    readonly item: WorkItemResponse;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const sprint = item.sprint;
    const testing = useQuery({
        queryKey: ['compass', inputs.httpBase, 'testing', environment, sprint?.org_id ?? ''],
        queryFn: () => client.testing(environment, sprint?.org_id),
        enabled: sprint !== null,
        retry: retryable,
    });
    const story = item.story.story;
    const task = item.story.tasks.find((x) => x.org_id === id);
    const self = task ?? story;
    const storyScenarios =
        testing.data?.stories.find((s) => s.org_id === story.org_id)?.scenarios ?? [];
    const scenarios =
        task === undefined ? storyScenarios : storyScenarios.filter((s) => s.task_id === id);
    return (
        <section
            aria-label={t('workItem.trail')}
            className="mb-6 grid gap-4 rounded-card border border-line bg-surface-raised p-4"
            data-testid="work-item"
        >
            <nav
                aria-label={t('workItem.trail')}
                className="flex flex-wrap items-center gap-2 text-xs"
            >
                {sprint === null ? (
                    <span className="text-ink-faint">{t('workItem.noSprint')}</span>
                ) : (
                    <Link
                        className="text-accent hover:underline"
                        to={inputs.linkTo({ environment, screen: 'sprint', sprint: sprint.org_id })}
                    >
                        {sprint.title}
                    </Link>
                )}
                {task === undefined ? null : (
                    <>
                        <span className="text-ink-faint">›</span>
                        <Link
                            className="text-accent hover:underline"
                            to={inputs.linkTo({
                                environment,
                                screen: 'documents',
                                document: story.org_id,
                            })}
                        >
                            {shortTitle(story.title)}
                        </Link>
                    </>
                )}
                <span className="text-ink-faint">›</span>
                <StateTag state={self.state} />
            </nav>
            {task === undefined ? (
                <StoryTasks
                    environment={environment}
                    tasks={item.story.tasks}
                    scenarios={scenarios}
                />
            ) : (
                <TaskFacts environment={environment} task={task} story={story} />
            )}
            <section className="grid gap-2" aria-labelledby="work-item-scenarios">
                <Heading>
                    <span id="work-item-scenarios">{t('workItem.scenarios')}</span>
                </Heading>
                {testing.isError ? (
                    <p role="alert" className="text-xs">
                        {t('workItem.testingFailed', { reason: testing.error.message })}
                    </p>
                ) : !testing.isSuccess ? null : scenarios.length === 0 ? (
                    <p className="text-xs text-ink-faint">
                        {task === undefined
                            ? t('workItem.noStoryScenarios')
                            : t('workItem.noTaskScenarios')}
                    </p>
                ) : (
                    <Scenarios
                        environment={environment}
                        scenarios={scenarios}
                        tasks={item.story.tasks}
                    />
                )}
            </section>
        </section>
    );
}

/**
 * A story's or a task's place in the sprint, for the document view to show
 * above the page's body: its sprint, its story, its state, its tasks or its
 * branch and pull request, and the test scenarios that verify it. Nothing
 * when compass.http holds no such story or task in the view.
 */
export function WorkItemPanel({
    environment,
    id,
}: {
    readonly environment: string;
    readonly id: string;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const item = useQuery({
        queryKey: ['compass', inputs.httpBase, 'work_item', environment, id],
        queryFn: () => client.workItem(environment, id),
        retry: retryable,
    });
    if (item.isPending) return null;
    if (item.isError) {
        if (item.error instanceof CompassRequestError && item.error.status === 404) return null;
        return (
            <p role="alert" className="mb-6 text-xs">
                {t('workItem.failed', { reason: item.error.message })}
            </p>
        );
    }
    return <Panel environment={environment} id={id} item={item.data} />;
}
