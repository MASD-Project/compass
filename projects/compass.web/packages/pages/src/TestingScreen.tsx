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
import { CompassRequestError, retryable, type TestingResponse } from './client.js';
import { useCompass } from './context.js';
import { useTranslation } from './i18n/Provider.js';
import { shortTitle } from './sprint.js';
import { Headline, StateTag, Tile } from './SprintScreen.js';
import { Scenarios } from './WorkItemPanel.js';

/** How many of @p testing's scenarios there are, need testing and passed, and its open notes. */
export function testingTotals(testing: TestingResponse): {
    readonly scenarios: number;
    readonly toTest: number;
    readonly openNotes: number;
    readonly withoutScenarios: number;
} {
    const all = testing.stories.flatMap((s) => s.scenarios);
    return {
        scenarios: all.length,
        toTest: all.filter((s) => s.state !== 'passed').length,
        openNotes: testing.stories.reduce((n, s) => n + s.open_notes, 0),
        withoutScenarios: testing.stories.filter((s) => s.scenarios.length === 0).length,
    };
}

function Queue({
    environment,
    testing,
}: {
    readonly environment: string;
    readonly testing: TestingResponse;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const sprint = useQuery({
        queryKey: ['compass', inputs.httpBase, 'sprint', environment, testing.sprint.org_id],
        queryFn: () => client.sprint(environment, testing.sprint.org_id),
        retry: retryable,
    });
    const tasks = sprint.data?.stories.flatMap((s) => s.tasks) ?? [];
    const totals = testingTotals(testing);
    const stories = testing.stories.filter((s) => s.scenarios.length > 0);
    return (
        <div className="grid gap-4">
            <div className="grid grid-cols-2 gap-3 md:grid-cols-4">
                <Tile label={t('testing.scenarios')} value={String(totals.scenarios)} />
                <Tile
                    label={t('testing.toTest')}
                    value={String(totals.toTest)}
                    sub={t('testing.toTestSub')}
                />
                <Tile
                    label={t('testing.passed')}
                    value={String(totals.scenarios - totals.toTest)}
                />
                <Tile label={t('testing.openNotes')} value={String(totals.openNotes)} />
            </div>
            {totals.scenarios > 0 && totals.toTest === 0 ? (
                <p className="rounded-card border border-line bg-surface-raised p-3 text-sm">
                    {t('testing.allPassed', { sprint: testing.sprint.title })}
                </p>
            ) : null}
            {stories.map((s) => (
                <section
                    key={s.org_id}
                    className="grid gap-2 rounded-card border border-line bg-surface-raised p-4"
                    data-testid="testing-story"
                >
                    <h2 className="flex flex-wrap items-center gap-2 font-semibold">
                        <Link
                            className="hover:underline"
                            to={inputs.linkTo({
                                environment,
                                screen: 'documents',
                                document: s.org_id,
                            })}
                        >
                            {shortTitle(s.title)}
                        </Link>
                        <StateTag state={s.state} />
                        {s.campaign === null ? null : (
                            <span className="text-xs font-normal text-ink-faint">
                                {t('testing.campaign', { campaign: s.campaign })}
                            </span>
                        )}
                    </h2>
                    <Scenarios environment={environment} scenarios={s.scenarios} tasks={tasks} />
                </section>
            ))}
            <p className="text-xs text-ink-faint">
                {t('testing.withoutScenarios', {
                    count: totals.withoutScenarios,
                    total: testing.stories.length,
                })}
            </p>
        </div>
    );
}

/**
 * What needs testing in a sprint of an environment, the present one unless
 * the address names another: each story's test scenarios with their state
 * from their latest finished run, each opening its own page.
 */
export function TestingScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const [params, setParams] = useSearchParams();
    const sprint = params.get('sprint') ?? undefined;
    const testing = useQuery({
        queryKey: ['compass', inputs.httpBase, 'testing', environment, sprint ?? ''],
        queryFn: () => client.testing(environment, sprint),
        retry: retryable,
    });
    const noneStarted =
        sprint === undefined &&
        testing.error instanceof CompassRequestError &&
        testing.error.code === 'unknown_sprint';
    return (
        <div className="grid gap-4">
            <Headline
                environment={environment}
                sprint={testing.data?.sprint}
                chosen={sprint}
                onChoose={(chosen) => setParams(new URLSearchParams({ sprint: chosen }))}
            />
            {testing.isPending ? (
                <p className="text-xs text-ink-faint">{t('testing.loading')}</p>
            ) : testing.isError ? (
                <p role="alert">
                    {noneStarted
                        ? t('sprint.noneStarted', { environment })
                        : t('workItem.testingFailed', { reason: testing.error.message })}
                </p>
            ) : (
                <Queue environment={environment} testing={testing.data} />
            )}
        </div>
    );
}
