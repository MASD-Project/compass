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

import {
    expect,
    request as requests,
    test,
    type APIRequestContext,
    type APIResponse,
} from '@playwright/test';

const GATEWAY = process.env['COMPASS_GATEWAY_URL'] ?? '';
const COMPASS = process.env['COMPASS_HTTP_URL'] ?? '';
const SECRET = process.env['COMPASS_SECRET'] ?? '';
const ENVIRONMENT = process.env['COMPASS_ENVIRONMENT'] ?? '';
const STUB = process.env['COMPASS_AGENT_STUB'] ?? '';

const HELLO = '5A0C1F3E-2B47-4D8E-9C61-7E3F0A9B2D14';
const MANUAL = '7C1D9E52-6A3B-4F80-B2C7-1E8D4A6F9B30';
const SPRINT = '479C5308-916C-427A-977E-6636A60EF141';
const STORY = '05FB229B-937C-4934-9644-A21C3726D4A4';
const TASK = '8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58';
const BACKLOG = '2E6F4A19-8D3C-4B71-9A05-C3F7E1D2B864';
const SCENARIO = 'B22AE41D-AD66-4215-BBC9-1911D2D2D36C';
const NO_SUCH_PAGE = '00000000-0000-4000-8000-000000000000';

const SPRINT_PAGES = [
    [SPRINT, 'doc/agile/sprint_1.org', 'Sprint 1'],
    [STORY, 'doc/agile/story_keep_the_light.org', 'Story: Keep the light'],
    [TASK, 'doc/agile/task_light_the_lamp.org', 'Task: Light the lamp'],
    [
        BACKLOG,
        'doc/agile/product_backlog/inbox/polish_the_brass/story.org',
        'Story: Polish the brass',
    ],
    [
        SCENARIO,
        'doc/agile/scenario_light_the_lamp_at_dusk.org',
        'Test Scenario: Light the lamp at dusk',
    ],
] as const;
const SPRINT_NAMES = new Set<string>([
    ...SPRINT_PAGES.flat(),
    'sprint',
    'story',
    'task',
    'test_scenario',
]);
const SPRINT_WORDS = /trim its\s+wick|polish the brass\s+rail|wickwright/i;

const MEMBERS_QUOTING_A_PAGES_ORG = new Set(['body', 'written']);

function stringsOutsideQuotedOrg(value: unknown, out: string[] = []): string[] {
    if (typeof value === 'string') out.push(value);
    else if (Array.isArray(value)) for (const v of value) stringsOutsideQuotedOrg(v, out);
    else if (value !== null && typeof value === 'object')
        for (const [k, v] of Object.entries(value))
            if (!MEMBERS_QUOTING_A_PAGES_ORG.has(k)) stringsOutsideQuotedOrg(v, out);
    return out;
}

function sprintPagesIn(answer: unknown): string[] {
    return stringsOutsideQuotedOrg(answer).filter(
        (s) => SPRINT_NAMES.has(s) || SPRINT_WORDS.test(s),
    );
}

type Person = 'developer' | 'reader' | 'agent' | 'archivist';

function as(person: Person): Promise<APIRequestContext> {
    return requests.newContext({
        baseURL: `${GATEWAY}/api/compass/`,
        extraHTTPHeaders: { Cookie: `ores_session=${person}` },
    });
}

async function json(response: APIResponse): Promise<unknown> {
    return JSON.parse(await response.text()) as unknown;
}

function sprintPagesNamedIn(text: string): string[] {
    const named = SPRINT_PAGES.flat().filter((name) => name !== 'Sprint 1' && text.includes(name));
    return SPRINT_WORDS.test(text) ? [...named, 'its words'] : named;
}

const v1 = (path: string) => `v1/${ENVIRONMENT}/${path}`;

