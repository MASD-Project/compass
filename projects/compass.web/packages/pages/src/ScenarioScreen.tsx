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

import { useMutation, useQuery, useQueryClient } from '@tanstack/react-query';
import { useState, type ReactNode } from 'react';
import { Link, useNavigate, useSearchParams } from 'react-router';
import {
    retryable,
    SCENARIO_TABS,
    type RunResponse,
    type ScenarioResponse,
    type ScenarioTab,
} from './client.js';
import { useCompass } from './context.js';
import { DocumentScreen } from './DocumentScreen.js';
import { useTranslation } from './i18n/Provider.js';
import { Report } from './Report.js';
import { Runner } from './Runner.js';
import { shortTitle } from './sprint.js';
import { StateTag } from './SprintScreen.js';

/** The tabs of @p scenario in order: a scenario that passed opens on its report. */
export function scenarioTabs(scenario: ScenarioResponse): readonly ScenarioTab[] {
    return scenario.state === 'passed' ? ['report', 'steps', 'story', 'task'] : SCENARIO_TABS;
}

/** The run and tab the address names, the tab one of @p tabs, else the first. */
export function readScenarioPlace(
    params: URLSearchParams,
    tabs: readonly ScenarioTab[],
): { readonly tab: ScenarioTab; readonly run?: number } {
    const tab = tabs.find((t) => t === params.get('tab')) ?? tabs[0] ?? 'steps';
    const run = Number(params.get('run'));
    return Number.isSafeInteger(run) && run > 0 ? { tab, run } : { tab };
}

/** Starts a run of @p scenario and opens its runner. */
function useStartRun(environment: string, scenario: string) {
    const { inputs, client } = useCompass();
    const queries = useQueryClient();
    const navigate = useNavigate();
    return useMutation({
        mutationFn: () => client.startRun(environment, scenario),
        onSuccess: async (started) => {
            await queries.invalidateQueries({ queryKey: ['compass', inputs.httpBase] });
            await navigate(
                inputs.linkTo({
                    environment,
                    screen: 'testing',
                    scenario,
                    tab: 'steps',
                    run: started.run,
                }),
            );
        },
    });
}

