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

import { z } from 'zod';
import type { ScreenKey } from './screens.js';

/**
 * compass.http's answers, as zod schemas of the JSON its operation models
 * generate. Every response is parsed here, so a page holds only what passed.
 */
export const environmentSchema = z.object({
    name: z.string().min(1),
    kind: z.enum(['worktree', 'branch', 'release']),
    synced_at: z.string(),
    documents: z.number().int().nonnegative(),
});

export const environmentsSchema = z.object({
    environments: z.array(environmentSchema),
});

/** A refusal: a code a page can act on and a sentence it can show. */
export const refusalSchema = z.object({
    code: z.string(),
    message: z.string(),
});

export type Environment = z.infer<typeof environmentSchema>;

/**
 * Whether a hit is the history of the work (a page under doc/agile/) or the
 * knowledge base (every other page), as compass.http ranks and labels it.
 */
export const HIT_KINDS = ['knowledge', 'work_history'] as const;

export const searchHitSchema = z.object({
    org_id: z.string(),
    title: z.string(),
    type: z.string(),
    description: z.string(),
    path: z.string(),
    heading_path: z.array(z.string()),
    anchor: z.string(),
    snippet: z.string(),
    rank: z.number(),
    kind: z.enum(HIT_KINDS),
});

export const searchResponseSchema = z.object({
    hits: z.array(searchHitSchema),
    total: z.number().int().nonnegative(),
    synced_at: z.string(),
});

const facetCountSchema = z.object({
    value: z.string(),
    label: z.string(),
    count: z.number().int().nonnegative(),
});

export const facetsResponseSchema = z.object({
    documents: z.number().int().nonnegative(),
    types: z.array(facetCountSchema),
    tags: z.array(facetCountSchema),
    states: z.array(facetCountSchema),
    sprints: z.array(facetCountSchema),
    levels: z.array(facetCountSchema),
    audiences: z.array(facetCountSchema),
});

export const documentSummarySchema = z.object({
    org_id: z.string(),
    title: z.string(),
    type: z.string(),
    description: z.string(),
    path: z.string(),
    tags: z.array(z.string()),
    updated: z.string(),
    excerpt: z.string(),
    state: z.string(),
    sprint: z.string(),
    owner: z.string(),
    created: z.string(),
    found_by: z.string(),
    answered: z.boolean(),
});

/** The document a link opens, as compass.http resolved it under the caller's view. */
const linkTargetSchema = z.object({
    org_id: z.string(),
    anchor: z.string(),
    title: z.string(),
});

/**
 * A document read for a reader that renders its org: the org source and what
 * only the server knows, each heading's stored anchor in document order, each
 * id:, file: and proj: link with its target (null when the view holds none)
 * and each image with its address (null when there is no such file).
 */
export const documentResponseSchema = z.object({
    document: documentSummarySchema,
    body: z.string(),
    anchors: z.array(z.string()),
    links: z.array(z.object({ written: z.string(), target: linkTargetSchema.nullable() })),
    images: z.array(z.object({ written: z.string(), address: z.string().nullable() })),
    synced_at: z.string(),
});

export const listDocumentsResponseSchema = z.object({
    documents: z.array(documentSummarySchema),
    total: z.number().int().nonnegative(),
    synced_at: z.string(),
});

export const backlinksResponseSchema = z.object({
    backlinks: z.array(
        z.object({
            document: documentSummarySchema,
            anchor: z.string(),
            text: z.string(),
            headings: z.array(z.object({ title: z.string(), anchor: z.string() })),
            excerpt: z.string(),
        }),
    ),
    synced_at: z.string(),
});