const READS: readonly { readonly what: string; readonly path: string }[] = [
    { what: 'search', path: v1('search?q=lighthouse&limit=50') },
    { what: 'facets', path: v1('facets?q=lighthouse') },
    { what: 'facets of every page', path: v1('facets?q=') },
    {
        what: "facets of a keyword's and a property's values",
        path: v1('facets?q=&facet_keyword=owner&facet_property=CUSTODIAN'),
    },
    { what: 'search by a keyword', path: v1('search?q=lighthouse&keyword=owner:wickwright') },
    { what: 'facets by a property', path: v1('facets?q=&property=CUSTODIAN:wickwright') },
    { what: 'search in the sprint', path: v1(`search?q=lighthouse&sprint=${SPRINT}`) },
    { what: 'facets in the sprint', path: v1(`facets?q=&sprint=${SPRINT}`) },
    { what: 'list', path: v1('documents?limit=100') },
    { what: "the knowledge page's links", path: v1(`documents/${HELLO}`) },
    { what: 'backlinks', path: v1(`documents/${MANUAL}/backlinks`) },
    { what: 'the graph', path: v1('graph') },
    { what: 'the local graph', path: v1(`graph?around=${MANUAL}&hops=3`) },
    { what: 'the sprint', path: v1('sprint') },
    { what: 'the sprint by its :ID:', path: v1(`sprint?sprint=${SPRINT}`) },
    { what: 'the charts', path: v1('sprint/charts') },
    { what: 'what needs testing', path: v1('testing') },
    { what: 'the backlog', path: v1('backlog') },
    { what: 'the environments', path: 'v1/environments' },
];

test.describe('a request naming the knowledge view', () => {
    for (const { what, path } of READS) {
        test(`finds no sprint page in ${what}`, async () => {
            const reader = await as('reader');
            const developer = await as('developer');
            const read = await reader.get(path);
            expect(read.status(), await read.text()).toBeLessThan(500);
            expect(sprintPagesIn(await json(read))).toEqual([]);
            const team = await developer.get(path);
            if (what !== 'the environments')
                expect(
                    sprintPagesIn(await json(team)),
                    `the team view sees them in ${what}`,
                ).not.toEqual([]);
        });
    }

    for (const filter of ['search?q=lighthouse&sprint=', 'facets?q=&sprint=']) {
        test(`answers ${filter} of a sprint it cannot see as of one that is not there`, async () => {
            const reader = await as('reader');
            const answer = async (id: string) => {
                const read = await reader.get(v1(filter + id));
                return { status: read.status(), body: (await read.text()).replaceAll(id, '{id}') };
            };
            expect(await answer(SPRINT)).toEqual(await answer(NO_SUCH_PAGE));
        });
    }

    for (const id of [SPRINT, STORY, TASK, BACKLOG, SCENARIO]) {
        test(`reads no sprint page by its :ID:, ${id}`, async () => {
            const reader = await as('reader');
            for (const path of [
                v1(`documents/${id}`),
                v1(`documents/${id}/backlinks`),
                v1(`work_items/${id}`),
            ]) {
                const read = await reader.get(path);
                expect(read.status(), path).toBe(404);
                expect(sprintPagesIn(await json(read))).toEqual([]);
            }
            expect((await (await as('developer')).get(v1(`documents/${id}`))).status()).toBe(200);
        });
    }

    test("resolves a knowledge page's link to a sprint page to nothing", async () => {
        const target = async (person: 'reader' | 'developer') => {
            const answer = (await json(await (await as(person)).get(v1(`documents/${HELLO}`)))) as {
                links: { written: string; target: { org_id: string } | null }[];
            };
            return answer.links.find((l) => l.written.includes(SPRINT))?.target ?? null;
        };
        expect(await target('reader')).toBeNull();
        expect(await target('developer')).toMatchObject({ org_id: SPRINT });
    });

    test("keeps the task's backlink, its heading path and its paragraph, to the team", async () => {
        const backlinks = async (person: 'reader' | 'developer') =>
            (
                (await json(await (await as(person)).get(v1(`documents/${MANUAL}/backlinks`)))) as {
                    backlinks: { document: { org_id: string } }[];
                }
            ).backlinks.map((b) => b.document.org_id);
        expect(await backlinks('reader')).toEqual([HELLO]);
        expect((await backlinks('developer')).sort()).toEqual([HELLO, TASK].sort());
    });

    test("gives the agent's model no passage of a sprint page, and streams none", async () => {
        const ask = async (person: 'reader' | 'developer') => {
            const answer = await (
                await as(person)
            ).get(v1(`agent?${new URLSearchParams({ q: 'lighthouse lamp wick brass' })}`), {
                headers: { Accept: 'text/event-stream' },
            });
            expect(answer.status()).toBe(200);
            const stream = await answer.text();
            const passages = stream
                .split('\n\n')
                .filter((frame) => frame.startsWith('event: passages'))
                .map((frame) => JSON.parse(frame.slice(frame.indexOf('data: ') + 6)) as unknown);
            const asked = (await (await fetch(`${STUB}/__last`)).json()) as {
                messages: { content: string }[];
            };
            const prompt = asked.messages.map((m) => m.content).join('\n');
            return { stream, passages, prompt };
        };
        const reader = await ask('reader');
        expect(reader.passages).not.toEqual([]);
        expect(sprintPagesIn(reader.passages)).toEqual([]);
        expect(reader.prompt).not.toMatch(SPRINT_WORDS);
        expect(sprintPagesNamedIn(reader.stream)).toEqual([]);
        const developer = await ask('developer');
        expect(sprintPagesIn(developer.passages)).not.toEqual([]);
        expect(developer.prompt).toMatch(SPRINT_WORDS);
        expect(sprintPagesNamedIn(developer.stream)).not.toEqual([]);
    });

    test("reads a knowledge page's image, and not a sprint page's", async () => {
        const image = async (person: Person, id: string) => {
            const people = await as(person);
            const page = (await json(await people.get(v1(`documents/${id}`)))) as {
                images: { address: string | null }[];
            };
            const address = page.images[0]?.address ?? '';
            expect(address, `${id} has an image`).toMatch(/\/images\/\d+$/);
            return address.replace(/^\/+/, '');
        };
        const reader = await as('reader');
        const knowledge = await reader.get(await image('reader', HELLO));
        expect(knowledge.status()).toBe(200);
        expect(await json(knowledge)).toMatchObject({ media_type: 'image/png' });
        const sprintImage = await image('developer', TASK);
        expect((await (await as('developer')).get(sprintImage)).status()).toBe(200);
        const refused = await reader.get(sprintImage);
        expect(refused.status()).toBe(404);
        expect(sprintPagesIn(await json(refused))).toEqual([]);
    });

    test('is the view the gateway names, whatever view the browser names', async () => {
        const reader = await as('reader');
        const read = await reader.get(v1(`documents/${TASK}`), {
            headers: { 'Compass-View': 'team', 'Compass-Secret': SECRET },
        });
        expect(read.status()).toBe(404);
    });
});

