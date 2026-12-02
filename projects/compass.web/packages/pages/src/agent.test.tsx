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

// @vitest-environment jsdom

import { QueryClient, QueryClientProvider } from '@tanstack/react-query';
import { act, StrictMode, type ReactNode } from 'react';
import { createRoot, type Root } from 'react-dom/client';
import { renderToStaticMarkup } from 'react-dom/server';
import { createMemoryRouter, RouterProvider } from 'react-router';
import { afterEach, beforeAll, describe, expect, it, vi } from 'vitest';
import {
    answerBlocks,
    citedPassage,
    clipQuestion,
    contextUsageOf,
    conversationReducer,
    sources,
    statusText,
    stillStreaming,
    turnsOf,
    UNFINISHED_MS,
    type Turn,
} from './agent.js';
import { AgentPanel, AgentScreen, SessionsPanel, TurnView } from './AgentPanel.js';
import {
    createClient,
    createFrameReader,
    type AgentEvent,
    type AgentStatus,
    type CompassInputs,
    type DoneEvent,
    type GetAgentSessionResponse,
    type Passage,
} from './client.js';
import { CompassPagesProvider } from './context.js';
import { agentStatusKey } from './conversation.js';
import { enFlat } from './i18n/en.js';
import { createTranslator } from './i18n/translate.js';

const english = createTranslator('en', enFlat, enFlat);

const hello: Passage = {
    number: 1,
    org_id: 'HELLO-1',
    title: 'Hello',
    type: 'knowledge',
    path: 'doc/hello.org',
    heading_path: ['The log'],
    anchor: 'the-log',
    kind: 'knowledge',
};

const lamp: Passage = {
    number: 2,
    org_id: 'TASK-1',
    title: 'Task: Light the lamp',
    type: 'task',
    path: 'doc/agile/task_light_the_lamp.org',
    heading_path: ['Goal'],
    anchor: 'goal',
    kind: 'work_history',
};

const done: DoneEvent = {
    cited: [1],
    dropped: [7],
    first_token_ms: 14000,
    total_ms: 20000,
    prompt_tokens: 600,
    generated_tokens: 40,
    tokens_per_second: 4.9,
    finish_reason: 'stop',
    context_tokens: 65536,
    history_budget: 24000,
    history_turns: 2,
    history_bytes: 317,
    dropped_turns: 3,
};

const asked: Turn = {
    id: 1,
    environment: 'compass',
    question: "What does the keeper's log record?",
    asked: 0,
    retrieval: null,
    text: '',
    thought: '',
    end: null,
};

function play(...events: AgentEvent[]): Turn {
    return events.reduce<readonly Turn[]>(
        (turns, event) => conversationReducer(turns, { type: 'event', id: 1, event }),
        [asked],
    )[0] as Turn;
}

const passages = (...given: Passage[]): AgentEvent => ({
    event: 'passages',
    data: { queries: ['keeper log'], passages: given, retrieval_ms: 12 },
});
const token = (text: string): AgentEvent => ({ event: 'token', data: { text } });
const thought = (text: string): AgentEvent => ({ event: 'thought', data: { text } });

describe('the frame reader', () => {
    it('reads a frame split across reads, at any byte', () => {
        const read = createFrameReader();
        const wire = 'event: token\ndata: {"text":"The keeper"}\n\nevent: done\ndata: {}\n\n';
        const frames = [...wire].flatMap((char) => read(char));
        expect(frames).toEqual([
            { event: 'token', data: '{"text":"The keeper"}' },
            { event: 'done', data: '{}' },
        ]);
    });

    it('reads frames whose lines end in \\r\\n, even when a read ends between \\r and \\n', () => {
        const read = createFrameReader();
        expect(read('event: token\r\ndata: {"text":"a"}\r')).toEqual([]);
        expect(read('\n\r')).toEqual([]);
        expect(read('\nevent: token\r\ndata: {"text":"b"}\r\n\r\n')).toEqual([
            { event: 'token', data: '{"text":"a"}' },
            { event: 'token', data: '{"text":"b"}' },
        ]);
    });

    it('holds a frame until its blank line, and skips comments', () => {
        const read = createFrameReader();
        expect(read(': keep-alive\n\nevent: token\ndata: {"text":"x"}\n')).toEqual([]);
        expect(read('\n')).toEqual([{ event: 'token', data: '{"text":"x"}' }]);
    });
});

