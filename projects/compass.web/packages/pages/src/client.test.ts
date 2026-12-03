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

import { describe, expect, it } from 'vitest';
import { QueryClient } from '@tanstack/react-query';
import {
    CompassRequestError,
    createClient,
    retryable,
    UNREADABLE,
    type CompassClient,
} from './client.js';
import { environmentsQuery } from './environments.js';

/** GET /v1/environments as compass serve answered it on 2026-11-30. */
const answered = {
    environments: [
        { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:12:44Z', documents: 742 },
        {
            name: 'agent-a6b5022b8e99c1f0d',
            kind: 'worktree',
            synced_at: '2026-11-30T10:01:02Z',
            documents: 745,
        },
    ],
};

function answering(status: number, body: unknown, asked: string[] = []): typeof fetch {
    return (input) => {
        asked.push(String(input));
        return Promise.resolve(new Response(JSON.stringify(body), { status }));
    };
}

describe('the client', () => {
    it('reads the environments from the HTTP base it is given', async () => {
        const asked: string[] = [];
        const denied: CompassRequestError[] = [];
        const client = createClient(
            { httpBase: '/gateway/compass/', onDenied: (s) => denied.push(s) },
            answering(200, answered, asked),
        );
        const environments = await client.environments();
        expect(asked).toEqual(['/gateway/compass/v1/environments']);
        expect(environments.map((e) => e.name)).toEqual(['compass', 'agent-a6b5022b8e99c1f0d']);
        expect(denied).toEqual([]);
    });

    it("reads a document's image through the HTTP base, at the address compass.http gave", async () => {
        const asked: string[] = [];
        const client = createClient(
            { httpBase: '/gateway/compass/', onDenied: () => undefined },
            answering(200, { media_type: 'image/png', bytes: 'iVBORw0KGgo=' }, asked),
        );
        const image = await client.image('/v1/compass/documents/A-1/images/3');
        expect(asked).toEqual(['/gateway/compass/v1/compass/documents/A-1/images/3']);
        expect(image.media_type).toBe('image/png');
    });

    it('refuses an image answer whose media type is not an image', async () => {
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(200, { media_type: 'text/html', bytes: 'PHNjcmlwdD4=' }),
        );
        await expect(client.image('/v1/compass/documents/A-1/images/3')).rejects.toMatchObject({
            code: UNREADABLE,
        });
    });

    it('refuses an answer that is not the shape compass.http states', async () => {
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(200, { environments: [{ name: 'compass', documents: '742' }] }),
        );
        await expect(client.environments()).rejects.toMatchObject({
            status: 200,
            code: UNREADABLE,
        });
    });

    it.each([401, 403] as const)(
        'tells the host of a %i, then fails with compass.http reason',
        async (status) => {
            const denied: CompassRequestError[] = [];
            const client = createClient(
                { httpBase: '/', onDenied: (s) => denied.push(s) },
                answering(status, { code: 'forbidden', message: 'No secret.' }),
            );
            const failure = await client.environments().catch((e: unknown) => e);
            expect(denied).toEqual([failure]);
            expect(failure).toBeInstanceOf(CompassRequestError);
            expect(failure).toMatchObject({ status, code: 'forbidden', message: 'No secret.' });
        },
    );

    it.each([
        ['not-authenticated', 'A bearer token or a session cookie is required'],
        ['no_view', 'The view archive is not one this service serves.'],
        ['no_subject', 'The request names no subject in Compass-Subject.'],
    ])(
        'tells the host the code of a 401, %s, so only the session ending signs out',
        async (code, message) => {
            const denied: CompassRequestError[] = [];
            const client = createClient(
                { httpBase: '/', onDenied: (r) => denied.push(r) },
                answering(401, { code, message }),
            );
            await expect(client.environments()).rejects.toMatchObject({
                status: 401,
                code,
                message,
            });
            expect(denied.map((r) => [r.status, r.code])).toEqual([[401, code]]);
        },
    );

    it.each(['Compass-View', 'compass-secret', 'Authorization', 'COOKIE'])(
        'refuses a host that sets the caller header %s',
        (name) => {
            expect(() =>
                createClient(
                    {
                        httpBase: '/',
                        onDenied: () => undefined,
                        requestHeaders: { 'X-Ores-Request': '1', [name]: 'team' },
                    },
                    () => Promise.reject(new Error('asked')),
                ),
            ).toThrow(name);
        },
    );

    it('does not tell the host of a refusal that is not about the caller', async () => {
        const denied: CompassRequestError[] = [];
        const client = createClient(
            { httpBase: '/', onDenied: (s) => denied.push(s) },
            answering(500, { code: 'internal', message: 'The service could not answer.' }),
        );
        await expect(client.environments()).rejects.toMatchObject({ status: 500 });
        expect(denied).toEqual([]);
    });
});