test.describe('compass.http behind the gateway', () => {
    test('refuses a request without the secret, or with another', async () => {
        const direct = await requests.newContext({ baseURL: `${COMPASS}/` });
        for (const headers of [
            { 'Compass-View': 'team', 'Compass-Subject': 'someone' },
            { 'Compass-View': 'team', 'Compass-Subject': 'someone', 'Compass-Secret': 'guess' },
            { 'Compass-View': 'team', 'Compass-Subject': 'someone', Host: 'localhost' },
        ]) {
            const read = await direct.get(v1(`documents/${TASK}`), { headers });
            expect(read.status()).toBe(403);
            expect(await json(read)).toMatchObject({ code: 'forbidden' });
        }
        const allowed = await direct.get(v1(`documents/${TASK}`), {
            headers: { 'Compass-View': 'team', 'Compass-Secret': SECRET },
        });
        expect(allowed.status()).toBe(200);
    });

    test('refuses a write without a subject', async () => {
        const direct = await requests.newContext({ baseURL: `${COMPASS}/` });
        for (const subject of [undefined, ' ']) {
            const write = await direct.post(v1('sync'), {
                headers: {
                    'Compass-View': 'team',
                    'Compass-Secret': SECRET,
                    ...(subject === undefined ? {} : { 'Compass-Subject': subject }),
                },
            });
            expect(write.status()).toBe(401);
            expect(await json(write)).toMatchObject({ code: 'no_subject' });
        }
    });

    test('refuses a view it does not declare', async () => {
        const direct = await requests.newContext({ baseURL: `${COMPASS}/` });
        const read = await direct.get(v1('documents'), {
            headers: { 'Compass-View': 'everything', 'Compass-Secret': SECRET },
        });
        expect(read.status()).toBe(401);
        expect(await json(read)).toMatchObject({ code: 'no_view' });
    });

    test("keeps ores.http's rule for a write on the session cookie", async () => {
        const developer = await as('developer');
        for (const [headers, message] of [
            [{ Origin: GATEWAY }, 'A session request must carry the X-Ores-Request header'],
            [{ 'X-Ores-Request': '1' }, 'A session request must carry an Origin'],
            [
                { 'X-Ores-Request': '1', Origin: 'https://evil.example' },
                'The Origin does not match this deployment',
            ],
        ] as const) {
            const write = await developer.post(v1('sync'), { headers });
            expect(write.status()).toBe(403);
            expect(await json(write)).toMatchObject({ code: 'forbidden', message });
        }
    });

    test("records the gateway's subject and actor on a write", async () => {
        const agent = await as('agent');
        const write = await agent.post(v1('sync'), {
            headers: { 'X-Ores-Request': '1', Origin: GATEWAY },
        });
        expect(write.status(), await write.text()).toBe(200);
    });
});