function streaming(
    status: number,
    pieces: readonly string[],
    contentType = 'text/event-stream',
): typeof fetch {
    return () => {
        const bytes = new TextEncoder();
        const body = new ReadableStream<Uint8Array>({
            start(controller) {
                for (const piece of pieces) {
                    controller.enqueue(bytes.encode(piece));
                }
                controller.close();
            },
        });
        return Promise.resolve(
            new Response(body, { status, headers: { 'Content-Type': contentType } }),
        );
    };
}

async function collect(fetchImpl: typeof fetch): Promise<AgentEvent[]> {
    const client = createClient({ httpBase: '/', onDenied: () => undefined }, fetchImpl);
    const events: AgentEvent[] = [];
    for await (const event of client.askAgent('compass', 'q', new AbortController().signal)) {
        events.push(event);
    }
    return events;
}

describe("the client's agent stream", () => {
    it('parses each event the route sends, in order, and skips one it does not know', async () => {
        const events = await collect(
            streaming(200, [
                `event: passages\ndata: ${JSON.stringify(passages(hello).data)}\n\n`,
                'event: token\ndata: {"text":"The keeper"}\n\nevent: heartbeat\ndata: {}\n\n',
                `event: done\ndata: ${JSON.stringify(done).slice(0, 20)}`,
                `${JSON.stringify(done).slice(20)}\n\n`,
            ]),
        );
        expect(events.map((e) => e.event)).toEqual(['passages', 'token', 'done']);
        expect(events[2]).toEqual({ event: 'done', data: done });
    });

    it('parses a failure', async () => {
        const failure = {
            code: 'not_running',
            message: 'llama-server is not running at 127.0.0.1:8081.',
        };
        expect(
            await collect(streaming(200, [`event: failure\ndata: ${JSON.stringify(failure)}\n\n`])),
        ).toEqual([{ event: 'failure', data: failure }]);
    });

    it('refuses an event that is not the shape compass.http states', async () => {
        await expect(
            collect(streaming(200, ['event: done\ndata: {"cited":"all"}\n\n'])),
        ).rejects.toMatchObject({ code: 'unreadable' });
        await expect(
            collect(streaming(200, ['event: token\ndata: {not json\n\n'])),
        ).rejects.toMatchObject({
            code: 'unreadable',
        });
    });

    it("throws compass.http's refusal", async () => {
        await expect(
            collect(
                streaming(
                    400,
                    ['{"code":"invalid","message":"A question is 1 to 500 characters."}'],
                    'application/json',
                ),
            ),
        ).rejects.toMatchObject({
            status: 400,
            code: 'invalid',
            message: 'A question is 1 to 500 characters.',
        });
    });

    it('asks the environment its question in the address', async () => {
        const seen: string[] = [];
        const client = createClient(
            { httpBase: '/gateway/', onDenied: () => undefined },
            (input) => {
                seen.push(String(input));
                return streaming(200, [])(input);
            },
        );
        for await (const event of client.askAgent(
            'a b',
            'how & why?',
            new AbortController().signal,
        )) {
            expect(event).toBeUndefined();
        }
        expect(seen).toEqual(['/gateway/v1/a%20b/agent?q=how+%26+why%3F']);
    });
});

describe('a turn of the conversation', () => {
    it('streams the answer token by token', () => {
        const turn = play(passages(hello), token('The keeper'), token("'s log"));
        expect(turn.text).toBe("The keeper's log");
        expect(turn.end).toBeNull();
    });

    it('ignores events after it ended, as a superseded answer sends', () => {
        const turns = conversationReducer([asked], {
            type: 'end',
            id: 1,
            end: { kind: 'stopped' },
        });
        const after = conversationReducer(turns, { type: 'event', id: 1, event: token('late') });
        expect(after[0]?.text).toBe('');
    });

    it('lists as sources only the passages the answer cites', () => {
        const turn = play(passages(hello, lamp), token('[1]'), { event: 'done', data: done });
        expect(sources(turn)).toEqual([hello]);
    });
});

