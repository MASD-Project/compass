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
import type {
    BacklogResponse,
    CompassInputs,
    DocumentResponse,
    Environment,
    SprintChartsResponse,
    SprintStateResponse,
    StoryState,
    TestingResponse,
    WorkItem,
    WorkItemResponse,
} from './client.js';
import { createClient } from './client.js';
import { CompassPagesProvider } from './context.js';
import { environmentsKey } from './environments.js';
import { compassRoutes } from './pages.js';
import {
    burnupOf,
    columnsOf,
    dayLabelEvery,
    ellipsized,
    monthDay,
    niceMax,
    ticks,
} from './charts.js';
import { boardColumns, shortTitle, sprintDay } from './sprint.js';

const inputs: CompassInputs = {
    httpBase: '/',
    linkTo: (place) => {
        if ('document' in place) return `/${place.environment}/docs/${place.document}`;
        if ('sprint' in place) return `/${place.environment}/sprint?sprint=${place.sprint}`;
        return `/${place.environment}/${place.screen ?? ''}`;
    },
    onDenied: () => undefined,
};

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:00:00Z', documents: 9 },
];

function item(
    org_id: string,
    title: string,
    state: string,
    more: Partial<WorkItem> = {},
): WorkItem {
    return {
        org_id,
        title,
        state,
        path: `doc/${org_id}.org`,
        branch: '',
        pr: '',
        blocked_on: '',
        start_date: '',
        end_date: '',
        ...more,
    };
}

const sprint = {
    org_id: 'SPRINT-1',
    title: 'Sprint 1',
    state: 'STARTED',
    start_date: '2026-10-27',
    end_date: '',
};

const lit: StoryState = {
    story: item('STORY-1', 'Story: Keep the light', 'STARTED'),
    tasks: [
        item('TASK-1', 'Task: Light the lamp', 'DONE', {
            start_date: '2026-11-01',
            end_date: '2026-11-02',
            branch: 'feature/light-the-lamp',
            pr: '7',
        }),
        item('TASK-2', 'Task: Trim the wick', 'STARTED'),
    ],
};