const WRITE = { 'X-Ores-Request': '1', Origin: GATEWAY };
const ONE_PIXEL_PNG =
    'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==';

interface Recorded {
    readonly run: number;
    readonly campaign: number;
    readonly attached: number;
    readonly step: number;
    readonly note: number;
    readonly image: string;
}

async function write(
    people: APIRequestContext,
    method: 'POST' | 'PUT' | 'PATCH' | 'DELETE',
    path: string,
    data?: unknown,
): Promise<APIResponse> {
    return people.fetch(path, { method, headers: WRITE, ...(data === undefined ? {} : { data }) });
}

async function recordARun(): Promise<Recorded> {
    const developer = await as('developer');
    const ok = async (answer: Promise<APIResponse>) => {
        const response = await answer;
        expect(response.status(), await response.text()).toBeLessThan(300);
        return response.status() === 204 ? {} : ((await json(response)) as Record<string, unknown>);
    };
    const started = await ok(write(developer, 'POST', v1('runs'), { scenario_id: SCENARIO }));
    const run = started['run'] as number;
    const campaign = started['campaign'] as number;
    const step = (started['steps'] as { ord: number }[])[0]?.ord ?? 0;
    await ok(
        write(developer, 'PUT', v1(`runs/${run}/steps/${step}`), {
            outcome: 'pass',
            notes: "the wickwright's match",
        }),
    );
    const attached = await ok(
        write(developer, 'POST', v1('attachments'), {
            run,
            step_ord: step,
            media_type: 'image/png',
            bytes: ONE_PIXEL_PNG,
            caption: "the wickwright's lamp",
        }),
    );
    const noted = await ok(
        write(developer, 'POST', v1(`campaigns/${campaign}/notes`), {
            scenario_id: SCENARIO,
            step_ord: step,
            kind: 'defect',
            text: 'The wickwright wants a longer match.',
        }),
    );
    const task = (await ok(developer.get(v1(`documents/${TASK}`)))) as {
        images: { address: string }[];
    };
    return {
        run,
        campaign,
        attached: attached['attached'] as number,
        step,
        note: noted['note'] as number,
        image: (task.images[0]?.address ?? '').replace(/^\/+/, ''),
    };
}