describe('a question', () => {
    it('is cut at 500 characters, counted as compass.http counts them', () => {
        expect(clipQuestion('short')).toBe('short');
        expect(clipQuestion('é'.repeat(501))).toBe('é'.repeat(500));
        const astral = '𝒳'.repeat(500);
        expect(astral.length).toBe(1000);
        expect(clipQuestion(astral)).toBe(astral);
        expect(clipQuestion(`${astral}a`)).toBe(astral);
    });
});

describe('a citation', () => {
    it('while streaming, names any passage given, and no number past them', () => {
        const turn = play(passages(hello, lamp));
        expect(citedPassage(turn, 2)).toEqual(lamp);
        expect(citedPassage(turn, 3)).toBeUndefined();
        expect(citedPassage(turn, 0)).toBeUndefined();
    });

    it('once done, is dropped when the agent dropped it', () => {
        const turn = play(passages(hello), { event: 'done', data: { ...done, dropped: [1, 7] } });
        expect(citedPassage(turn, 1)).toBeUndefined();
        expect(citedPassage(turn, 7)).toBeUndefined();
    });

    it('splits a group into one chip a number', () => {
        expect(answerBlocks('The log [1, 7] and **oil** `x`.')).toEqual([
            {
                kind: 'paragraph',
                lines: [
                    [
                        { kind: 'text', text: 'The log ' },
                        { kind: 'cite', number: 1 },
                        { kind: 'cite', number: 7 },
                        { kind: 'text', text: ' and ' },
                        { kind: 'strong', text: 'oil' },
                        { kind: 'text', text: ' ' },
                        { kind: 'code', text: 'x' },
                        { kind: 'text', text: '.' },
                    ],
                ],
            },
        ]);
    });

    it('leaves a citation still arriving as text', () => {
        expect(answerBlocks('The log [1')).toEqual([
            { kind: 'paragraph', lines: [[{ kind: 'text', text: 'The log [1' }]] },
        ]);
    });

    it('reads lists and paragraphs', () => {
        const blocks = answerBlocks(
            'It records:\n- the weather [1]\n- the ships\n\n1. one\n2. two',
        );
        expect(blocks.map((b) => b.kind)).toEqual(['paragraph', 'list', 'list']);
        expect(blocks[1]).toMatchObject({ ordered: false });
        expect(blocks[2]).toMatchObject({ ordered: true });
    });
});

describe('the status line', () => {
    it('says it searches compass, with the seconds, until the passages arrive', () => {
        expect(statusText(asked, 1234, english)).toBe('Searching compass · 1.2 s');
        expect(statusText(asked, 14_600, english)).toBe('Searching compass · 15 s');
    });

    it('then says how many sections it reads', () => {
        expect(statusText(play(passages(hello, lamp)), 3000, english)).toBe(
            'Reading 2 sections · 3.0 s',
        );
        expect(statusText(play(passages(hello)), 3000, english)).toBe('Reading 1 section · 3.0 s');
    });

    it('says no document matched when the agent gave the model none', () => {
        expect(statusText(play(passages()), 2000, english)).toBe(
            'No document matched; asking the model anyway · 2.0 s',
        );
    });

    it('says it writes from the first token, then how long the answer took', () => {
        expect(statusText(play(passages(hello), token('The')), 30_000, english)).toBe('Writing');
        expect(
            statusText(
                play(passages(hello), token('The'), { event: 'done', data: done }),
                0,
                english,
            ),
        ).toBe('Answered in 20 s');
    });

    it('says it thinks while only the reasoning has arrived', () => {
        expect(statusText(play(passages(hello), thought('I think')), 3000, english)).toBe(
            'Thinking · 3.0 s',
        );
        expect(
            statusText(play(passages(hello), thought('I think'), token('The')), 3000, english),
        ).toBe('Writing');
    });

    it('is gone once the answer failed, which says why instead', () => {
        const failed = play(passages(hello), {
            event: 'failure',
            data: { code: 'not_running', message: 'not running' },
        });
        expect(statusText(failed, 0, english)).toBeNull();
    });

    it("writes the seconds in the person's language", () => {
        const french = createTranslator('fr', enFlat, enFlat);
        expect(statusText(asked, 1234, french)).toBe('Searching compass · 1,2 s');
    });
});