describe('the environments query', () => {
    /** Runs the query against @p status and @p body, and counts what it asked. */
    async function run(status: number, body: unknown) {
        const asked: string[] = [];
        const denied: CompassRequestError[] = [];
        const client = createClient(
            { httpBase: '/', onDenied: (s) => denied.push(s) },
            answering(status, body, asked),
        );
        const failure = await new QueryClient()
            .fetchQuery({ ...environmentsQuery('/', client), retryDelay: 0 })
            .catch((e: unknown) => e);
        return { asked: asked.length, denied, failure };
    }

    it.each([401, 403, 404])('asks once when compass.http answers %i', async (status) => {
        const { asked, denied, failure } = await run(status, {
            code: 'forbidden',
            message: 'No.',
        });
        expect(asked).toBe(1);
        expect(denied.length).toBe(status === 404 ? 0 : 1);
        expect(failure).toBeInstanceOf(CompassRequestError);
    });

    it('asks once when the answer is not the shape compass.http states', async () => {
        const { asked, failure } = await run(200, { environments: [{ name: 'x' }] });
        expect(asked).toBe(1);
        expect(failure).toMatchObject({ code: UNREADABLE });
    });

    it('asks again, twice, when compass.http fails', async () => {
        const { asked } = await run(503, { code: 'internal', message: 'Down.' });
        expect(asked).toBe(3);
    });
});

describe('a failure', () => {
    it('is asked again only while it may pass', () => {
        const refused = new CompassRequestError(403, 'forbidden', 'No.');
        const unreadable = new CompassRequestError(200, UNREADABLE, 'Bad shape.');
        const down = new CompassRequestError(502, 'unexpected', 'Down.');
        const offline = new TypeError('Failed to fetch');
        expect(retryable(0, refused)).toBe(false);
        expect(retryable(0, unreadable)).toBe(false);
        expect([0, 1, 2].map((n) => retryable(n, down))).toEqual([true, true, false]);
        expect([0, 1, 2].map((n) => retryable(n, offline))).toEqual([true, true, false]);
    });
});

