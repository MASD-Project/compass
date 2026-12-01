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

import { QueryClient, QueryClientProvider } from '@tanstack/react-query';
import { renderToStaticMarkup } from 'react-dom/server';
import { createMemoryRouter, RouterProvider } from 'react-router';
import { describe, expect, it } from 'vitest';
import {
    createClient,
    type CompassInputs,
    type Environment,
    type RunResponse,
    type ScenarioResponse,
    type TestingResponse,
} from './client.js';
import { CompassPagesProvider } from './context.js';
import { environmentsKey } from './environments.js';
import { compassRoutes } from './pages.js';
import {
    canFinish,
    failedSteps,
    markAfter,
    runner,
    runOutcomeOf,
    startRunner,
    unsavedSteps,
    withMark,
    writeFor,
    type RunnerState,
} from './runnerModel.js';
import { readScenarioPlace, scenarioTabs } from './ScenarioScreen.js';
import { testingTotals } from './TestingScreen.js';

const inputs: CompassInputs = {
    httpBase: '/',
    linkTo: (place) => {
        if ('scenario' in place) {
            const run = place.run === undefined ? '' : `&run=${place.run}`;
            return `/${place.environment}/scenarios/${place.scenario}?tab=${place.tab ?? ''}${run}`;
        }
        if ('document' in place) return `/${place.environment}/docs/${place.document}`;
        if ('sprint' in place)
            return `/${place.environment}/${place.screen}?sprint=${place.sprint}`;
        return `/${place.environment}/${place.screen ?? ''}`;
    },
    onDenied: () => undefined,
};

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:00:00Z', documents: 9 },
];

const sprint = {
    org_id: 'SPRINT-1',
    title: 'Sprint 1',
    state: 'STARTED',
    start_date: '2026-10-27',
    end_date: '',
};