const inputs: CompassInputs = {
    httpBase: '/',
    linkTo: (place) =>
        'document' in place
            ? `/${place.environment}/docs/${place.document}#${place.anchor ?? ''}`
            : `/${place.environment}/${place.screen ?? ''}`,
    onDenied: () => undefined,
};

function draw(element: ReactNode, status?: AgentStatus): string {
    const queries = new QueryClient();
    if (status !== undefined) {
        queries.setQueryData(agentStatusKey(inputs.httpBase), status);
    }
    const router = createMemoryRouter([{ path: '*', element }]);
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

function drawPanel(status: AgentStatus): string {
    return draw(<AgentPanel environment="compass" />, status);
}

function chips(turn: Turn): string[] {
    const html = draw(<TurnView turn={turn} />);
    return [...html.matchAll(/<(a|s|span)[^>]*data-testid="cite"[^>]*>(\d+)</g)].map(
        ([tag, name, n]) => {
            const state = /data-state="(\w+)"/.exec(tag)?.[1];
            const href = /href="([^"]*)"/.exec(tag)?.[1];
            return `${name} ${state} ${n}${href === undefined ? '' : ` ${href}`}`;
        },
    );
}

describe('the chips of an answer', () => {
    it('while streaming, link a number given to its section, and strike one past the passages', () => {
        expect(chips(play(passages(hello), token('The log [1] and the lamp [7]')))).toEqual([
            'a given 1 /compass/docs/HELLO-1#the-log',
            's dropped 7',
        ]);
    });

    it('once done, strike the numbers the agent dropped, here and in no source', () => {
        const turn = play(passages(hello), token('The log [1, 7].'), {
            event: 'done',
            data: done,
        });
        const html = draw(<TurnView turn={turn} />);
        expect(chips(turn)).toEqual([
            'a given 1 /compass/docs/HELLO-1#the-log',
            's dropped 7',
            'a given 1 /compass/docs/HELLO-1#the-log',
        ]);
        expect(html).toContain(enFlat['agent.dropped'].replace('{number}', '7'));
        expect(html.match(/data-testid="agent-source"/g)).toHaveLength(1);
        expect(html).toContain('first token after 14 s');
    });

    it('say the answer cites nothing when it cites nothing', () => {
        const turn = play(passages(), token('No compass document matched.'), {
            event: 'done',
            data: { ...done, cited: [], dropped: [] },
        });
        const html = draw(<TurnView turn={turn} />);
        expect(chips(turn)).toEqual([]);
        expect(html).toContain(enFlat['agent.noSources']);
    });
});