const state: SprintStateResponse = {
    sprint,
    stories: [
        lit,
        { story: item('STORY-2', 'Story: Paint the tower', 'DISCOVERED'), tasks: [] },
        { story: item('STORY-3', 'Story: Count the gulls', 'PARKED'), tasks: [] },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

const testing: TestingResponse = {
    sprint,
    stories: [
        {
            org_id: 'STORY-1',
            title: 'Story: Keep the light',
            state: 'STARTED',
            path: 'doc/STORY-1.org',
            campaign: 3,
            open_notes: 2,
            scenarios: [
                {
                    org_id: 'SC-1',
                    title: 'Test Scenario: The lamp lights',
                    path: 'doc/SC-1.org',
                    task_id: 'TASK-1',
                    state: 'failed',
                    latest_run: {
                        id: 4,
                        tester: 'ana',
                        finished_at: '2026-11-29T10:00:00Z',
                        outcome: 'failed',
                        current_definition: true,
                    },
                    open_notes: 2,
                },
            ],
        },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

const backlog: BacklogResponse = {
    buckets: [
        {
            name: 'inbox',
            items: [
                {
                    org_id: 'CAP-1',
                    title: 'Capture: The fog horn is quiet',
                    type: 'capture',
                    description: 'Nobody hears it.',
                    path: 'doc/agile/product_backlog/inbox/fog.org',
                    updated: '2026-11-20',
                    tasks: 0,
                },
                {
                    org_id: 'BIG',
                    title: 'Story: Build a second tower',
                    type: 'story',
                    description: 'Two lights.',
                    path: 'doc/agile/product_backlog/inbox/tower/story.org',
                    updated: '2026-11-10',
                    tasks: 3,
                },
            ],
        },
        { name: 'next', items: [] },
        { name: 'deferred', items: [] },
        { name: 'discarded', items: [] },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

function page(id: string, type: string, title: string): DocumentResponse {
    return {
        document: {
            org_id: id,
            title,
            type,
            description: '',
            path: `doc/${id}.org`,
            excerpt: '',
            tags: [],
            updated: '2026-11-30',
        },
        body: `:PROPERTIES:\n:ID: ${id}\n:END:\n#+title: ${title}\n\n* Goal\n\nKeep it lit.\n`,
        anchors: ['goal'],
        links: [],
        images: [],
        synced_at: '2026-11-30T09:00:00Z',
    };
}

const workItem: WorkItemResponse = { sprint, story: lit, synced_at: '2026-11-30T09:00:00Z' };

const charts: SprintChartsResponse = {
    sprint: { ...sprint, start_date: '2026-11-01', end_date: '2026-11-05' },
    today: '2026-11-03',
    velocity: [
        { org_id: 'SPRINT-0', title: 'Sprint 0', done: 4 },
        { org_id: 'SPRINT-1', title: 'Sprint 1', done: 1 },
    ],
    burnup: [
        { date: '2026-11-02', done: 2 },
        { date: '2026-11-03', done: 3 },
    ],
    scope: 6,
    per_day: [
        { date: '2026-11-01', day: 1, done: 0, future: false },
        { date: '2026-11-02', day: 2, done: 2, future: false },
        { date: '2026-11-03', day: 3, done: 1, future: false },
        { date: '2026-11-04', day: 4, done: 0, future: true },
        { date: '2026-11-05', day: 5, done: 0, future: true },
    ],
    per_day_truncated: false,
    by_state: [
        { state: 'STARTED', count: 3 },
        { state: 'DONE', count: 3 },
    ],
    disagreements: [
        {
            kind: 'row_state_differs',
            story_id: 'STORY-1',
            story: 'Story: Keep the light',
            task_id: 'TASK-2',
            task: 'Task: Trim the wick',
            row_state: 'DONE',
            document_state: 'STARTED',
        },
        {
            kind: 'row_without_document',
            story_id: 'STORY-1',
            story: 'Story: Keep the light',
            task_id: '',
            task: 'Sweep the stairs',
            row_state: 'BACKLOG',
            document_state: '',
        },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

function draw(address: string, seed: (queries: QueryClient) => void = () => undefined): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    queries.setQueryData(['compass', '/', 'sprint', 'compass', ''], state);
    queries.setQueryData(['compass', '/', 'testing', 'compass', 'SPRINT-1'], testing);
    queries.setQueryData(['compass', '/', 'backlog', 'compass'], backlog);
    queries.setQueryData(['compass', '/', 'charts', 'compass', 'SPRINT-1'], charts);
    queries.setQueryData(['compass', '/', 'sprints', 'compass'], {
        documents: [
            { ...page('SPRINT-0', 'sprint', 'Sprint 0').document },
            { ...page('SPRINT-1', 'sprint', 'Sprint 1').document },
        ],
        total: 2,
        synced_at: '2026-11-30T09:00:00Z',
    });
    for (const [id, type, title] of [
        ['STORY-1', 'story', 'Story: Keep the light'],
        ['TASK-1', 'task', 'Task: Light the lamp'],
    ] as const) {
        queries.setQueryData(['compass', '/', 'document', 'compass', id], page(id, type, title));
        queries.setQueryData(['compass', '/', 'backlinks', 'compass', id], []);
        queries.setQueryData(['compass', '/', 'work_item', 'compass', id], workItem);
    }
    seed(queries);
    const router = createMemoryRouter(compassRoutes(), { initialEntries: [address] });
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

describe("the board's columns", () => {
    it('keeps every column of the board, puts DISCOVERED in BACKLOG and adds a column for another state', () => {
        const columns = boardColumns(state.stories, '');
        expect(columns.map((c) => c.state)).toEqual([
            'BACKLOG',
            'STARTED',
            'BLOCKED',
            'DONE',
            'ABANDONED',
            'PARKED',
        ]);
        expect(columns[0]?.stories.map((s) => s.story.org_id)).toEqual(['STORY-2']);
        expect(columns[2]?.stories).toEqual([]);
    });

    it("matches a story by a task's title, ignoring case", () => {
        const shown = boardColumns(state.stories, 'WICK').flatMap((c) => c.stories);
        expect(shown.map((s) => s.story.org_id)).toEqual(['STORY-1']);
    });

    it('counts the days of a STARTED sprint from its start as day 1, and none of another', () => {
        expect(sprintDay(sprint, new Date('2026-11-30T23:00:00Z'))).toBe(35);
        expect(sprintDay(sprint, new Date('2026-10-27T01:00:00Z'))).toBe(1);
        expect(sprintDay(sprint, new Date('2026-10-26T01:00:00Z'))).toBeUndefined();
        expect(sprintDay({ ...sprint, state: 'DONE' }, new Date())).toBeUndefined();
        expect(sprintDay({ ...sprint, start_date: '' }, new Date())).toBeUndefined();
        expect(shortTitle('Story: Keep the light')).toBe('Keep the light');
    });
});

describe('the sprint screen', () => {
    const board = draw('/compass/sprint');

    it('names the environment it shows and the sprint with its dates', () => {
        expect(board).toContain('Environment compass');
        expect(board).toContain('data-testid="sprint-title">Sprint 1</h2>');
        expect(board).toContain('started 2026-10-27, no end date');
        expect(board).toContain('<option value="SPRINT-0">Sprint 0</option>');
    });

    it('opens each story in the document view, with its task progress and what needs testing', () => {
        expect(board).toContain('href="/compass/docs/STORY-1"');
        expect(board).toContain('aria-label="1 of 2 tasks done"');
        expect(board).toContain('2 tasks, 1 done');
        expect(board).toContain('1 scenario, 1 to test');
        expect(board).toContain('2 open notes');
        expect(board).toContain('aria-label="PARKED"');
    });

    it('lists the backlog by bucket, each item opening in the document view', () => {
        const html = draw('/compass/sprint?view=backlog');
        expect(html).toMatch(/<a[^>]*aria-current="page"[^>]*>Backlog<\/a>/);
        expect(html).toContain('>Inbox<');
        expect(html).toContain('href="/compass/docs/CAP-1"');
        expect(html).toContain('Story, 3 tasks');
        expect(html).toContain('Nothing in this bucket.');
        expect(html).not.toContain('data-testid="story-card"');
    });
});

describe('the sprint charts', () => {
    const html = draw('/compass/sprint?view=charts');
    const card = (id: string): string =>
        html.slice(
            html.indexOf(`data-chart="${id}"`),
            html.indexOf('</section>', html.indexOf(`data-chart="${id}"`)),
        );

    it('draws the four charts on the Charts view, each with its tooltips', () => {
        expect(html).toMatch(/<a[^>]*aria-current="page"[^>]*>Charts<\/a>/);
        for (const id of ['velocity', 'burnup', 'per-day', 'by-state'])
            expect(html).toContain(`data-chart="${id}"`);
        expect(card('velocity')).toContain('data-tip="Sprint 0: 4 stories done"');
        expect(card('velocity')).toContain('data-tip="Sprint 1: 1 story done"');
        expect(card('burnup')).toContain('data-tip="2026-11-03: 3 of 6 tasks done"');
        expect(card('burnup')).toContain('Scope 6');
        expect(card('per-day')).toContain('data-tip="Day 4, 2026-11-04: 0 done (after today)"');
        expect(card('by-state')).toContain('data-tip="Done: 3 tasks"');
        expect(html).not.toContain('data-testid="story-card"');
    });

    it('names each chart by its card title, and switches to a table by a button that says which', () => {
        for (const id of ['velocity', 'burnup', 'per-day', 'by-state']) {
            expect(card(id)).toMatch(new RegExp(`<span id="chart-${id}">[^<]+</span>`));
            expect(card(id)).toContain(`role="img" aria-labelledby="chart-${id}"`);
        }
        expect(card('velocity')).toMatch(/<button[^>]*>Table<\/button>/);
        expect(html).not.toContain('aria-pressed');
        expect(html).not.toContain('<title>');
    });

    it('says when the days stop short of the sprint, and names a task done before its start', () => {
        const cut = draw('/compass/sprint?view=charts', (queries) =>
            queries.setQueryData(['compass', '/', 'charts', 'compass', 'SPRINT-1'], {
                ...charts,
                per_day_truncated: true,
                disagreements: [
                    {
                        ...charts.disagreements[0],
                        kind: 'done_before_start',
                        row_state: 'DONE',
                        document_state: 'DONE',
                    },
                ],
            }),
        );
        expect(cut).toContain(
            'The sprint runs longer than 5 days, so only 5 of them are drawn, from 2026-11-01 to 2026-11-05.',
        );
        expect(cut).toContain('so the line starts on 2026-11-01, at the total done before it.');
        expect(cut).toContain(
            'Done before the sprint&#x27;s start, so the burn-up leaves it out (1):',
        );
    });

    it('draws a day after today as a dashed outline and a day before it as a filled column', () => {
        const days = card('per-day');
        expect(days.match(/stroke-dasharray:2_2/g)).toHaveLength(2);
        expect(days.match(/fill-accent group-hover/g)).toHaveLength(2);
    });

    it('names each task the story tables and the task pages disagree on, linked to its page', () => {
        expect(html).toContain('The story tables and the task pages disagree on 2 tasks.');
        expect(html).toContain('The row&#x27;s state is not the page&#x27;s (1):');
        expect(html).toMatch(/href="\/compass\/docs\/TASK-2"[^>]*>Trim the wick<\/a>/);
        expect(html).toContain('row DONE, page STARTED');
        expect(html).toMatch(/href="\/compass\/docs\/STORY-1"[^>]*>Sweep the stairs<\/a>/);
    });

    it('says when it computed them', () => {
        expect(html).toContain('what sync stored at 2026-11-30T09:00:00Z');
        expect(html).toContain('today is 2026-11-03.');
    });
});

describe("the charts' geometry", () => {
    it('tops the value axis at the next round number', () => {
        expect([0, 3, 5, 6, 16, 131, 192].map(niceMax)).toEqual([1, 3, 5, 10, 20, 200, 200]);
    });

    it('scales each column to the axis and keeps a zero column flat', () => {
        const { max, columns } = columnsOf([
            { label: 'a', value: 0, tip: '' },
            { label: 'b', value: 5, tip: '' },
        ]);
        expect(max).toBe(5);
        expect(columns[0]?.height).toBe(0);
        expect(columns[1]?.height).toBe(188);
        expect(columns[1]?.y).toBe(16);
    });

    it('marks the axis in whole tasks', () => {
        for (const max of [1, 5, 10, 20, 50, 200])
            expect(ticks(max).every((t) => Number.isInteger(t.value))).toBe(true);
    });

    it('cuts a label to the room its column has', () => {
        expect(ellipsized('Sprint 1', 257)).toBe('Sprint 1');
        expect(ellipsized('Sprint 12: Build the front end', 64)).toBe('Sprin…');
    });

    it('labels every week, or every few weeks, so each day label fits whole', () => {
        const room = 514;
        for (const [days, every] of [
            [60, 7],
            [120, 14],
            [366, 42],
        ] as const) {
            expect(dayLabelEvery(days)).toBe(every);
            const slot = room / days;
            expect(ellipsized(monthDay('2026-11-30'), slot * dayLabelEvery(days))).toBe('11-30');
        }
    });

    it('steps the burn-up from the sprint start, holding each total to the next finish', () => {
        const b = burnupOf(charts);
        expect(b?.first).toBe('2026-11-01');
        expect(b?.last).toBe('2026-11-05');
        expect(b?.steps.map((s) => [s.date, s.done])).toEqual([
            ['2026-11-01', 0],
            ['2026-11-02', 2],
            ['2026-11-03', 3],
        ]);
        const end = b?.steps[2];
        expect((end?.x ?? 0) + (end?.width ?? 0)).toBeCloseTo(548);
        expect(burnupOf({ ...charts, burnup: [] })).toBeUndefined();
    });

    it('runs the burn-up on to a task finished after the last day', () => {
        const late = burnupOf({
            ...charts,
            burnup: [...charts.burnup, { date: '2026-11-09', done: 4 }],
        });
        expect(late?.last).toBe('2026-11-09');
        expect(late?.steps.at(-1)?.done).toBe(4);
    });

    it('draws a burn-up whose start is not a date, or centuries early, with finite marks and no more of them', () => {
        const typed = burnupOf({
            ...charts,
            sprint: { ...charts.sprint, start_date: 'soon' },
            per_day: [],
        });
        expect(typed?.first).toBe('2026-11-02');
        expect(typed?.line).not.toContain('NaN');
        const early = burnupOf({
            ...charts,
            sprint: { ...charts.sprint, start_date: '1026-11-01' },
            per_day: [
                { date: '2026-11-03', day: 365_002, done: 1, future: false },
                { date: '2026-11-04', day: 365_003, done: 0, future: false },
            ],
            per_day_truncated: true,
        });
        expect(early?.first).toBe('2026-11-03');
        expect(early?.steps.map((s) => [s.date, s.done])).toEqual([['2026-11-03', 3]]);
        expect(early?.steps[0]?.x).toBe(34);
        expect(early?.line).not.toContain('NaN');
        const later = burnupOf({
            ...charts,
            per_day: [{ date: '2026-11-04', day: 365_003, done: 0, future: false }],
        });
        expect(later?.steps.map((s) => [s.date, s.done])).toEqual([['2026-11-04', 3]]);
    });
});

describe('a work item in the document view', () => {
    it("shows a story's sprint, its tasks with their states and dates, and its scenarios", () => {
        const html = draw('/compass/docs/STORY-1');
        expect(html).toMatch(/href="\/compass\/sprint\?sprint=SPRINT-1"[^>]*>Sprint 1<\/a>/);
        expect(html).toContain('data-testid="work-item-tasks"');
        expect(html).toMatch(/href="\/compass\/docs\/TASK-2"[^>]*>Trim the wick<\/a>/);
        expect(html).toContain('2026-11-02');
        expect(html).toContain('Run 4, failed');
        expect(html).toContain('data-testid="document-body"');
    });

    it("shows a task's story, branch and pull request, and the scenarios that verify it", () => {
        const html = draw('/compass/docs/TASK-1');
        expect(html).toContain('data-testid="work-item-facts"');
        expect(html).toMatch(/href="\/compass\/docs\/STORY-1"[^>]*>Keep the light<\/a>/);
        expect(html).toContain('feature/light-the-lamp');
        expect(html).toContain('The lamp lights');
        expect(html).not.toContain('data-testid="work-item-tasks"');
    });
});

describe("a work item's scenarios", () => {
    const none = 'This story has no test scenarios.';

    it("say there are none only once the sprint's testing has answered", () => {
        const answered = draw('/compass/docs/STORY-1', (q) =>
            q.setQueryData(['compass', '/', 'testing', 'compass', 'SPRINT-1'], {
                ...testing,
                stories: [],
            }),
        );
        expect(answered).toContain(none);

        const loading = draw('/compass/docs/STORY-1', (q) =>
            q.removeQueries({ queryKey: ['compass', '/', 'testing'] }),
        );
        expect(loading).not.toContain(none);

        const unplanned = draw('/compass/docs/STORY-1', (q) =>
            q.setQueryData(['compass', '/', 'work_item', 'compass', 'STORY-1'], {
                ...workItem,
                sprint: null,
            }),
        );
        expect(unplanned).toContain('In no sprint');
        expect(unplanned).not.toContain(none);
    });
});

describe('the sprint reads', () => {
    it('ask compass.http for a named sprint, its charts, a work item and the backlog, and only read', async () => {
        const asked: { url: string; method: string }[] = [];
        const answers: Record<string, unknown> = {
            '/v1/compass/sprint?sprint=Sprint+1': state,
            '/v1/compass/work_items/STORY%2F1': { ...workItem, sprint: null },
            '/v1/compass/backlog': backlog,
            '/v1/compass/sprint/charts?sprint=SPRINT-1': charts,
        };
        const client = createClient(inputs, async (input, init) => {
            asked.push({ url: String(input), method: init?.method ?? 'GET' });
            return new Response(JSON.stringify(answers[String(input)]), { status: 200 });
        });
        expect((await client.sprint('compass', 'Sprint 1')).stories).toHaveLength(3);
        expect((await client.workItem('compass', 'STORY/1')).sprint).toBeNull();
        expect((await client.backlog('compass')).buckets).toHaveLength(4);
        expect((await client.charts('compass', 'SPRINT-1')).disagreements).toHaveLength(2);
        expect(asked.every((a) => a.method === 'GET')).toBe(true);
    });
});