describe('every request of the client', () => {
    const oneCallPerMember: {
        readonly [K in keyof CompassClient]: (c: CompassClient) => Promise<unknown>;
    } = {
        agent: (c) => c.agent(),
        askAgent: async (c) => {
            for await (const event of c.askAgent('compass', 'how?', new AbortController().signal))
                void event;
        },
        askAgentSession: async (c) => {
            for await (const event of c.askAgentSession(
                'compass',
                7,
                'how?',
                new AbortController().signal,
            ))
                void event;
        },
        createAgentSession: (c) => c.createAgentSession('compass', 'Title'),
        listAgentSessions: (c) => c.listAgentSessions('compass'),
        getAgentSession: (c) => c.getAgentSession('compass', 7),
        deleteAgentSession: (c) => c.deleteAgentSession('compass', 7),
        environments: (c) => c.environments(),
        search: (c) =>
            c.search({
                environment: 'compass',
                q: 'lamp',
                filter: { tags: [] },
                limit: 20,
                offset: 0,
            }),
        facets: (c) => c.facets({ environment: 'compass', q: 'lamp', filter: { tags: [] } }),
        documents: (c) => c.documents({ environment: 'compass', limit: 20, offset: 0 }),
        document: (c) => c.document('compass', 'A-1'),
        backlinks: (c) => c.backlinks('compass', 'A-1'),
        image: (c) => c.image('/v1/compass/documents/A-1/images/3'),
        sprint: (c) => c.sprint('compass'),
        charts: (c) => c.charts('compass'),
        testing: (c) => c.testing('compass'),
        workItem: (c) => c.workItem('compass', 'A-1'),
        backlog: (c) => c.backlog('compass'),
        graph: (c) => c.graph('compass', { id: 'A-1', hops: 2 }),
        scenario: (c) => c.scenario('compass', 'A-1'),
        run: (c) => c.run('compass', 1),
        attachment: (c) => c.attachment('/v1/compass/attachments/ab'),
        notes: (c) => c.notes('compass', 1),
        startRun: (c) => c.startRun('compass', 'A-1'),
        recordStep: (c) => c.recordStep('compass', 1, 1, 'pass', null),
        clearStep: (c) => c.clearStep('compass', 1, 1),
        finishRun: (c) => c.finishRun('compass', 1),
        attach: (c) =>
            c.attach('compass', {
                run: 1,
                step_ord: null,
                media_type: 'image/png',
                bytes: 'iVBORw0KGgo=',
                caption: null,
            }),
        addNote: (c) =>
            c.addNote('compass', 1, { scenario_id: 'A-1', step_ord: null, kind: 'bug', text: 'x' }),
    };

    it.each(Object.keys(oneCallPerMember) as (keyof CompassClient)[])(
        '%s asks under the HTTP base, with no credentials and no caller header of its own',
        async (member) => {
            const asked: { url: string; init: RequestInit | undefined }[] = [];
            const client = createClient(
                {
                    httpBase: '/api/compass/',
                    onDenied: () => undefined,
                    requestHeaders: { 'X-Ores-Request': '1' },
                },
                (input, init) => {
                    asked.push({ url: String(input), init });
                    return Promise.resolve(
                        new Response(
                            JSON.stringify({ code: 'not-authenticated', message: 'No.' }),
                            {
                                status: 401,
                            },
                        ),
                    );
                },
            );
            await oneCallPerMember[member](client).catch(() => undefined);
            expect(asked).toHaveLength(1);
            const [{ url, init }] = asked as [(typeof asked)[number]];
            expect(url.startsWith('/api/compass/v1/')).toBe(true);
            expect(init?.credentials).toBeUndefined();
            const headers = new Headers(init?.headers);
            const names = [...headers.keys()];
            expect(names.filter((n) => /^(compass-|authorization$|cookie$)/.test(n))).toEqual([]);
            expect(headers.get('x-ores-request')).toBe('1');
        },
    );
});