describe('the model thinking', () => {
    it('shows the reasoning in a collapsed element, summarised while it thinks', () => {
        const live = play(passages(hello), thought('I check the log.'));
        const liveHtml = draw(<TurnView turn={live} />);
        expect(liveHtml).toContain('data-testid="agent-thinking"');
        expect(liveHtml).toContain('data-live');
        expect(liveHtml).toContain(enFlat['agent.thinking']);
        expect(liveHtml).toContain('I check the log.');
        expect(liveHtml).not.toContain(' open=');

        const doneTurn = play(passages(hello), thought('I check the log.'), token('The log.'));
        const doneHtml = draw(<TurnView turn={doneTurn} />);
        expect(doneHtml).toContain('I check the log.');
        expect(doneHtml).not.toContain(enFlat['agent.thinking']);
    });

    it('measures the context from the last answered turn, dropped turns included', () => {
        const turn = play(passages(hello), thought('I check.'), token('The log [1].'), {
            event: 'done',
            data: done,
        });
        expect(contextUsageOf([turn])).toEqual({
            context_tokens: 65536,
            prompt_tokens: 600,
            generated_tokens: 40,
            used_tokens: 640,
            left_tokens: 64896,
            history_budget: 24000,
            history_turns: 2,
            history_bytes: 317,
            dropped_turns: 3,
        });
        expect(contextUsageOf([asked])).toBeNull();
    });

    it('shows the context indicator with its window, use and dropped turns', () => {
        const html = draw(<SessionsPanel environment="compass" />, status);
        expect(html).toContain('data-testid="agent-context"');
        expect(html).toContain('65,536 token window');
        expect(html).toContain(enFlat['agent.context.none']);
        expect(html).toContain(enFlat['agent.context.measure']);
    });

    it('writes the history count into the plural message', () => {
        expect(english.plural('agent.context.history', 2, { used: '10', budget: '20' })).toBe(
            'History kept 2 turns, 10 of 20 bytes.',
        );
        expect(english.plural('agent.context.history', 1, { used: '10', budget: '20' })).toBe(
            'History kept 1 turn, 10 of 20 bytes.',
        );
    });
});

const status: AgentStatus = {
    model: 'Qwen2.5-7B-Instruct-Q4_K_M.gguf',
    server: '127.0.0.1:8081',
    health: 'ready',
    detail: '',
    start: 'llama-server --model qwen.gguf --host 127.0.0.1 --port 8081',
    context_tokens: 65536,
};

describe('the agent initial question', () => {
    const asked: string[] = [];

    // The status route answers ready; the agent route answers with one token
    // and a done event, so the panel settles.
    const answerWire =
        `event: token\ndata: ${JSON.stringify({ text: 'The keeper' })}\n\n` +
        `event: done\ndata: ${JSON.stringify({ ...done, cited: [], dropped: [] })}\n\n`;

    const asks: { readonly url: string; readonly body: string }[] = [];

    // The panel opens a conversation and asks the question in it, so AI mode's
    // question is stored like any other. The status route answers ready; the
    // sessions routes list nothing and make one; the ask streams one token
    // and a done event, so the panel settles.
    const fakeFetch: typeof fetch = (input, init) => {
        const url = String(input);
        if (url.endsWith('/agent')) {
            return Promise.resolve(new Response(JSON.stringify(status)));
        }
        if (url.includes('/agent/sessions?')) {
            asked.push(url);
            return Promise.resolve(new Response(JSON.stringify({ sessions: [] })));
        }
        if (url.endsWith('/agent/sessions')) {
            asked.push(url);
            return Promise.resolve(
                new Response(JSON.stringify({ session: 1, created_at: '2026-12-02T10:00:00Z' })),
            );
        }
        if (url.endsWith('/ask')) {
            asks.push({ url, body: String(init?.body ?? '') });
            return Promise.resolve(
                new Response(answerWire, { headers: { 'Content-Type': 'text/event-stream' } }),
            );
        }
        return Promise.resolve(
            new Response(
                JSON.stringify({
                    session: 1,
                    environment: 'compass',
                    title: '',
                    created_at: '2026-12-02T10:00:00Z',
                    updated_at: '2026-12-02T10:00:00Z',
                    turns: [],
                }),
            ),
        );
    };

    interface Mounted {
        readonly root: Root;
        readonly container: HTMLElement;
        readonly router: ReturnType<typeof createMemoryRouter>;
    }

    async function mount(address: string): Promise<Mounted> {
        const queries = new QueryClient();
        const router = createMemoryRouter(
            [{ path: '*', element: <AgentScreen environment="compass" /> }],
            { initialEntries: [address] },
        );
        const container = document.createElement('div');
        document.body.append(container);
        const root = createRoot(container);
        await act(async () => {
            root.render(
                <StrictMode>
                    <QueryClientProvider client={queries}>
                        <CompassPagesProvider inputs={inputs}>
                            <RouterProvider router={router} />
                        </CompassPagesProvider>
                    </QueryClientProvider>
                </StrictMode>,
            );
        });
        await act(async () => {
            await new Promise((resolve) => {
                setTimeout(resolve, 50);
            });
        });
        return { root, container, router };
    }

    async function unmount(mounted: Mounted): Promise<void> {
        await act(async () => {
            mounted.root.unmount();
        });
        mounted.container.remove();
    }

    beforeAll(() => {
        (
            globalThis as typeof globalThis & { IS_REACT_ACT_ENVIRONMENT: boolean }
        ).IS_REACT_ACT_ENVIRONMENT = true;
        Element.prototype.scrollIntoView = () => undefined;
    });

    afterEach(() => {
        asked.length = 0;
        asks.length = 0;
        vi.unstubAllGlobals();
    });

    it('asks the question the address names, once, in a conversation it opens', async () => {
        vi.stubGlobal('fetch', fakeFetch);
        const mounted = await mount('/?q=What+does+the+log+say%3F');
        expect(asked).toContain('/v1/compass/agent/sessions');
        expect(asks.map((a) => a.url)).toEqual(['/v1/compass/agent/sessions/1/ask']);
        expect(JSON.parse(asks[0]?.body ?? '{}')).toEqual({ q: 'What does the log say?' });
        expect(mounted.container.textContent).toContain('What does the log say?');
        expect(mounted.container.textContent).toContain('The keeper');

        await act(async () => {
            await mounted.router.navigate('/?q=Another+question');
        });
        expect(asks).toHaveLength(1);
        await unmount(mounted);
    });

    it('asks nothing when the address names no question', async () => {
        vi.stubGlobal('fetch', fakeFetch);
        const mounted = await mount('/agent');
        expect(asks).toEqual([]);
        expect(asked).not.toContain('/v1/compass/agent/sessions');
        expect(mounted.container.textContent).toContain(enFlat['agent.home']);
        await unmount(mounted);
    });

    it('cuts the question to the 500 characters compass.http takes', async () => {
        vi.stubGlobal('fetch', fakeFetch);
        const mounted = await mount(`/?q=${'a'.repeat(501)}`);
        expect(JSON.parse(asks[0]?.body ?? '{}')).toEqual({ q: 'a'.repeat(500) });
        await unmount(mounted);
    });
});