function StartPanel({
    environment,
    scenario,
}: {
    readonly environment: string;
    readonly scenario: ScenarioResponse;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const start = useStartRun(environment, scenario.org_id);
    const open = scenario.runs.filter((r) => r.finished === null);
    return (
        <section className="grid gap-3 rounded-card border border-line bg-surface-raised p-4">
            <p className="text-sm text-ink-muted">
                {t('scenario.startHint', { steps: scenario.steps })}
            </p>
            {open.length === 0 ? null : (
                <ul className="grid gap-1 text-sm" data-testid="open-runs">
                    {open.map((r) => (
                        <li key={r.id} className="flex flex-wrap items-center gap-2">
                            <span>
                                {t('scenario.openRun', {
                                    id: r.id,
                                    tester: r.tester,
                                    when: r.started_at,
                                })}
                            </span>
                            <Link
                                className="text-accent hover:underline"
                                to={inputs.linkTo({
                                    environment,
                                    screen: 'testing',
                                    scenario: scenario.org_id,
                                    tab: 'steps',
                                    run: r.id,
                                })}
                            >
                                {t('scenario.resume')}
                            </Link>
                        </li>
                    ))}
                </ul>
            )}
            <div>
                <button
                    type="button"
                    className="rounded-chip bg-accent px-3 py-1.5 text-sm font-semibold text-bg-primary disabled:opacity-50"
                    disabled={start.isPending || scenario.steps === 0}
                    onClick={() => start.mutate()}
                >
                    {open.length === 0 ? t('scenario.start') : t('scenario.startNew')}
                </button>
            </div>
            {start.isError ? (
                <p role="alert" className="text-xs">
                    {t('scenario.startFailed', { reason: start.error.message })}
                </p>
            ) : null}
        </section>
    );
}

function useRun(environment: string, run: number) {
    const { inputs, client } = useCompass();
    return useQuery({
        queryKey: ['compass', inputs.httpBase, 'run', environment, run],
        queryFn: () => client.run(environment, run),
        retry: retryable,
    });
}

function RunTab({
    environment,
    scenario,
    run,
    children,
}: {
    readonly environment: string;
    readonly scenario: ScenarioResponse;
    readonly run: number;
    readonly children: (run: RunResponse) => ReactNode;
}): ReactNode {
    const { t } = useTranslation();
    const answer = useRun(environment, run);
    if (answer.isPending) return <p className="text-xs text-ink-faint">{t('run.loading')}</p>;
    if (answer.isError) {
        return <p role="alert">{t('run.failed', { reason: answer.error.message })}</p>;
    }
    if (answer.data.scenario_id !== scenario.org_id) {
        return <p role="alert">{t('run.otherScenario', { run })}</p>;
    }
    return children(answer.data);
}

function RetestButton({
    environment,
    scenario,
}: {
    readonly environment: string;
    readonly scenario: string;
}): ReactNode {
    const { t } = useTranslation();
    const start = useStartRun(environment, scenario);
    const [asking, setAsking] = useState(false);
    if (!asking) {
        return (
            <button
                type="button"
                className="rounded-chip border border-line px-3 py-1 text-sm"
                onClick={() => setAsking(true)}
            >
                {t('run.retest')}
            </button>
        );
    }
    return (
        <div role="alertdialog" aria-label={t('run.retestTitle')} className="grid gap-2 text-sm">
            <p>{t('run.retestHint')}</p>
            <div className="flex gap-2">
                <button
                    type="button"
                    className="rounded-chip bg-accent px-3 py-1 font-semibold text-bg-primary"
                    disabled={start.isPending}
                    onClick={() => start.mutate()}
                >
                    {t('run.retest')}
                </button>
                <button type="button" className="px-3 py-1" onClick={() => setAsking(false)}>
                    {t('run.cancel')}
                </button>
            </div>
            {start.isError ? (
                <p role="alert" className="text-xs">
                    {t('scenario.startFailed', { reason: start.error.message })}
                </p>
            ) : null}
        </div>
    );
}

function TabBody({
    environment,
    scenario,
    tab,
    run,
}: {
    readonly environment: string;
    readonly scenario: ScenarioResponse;
    readonly tab: ScenarioTab;
    readonly run: number | undefined;
}): ReactNode {
    const { t } = useTranslation();
    if (tab === 'story') {
        return <DocumentScreen environment={environment} id={scenario.story_id} />;
    }
    if (tab === 'task') {
        return scenario.task_id === '' ? (
            <p className="text-sm text-ink-faint">{t('scenario.noTask')}</p>
        ) : (
            <DocumentScreen environment={environment} id={scenario.task_id} />
        );
    }
    if (tab === 'steps') {
        if (run === undefined) return <StartPanel environment={environment} scenario={scenario} />;
        return (
            <RunTab environment={environment} scenario={scenario} run={run}>
                {(r) => (
                    <Runner
                        key={r.id}
                        environment={environment}
                        run={r}
                        retest={
                            <RetestButton environment={environment} scenario={scenario.org_id} />
                        }
                    />
                )}
            </RunTab>
        );
    }
    const shown = run ?? scenario.runs.find((r) => r.finished !== null)?.id ?? scenario.runs[0]?.id;
    if (shown === undefined) {
        return <p className="text-sm text-ink-faint">{t('scenario.neverRun')}</p>;
    }
    return (
        <RunTab environment={environment} scenario={scenario} run={shown}>
            {(r) => <Report environment={environment} scenario={scenario} run={r} />}
        </RunTab>
    );
}

/**
 * A test scenario of an environment: its runner, a run's report, and its
 * story's and task's pages as the document view draws them.
 */
export function ScenarioScreen({
    environment,
    id,
}: {
    readonly environment: string;
    readonly id: string;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const [params] = useSearchParams();
    const scenario = useQuery({
        queryKey: ['compass', inputs.httpBase, 'scenario', environment, id],
        queryFn: () => client.scenario(environment, id),
        retry: retryable,
    });
    if (scenario.isPending) {
        return <p className="text-xs text-ink-faint">{t('scenario.loading')}</p>;
    }
    if (scenario.isError) {
        return <p role="alert">{t('scenario.failed', { reason: scenario.error.message })}</p>;
    }
    const s = scenario.data;
    const tabs = scenarioTabs(s);
    const place = readScenarioPlace(params, tabs);
    const to = (tab: ScenarioTab) =>
        inputs.linkTo({
            environment,
            screen: 'testing',
            scenario: id,
            tab,
            ...(place.run === undefined ? {} : { run: place.run }),
        });
    return (
        <section className="grid gap-4" aria-labelledby="scenario-title">
            <nav aria-label={t('scenario.trail')} className="flex flex-wrap gap-1 text-xs">
                <Link
                    className="text-ink-muted hover:text-ink"
                    to={inputs.linkTo({ environment, screen: 'testing' })}
                >
                    {t('screens.testing.title')}
                </Link>
                <span className="text-ink-faint">/</span>
                <Link
                    className="text-ink-muted hover:text-ink"
                    to={inputs.linkTo({ environment, screen: 'documents', document: s.story_id })}
                >
                    {shortTitle(s.story_title === '' ? s.story_id : s.story_title)}
                </Link>
            </nav>
            <header className="grid gap-1">
                <div className="flex flex-wrap items-center gap-3">
                    <h1 id="scenario-title" className="text-xl font-semibold">
                        {shortTitle(s.title)}
                    </h1>
                    <StateTag state={s.state} />
                    <span
                        className="rounded-full border border-line px-2 font-mono text-micro text-ink-muted"
                        data-testid="screen-environment"
                    >
                        {t('screen.environment', { environment })}
                    </span>
                </div>
                <p className="flex flex-wrap gap-x-3 text-xs text-ink-muted">
                    <span>{plural('scenario.steps', s.steps)}</span>
                    {s.target === '' ? null : (
                        <span>{t('scenario.target', { target: s.target })}</span>
                    )}
                    <Link
                        className="text-ink-faint hover:text-ink"
                        to={inputs.linkTo({ environment, screen: 'documents', document: s.org_id })}
                    >
                        {t('scenario.openPage')}
                    </Link>
                </p>
            </header>
            <nav aria-label={t('scenario.views')} className="flex gap-1 border-b border-line">
                {tabs.map((tab) => (
                    <Link
                        key={tab}
                        to={to(tab)}
                        aria-current={place.tab === tab ? 'page' : undefined}
                        className="-mb-px border-b-2 border-transparent px-3 py-1.5 text-sm text-ink-muted hover:text-ink aria-[current=page]:border-accent aria-[current=page]:text-ink"
                    >
                        {t(`scenario.tab.${tab}`)}
                    </Link>
                ))}
            </nav>
            <TabBody environment={environment} scenario={s} tab={place.tab} run={place.run} />
        </section>
    );
}