describe("the agent's conversations", () => {
    const storedTurn = {
        id: 1,
        ord: 1,
        question: 'What does the log record?',
        asked_at: '2026-12-02T10:00:00Z',
        retrieval: { queries: ['log'], passages: [], retrieval_ms: 3 },
        answer: 'The weather [1].',
        thought: 'The log names the weather.',
        status: 'done',
        done: {
            cited: [1],
            dropped: [],
            first_token_ms: 10,
            total_ms: 20,
            prompt_tokens: 30,
            generated_tokens: 4,
            tokens_per_second: 5,
            finish_reason: 'stop',
            context_tokens: 65536,
            history_budget: 24000,
            history_turns: 1,
            history_bytes: 42,
            dropped_turns: 2,
        },
        failure: null,
    };
    const storedSession = {
        session: 7,
        environment: 'compass',
        title: 'The log',
        created_at: '2026-12-02T09:00:00Z',
        updated_at: '2026-12-02T10:00:01Z',
        turns: [
            storedTurn,
            {
                id: 2,
                ord: 2,
                question: 'And why?',
                asked_at: '2026-12-02T10:01:00Z',
                retrieval: { queries: [], passages: [], retrieval_ms: 1 },
                answer: '',
                thought: '',
                status: 'cut',
                done: null,
                failure: null,
            },
        ],
    };

    it('creates a conversation with an empty body when it gives no title', async () => {
        const asked: { url: string; init: RequestInit | undefined }[] = [];
        const client = createClient({ httpBase: '/', onDenied: () => undefined }, (input, init) => {
            asked.push({ url: String(input), init });
            return Promise.resolve(
                new Response(JSON.stringify({ session: 7, created_at: 'at' }), {
                    status: 200,
                }),
            );
        });
        await expect(client.createAgentSession('compass')).resolves.toEqual({
            session: 7,
            created_at: 'at',
        });
        expect(asked[0]?.url).toBe('/v1/compass/agent/sessions');
        expect(asked[0]?.init?.method).toBe('POST');
        expect(asked[0]?.init?.body).toBe('{}');
    });

    it("lists the caller's conversations with the page asked for", async () => {
        const asked: string[] = [];
        const client = createClient({ httpBase: '/', onDenied: () => undefined }, (input) => {
            asked.push(String(input));
            return Promise.resolve(
                new Response(
                    JSON.stringify({
                        sessions: [
                            {
                                session: 7,
                                title: 'The log',
                                created_at: 'a',
                                updated_at: 'b',
                                turns: 2,
                            },
                        ],
                    }),
                    { status: 200 },
                ),
            );
        });
        await expect(client.listAgentSessions('compass', 10, 5)).resolves.toEqual([
            { session: 7, title: 'The log', created_at: 'a', updated_at: 'b', turns: 2 },
        ]);
        expect(asked).toEqual(['/v1/compass/agent/sessions?limit=10&offset=5']);
    });

    it('reads a conversation with the stored events of each turn', async () => {
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(200, storedSession),
        );
        const session = await client.getAgentSession('compass', 7);
        expect(session.turns[0]?.retrieval.retrieval_ms).toBe(3);
        expect(session.turns[0]?.done?.cited).toEqual([1]);
        expect(session.turns[1]?.status).toBe('cut');
        expect(session.turns[1]?.done).toBeNull();
    });

    it('restores an answer stored before answers carried the context', async () => {
        const old = {
            ...storedSession,
            turns: [
                {
                    ...storedTurn,
                    done: {
                        cited: [1],
                        dropped: [],
                        first_token_ms: 10,
                        total_ms: 20,
                        prompt_tokens: 30,
                        generated_tokens: 4,
                        tokens_per_second: 5,
                        finish_reason: 'stop',
                    },
                },
            ],
        };
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(200, old),
        );
        const session = await client.getAgentSession('compass', 7);
        expect(session.turns[0]?.done?.context_tokens).toBe(0);
        expect(session.turns[0]?.done?.dropped_turns).toBe(0);
    });

    it('asks in a conversation with a POST whose body holds the question', async () => {
        const asked: { url: string; init: RequestInit | undefined }[] = [];
        const client = createClient({ httpBase: '/', onDenied: () => undefined }, (input, init) => {
            asked.push({ url: String(input), init });
            return Promise.resolve(
                new Response(
                    'event: thought\ndata: {"text":"The log names the weather."}\n\n' +
                        'event: token\ndata: {"text":"The weather"}\n\n' +
                        'event: done\ndata: {"cited":[1],"dropped":[],"first_token_ms":1,' +
                        '"total_ms":2,"prompt_tokens":3,"generated_tokens":4,' +
                        '"tokens_per_second":5,"finish_reason":"stop",' +
                        '"context_tokens":65536,"history_budget":24000,' +
                        '"history_turns":1,"history_bytes":42,"dropped_turns":0}\n\n',
                    { status: 200 },
                ),
            );
        });
        const events = [];
        for await (const event of client.askAgentSession(
            'compass',
            7,
            'and why?',
            new AbortController().signal,
        )) {
            events.push(event.event);
        }
        expect(asked[0]?.url).toBe('/v1/compass/agent/sessions/7/ask');
        expect(asked[0]?.init?.method).toBe('POST');
        expect(asked[0]?.init?.body).toBe('{"q":"and why?"}');
        expect(events).toEqual(['thought', 'token', 'done']);
    });

    it('surfaces a 404 for a conversation of another caller as the refusal it is', async () => {
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(404, { code: 'not_found', message: 'No such conversation.' }),
        );
        await expect(client.getAgentSession('compass', 7)).rejects.toMatchObject({
            status: 404,
            code: 'not_found',
        });
    });
});