describe('the agent panel', () => {
    it('names the model and says it is ready', () => {
        const html = drawPanel(status);
        expect(html).toContain('Qwen2.5-7B-Instruct-Q4_K_M.gguf');
        expect(html).toContain('data-health="ready"');
        expect(html).toContain(enFlat['agent.question']);
    });

    it('says llama-server is not running and shows how to start it', () => {
        const html = drawPanel({ ...status, health: 'not_running' });
        expect(html).toContain('llama-server is not running at 127.0.0.1:8081. Start it with:');
        expect(html).toContain('llama-server --model qwen.gguf --host 127.0.0.1 --port 8081');
    });

    it('names no server and no command to a caller compass.http tells neither', () => {
        const untold = { ...status, server: '', detail: '', start: '' };
        const down = drawPanel({ ...untold, health: 'not_running' });
        expect(down).toContain(enFlat['agent.notRunningUnnamed']);
        expect(down).not.toContain('data-testid="agent-start"');
        expect(down).not.toContain('llama-server');
        expect(drawPanel({ ...untold, health: 'loading' })).toContain(
            enFlat['agent.loadingUnnamed'],
        );
        expect(drawPanel({ ...untold, health: 'failing' })).toContain(
            enFlat['agent.failingUnnamed'],
        );
        expect(drawPanel({ ...untold, health: 'ready' })).not.toContain('agent-health-detail');
    });

    it('says the model is loading, and shows why llama-server fails', () => {
        expect(drawPanel({ ...status, health: 'loading' })).toContain(
            'llama-server at 127.0.0.1:8081 is loading the model.',
        );
        expect(drawPanel({ ...status, health: 'failing', detail: 'out of memory' })).toContain(
            'llama-server at 127.0.0.1:8081 is failing: out of memory',
        );
    });

    it('shows the conversations and the controls that make or delete one', () => {
        const html = drawPanel(status);
        expect(html).toContain(enFlat['agent.sessions.label']);
        expect(html).toContain(enFlat['agent.sessions.create']);
        expect(html).toContain(enFlat['agent.sessions.delete']);
        expect(html).toContain('data-testid="agent-sessions"');
    });
});