const testing: TestingResponse = {
    sprint,
    stories: [
        {
            org_id: 'STORY-1',
            title: 'Story: Keep the light',
            state: 'STARTED',
            path: 'doc/story.org',
            campaign: 4,
            open_notes: 2,
            scenarios: [
                {
                    org_id: 'SC-1',
                    title: 'Test Scenario: Light the lamp',
                    path: 'doc/scenario_1.org',
                    task_id: 'TASK-1',
                    state: 'failed',
                    latest_run: {
                        id: 7,
                        tester: 'Ana',
                        finished_at: '2026-11-30T10:00:00Z',
                        outcome: 'failed',
                        current_definition: true,
                    },
                    open_notes: 2,
                },
                {
                    org_id: 'SC-2',
                    title: 'Test Scenario: Trim the wick',
                    path: 'doc/scenario_2.org',
                    task_id: '',
                    state: 'passed',
                    latest_run: null,
                    open_notes: 0,
                },
            ],
        },
        {
            org_id: 'STORY-2',
            title: 'Story: Paint the tower',
            state: 'BACKLOG',
            path: 'doc/story_2.org',
            campaign: null,
            open_notes: 0,
            scenarios: [],
        },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

function runOf(finished: boolean): RunResponse {
    return {
        id: 7,
        campaign: 4,
        scenario_id: 'SC-1',
        tester: 'Ana',
        definition: 'abcdef0123456789',
        started_at: '2026-11-30T09:30:00Z',
        finished: finished ? { at: '2026-11-30T10:00:00Z', outcome: 'failed' } : null,
        steps: [
            { ord: 0, title: 'Light it', body: '- Strike a match.', outcome: 'pass', notes: null },
            {
                ord: 1,
                title: 'Trim it',
                body: '- Cut the wick.',
                outcome: finished ? 'fail' : null,
                notes: finished ? 'It smokes.' : null,
            },
            { ord: 2, title: 'Shade it', body: '- Lower the shade.', outcome: null, notes: null },
        ],
        attachments: [
            {
                attached: 31,
                step_ord: 1,
                media_type: 'image/png',
                caption: 'The smoke',
                attachment: '8b7bfd25eac1415fa24a861637e529c009495861',
                address: '/v1/compass/attachments/31',
            },
        ],
    };
}

const scenario: ScenarioResponse = {
    org_id: 'SC-1',
    title: 'Test Scenario: Light the lamp',
    path: 'doc/scenario_1.org',
    story_id: 'STORY-1',
    story_title: 'Story: Keep the light',
    task_id: 'TASK-1',
    target: 'the lamp room',
    steps: 3,
    state: 'failed',
    campaign: 4,
    open_notes: 2,
    runs: [
        {
            id: 7,
            tester: 'Ana',
            started_at: '2026-11-30T09:30:00Z',
            finished: { at: '2026-11-30T10:00:00Z', outcome: 'failed' },
            current_definition: true,
        },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

function draw(address: string, run: RunResponse = runOf(true)): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    queries.setQueryData(['compass', '/', 'testing', 'compass', ''], testing);
    queries.setQueryData(['compass', '/', 'scenario', 'compass', 'SC-1'], scenario);
    queries.setQueryData(['compass', '/', 'run', 'compass', 7], run);
    queries.setQueryData(['compass', '/', 'notes', 'compass', 4], {
        notes: [
            {
                id: 1,
                scenario_id: 'SC-1',
                step_ord: 1,
                kind: 'defect',
                text: 'The wick smokes.',
                author: 'Ana',
                created_at: '2026-11-30T09:50:00Z',
                addressed: null,
            },
        ],
        kinds: ['defect', 'question'],
    });
    const router = createMemoryRouter(compassRoutes(), { initialEntries: [address] });
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

describe('the runner', () => {
    const start = (): RunnerState => startRunner(runOf(false));

    it('opens at the first step with no outcome, holding what compass.http recorded', () => {
        const state = start();
        expect(state.at).toBe(1);
        expect(state.steps[0]?.saved).toEqual({ outcome: 'pass', notes: '' });
        expect(unsavedSteps(state)).toEqual([]);
    });

    it('moves on after a Pass or a Skip, and stays on a Fail or Blocked for the note', () => {
        expect(runner(start(), { type: 'mark', outcome: 'pass' }).at).toBe(2);
        expect(runner(start(), { type: 'mark', outcome: 'skipped' }).at).toBe(2);
        expect(runner(start(), { type: 'mark', outcome: 'fail' }).at).toBe(1);
        expect(runner(start(), { type: 'mark', outcome: 'blocked' }).at).toBe(1);
        const last = runner(start(), { type: 'go', to: 2 });
        expect(runner(last, { type: 'mark', outcome: 'pass' }).at).toBe(2);
    });

    it('holds a mark as unsaved until compass.http acknowledges the write that sends it', () => {
        const marked = runner(start(), { type: 'mark', outcome: 'fail' });
        const typed = runner(marked, { type: 'type', notes: 'It smokes.' });
        const step = typed.steps[1];
        expect(step).toBeDefined();
        if (step === undefined) return;
        const write = writeFor(step);
        expect(write).toEqual({ kind: 'record', outcome: 'fail', notes: 'It smokes.' });
        expect(unsavedSteps(typed).map((s) => s.ord)).toEqual([1]);
        if (write === undefined) return;
        const saved = runner(typed, { type: 'saved', ord: 1, mark: markAfter(write) });
        expect(unsavedSteps(saved)).toEqual([]);
        expect(writeFor(saved.steps[1] ?? step)).toBeUndefined();
    });

    it('cannot send a note on a step with no outcome, and keeps it unsaved', () => {
        const typed = runner(start(), { type: 'type', notes: 'Before I mark it' });
        const step = typed.steps[1];
        expect(step === undefined ? 'none' : writeFor(step)).toBeUndefined();
        expect(unsavedSteps(typed).map((s) => s.ord)).toEqual([1]);
    });

    it('clears a recorded mark, and compass.http then holds neither outcome nor notes', () => {
        const back = runner(start(), { type: 'go', to: 0 });
        const cleared = runner(back, { type: 'mark', outcome: null });
        const step = cleared.steps[0];
        const write = step === undefined ? undefined : writeFor(step);
        expect(write).toEqual({ kind: 'clear' });
        if (write !== undefined) expect(markAfter(write)).toEqual({ outcome: null, notes: '' });
    });

    it('keeps a failed write unsaved, with the reason', () => {
        const marked = runner(start(), { type: 'mark', outcome: 'fail' });
        const failed = runner(marked, { type: 'failed', ord: 1, error: 'conflict' });
        expect(failed.steps[1]?.error).toBe('conflict');
        expect(unsavedSteps(failed).map((s) => s.ord)).toEqual([1]);
        expect(failedSteps(failed).map((s) => s.ord)).toEqual([1]);
        const retried = runner(failed, {
            type: 'saved',
            ord: 1,
            mark: { outcome: 'fail', notes: '' },
        });
        expect(failedSteps(retried)).toEqual([]);
    });

    it('gives the run as compass.http answers it once it holds a mark, so a runner started from it resumes there', () => {
        const run = withMark(runOf(false), 1, { outcome: 'fail', notes: 'It smokes.' });
        expect(run.steps[1]).toMatchObject({ outcome: 'fail', notes: 'It smokes.' });
        expect(run.steps[0]).toEqual(runOf(false).steps[0]);
        const resumed = startRunner(run);
        expect(resumed.steps[1]?.shown).toEqual({ outcome: 'fail', notes: 'It smokes.' });
        expect(resumed.at).toBe(2);
        const cleared = withMark(run, 1, { outcome: null, notes: '' });
        expect(cleared.steps[1]).toMatchObject({ outcome: null, notes: null });
    });

    it('finishes only when every step has an outcome compass.http holds', () => {
        expect(canFinish(start())).toBe(false);
        expect(canFinish(startRunner(runOf(true)))).toBe(false);
        const all = startRunner({
            ...runOf(false),
            steps: runOf(false).steps.map((s) => ({ ...s, outcome: 'pass' as const })),
        });
        expect(canFinish(all)).toBe(true);
        expect(canFinish(runner(all, { type: 'type', notes: 'more' }))).toBe(false);
    });

    it("gives a run's outcome as compass.http does", () => {
        expect(runOutcomeOf(['pass', 'blocked', 'fail'])).toBe('failed');
        expect(runOutcomeOf(['pass', 'blocked', 'skipped'])).toBe('blocked');
        expect(runOutcomeOf(['pass', 'skipped'])).toBe('passed');
    });
});

describe("the client's run writes", () => {
    function recording(answers: Response[]) {
        const asked: { method: string; url: string; body: unknown }[] = [];
        const fetchImpl: typeof fetch = (input, init) => {
            asked.push({
                method: init?.method ?? 'GET',
                url: String(input),
                body: typeof init?.body === 'string' ? JSON.parse(init.body) : undefined,
            });
            return Promise.resolve(answers.shift() ?? new Response(null, { status: 204 }));
        };
        return {
            asked,
            client: createClient({ httpBase: '/gw/', onDenied: () => undefined }, fetchImpl),
        };
    }

    it('sends each write to the route compass.http declares, with its JSON body', async () => {
        const { asked, client } = recording([
            new Response(
                JSON.stringify({
                    run: 9,
                    campaign: 4,
                    definition: 'ab',
                    scenario_hash: 'cd',
                    started_at: '2026-11-30T11:00:00Z',
                    steps: [{ ord: 0, title: 'Light it', body: '' }],
                }),
                { status: 200 },
            ),
            new Response(null, { status: 204 }),
            new Response(null, { status: 204 }),
            new Response(JSON.stringify({ attached: 12, attachment: 'ef' }), { status: 200 }),
            new Response(JSON.stringify({ outcome: 'passed', finished_at: 'now' }), {
                status: 200,
            }),
        ]);
        expect((await client.startRun('a b', 'SC-1')).run).toBe(9);
        await client.recordStep('a b', 9, 0, 'fail', 'It smokes.');
        await client.clearStep('a b', 9, 0);
        expect(
            await client.attach('a b', {
                run: 9,
                step_ord: 0,
                media_type: 'image/png',
                bytes: 'iVBORw0KGgo=',
                caption: null,
            }),
        ).toBe(12);
        expect((await client.finishRun('a b', 9)).outcome).toBe('passed');
        expect(asked).toEqual([
            { method: 'POST', url: '/gw/v1/a%20b/runs', body: { scenario_id: 'SC-1' } },
            {
                method: 'PUT',
                url: '/gw/v1/a%20b/runs/9/steps/0',
                body: { outcome: 'fail', notes: 'It smokes.' },
            },
            { method: 'DELETE', url: '/gw/v1/a%20b/runs/9/steps/0', body: undefined },
            {
                method: 'POST',
                url: '/gw/v1/a%20b/attachments',
                body: {
                    run: 9,
                    step_ord: 0,
                    media_type: 'image/png',
                    bytes: 'iVBORw0KGgo=',
                    caption: null,
                },
            },
            { method: 'POST', url: '/gw/v1/a%20b/runs/9/finish', body: undefined },
        ]);
    });

    it("throws compass.http's refusal of a write", async () => {
        const { client } = recording([
            new Response(JSON.stringify({ code: 'conflict', message: 'The run has finished.' }), {
                status: 409,
            }),
        ]);
        await expect(client.clearStep('compass', 9, 0)).rejects.toMatchObject({
            status: 409,
            code: 'conflict',
        });
    });
});

describe('the testing screen', () => {
    it('counts what needs testing and lists each story with scenarios', () => {
        expect(testingTotals(testing)).toEqual({
            scenarios: 2,
            toTest: 1,
            openNotes: 2,
            withoutScenarios: 1,
        });
        const html = draw('/compass/testing');
        expect(html).toContain('data-testid="testing-story"');
        expect(html).not.toContain('Paint the tower');
        expect(html).toContain('href="/compass/scenarios/SC-1?tab="');
        expect(html).toContain('1 of the sprint&#x27;s 2 stories have no test scenario.');
    });
});

describe("a scenario's page", () => {
    it('opens a passed scenario on its report and any other on its steps', () => {
        expect(scenarioTabs(scenario)[0]).toBe('steps');
        expect(scenarioTabs({ ...scenario, state: 'passed' })[0]).toBe('report');
        const tabs = scenarioTabs(scenario);
        expect(readScenarioPlace(new URLSearchParams('tab=report&run=7'), tabs)).toEqual({
            tab: 'report',
            run: 7,
        });
        expect(readScenarioPlace(new URLSearchParams('tab=nope&run=-1'), tabs)).toEqual({
            tab: 'steps',
        });
    });

    it('reopens a finished run read-only, with a retest', () => {
        const html = draw('/compass/scenarios/SC-1?tab=steps&run=7');
        expect(html).toContain('data-testid="run-read-only"');
        expect(html).toContain('Retest');
        expect(html).not.toContain('data-testid="drop-zone"');
        expect(html).not.toContain('Finish the run');
        expect(html).toMatch(
            /<button[^>]*aria-pressed="false"[^>]*disabled=""[^>]*>Pass<\/button>/,
        );
    });

    it('runs an unfinished run with a drop zone and the step it stopped at', () => {
        const html = draw('/compass/scenarios/SC-1?tab=steps&run=7', runOf(false));
        expect(html).not.toContain('data-testid="run-read-only"');
        expect(html).toContain('data-testid="drop-zone"');
        expect(html).toContain('Step 2 of 3, 1 marked');
        expect(html).toContain('Finish the run');
    });

    it("reports a run step by step with its screenshots and the campaign's notes", () => {
        const html = draw('/compass/scenarios/SC-1?tab=report&run=7');
        expect(html).toContain('data-testid="run-report"');
        expect(html).toContain('It smokes.');
        expect(html).toContain('data-attached="31"');
        expect(html).toContain('The wick smokes.');
        expect(html).toContain('tests the lamp room');
    });
});