/** An image a document shows: its media type and its bytes as base64. */
export const imageResponseSchema = z.object({
    media_type: z.string().regex(/^image\//),
    bytes: z.string(),
});

/** A sprint as its page states it; a date is empty when the page has none. */
export const sprintSummarySchema = z.object({
    org_id: z.string(),
    title: z.string(),
    state: z.string(),
    start_date: z.string(),
    end_date: z.string(),
});

/**
 * A story or a task as its page states it, with the dates of its row in its
 * parent's table: a story's in its sprint's, a task's in its story's.
 */
export const workItemSchema = z.object({
    org_id: z.string(),
    title: z.string(),
    state: z.string(),
    path: z.string(),
    branch: z.string(),
    pr: z.string(),
    blocked_on: z.string(),
    start_date: z.string(),
    end_date: z.string(),
});

const storyStateSchema = z.object({
    story: workItemSchema,
    tasks: z.array(workItemSchema),
});

export const sprintStateResponseSchema = z.object({
    sprint: sprintSummarySchema,
    stories: z.array(storyStateSchema),
    synced_at: z.string(),
});

/** A story or a task with its story's tasks and the sprint its story names, if any. */
export const workItemResponseSchema = z.object({
    sprint: sprintSummarySchema.nullable(),
    story: storyStateSchema,
    synced_at: z.string(),
});

/** Whether a scenario needs testing, from its latest finished run in the environment. */
export const SCENARIO_STATES = ['untested', 'failed', 'passed', 'changed'] as const;

const scenarioStatusSchema = z.object({
    org_id: z.string(),
    title: z.string(),
    path: z.string(),
    task_id: z.string(),
    state: z.enum(SCENARIO_STATES),
    latest_run: z
        .object({
            id: z.number().int(),
            tester: z.string(),
            finished_at: z.string(),
            outcome: z.enum(['passed', 'failed', 'blocked']),
            current_definition: z.boolean(),
        })
        .nullable(),
    open_notes: z.number().int().nonnegative(),
});

export const testingResponseSchema = z.object({
    sprint: sprintSummarySchema,
    stories: z.array(
        z.object({
            org_id: z.string(),
            title: z.string(),
            state: z.string(),
            path: z.string(),
            campaign: z.number().int().nullable(),
            open_notes: z.number().int().nonnegative(),
            scenarios: z.array(scenarioStatusSchema),
        }),
    ),
    synced_at: z.string(),
});

/** The product backlog's buckets, in compass.http's order, each present when empty. */
export const backlogResponseSchema = z.object({
    buckets: z.array(
        z.object({
            name: z.string(),
            items: z.array(
                z.object({
                    org_id: z.string(),
                    title: z.string(),
                    type: z.string(),
                    description: z.string(),
                    path: z.string(),
                    updated: z.string(),
                    tasks: z.number().int().nonnegative(),
                }),
            ),
        }),
    ),
    synced_at: z.string(),
});

const count = z.number().int().nonnegative();

/** Where a story's * Tasks table and its task pages disagree, so a chart leaves the task out. */
export const DISAGREEMENT_KINDS = [
    'row_without_document',
    'document_without_row',
    'done_without_end_date',
    'done_before_start',
    'row_state_differs',
] as const;

/**
 * A sprint's four charts as compass.http computed them when asked: stories
 * done in every sprint, tasks done against the scope, tasks done each day
 * and tasks by state, with each task the two sources disagree on.
 */
export const sprintChartsResponseSchema = z.object({
    sprint: sprintSummarySchema,
    today: z.string(),
    velocity: z.array(z.object({ org_id: z.string(), title: z.string(), done: count })),
    burnup: z.array(z.object({ date: z.string(), done: count })),
    scope: count,
    per_day: z.array(z.object({ date: z.string(), day: count, done: count, future: z.boolean() })),
    per_day_truncated: z.boolean(),
    by_state: z.array(z.object({ state: z.string(), count })),
    disagreements: z.array(
        z.object({
            kind: z.enum(DISAGREEMENT_KINDS),
            story_id: z.string(),
            story: z.string(),
            task_id: z.string(),
            task: z.string(),
            row_state: z.string(),
            document_state: z.string(),
        }),
    ),
    synced_at: z.string(),
});

const graphNodeSchema = z.object({
    id: z.string(),
    title: z.string(),
    type: z.string(),
    state: z.string().nullable(),
    tags: z.array(z.string()),
    path: z.string(),
    broken_links: count,
    x: z.number().nullish(),
    y: z.number().nullish(),
});

/**
 * An environment's link graph under the caller's view, or the part of it
 * within some hops of one document: its best-linked documents up to the
 * asked limit, `total` of them before the limit, and one edge for the id:
 * links from one answered document to another, by the documents' indices.
 * The layout is answered only to a view that sees every document; a
 * document is laid out exactly when it has a position.
 */
export const graphResponseSchema = z
    .object({
        nodes: z.array(graphNodeSchema),
        edges: z.array(z.object({ source: count, target: count, links: count })),
        total: count,
        truncated: z.boolean(),
        layout: z
            .object({ iterations: count, settled: z.boolean(), laid_out_at: z.string() })
            .nullish(),
    })
    .refine(
        (g) =>
            g.edges.every(
                (e) =>
                    e.source < g.nodes.length && e.target < g.nodes.length && e.source !== e.target,
            ),
        { message: 'an edge names a document the graph does not hold' },
    )
    .refine((g) => g.total >= g.nodes.length && g.truncated === g.total > g.nodes.length, {
        message: 'the total and truncated disagree with the documents answered',
    });

export const AGENT_HEALTHS = ['ready', 'loading', 'not_running', 'failing'] as const;

/**
 * `GET /v1/agent`: the model and its health, and, for whoever runs the
 * service, the llama-server it runs on, what it said and how to start it;
 * for anyone else those three are empty.
 */
export const agentStatusSchema = z.object({
    model: z.string(),
    server: z.string(),
    health: z.enum(AGENT_HEALTHS),
    detail: z.string(),
    start: z.string(),
    context_tokens: count,
});

export const passageSchema = z.object({
    number: z.number().int().positive(),
    org_id: z.string(),
    title: z.string(),
    type: z.string(),
    path: z.string(),
    heading_path: z.array(z.string()),
    anchor: z.string(),
    kind: z.enum(HIT_KINDS),
});

export const passagesEventSchema = z.object({
    queries: z.array(z.string()),
    passages: z.array(passageSchema),
    retrieval_ms: count,
});

export const tokenEventSchema = z.object({ text: z.string() });

/** The model's reasoning, as llama-server streams it before the answer. */
export const thoughtEventSchema = z.object({ text: z.string() });

export const doneEventSchema = z.object({
    cited: z.array(z.number().int()),
    dropped: z.array(z.number().int()),
    first_token_ms: count,
    total_ms: count,
    prompt_tokens: count,
    generated_tokens: count,
    tokens_per_second: z.number().nonnegative(),
    finish_reason: z.string(),
    // A turn stored before compass measured the context has no context
    // fields; they read as zero and the panel shows no meter for it.
    context_tokens: count.default(0),
    history_budget: count.default(0),
    history_turns: count.default(0),
    history_bytes: count.default(0),
    dropped_turns: count.default(0),
});

export const failureEventSchema = z.object({
    code: z.string(),
    message: z.string(),
});

/** An event of an answer, by the name its server-sent frame gives it. */
export const agentEventSchema = z.discriminatedUnion('event', [
    z.object({ event: z.literal('passages'), data: passagesEventSchema }),
    z.object({ event: z.literal('thought'), data: thoughtEventSchema }),
    z.object({ event: z.literal('token'), data: tokenEventSchema }),
    z.object({ event: z.literal('done'), data: doneEventSchema }),
    z.object({ event: z.literal('failure'), data: failureEventSchema }),
]);

export const AGENT_EVENTS: readonly string[] = agentEventSchema.options.map(
    (option) => option.shape.event.value,
);

export type AgentHealth = (typeof AGENT_HEALTHS)[number];
export type AgentStatus = z.infer<typeof agentStatusSchema>;
export type Passage = z.infer<typeof passageSchema>;
export type PassagesEvent = z.infer<typeof passagesEventSchema>;
export type DoneEvent = z.infer<typeof doneEventSchema>;
export type FailureEvent = z.infer<typeof failureEventSchema>;
export type AgentEvent = z.infer<typeof agentEventSchema>;

/** How a stored exchange ended, as agent.agent_turn.status holds it. */
export const AGENT_TURN_STATUSES = ['streaming', 'done', 'failed', 'stopped', 'cut'] as const;
export const agentTurnStatusSchema = z.enum(AGENT_TURN_STATUSES);

/** One conversation in the caller's list. */
export const agentSessionSummarySchema = z.object({
    session: z.number().int(),
    title: z.string(),
    created_at: z.string(),
    updated_at: z.string(),
    turns: count,
});

export const listAgentSessionsResponseSchema = z.object({
    sessions: z.array(agentSessionSummarySchema),
});

export const createAgentSessionResponseSchema = z.object({
    session: z.number().int(),
    created_at: z.string(),
});

/**
 * One stored exchange: the question, the passages event the stream sent, the
 * answer as stored, and the event that settled it.
 */
export const agentTurnSchema = z.object({
    id: z.number().int(),
    ord: z.number().int(),
    question: z.string(),
    asked_at: z.string(),
    retrieval: passagesEventSchema,
    answer: z.string(),
    thought: z.string(),
    status: agentTurnStatusSchema,
    done: doneEventSchema.nullable(),
    failure: failureEventSchema.nullable(),
});

export const getAgentSessionResponseSchema = z.object({
    session: z.number().int(),
    environment: z.string(),
    title: z.string(),
    created_at: z.string(),
    updated_at: z.string(),
    turns: z.array(agentTurnSchema),
});

export type AgentTurnStatus = z.infer<typeof agentTurnStatusSchema>;
export type AgentSessionSummary = z.infer<typeof agentSessionSummarySchema>;
export type AgentTurn = z.infer<typeof agentTurnSchema>;
export type GetAgentSessionResponse = z.infer<typeof getAgentSessionResponseSchema>;
export type CreateAgentSessionResponse = z.infer<typeof createAgentSessionResponseSchema>;

export interface SseFrame {
    readonly event: string;
    readonly data: string;
}

function frameOf(block: string): SseFrame | undefined {
    let event = 'message';
    const data: string[] = [];
    for (const line of block.split('\n')) {
        if (line === '' || line.startsWith(':')) {
            continue;
        }
        const colon = line.indexOf(':');
        const field = colon < 0 ? line : line.slice(0, colon);
        const value = colon < 0 ? '' : line.slice(colon + 1).replace(/^ /, '');
        if (field === 'event') {
            event = value;
        } else if (field === 'data') {
            data.push(value);
        }
    }
    return data.length === 0 ? undefined : { event, data: data.join('\n') };
}

/**
 * Splits text read in arbitrary pieces into server-sent frames. A frame ends
 * at a blank line; lines end in `\n`, `\r\n` or `\r`, so a `\r` that ends a
 * piece waits for the next one in case a `\n` follows it.
 */
export function createFrameReader(): (piece: string) => SseFrame[] {
    let pending = '';
    return (piece) => {
        let text = pending + piece;
        const held = text.endsWith('\r') ? '\r' : '';
        text = text.slice(0, text.length - held.length).replace(/\r\n?/g, '\n');
        const blocks = text.split('\n\n');
        pending = (blocks.pop() ?? '') + held;
        return blocks.map(frameOf).filter((frame) => frame !== undefined);
    };
}

/** What a tester records for a step, as compass.http's run routes take it. */
export const STEP_OUTCOMES = ['pass', 'fail', 'blocked', 'skipped'] as const;
export const RUN_OUTCOMES = ['passed', 'failed', 'blocked'] as const;

const runFinishSchema = z.object({ at: z.string(), outcome: z.enum(RUN_OUTCOMES) });

const runAttachmentSchema = z.object({
    attached: z.number().int(),
    step_ord: z.number().int().nullable(),
    media_type: z.string(),
    caption: z.string().nullable(),
    attachment: z.string(),
    address: z.string(),
});

/** A run, finished or not, with each step of its definition and what was recorded. */
export const runResponseSchema = z.object({
    id: z.number().int(),
    campaign: z.number().int(),
    scenario_id: z.string(),
    tester: z.string(),
    definition: z.string(),
    started_at: z.string(),
    finished: runFinishSchema.nullable(),
    steps: z.array(
        z.object({
            ord: z.number().int(),
            title: z.string(),
            body: z.string(),
            outcome: z.enum(STEP_OUTCOMES).nullable(),
            notes: z.string().nullable(),
        }),
    ),
    attachments: z.array(runAttachmentSchema),
});

/** A scenario with its story, task, target, step count, state and every run, newest first. */
export const scenarioResponseSchema = z.object({
    org_id: z.string(),
    title: z.string(),
    path: z.string(),
    story_id: z.string(),
    story_title: z.string(),
    task_id: z.string(),
    target: z.string(),
    steps: count,
    state: z.enum(SCENARIO_STATES),
    campaign: z.number().int().nullable(),
    open_notes: count,
    runs: z.array(
        z.object({
            id: z.number().int(),
            tester: z.string(),
            started_at: z.string(),
            finished: runFinishSchema.nullable(),
            current_definition: z.boolean(),
        }),
    ),
    synced_at: z.string(),
});

/** An attached screenshot: its media type, caption and bytes as base64. */
export const attachmentResponseSchema = z.object({
    media_type: z.string().regex(/^image\//),
    caption: z.string().nullable(),
    bytes: z.string(),
});

/** A campaign's notes, oldest first, and the kinds a new one may take. */
export const notesResponseSchema = z.object({
    notes: z.array(
        z.object({
            id: z.number().int(),
            scenario_id: z.string().nullable(),
            step_ord: z.number().int().nullable(),
            kind: z.string(),
            text: z.string(),
            author: z.string(),
            created_at: z.string(),
            addressed: z
                .object({ by: z.string(), at: z.string(), reply: z.string().nullable() })
                .nullable(),
        }),
    ),
    kinds: z.array(z.string()),
});

export const startRunResponseSchema = z.object({
    run: z.number().int(),
    campaign: z.number().int(),
    definition: z.string(),
    scenario_hash: z.string(),
    started_at: z.string(),
    steps: z.array(z.object({ ord: z.number().int(), title: z.string(), body: z.string() })),
});

export const finishRunResponseSchema = runFinishSchema
    .omit({ at: true })
    .extend({ finished_at: z.string() });

export const attachResponseSchema = z.object({
    attached: z.number().int(),
    attachment: z.string(),
});

export const addNoteResponseSchema = z.object({ note: z.number().int() });

export type StepOutcome = (typeof STEP_OUTCOMES)[number];
export type RunOutcome = (typeof RUN_OUTCOMES)[number];
export type RunResponse = z.infer<typeof runResponseSchema>;
export type RunAttachment = RunResponse['attachments'][number];
export type ScenarioResponse = z.infer<typeof scenarioResponseSchema>;
export type ScenarioRun = ScenarioResponse['runs'][number];
export type AttachmentResponse = z.infer<typeof attachmentResponseSchema>;
export type NotesResponse = z.infer<typeof notesResponseSchema>;
export type CampaignNote = NotesResponse['notes'][number];
export type StartRunResponse = z.infer<typeof startRunResponseSchema>;
export type FinishRunResponse = z.infer<typeof finishRunResponseSchema>;

/** A screenshot to attach to a run, at one of its steps or to the run as a whole. */
export interface Screenshot {
    readonly run: number;
    readonly step_ord: number | null;
    readonly media_type: string;
    /** The image's bytes as base64. */
    readonly bytes: string;
    readonly caption: string | null;
}

export type GraphResponse = z.infer<typeof graphResponseSchema>;
export type GraphNode = GraphResponse['nodes'][number];

/** What a graph request asks: the part around one document, and the most documents. */
export interface GraphQuery {
    readonly around?: { readonly id: string; readonly hops: number };
    readonly limit?: number;
}
export type SprintSummary = z.infer<typeof sprintSummarySchema>;
export type SprintChartsResponse = z.infer<typeof sprintChartsResponseSchema>;
export type Disagreement = SprintChartsResponse['disagreements'][number];
export type WorkItem = z.infer<typeof workItemSchema>;
export type StoryState = z.infer<typeof storyStateSchema>;
export type SprintStateResponse = z.infer<typeof sprintStateResponseSchema>;
export type WorkItemResponse = z.infer<typeof workItemResponseSchema>;
export type ScenarioStatus = z.infer<typeof scenarioStatusSchema>;
export type TestingResponse = z.infer<typeof testingResponseSchema>;
export type StoryTesting = TestingResponse['stories'][number];
export type BacklogResponse = z.infer<typeof backlogResponseSchema>;
export type SearchHit = z.infer<typeof searchHitSchema>;
export type HitKind = SearchHit['kind'];
export type SearchResponse = z.infer<typeof searchResponseSchema>;
export type FacetCount = z.infer<typeof facetCountSchema>;
export type FacetsResponse = z.infer<typeof facetsResponseSchema>;
export type DocumentSummary = z.infer<typeof documentSummarySchema>;
export type LinkTarget = z.infer<typeof linkTargetSchema>;
export type DocumentResponse = z.infer<typeof documentResponseSchema>;
export type ListDocumentsResponse = z.infer<typeof listDocumentsResponseSchema>;
export type Backlink = z.infer<typeof backlinksResponseSchema>['backlinks'][number];
export type ImageResponse = z.infer<typeof imageResponseSchema>;

/** The document filters a search and its facets take, as compass.http names them. */
export interface SearchFilter {
    readonly type?: string;
    readonly tags: readonly string[];
    readonly state?: string;
    readonly sprint?: string;
    readonly level?: string;
    readonly audience?: string;
}

/** A search of an environment: the query, its filters and the page of hits asked for. */
export interface SearchQuery {
    readonly environment: string;
    readonly q: string;
    readonly filter: SearchFilter;
    readonly limit: number;
    readonly offset: number;
}

/**
 * Where a page is: an environment, a screen of it once one is chosen, on the
 * documents screen a document by its :ID: and the anchor of a heading, on
 * the sprint and testing screens a sprint other than the present one, by its
 * :ID:, and on the testing screen a scenario by its :ID:, with the view of it
 * and the run it shows.
 */
export type Place =
    | { readonly environment: string; readonly screen?: ScreenKey }
    | {
          readonly environment: string;
          readonly screen: 'agent';
          readonly session: number;
      }
    | {
          readonly environment: string;
          readonly screen: 'documents';
          readonly document: string;
          readonly anchor?: string;
      }
    | {
          readonly environment: string;
          readonly screen: 'sprint' | 'testing';
          readonly sprint: string;
      }
    | {
          readonly environment: string;
          readonly screen: 'testing';
          readonly scenario: string;
          readonly tab?: ScenarioTab;
          readonly run?: number;
      };

/** The views of a scenario's page: its runner, a run's report and its story's and task's pages. */
export const SCENARIO_TABS = ['steps', 'report', 'story', 'task'] as const;
export type ScenarioTab = (typeof SCENARIO_TABS)[number];

/**
 * What the host gives the pages. On its own, compass.web is served by
 * compass.http and asks it at `/`; inside ORE Studio, ores.web mounts the pages
 * and they ask through ores.http's prefix, on ores.web's session.
 */
export interface CompassInputs {
    /** Where compass.http's routes are, ending in a slash: `/`, or a gateway's prefix. */
    readonly httpBase: string;
    /** The address in the host of a place, for links and navigation. */
    readonly linkTo: (place: Place) => string;
    /**
     * Called with the refusal of a 401 or a 403, from compass.http or the
     * gateway in front of it. Its code tells them apart: a gateway's
     * `not-authenticated` or `session-expired` means the session is over, while
     * compass.http's own `no_view` or `no_subject` does not, and the page shows
     * its message.
     */
    readonly onDenied: (refusal: CompassRequestError) => void;
    /**
     * Headers the host's gateway asks of every request, such as ores.http's
     * X-Ores-Request, which it requires of a write on its session cookie. A
     * caller header (`Compass-*`, `Authorization`, `Cookie`) is the gateway's
     * to set, and `createClient` throws on one.
     */
    readonly requestHeaders?: Readonly<Record<string, string>>;
}

/** The code of a failure whose answer was not the shape compass.http states. */
export const UNREADABLE = 'unreadable';

/** How many times a query asks again after a failure that may pass. */
const RETRIES = 2;

/**
 * Whether a query that failed @p failures times with @p error asks again. A
 * network failure or a 5xx may pass; a refusal or an answer compass.web
 * cannot read will not, so asking again only delays saying so.
 */
export function retryable(failures: number, error: Error): boolean {
    if (error instanceof CompassRequestError && (error.status < 500 || error.code === UNREADABLE)) {
        return false;
    }
    return failures < RETRIES;
}

export class CompassRequestError extends Error {
    readonly status: number;
    readonly code: string;

    constructor(status: number, code: string, message: string) {
        super(message);
        this.name = 'CompassRequestError';
        this.status = status;
        this.code = code;
    }
}

export interface CompassClient {
    /** The compass agent's model, its llama-server's health and how to start it. */
    readonly agent: () => Promise<AgentStatus>;
    /**
     * Asks the compass agent @p question about @p environment's documents: the
     * events of its answer as they arrive, until it is done or failed or
     * @p signal abandons it. A refusal or an event not the shape compass.http
     * states throws.
     */
    readonly askAgent: (
        environment: string,
        question: string,
        signal: AbortSignal,
    ) => AsyncIterable<AgentEvent>;
    /** Makes a conversation in @p environment, titled when @p title is given. */
    readonly createAgentSession: (
        environment: string,
        title?: string,
    ) => Promise<CreateAgentSessionResponse>;
    /** The caller's conversations in @p environment, most recently changed first. */
    readonly listAgentSessions: (
        environment: string,
        limit?: number,
        offset?: number,
    ) => Promise<AgentSessionSummary[]>;
    /** A conversation and its exchanges, or a 404 when this caller does not own it. */
    readonly getAgentSession: (
        environment: string,
        session: number,
    ) => Promise<GetAgentSessionResponse>;
    readonly deleteAgentSession: (environment: string, session: number) => Promise<void>;
    /**
     * Asks @p question in conversation @p session, as the stateless ask does:
     * the same events, yielded as they arrive.
     */
    readonly askAgentSession: (
        environment: string,
        session: number,
        question: string,
        signal: AbortSignal,
    ) => AsyncIterable<AgentEvent>;
    readonly environments: () => Promise<Environment[]>;
    /** A search; @p signal abandons it, as when a newer keystroke supersedes it. */
    readonly search: (query: SearchQuery, signal?: AbortSignal) => Promise<SearchResponse>;
    readonly facets: (
        query: Omit<SearchQuery, 'limit' | 'offset'>,
        signal?: AbortSignal,
    ) => Promise<FacetsResponse>;
    /** A page of an environment's documents, by path, of one type or of all. */
    readonly documents: (
        query: {
            readonly environment: string;
            readonly type?: string;
            readonly owner_field?: string;
            readonly found_by_field?: string;
            readonly answered_heading?: string;
            readonly limit: number;
            readonly offset: number;
        },
        signal?: AbortSignal,
    ) => Promise<ListDocumentsResponse>;
    readonly document: (environment: string, id: string) => Promise<DocumentResponse>;
    readonly backlinks: (environment: string, id: string) => Promise<Backlink[]>;
    /** The image at @p address, a path of compass.http as a document's `images` names it. */
    readonly image: (address: string) => Promise<ImageResponse>;
    /** A sprint's stories and their tasks: the one @p sprint names, else the present one. */
    readonly sprint: (environment: string, sprint?: string) => Promise<SprintStateResponse>;
    /** A sprint's four charts: the one @p sprint names, else the present one. */
    readonly charts: (environment: string, sprint?: string) => Promise<SprintChartsResponse>;
    /** A sprint's stories with their test scenarios and each one's state. */
    readonly testing: (environment: string, sprint?: string) => Promise<TestingResponse>;
    readonly workItem: (environment: string, id: string) => Promise<WorkItemResponse>;
    readonly backlog: (environment: string) => Promise<BacklogResponse>;
    /**
     * The environment's link graph, or with `around` only the documents within
     * `hops` links of that :ID:, in either direction; at most `limit`
     * documents, else compass.http's default.
     */
    readonly graph: (environment: string, query?: GraphQuery) => Promise<GraphResponse>;
    readonly scenario: (environment: string, id: string) => Promise<ScenarioResponse>;
    readonly run: (environment: string, run: number) => Promise<RunResponse>;
    /** The screenshot at @p address, a path of compass.http as a run's `attachments` name it. */
    readonly attachment: (address: string) => Promise<AttachmentResponse>;
    readonly notes: (environment: string, campaign: number) => Promise<NotesResponse>;
    readonly startRun: (environment: string, scenario: string) => Promise<StartRunResponse>;
    /** Records, or replaces, a step's outcome and the notes that go with it. */
    readonly recordStep: (
        environment: string,
        run: number,
        step: number,
        outcome: StepOutcome,
        notes: string | null,
    ) => Promise<void>;
    readonly clearStep: (environment: string, run: number, step: number) => Promise<void>;
    readonly finishRun: (environment: string, run: number) => Promise<FinishRunResponse>;
    readonly attach: (environment: string, screenshot: Screenshot) => Promise<number>;
    readonly addNote: (
        environment: string,
        campaign: number,
        note: {
            readonly scenario_id: string;
            readonly step_ord: number | null;
            readonly kind: string;
            readonly text: string;
        },
    ) => Promise<number>;
}

/** The query string of a filter, each member its own parameter as compass.http binds them. */
export function filterParameters(filter: SearchFilter): URLSearchParams {
    const params = new URLSearchParams();
    for (const name of ['type', 'state', 'sprint', 'level', 'audience'] as const) {
        const value = filter[name];
        if (value !== undefined) {
            params.set(name, value);
        }
    }
    for (const tag of filter.tags) {
        params.append('tag', tag);
    }
    return params;
}

function sprintQuery(sprint: string | undefined): string {
    return sprint === undefined ? '' : `?${new URLSearchParams({ sprint })}`;
}

function environmentPath(environment: string): string {
    return `v1/${encodeURIComponent(environment)}`;
}

const CALLER_HEADER = /^(compass-|authorization$|cookie$)/i;

/**
 * The client of compass.http for @p inputs. A 401 or a 403 calls `onDenied`
 * with the refusal before it is thrown, so the host can send the person to
 * sign in when the refusal says the session is over.
 */
export function createClient(
    inputs: Pick<CompassInputs, 'httpBase' | 'onDenied' | 'requestHeaders'>,
    fetchImpl: typeof fetch = (input, init) => globalThis.fetch(input, init),
): CompassClient {
    const hostHeaders = inputs.requestHeaders ?? {};
    const callerHeaders = Object.keys(hostHeaders).filter((name) => CALLER_HEADER.test(name));
    if (callerHeaders.length > 0) {
        throw new Error(
            `A host may not set ${callerHeaders.join(', ')}: the gateway names the caller.`,
        );
    }

    function refused(method: string, path: string, status: number, body: unknown): Error {
        const parsed = refusalSchema.safeParse(body);
        const refusal = parsed.success
            ? new CompassRequestError(status, parsed.data.code, parsed.data.message)
            : new CompassRequestError(
                  status,
                  'unexpected',
                  `${method} ${path} answered ${status}.`,
              );
        if (status === 401 || status === 403) {
            inputs.onDenied(refusal);
        }
        return refusal;
    }

    async function ask(
        method: string,
        path: string,
        init: RequestInit & { readonly headers: Record<string, string> },
    ): Promise<unknown> {
        const response = await fetchImpl(inputs.httpBase + path, {
            ...init,
            headers: { ...hostHeaders, ...init.headers },
        });
        const body: unknown =
            response.status === 204 ? undefined : await response.json().catch(() => undefined);
        if (!response.ok) {
            throw refused(method, path, response.status, body);
        }
        return body;
    }

    function unreadable(method: string, path: string): CompassRequestError {
        return new CompassRequestError(
            200,
            UNREADABLE,
            `${method} ${path} answered a body that is not the shape compass.http states.`,
        );
    }

    function parse<T>(method: string, path: string, schema: z.ZodType<T>, body: unknown): T {
        const parsed = schema.safeParse(body);
        if (!parsed.success) {
            throw unreadable(method, path);
        }
        return parsed.data;
    }

    /**
     * The events of an answer compass.http streams, whatever opened it. A
     * refusal is thrown before the first event; a frame of another name, or
     * one whose data is not the shape the event names, is unreadable.
     */
    async function* answerStream(
        method: string,
        path: string,
        init: RequestInit,
        signal: AbortSignal,
    ): AsyncGenerator<AgentEvent> {
        const response = await fetchImpl(inputs.httpBase + path, { ...init, signal });
        if (!response.ok) {
            throw refused(
                method,
                path,
                response.status,
                await response.json().catch(() => undefined),
            );
        }
        if (response.body === null) {
            throw unreadable(method, path);
        }
        const reader = response.body.pipeThrough(new TextDecoderStream()).getReader();
        const frames = createFrameReader();
        try {
            for (;;) {
                const { done, value } = await reader.read();
                if (done) {
                    return;
                }
                for (const frame of frames(value)) {
                    if (!AGENT_EVENTS.includes(frame.event)) {
                        continue;
                    }
                    let data: unknown;
                    try {
                        data = JSON.parse(frame.data);
                    } catch {
                        throw unreadable(method, path);
                    }
                    const event = agentEventSchema.safeParse({ event: frame.event, data });
                    if (!event.success) {
                        throw unreadable(method, path);
                    }
                    yield event.data;
                }
            }
        } finally {
            reader.releaseLock();
        }
    }

    function askAgent(
        environment: string,
        question: string,
        signal: AbortSignal,
    ): AsyncIterable<AgentEvent> {
        const path = `${environmentPath(environment)}/agent?${new URLSearchParams({ q: question })}`;
        return answerStream(
            'GET',
            path,
            { headers: { ...hostHeaders, Accept: 'text/event-stream' } },
            signal,
        );
    }

    function askAgentSession(
        environment: string,
        session: number,
        question: string,
        signal: AbortSignal,
    ): AsyncIterable<AgentEvent> {
        const path = `${environmentPath(environment)}/agent/sessions/${session}/ask`;
        return answerStream(
            'POST',
            path,
            {
                method: 'POST',
                headers: {
                    ...hostHeaders,
                    Accept: 'text/event-stream',
                    'Content-Type': 'application/json',
                },
                body: JSON.stringify({ q: question }),
            },
            signal,
        );
    }

    async function read<T>(path: string, schema: z.ZodType<T>, signal?: AbortSignal): Promise<T> {
        const body = await ask('GET', path, {
            headers: { Accept: 'application/json' },
            ...(signal === undefined ? {} : { signal }),
        });
        return parse('GET', path, schema, body);
    }

    async function write<T>(
        method: 'POST' | 'PUT' | 'DELETE',
        path: string,
        body: object | undefined,
        schema: z.ZodType<T>,
    ): Promise<T> {
        const answer = await ask(method, path, {
            method,
            headers: {
                Accept: 'application/json',
                ...(body === undefined ? {} : { 'Content-Type': 'application/json' }),
            },
            ...(body === undefined ? {} : { body: JSON.stringify(body) }),
        });
        return parse(method, path, schema, answer);
    }

    const none = z.undefined();
    const runPath = (environment: string, run: number) =>
        `${environmentPath(environment)}/runs/${run}`;

    return {
        agent: () => read('v1/agent', agentStatusSchema),
        askAgent,
        askAgentSession,
        createAgentSession: (environment, title) =>
            write(
                'POST',
                `${environmentPath(environment)}/agent/sessions`,
                title === undefined ? {} : { title },
                createAgentSessionResponseSchema,
            ),
        listAgentSessions: async (environment, limit = 50, offset = 0) => {
            const params = new URLSearchParams({
                limit: String(limit),
                offset: String(offset),
            });
            return (
                await read(
                    `${environmentPath(environment)}/agent/sessions?${params}`,
                    listAgentSessionsResponseSchema,
                )
            ).sessions;
        },
        getAgentSession: (environment, session) =>
            read(
                `${environmentPath(environment)}/agent/sessions/${session}`,
                getAgentSessionResponseSchema,
            ),
        deleteAgentSession: async (environment, session) => {
            await write(
                'DELETE',
                `${environmentPath(environment)}/agent/sessions/${session}`,
                undefined,
                none,
            );
        },
        environments: async () => (await read('v1/environments', environmentsSchema)).environments,
        search: (query, signal) => {
            const params = filterParameters(query.filter);
            params.set('q', query.q);
            params.set('limit', String(query.limit));
            params.set('offset', String(query.offset));
            return read(
                `${environmentPath(query.environment)}/search?${params}`,
                searchResponseSchema,
                signal,
            );
        },
        facets: (query, signal) => {
            const params = filterParameters(query.filter);
            params.set('q', query.q);
            return read(
                `${environmentPath(query.environment)}/facets?${params}`,
                facetsResponseSchema,
                signal,
            );
        },
        documents: (query, signal) => {
            const params = new URLSearchParams();
            if (query.type !== undefined) {
                params.set('type', query.type);
            }
            if (query.owner_field !== undefined) {
                params.set('owner_field', query.owner_field);
            }
            if (query.found_by_field !== undefined) {
                params.set('found_by_field', query.found_by_field);
            }
            if (query.answered_heading !== undefined) {
                params.set('answered_heading', query.answered_heading);
            }
            params.set('limit', String(query.limit));
            params.set('offset', String(query.offset));
            return read(
                `${environmentPath(query.environment)}/documents?${params}`,
                listDocumentsResponseSchema,
                signal,
            );
        },
        document: (environment, id) =>
            read(
                `${environmentPath(environment)}/documents/${encodeURIComponent(id)}`,
                documentResponseSchema,
            ),
        backlinks: async (environment, id) =>
            (
                await read(
                    `${environmentPath(environment)}/documents/${encodeURIComponent(id)}/backlinks`,
                    backlinksResponseSchema,
                )
            ).backlinks,
        image: (address) => read(address.replace(/^\/+/, ''), imageResponseSchema),
        sprint: (environment, sprint) =>
            read(
                `${environmentPath(environment)}/sprint${sprintQuery(sprint)}`,
                sprintStateResponseSchema,
            ),
        charts: (environment, sprint) =>
            read(
                `${environmentPath(environment)}/sprint/charts${sprintQuery(sprint)}`,
                sprintChartsResponseSchema,
            ),
        testing: (environment, sprint) =>
            read(
                `${environmentPath(environment)}/testing${sprintQuery(sprint)}`,
                testingResponseSchema,
            ),
        workItem: (environment, id) =>
            read(
                `${environmentPath(environment)}/work_items/${encodeURIComponent(id)}`,
                workItemResponseSchema,
            ),
        backlog: (environment) =>
            read(`${environmentPath(environment)}/backlog`, backlogResponseSchema),
        graph: (environment, query = {}) => {
            const params = new URLSearchParams();
            if (query.around !== undefined) {
                params.set('around', query.around.id);
                params.set('hops', String(query.around.hops));
            }
            if (query.limit !== undefined) params.set('limit', String(query.limit));
            const search = params.toString();
            return read(
                `${environmentPath(environment)}/graph${search === '' ? '' : `?${search}`}`,
                graphResponseSchema,
            );
        },
        scenario: (environment, id) =>
            read(
                `${environmentPath(environment)}/scenarios/${encodeURIComponent(id)}`,
                scenarioResponseSchema,
            ),
        run: (environment, run) => read(runPath(environment, run), runResponseSchema),
        attachment: (address) => read(address.replace(/^\/+/, ''), attachmentResponseSchema),
        notes: (environment, campaign) =>
            read(
                `${environmentPath(environment)}/campaigns/${campaign}/notes`,
                notesResponseSchema,
            ),
        startRun: (environment, scenario) =>
            write(
                'POST',
                `${environmentPath(environment)}/runs`,
                { scenario_id: scenario },
                startRunResponseSchema,
            ),
        recordStep: (environment, run, step, outcome, notes) =>
            write('PUT', `${runPath(environment, run)}/steps/${step}`, { outcome, notes }, none),
        clearStep: (environment, run, step) =>
            write('DELETE', `${runPath(environment, run)}/steps/${step}`, undefined, none),
        finishRun: (environment, run) =>
            write(
                'POST',
                `${runPath(environment, run)}/finish`,
                undefined,
                finishRunResponseSchema,
            ),
        attach: async (environment, screenshot) =>
            (
                await write(
                    'POST',
                    `${environmentPath(environment)}/attachments`,
                    screenshot,
                    attachResponseSchema,
                )
            ).attached,
        addNote: async (environment, campaign, note) =>
            (
                await write(
                    'POST',
                    `${environmentPath(environment)}/campaigns/${campaign}/notes`,
                    note,
                    addNoteResponseSchema,
                )
            ).note,
    };
}