const storedSession: GetAgentSessionResponse = {
    session: 7,
    environment: 'compass',
    title: 'The log',
    created_at: '2026-12-02T09:00:00Z',
    updated_at: '2026-12-02T10:00:01Z',
    turns: [
        {
            id: 1,
            ord: 1,
            question: 'Done?',
            asked_at: '2026-12-02T10:00:00Z',
            retrieval: { queries: [], passages: [], retrieval_ms: 1 },
            answer: 'A [1].',
            thought: 'I thought about it.',
            status: 'done',
            done,
            failure: null,
        },
        {
            id: 2,
            ord: 2,
            question: 'Failed?',
            asked_at: '2026-12-02T10:00:01Z',
            retrieval: { queries: [], passages: [], retrieval_ms: 1 },
            thought: '',
            answer: '',
            status: 'failed',
            done: null,
            failure: { code: 'not_running', message: 'not running' },
        },
        {
            id: 3,
            ord: 3,
            question: 'Stopped?',
            asked_at: '2026-12-02T10:00:02Z',
            retrieval: { queries: [], passages: [], retrieval_ms: 1 },
            thought: '',
            answer: 'Half',
            status: 'stopped',
            done: null,
            failure: null,
        },
        {
            id: 4,
            ord: 4,
            question: 'Cut?',
            asked_at: '2026-12-02T10:00:03Z',
            retrieval: { queries: [], passages: [], retrieval_ms: 1 },
            thought: '',
            answer: '',
            status: 'cut',
            done: null,
            failure: null,
        },
        {
            id: 5,
            ord: 5,
            question: 'Streaming?',
            asked_at: new Date().toISOString(),
            retrieval: { queries: [], passages: [], retrieval_ms: 1 },
            thought: '',
            answer: 'Half',
            status: 'streaming',
            done: null,
            failure: null,
        },
    ],
};

describe('a restored conversation', () => {
    it('rebuilds each turn from the stored events and status', () => {
        const turns = turnsOf(storedSession);
        expect(turns.map((turn) => turn.end?.kind)).toEqual([
            'done',
            'failure',
            'stopped',
            'cut',
            'cut',
        ]);
        expect(turns[0]?.retrieval?.retrieval_ms).toBe(1);
        expect(turns[0]?.thought).toBe('I thought about it.');
        expect(turns[0]?.end).toEqual({ kind: 'done', done });
        expect(turns[1]?.end).toEqual({
            kind: 'failure',
            failure: { code: 'not_running', message: 'not running' },
        });
        expect(turns[2]?.text).toBe('Half');
        expect(turns[0]?.asked).toBe(Date.parse('2026-12-02T10:00:00Z'));
        expect(turns[0]?.environment).toBe('compass');
        expect(turns[0]?.id).toBe(1);
    });

    it('replaces the turns rather than appending them, so a StrictMode double restore is one copy', () => {
        const restored = conversationReducer([asked], {
            type: 'restore',
            turns: turnsOf(storedSession),
        });
        expect(restored).toHaveLength(5);
        const twice = conversationReducer(restored, {
            type: 'restore',
            turns: turnsOf(storedSession),
        });
        expect(twice).toHaveLength(5);
        expect(twice).toEqual(restored);
    });

    it('polls a streaming turn until it settles or is too old to be alive', () => {
        const fresh = storedSession.turns[4]!;
        expect(stillStreaming(fresh)).toBe(true);
        expect(stillStreaming(fresh, Date.parse(fresh.asked_at) + UNFINISHED_MS + 1)).toBe(false);
        expect(stillStreaming(storedSession.turns[0]!)).toBe(false);
    });
});