test.describe('a run of a scenario the knowledge view does not hold', () => {
    let recorded: Recorded;
    test.beforeAll(async () => {
        recorded = await recordARun();
    });

    const reads = (r: Recorded) => [
        {
            what: 'the scenario',
            path: v1(`scenarios/${SCENARIO}`),
            none: v1(`scenarios/${NO_SUCH_PAGE}`),
        },
        { what: 'the run', path: v1(`runs/${r.run}`), none: v1('runs/999999') },
        {
            what: "the campaign's notes",
            path: v1(`campaigns/${r.campaign}/notes`),
            none: v1('campaigns/999999/notes'),
        },
        {
            what: 'the screenshot',
            path: v1(`attachments/${r.attached}`),
            none: v1('attachments/999999'),
        },
    ];

    test('is read whole by the team view', async () => {
        const developer = await as('developer');
        for (const { what, path } of reads(recorded)) {
            const read = await developer.get(path);
            expect(read.status(), what).toBe(200);
        }
        const run = (await json(await developer.get(v1(`runs/${recorded.run}`)))) as {
            scenario_id: string;
            steps: { ord: number; notes: string | null }[];
        };
        expect(run.scenario_id).toBe(SCENARIO);
        expect(run.steps.find((s) => s.ord === recorded.step)?.notes).toMatch(SPRINT_WORDS);
    });

    test('is not there for the knowledge view, as one that never was', async () => {
        const reader = await as('reader');
        for (const { what, path, none } of reads(recorded)) {
            const read = await reader.get(path);
            const never = await reader.get(none);
            expect(read.status(), what).toBe(404);
            expect(never.status(), what).toBe(404);
            expect((await json(never)) as object, what).toMatchObject({ code: 'not_found' });
            expect((await json(read)) as object, what).toMatchObject({ code: 'not_found' });
            expect(sprintPagesIn(await json(read)), what).toEqual([]);
        }
    });

    test("refuses the knowledge view's writes to it, and leaves the run as it was", async () => {
        const reader = await as('reader');
        const r = recorded;
        const writes = [
            write(reader, 'POST', v1('runs'), { scenario_id: SCENARIO }),
            write(reader, 'PUT', v1(`runs/${r.run}/steps/${r.step}`), {
                outcome: 'fail',
                notes: 'x',
            }),
            write(reader, 'DELETE', v1(`runs/${r.run}/steps/${r.step}`)),
            write(reader, 'POST', v1(`runs/${r.run}/finish`)),
            write(reader, 'POST', v1('attachments'), {
                run: r.run,
                step_ord: r.step,
                media_type: 'image/png',
                bytes: ONE_PIXEL_PNG,
                caption: null,
            }),
            write(reader, 'POST', v1(`campaigns/${r.campaign}/notes`), {
                scenario_id: SCENARIO,
                step_ord: null,
                kind: 'defect',
                text: 'x',
            }),
            write(reader, 'PATCH', v1(`notes/${r.note}`), { reply: 'x' }),
        ];
        for (const answer of await Promise.all(writes)) {
            expect(answer.status(), `${answer.url()} ${await answer.text()}`).toBe(404);
            expect(sprintPagesIn(await json(answer))).toEqual([]);
        }
        const developer = await as('developer');
        const run = (await json(await developer.get(v1(`runs/${r.run}`)))) as {
            finished: unknown;
            steps: { ord: number; outcome: string | null }[];
            attachments: unknown[];
        };
        expect(run.finished).toBeNull();
        expect(run.steps.find((s) => s.ord === r.step)?.outcome).toBe('pass');
        expect(run.attachments).toHaveLength(1);
        const notes = (await json(await developer.get(v1(`campaigns/${r.campaign}/notes`)))) as {
            notes: { addressed: unknown }[];
        };
        expect(notes.notes.map((n) => n.addressed)).toEqual([null]);
    });

    test("through /mcp, the knowledge view's tools find no sprint page, and the team's do", async () => {
        const r = recorded;
        const developerHttp = await as('developer');
        const made = await write(developerHttp, 'POST', v1('agent/sessions'), { title: 'MCP' });
        expect(made.status(), await made.text()).toBe(200);
        const mcpSession = ((await json(made)) as { session: number }).session;
        const reads: Readonly<
            Record<
                string,
                {
                    args: object;
                    refusedAs?: string;
                    teamSees?: true;
                    aboutTheService?: true;
                    agentDetails?: true;
                }
            >
        > = {
            search_documents: { args: { q: 'lighthouse' }, teamSees: true },
            list_facets: {
                args: { q: '', keywords: ['owner'], properties: ['CUSTODIAN'] },
                teamSees: true,
            },
            list_documents: { args: {}, teamSees: true },
            get_document: { args: { id: TASK }, refusedAs: 'not_found', teamSees: true },
            get_document_image: {
                args: { id: TASK, link: Number(r.image.split('/').pop()) },
                refusedAs: 'not_found',
            },
            list_backlinks: { args: { id: MANUAL }, teamSees: true },
            get_graph: { args: {}, teamSees: true },
            get_sprint_state: { args: {}, refusedAs: 'unknown_sprint', teamSees: true },
            get_sprint_charts: { args: {}, refusedAs: 'unknown_sprint', teamSees: true },
            list_scenarios_to_test: { args: {}, refusedAs: 'unknown_sprint', teamSees: true },
            get_work_item: { args: { id: TASK }, refusedAs: 'not_found', teamSees: true },
            list_backlog: { args: {}, teamSees: true },
            get_scenario: { args: { id: SCENARIO }, refusedAs: 'not_found', teamSees: true },
            get_run: { args: { run: r.run }, refusedAs: 'not_found', teamSees: true },
            list_notes: { args: { campaign: r.campaign }, refusedAs: 'not_found', teamSees: true },
            get_attachment: {
                args: { attached: r.attached },
                refusedAs: 'not_found',
                teamSees: true,
            },
            list_environments: { args: {} },
            get_version: { args: {}, aboutTheService: true },
            get_agent: { args: {}, agentDetails: true },
            get_catalogue: { args: {}, aboutTheService: true },
            list_agent_sessions: { args: {} },
            get_agent_session: { args: { session: mcpSession }, refusedAs: 'not_found' },
        };
        const writes: Readonly<Record<string, object>> = {
            start_run: { scenario_id: SCENARIO },
            record_step_result: { run: r.run, step_ord: r.step, outcome: 'fail', notes: 'x' },
            clear_step_result: { run: r.run, step_ord: r.step },
            finish_run: { run: r.run },
            attach_screenshot: {
                run: r.run,
                step_ord: null,
                media_type: 'image/png',
                bytes: ONE_PIXEL_PNG,
                caption: null,
            },
            add_note: {
                campaign: r.campaign,
                scenario_id: SCENARIO,
                step_ord: null,
                kind: 'defect',
                text: 'x',
            },
            address_note: { note: r.note, reply: 'x' },
            create_agent_session: { title: 'MCP' },
            delete_agent_session: { session: 0 },
        };
        // A conversation belongs to no campaign, so the reader may make and
        // delete its own; the campaign writes are the ones scoped to it.
        const NO_CAMPAIGN = new Set(['create_agent_session', 'delete_agent_session']);
        const NOT_A_VIEWS_MATTER = new Set(['sync_environment']);
        const OF_EVERY_ENVIRONMENT = new Set([
            'list_environments',
            'get_version',
            'get_agent',
            'get_catalogue',
        ]);

        const reader = await mcp('reader');
        const developer = await mcp('developer');
        const listed = (await reader.ask('tools/list')) as {
            tools: { name: string; annotations: { readOnlyHint: boolean } }[];
        };
        const named = (readOnly: boolean) =>
            listed.tools
                .filter(
                    (t) =>
                        t.annotations.readOnlyHint === readOnly && !NOT_A_VIEWS_MATTER.has(t.name),
                )
                .map((t) => t.name)
                .sort();
        expect(named(true)).toEqual(Object.keys(reads).sort());
        expect(named(false)).toEqual(Object.keys(writes).sort());

        for (const [
            name,
            { args, refusedAs, teamSees, aboutTheService, agentDetails },
        ] of Object.entries(reads)) {
            const asked = OF_EVERY_ENVIRONMENT.has(name)
                ? args
                : { ...args, environment: ENVIRONMENT };
            const read = await reader.call(name, asked);
            const team = await developer.call(name, asked);
            expect(team.isError, `${name} ${JSON.stringify(team.answer)}`).toBe(false);
            if (agentDetails === true) {
                expect(read.answer, name).toMatchObject({ server: '', detail: '', start: '' });
                expect(team.answer, name).toMatchObject({
                    server: expect.stringMatching(/.+/),
                    start: expect.stringMatching(/.+/),
                });
                const readerAgent = read.answer as { model: unknown; health: unknown };
                const teamAgent = team.answer as { model: unknown; health: unknown };
                expect(readerAgent.model, name).toEqual(teamAgent.model);
                expect(readerAgent.health, name).toEqual(teamAgent.health);
                continue;
            }
            if (aboutTheService === true) {
                expect(read.answer, name).toEqual(team.answer);
                continue;
            }
            expect(read.isError, `${name} ${JSON.stringify(read.answer)}`).toBe(
                refusedAs !== undefined,
            );
            if (refusedAs !== undefined)
                expect(read.answer, name).toMatchObject({ code: refusedAs });
            expect(sprintPagesIn(read.answer), name).toEqual([]);
            if (teamSees === true)
                expect(
                    sprintPagesIn(team.answer),
                    `the team view sees them in ${name}`,
                ).not.toEqual([]);
        }
        for (const [name, args] of Object.entries(writes)) {
            if (NO_CAMPAIGN.has(name)) {
                continue;
            }
            const refused = await reader.call(name, { ...args, environment: ENVIRONMENT });
            expect(refused.isError, name).toBe(true);
            expect(refused.answer, name).toMatchObject({ code: 'not_found' });
        }
    });
});

async function mcp(person: Person) {
    const people = await as(person);
    let id = 0;
    let session = '';
    const post = async (method: string, params: object = {}) => {
        id += 1;
        const answer = await people.post('mcp', {
            headers: {
                ...WRITE,
                Accept: 'application/json, text/event-stream',
                ...(session === '' ? {} : { 'Mcp-Session-Id': session }),
            },
            data: { jsonrpc: '2.0', id, method, params },
        });
        expect(answer.status(), `${method} ${await answer.text()}`).toBe(200);
        session = answer.headers()['mcp-session-id'] ?? session;
        const body = (await json(answer)) as { result?: unknown; error?: unknown };
        expect(body.error, method).toBeUndefined();
        return body.result;
    };
    await post('initialize', {
        protocolVersion: '2025-06-18',
        capabilities: {},
        clientInfo: { name: 'gateway test' },
    });
    return {
        ask: post,
        call: async (name: string, args: object) => {
            const result = (await post('tools/call', { name, arguments: args })) as {
                isError: boolean;
                content: { text: string }[];
            };
            return {
                isError: result.isError,
                answer: JSON.parse(result.content[0]?.text ?? 'null') as unknown,
            };
        },
    };
}

test.describe("compass.web's pages, installed from their tarball, in a host shaped like ores.web", () => {
    test("open from the host's menu inside its shell, and know the environment", async ({
        page,
    }) => {
        await page.goto(`${GATEWAY}/sign-in?as=reader`);
        await page.goto(`${GATEWAY}/`);
        const menu = page.getByRole('navigation', { name: 'Areas' });
        await menu.getByRole('link', { name: 'Documentation' }).click();

        await expect(page).toHaveURL(`${GATEWAY}/compass/${ENVIRONMENT}/search`);
        await expect(page.getByTestId('host-shell')).toBeVisible();
        await expect(menu.getByRole('link', { name: 'Documentation' })).toHaveAttribute(
            'aria-current',
            'page',
        );
        await expect(page.getByRole('heading', { level: 1 })).toHaveText('Search');
        await expect(page.getByRole('combobox', { name: 'Environment' })).toHaveValue(ENVIRONMENT);
        await expect(page.getByTestId('last-sync')).toContainText('synced');
    });

    test("draw a document with the pages' own classes and look", async ({ page }) => {
        await page.goto(`${GATEWAY}/sign-in?as=reader`);
        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/docs/${MANUAL}`);
        const title = page.getByRole('heading', { level: 1 });
        await expect(title).toHaveText('The lamp manual');
        await expect(title).toHaveCSS('font-size', '24px');
        const section = page.getByTestId('document-body').getByRole('heading', { level: 2 });
        await expect(section).toContainText('Filling the lamp');
        await expect(section).toHaveCSS('font-size', '20px');
    });

    test('read through the prefix, send no caller header, and show the knowledge view', async ({
        page,
    }) => {
        const sent: Record<string, string>[] = [];
        page.on('request', (r) => {
            if (new URL(r.url()).pathname.startsWith('/api/compass/')) sent.push(r.headers());
        });
        await page.goto(`${GATEWAY}/sign-in?as=reader`);
        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/search?q=lighthouse`);
        await expect(page.getByTestId('result').first()).toBeVisible();
        await expect(page.getByTestId('result')).toHaveCount(2);
        await expect(page.locator('[data-kind="work_history"]')).toHaveCount(0);

        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/docs/${HELLO}`);
        const body = page.getByTestId('document-body');
        await expect(page.getByRole('heading', { level: 1 })).toHaveText('Hello');
        await expect(body.getByRole('link', { name: 'The lamp manual' })).toHaveAttribute(
            'href',
            `/compass/${ENVIRONMENT}/docs/${MANUAL}`,
        );
        await expect(body.locator('.org-unresolved', { hasText: 'Sprint 1' })).toBeVisible();

        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/docs/${TASK}`);
        await expect(page.getByRole('alert')).toContainText(`has no document ${TASK} in this view`);

        expect(sent.length).toBeGreaterThan(0);
        for (const headers of sent) {
            expect(
                Object.keys(headers).filter((n) => /^(compass-|authorization$)/.test(n)),
            ).toEqual([]);
            expect(headers['x-ores-request']).toBe('1');
        }
    });

    test("show the gateway's refusal and tell the host when no one is signed in", async ({
        page,
    }) => {
        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/search`);
        await expect(page.getByTestId('host-denied')).toContainText(
            'told of a 401 not-authenticated and would send you to sign in',
        );
        await expect(page.getByRole('alert')).toContainText(
            'A bearer token or a session cookie is required',
        );
    });

    test("show compass's refusal of a view it does not declare, and the host keeps the session", async ({
        page,
    }) => {
        await page.goto(`${GATEWAY}/sign-in?as=archivist`);
        const at = `${GATEWAY}/compass/${ENVIRONMENT}/search?q=lighthouse`;
        await page.goto(at);
        await expect(page.getByRole('alert')).toContainText(
            'The view archive is not one this service serves.',
        );
        await expect(page.getByTestId('host-denied')).toContainText(
            'told of a 401 no_view and leaves it to the page',
        );
        await expect(page.getByTestId('host-denied').getByRole('link')).toHaveCount(0);
        expect(page.url()).toBe(at);
    });
});

test.describe("the agent's conversations", () => {
    const sleep = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms));

    async function made(people: APIRequestContext, title?: string): Promise<number> {
        const answer = await write(
            people,
            'POST',
            v1('agent/sessions'),
            title === undefined ? {} : { title },
        );
        expect(answer.status(), await answer.text()).toBe(200);
        return ((await json(answer)) as { session: number }).session;
    }

    async function asked(
        people: APIRequestContext,
        session: number,
        question: string,
    ): Promise<void> {
        const answer = await write(people, 'POST', v1(`agent/sessions/${session}/ask`), {
            q: question,
        });
        expect(answer.status(), await answer.text()).toBe(200);
        await answer.text();
    }

    interface StoredTurn {
        readonly status: string;
        readonly retrieval: {
            readonly passages: readonly { readonly title: string; readonly path: string }[];
        };
    }

    /** The stored conversation once no turn still streams. */
    async function stored(
        people: APIRequestContext,
        session: number,
    ): Promise<{ readonly turns: readonly StoredTurn[] }> {
        for (let attempt = 0; attempt < 100; ++attempt) {
            const read = await people.get(v1(`agent/sessions/${session}`));
            expect(read.status(), await read.text()).toBe(200);
            const body = (await json(read)) as { readonly turns: readonly StoredTurn[] };
            if (body.turns.every((turn) => turn.status !== 'streaming')) {
                return body;
            }
            await sleep(100);
        }
        throw new Error('the turn did not settle');
    }

    test('belong to the view and subject that made them, and are no one else’s', async () => {
        const developer = await as('developer');
        const reader = await as('reader');
        const session = await made(developer);
        await asked(developer, session, 'lighthouse lamp wick brass');

        const read = await stored(developer, session);
        expect(read.turns[0]?.retrieval.passages.map((p) => p.title)).toContain(
            'Task: Light the lamp',
        );

        expect((await reader.get(v1(`agent/sessions/${session}`))).status()).toBe(404);
        const list = (await json(await reader.get(v1('agent/sessions')))) as {
            sessions: { session: number }[];
        };
        expect(list.sessions.map((s) => s.session)).not.toContain(session);
        expect(
            (await write(reader, 'DELETE', v1(`agent/sessions/${session}`))).status(),
        ).toBe(404);
        expect(
            (
                await write(reader, 'POST', v1(`agent/sessions/${session}/ask`), {
                    q: 'and why?',
                })
            ).status(),
        ).toBe(404);
    });

    test('from the knowledge view never name a sprint page, and follow the subject', async () => {
        const reader = await as('reader');
        const agent = await as('agent');
        const developer = await as('developer');
        const session = await made(reader);
        await asked(reader, session, 'lighthouse lamp wick brass');

        const transcript = JSON.stringify(await stored(reader, session));
        expect(transcript).not.toContain('Task: Light the lamp');
        expect(transcript).not.toContain('Sprint 1');

        // The same subject and view, through an agent acting for them, reads it.
        expect((await agent.get(v1(`agent/sessions/${session}`))).status()).toBe(200);
        // Another subject and view does not.
        expect((await developer.get(v1(`agent/sessions/${session}`))).status()).toBe(404);
    });

    test("ask with a POST only with the gateway's CSRF headers", async () => {
        const reader = await as('reader');
        const session = await made(reader);
        const path = v1(`agent/sessions/${session}/ask`);
        const withoutRequest = await reader.post(path, { data: { q: 'why?' } });
        expect(withoutRequest.status()).toBe(403);
        expect(await json(withoutRequest)).toMatchObject({
            message: 'A session request must carry the X-Ores-Request header',
        });
        const withoutOrigin = await reader.post(path, {
            headers: { 'X-Ores-Request': '1' },
            data: { q: 'why?' },
        });
        expect(withoutOrigin.status()).toBe(403);
        expect(await json(withoutOrigin)).toMatchObject({
            message: 'A session request must carry an Origin',
        });
    });

    test('is deleted by its owner, twice, and gone from the list', async () => {
        const reader = await as('reader');
        const session = await made(reader, 'To delete');
        expect(
            (await write(reader, 'DELETE', v1(`agent/sessions/${session}`))).status(),
        ).toBe(204);
        expect((await reader.get(v1(`agent/sessions/${session}`))).status()).toBe(404);
        expect(
            (await write(reader, 'DELETE', v1(`agent/sessions/${session}`))).status(),
        ).toBe(204);
        const list = (await json(await reader.get(v1('agent/sessions')))) as {
            sessions: { session: number }[];
        };
        expect(list.sessions.map((s) => s.session)).not.toContain(session);
    });
});
