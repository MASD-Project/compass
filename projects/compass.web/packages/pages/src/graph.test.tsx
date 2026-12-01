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
import type Sigma from 'sigma';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import {
    createClient,
    graphResponseSchema,
    type CompassInputs,
    type Environment,
    type GraphResponse,
} from './client.js';
import { CompassPagesProvider } from './context.js';
import { environmentsKey } from './environments.js';
import {
    GpuWarning,
    openStage,
    Stage,
    type GraphMetrics,
    type SavedCamera,
    type StageMount,
} from './GraphScreen.js';
import {
    buildModel,
    deriveScene,
    edgeLook,
    graphKey,
    graphParams,
    hoverRepaint,
    hoverScene,
    isSoftwareRenderer,
    nodeLook,
    OTHER,
    PALETTE,
    readGraphState,
    repaint,
    THEMES,
    WHOLE_GRAPH_LIMIT,
    type GraphModel,
    type GraphState,
    type Scene,
} from './graph.js';
import { enFlat } from './i18n/en.js';
import { TranslationProvider } from './i18n/Provider.js';
import { LocalGraph, localPicture } from './LocalGraph.js';
import { compassRoutes } from './pages.js';

type Node = GraphResponse['nodes'][number];

const node = (id: string, overrides: Partial<Node> = {}): Node => ({
    id,
    title: `Title ${id}`,
    type: 'task',
    state: null,
    tags: [],
    path: `doc/${id.toLowerCase()}.org`,
    broken_links: 0,
    x: 0,
    y: 0,
    ...overrides,
});

const LAYOUT = { iterations: 440, settled: true, laid_out_at: '2026-11-30T09:00:00Z' };

const answer: GraphResponse = {
    nodes: [
        node('A', { title: 'Sprint 1', type: 'sprint', x: 0, y: 0 }),
        node('B', { title: 'Story: Keep the light', type: 'story', x: 10, y: 0 }),
        node('C', { title: 'Task: Light the lamp', tags: ['lamp'], x: 20, y: 0 }),
        node('D', { title: 'Task: Trim the wick', x: 30, y: 0 }),
        node('E', { title: 'Lamp oil', type: 'knowledge', broken_links: 2, x: 40, y: 10 }),
    ],
    edges: [
        { source: 0, target: 1, links: 1 },
        { source: 1, target: 2, links: 3 },
        { source: 2, target: 3, links: 1 },
        { source: 0, target: 2, links: 1 },
    ],
    total: 5,
    truncated: false,
    layout: LAYOUT,
};

/** @p response with the documents at @p indices not laid out yet. */
function unplace(response: GraphResponse, ...indices: number[]): GraphResponse {
    return {
        ...response,
        nodes: response.nodes.map((n, i) => (indices.includes(i) ? { ...n, x: null, y: null } : n)),
    };
}

function ready(response: GraphResponse = answer): GraphModel {
    const drawable = buildModel(response, 'untyped');
    if (drawable.kind !== 'ready') throw new Error(`expected a model, got ${drawable.kind}`);
    return drawable.model;
}

const FRESH: GraphState = readGraphState(new URLSearchParams());

function sceneOf(model: GraphModel, changes: Partial<GraphState> = {}, before?: Scene): Scene {
    return deriveScene(model, { ...FRESH, ...changes }, THEMES.dark, before);
}

function lookOf(model: GraphModel, key: string, scene: Scene) {
    return nodeLook(key, model.graph.getNodeAttributes(key), scene);
}

function repaintFrom(model: GraphModel, before: Scene, after: Scene) {
    const painted = new Map<string, string>();
    repaint(model.graph, painted, before);
    return repaint(model.graph, painted, after);
}

describe("the graph route's answer", () => {
    it('parses the contract, with positions and layout or with null for either', () => {
        expect(graphResponseSchema.parse(answer).nodes).toHaveLength(5);
        const parsed = graphResponseSchema.parse({ ...unplace(answer, 0), layout: null });
        expect(parsed.layout).toBeNull();
        expect(parsed.nodes[0]).toMatchObject({ x: null, y: null, state: null });
    });

    it('refuses an answer without its total, or whose total and truncated disagree with its documents', () => {
        const { total: _t, ...untotalled } = answer;
        expect(graphResponseSchema.safeParse(untotalled).success).toBe(false);
        expect(graphResponseSchema.safeParse({ ...answer, total: 4 }).success).toBe(false);
        expect(graphResponseSchema.safeParse({ ...answer, total: 9 }).success).toBe(false);
        expect(graphResponseSchema.safeParse({ ...answer, truncated: true }).success).toBe(false);
        expect(graphResponseSchema.parse({ ...answer, total: 9, truncated: true }).total).toBe(9);
    });

    it('refuses an edge to a document the answer does not hold, or to itself', () => {
        const beyond = { ...answer, edges: [{ source: 0, target: 5, links: 1 }] };
        expect(graphResponseSchema.safeParse(beyond).success).toBe(false);
        const self = { ...answer, edges: [{ source: 2, target: 2, links: 1 }] };
        expect(graphResponseSchema.safeParse(self).success).toBe(false);
    });

    it('refuses a document without its broken links or a state that is not text or null', () => {
        const { broken_links: _b, ...partial } = node('A');
        expect(graphResponseSchema.safeParse({ ...answer, nodes: [partial] }).success).toBe(false);
        const stateless = { ...answer, nodes: [{ ...node('A'), state: 3 }], edges: [] };
        expect(graphResponseSchema.safeParse(stateless).success).toBe(false);
    });

    it('is asked for whole, around a document with its hops, and with a limit', async () => {
        const asked: string[] = [];
        const client = createClient(
            { httpBase: '/gateway/', onDenied: () => undefined },
            (input) => {
                asked.push(String(input));
                return Promise.resolve(new Response(JSON.stringify(answer)));
            },
        );
        await client.graph('compass');
        await client.graph('compass', { around: { id: 'A B', hops: 2 } });
        await client.graph('compass', { limit: WHOLE_GRAPH_LIMIT });
        expect(asked).toEqual([
            '/gateway/v1/compass/graph',
            '/gateway/v1/compass/graph?around=A+B&hops=2',
            '/gateway/v1/compass/graph?limit=20000',
        ]);
    });
});

describe('the address of the graph', () => {
    it('reads every parameter, clamping the hops and refusing unknown values', () => {
        const state = readGraphState(
            new URLSearchParams('q=lamp&focus=C&local=1&hops=9&overlay=moon&size=uniform'),
        );
        expect(state).toEqual({
            q: 'lamp',
            focus: 'C',
            local: true,
            hops: 4,
            overlay: 'none',
            size: 'uniform',
        });
        expect(readGraphState(new URLSearchParams('hops=0')).hops).toBe(1);
        expect(readGraphState(new URLSearchParams('hops=two')).hops).toBe(1);
    });

    it('writes only what differs from a fresh screen, and the local graph only with a centre', () => {
        expect(graphParams(FRESH).toString()).toBe('');
        expect(graphParams({ ...FRESH, local: true, hops: 3 }).toString()).toBe('');
        const state: GraphState = {
            ...FRESH,
            q: 'lamp',
            focus: 'C',
            local: true,
            hops: 3,
            overlay: 'broken',
        };
        const written = graphParams(state);
        expect(written.toString()).toBe('q=lamp&focus=C&local=1&hops=3&overlay=broken');
        expect(readGraphState(written)).toEqual(state);
    });
});

describe('the graph built from the answer', () => {
    it('says there is nothing to draw, or nothing laid out, rather than build a pile', () => {
        const none = { nodes: [], edges: [], total: 0, truncated: false };
        expect(buildModel(none, 'untyped').kind).toBe('empty');
        const allMissing = { ...unplace(answer, 0, 1, 2, 3, 4), layout: null };
        expect(buildModel(allMissing, 'untyped')).toEqual({ kind: 'unplaced', documents: 5 });
    });

    it('draws the laid-out documents and the links between them, counting those waiting', () => {
        const model = ready(unplace(answer, 2, 4));
        expect(model.graph.nodes()).toEqual(['A', 'B', 'D']);
        expect(model.graph.size).toBe(1);
        expect(model.graph.hasEdge('A', 'B')).toBe(true);
        expect(model.waiting).toBe(2);
        expect(model.graph.getNodeAttributes('D')).toMatchObject({ x: 30, y: 0, inbound: 1 });
    });

    it('draws a laid-out graph that the view is not told the layout of', () => {
        const model = ready({ ...answer, layout: null });
        expect(model.graph.order).toBe(5);
        expect(model.waiting).toBe(0);
        expect(model.layout).toBeUndefined();
        expect(ready().layout).toEqual(LAYOUT);
    });

    it('carries how many documents the answer holds of how many', () => {
        expect(ready({ ...answer, total: 40, truncated: true })).toMatchObject({
            total: 40,
            truncated: true,
        });
    });

    it('counts links in and out, and puts each document in the overlays it belongs to', () => {
        const model = ready();
        const attrs = (k: string) => model.graph.getNodeAttributes(k);
        expect([attrs('C').inbound, attrs('C').outbound]).toEqual([2, 1]);
        expect([...model.overlays.orphans]).toEqual(['E']);
        expect([...model.overlays.deadends]).toEqual(['D']);
        expect([...model.overlays.broken]).toEqual(['E']);
    });

    it('gives the ten commonest types a hue each and the rest one grey, a blank type named untyped', () => {
        const types = Array.from({ length: 12 }, (_, i) => `type${String(i).padStart(2, '0')}`);
        const nodes = types.flatMap((type, i) =>
            Array.from({ length: 12 - i }, (_, j) => node(`${type}-${j}`, { type })),
        );
        nodes.push(node('blank', { type: '' }));
        const model = ready({
            nodes,
            edges: [],
            total: nodes.length,
            truncated: false,
            layout: LAYOUT,
        });
        expect(model.legend.slice(0, 10).map((l) => l.colour)).toEqual([...PALETTE]);
        expect(model.legend.slice(10).map((l) => l.colour)).toEqual([OTHER, OTHER, OTHER]);
        expect(model.legend.at(-1)).toEqual({ type: 'untyped', count: 1, colour: OTHER });
        expect(model.graph.getNodeAttribute('type00-0', 'colour')).toBe(PALETTE[0]);
        expect(model.graph.getNodeAttribute('type11-0', 'colour')).toBe(OTHER);
    });
});

describe('how a node looks', () => {
    const model = ready();
    const typeColour = (k: string) => model.graph.getNodeAttribute(k, 'colour');

    it('keeps the colour and label of a search match and dims every other node to an empty label', () => {
        const scene = sceneOf(model, { q: 'LAMP' });
        expect([...(scene.matches ?? [])].sort()).toEqual(['C', 'E']);
        expect(lookOf(model, 'C', scene)).toMatchObject({
            color: typeColour('C'),
            label: 'Task: Light the lamp',
            forceLabel: true,
        });
        expect(lookOf(model, 'A', scene)).toMatchObject({
            color: THEMES.dark.dim,
            label: '',
            hidden: false,
        });
    });

    it('matches paths, tags and :ID:s as well as titles', () => {
        expect([...(sceneOf(model, { q: 'doc/d.org' }).matches ?? [])]).toEqual(['D']);
        expect([...(sceneOf(model, { q: 'lamp' }).matches ?? [])]).toContain('C');
        expect([...(sceneOf(model, { q: 'e' }).matches ?? [])]).toContain('E');
    });

    it('lights only the members of an overlay, and the selected node above all', () => {
        for (const [overlay, members] of [
            ['orphans', ['E']],
            ['deadends', ['D']],
            ['broken', ['E']],
        ] as const) {
            const scene = sceneOf(model, { overlay, focus: 'A' });
            for (const key of model.graph.nodes()) {
                const lit = (members as readonly string[]).includes(key) || key === 'A';
                expect(lookOf(model, key, scene).color, `${overlay} ${key}`).toBe(
                    lit ? typeColour(key) : THEMES.dark.dim,
                );
            }
        }
        expect(lookOf(model, 'A', sceneOf(model, { focus: 'A' }))).toMatchObject({
            zIndex: 2,
            highlighted: true,
            forceLabel: true,
        });
    });

    it('hides the documents beyond the hops of the local graph, in either direction', () => {
        const hidden = (hops: number) =>
            model.graph
                .nodes()
                .filter(
                    (k) =>
                        lookOf(model, k, sceneOf(model, { focus: 'D', local: true, hops })).hidden,
                );
        expect(hidden(1)).toEqual(['A', 'B', 'E']);
        expect(hidden(2)).toEqual(['E']);
        expect(hidden(4)).toEqual(['E']);
        expect(sceneOf(model, { focus: 'D', local: false, hops: 1 }).local).toBeNull();
    });

    it("never dims a link for a search or an overlay, and lights the hovered node's links", () => {
        const plain = edgeLook(model.graph.getEdgeAttributes('A', 'B'), sceneOf(model));
        const searched = sceneOf(model, { q: 'wick', overlay: 'orphans' });
        expect(edgeLook(model.graph.getEdgeAttributes('A', 'B'), searched)).toEqual(plain);
        const hovered = hoverScene(model.graph, searched, 'B');
        expect(edgeLook(model.graph.getEdgeAttributes('A', 'B'), hovered).color).toBe(
            THEMES.dark.edgeLit,
        );
        expect(edgeLook(model.graph.getEdgeAttributes('C', 'D'), hovered)).toEqual(plain);
    });
});

describe('what a change repaints', () => {
    const model = ready();

    it('repaints only the old and the new selection on a click, without a full refresh', () => {
        const first = sceneOf(model, { focus: 'B' });
        const second = sceneOf(model, { focus: 'D' }, first);
        const changed = repaintFrom(model, first, second);
        expect([...changed.nodes].sort()).toEqual(['B', 'D']);
        expect(changed.full).toBe(false);
    });

    it('repaints nothing for a keystroke that leaves the matches as they were', () => {
        const before = sceneOf(model, { q: 'wic' });
        const after = sceneOf(model, { q: 'wick' }, before);
        expect(repaintFrom(model, before, after)).toEqual({ nodes: [], full: false });
    });

    it('repaints the documents that enter or leave the matches', () => {
        const before = sceneOf(model, { q: 'lamp' });
        const after = sceneOf(model, { q: 'lamp oil' }, before);
        expect(repaintFrom(model, before, after)).toEqual({ nodes: ['C'], full: false });
    });

    it('repaints the nodes an overlay lights or dims, without a full refresh', () => {
        const before = sceneOf(model);
        const after = sceneOf(model, { overlay: 'deadends' }, before);
        const changed = repaintFrom(model, before, after);
        expect([...changed.nodes].sort()).toEqual(['A', 'B', 'C', 'E']);
        expect(changed.full).toBe(false);
    });

    it('needs a full refresh for the local graph, its hops and the size, which show or resize nodes', () => {
        const centred = sceneOf(model, { focus: 'D' });
        const local = sceneOf(model, { focus: 'D', local: true }, centred);
        expect(repaintFrom(model, centred, local).full).toBe(true);
        const further = sceneOf(model, { focus: 'D', local: true, hops: 2 }, local);
        expect(repaintFrom(model, local, further).full).toBe(true);
        const uniform = sceneOf(model, { size: 'uniform' }, centred);
        expect(repaintFrom(model, centred, uniform).full).toBe(true);
    });

    it('repaints a hovered node with its neighbours and links, and the same on leaving', () => {
        const scene = sceneOf(model);
        const over = hoverScene(model.graph, scene, 'B');
        const entering = hoverRepaint(model.graph, scene, over);
        expect([...entering.nodes].sort()).toEqual(['A', 'B', 'C']);
        expect(entering.edges).toHaveLength(2);
        const leaving = hoverRepaint(model.graph, over, hoverScene(model.graph, over, null));
        expect([...leaving.nodes].sort()).toEqual(['A', 'B', 'C']);
        expect(leaving.edges).toHaveLength(2);
    });

    it('keeps the hovered node through a change of state', () => {
        const over = hoverScene(model.graph, sceneOf(model), 'B');
        expect(sceneOf(model, { q: 'lamp' }, over).hovered).toBe('B');
    });
});

describe("the document view's local graph", () => {
    it('says the graph is not laid out, or that no link reaches the document', () => {
        expect(localPicture(unplace(answer, 0, 1, 2, 3, 4), 'A').kind).toBe('unplaced');
        expect(localPicture(unplace(answer, 1, 2, 3, 4), 'A').kind).toBe('unplaced');
        const alone = { nodes: [node('A')], edges: [], total: 1, truncated: false, layout: null };
        expect(localPicture(alone, 'A').kind).toBe('alone');
    });

    it('draws every answered document, upward as compass lays out, without being told the layout', () => {
        const picture = localPicture({ ...answer, layout: null }, 'A');
        if (picture.kind !== 'drawn') throw new Error(picture.kind);
        expect(picture.dots.map((d) => d.id)).toEqual(['A', 'B', 'C', 'D', 'E']);
        expect(picture.lines).toHaveLength(4);
        const d = picture.dots.find((dot) => dot.id === 'D');
        const e = picture.dots.find((dot) => dot.id === 'E');
        expect(e?.y).toBeLessThan(d?.y ?? 0);
    });

    it('draws the laid-out documents and their links, and counts those waiting', () => {
        const picture = localPicture({ ...unplace(answer, 2), total: 12, truncated: true }, 'A');
        if (picture.kind !== 'drawn') throw new Error(picture.kind);
        expect(picture.dots.map((d) => d.id)).toEqual(['A', 'B', 'D', 'E']);
        expect(picture.lines.map(({ from, to }) => `${from.id}>${to.id}`)).toEqual(['A>B']);
        expect(picture).toMatchObject({ answered: 5, total: 12, truncated: true, waiting: 1 });
    });

    it("says how many of the neighbourhood's documents it holds and how many wait for layout", () => {
        const html = drawLocal({ ...unplace(answer, 2, 3), total: 12, truncated: true });
        expect(html).toContain('Showing the 5 best-linked of 12 documents.');
        expect(html).toContain('2 documents are waiting for layout and are not drawn.');
        expect(html.match(/<circle/g)).toHaveLength(3);
        const whole = drawLocal(answer);
        expect(whole).toContain('>5 documents</p>');
        expect(whole).not.toContain('local-graph-waiting');
    });
});

const inputs: CompassInputs = {
    httpBase: '/',
    linkTo: (place) =>
        'document' in place
            ? `/${place.environment}/docs/${place.document}`
            : `/${place.environment}/${place.screen ?? ''}`,
    onDenied: () => undefined,
};

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:00:00Z', documents: 5 },
];

function drawLocal(response: GraphResponse): string {
    const queries = new QueryClient();
    queries.setQueryData(
        graphKey(inputs.httpBase, 'compass', { around: { id: 'A', hops: 1 } }),
        response,
    );
    const router = createMemoryRouter([
        { path: '/', element: <LocalGraph environment="compass" id="A" /> },
    ]);
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

function drawScreen(address: string, response: GraphResponse): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    queries.setQueryData(
        graphKey(inputs.httpBase, 'compass', { limit: WHOLE_GRAPH_LIMIT }),
        response,
    );
    const router = createMemoryRouter(compassRoutes(), { initialEntries: [address] });
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

describe('the Graph screen', () => {
    it('says the graph is not laid out and how to lay it out, and draws no stage', () => {
        const html = drawScreen('/compass/graph', unplace(answer, 0, 1, 2, 3, 4));
        expect(html).toContain('The graph of compass has not been laid out yet.');
        expect(html).toContain('Its 5 documents have no positions');
        expect(html).toContain('Run compass sync in the worktree of compass');
        expect(html).not.toContain('data-testid="graph-stage"');
    });

    it('says so when no document has an :ID:', () => {
        const html = drawScreen('/compass/graph', {
            nodes: [],
            edges: [],
            total: 0,
            truncated: false,
        });
        expect(html).toContain(enFlat['graph.empty']?.replace('{environment}', 'compass'));
    });

    it("opens at the address's state: the matches, the centre's card and its link to the document view", () => {
        const html = drawScreen(
            '/compass/graph?q=lamp&focus=C&local=1&hops=1&overlay=broken',
            answer,
        );
        expect(html).toContain('data-testid="graph-stage"');
        expect(html).toContain('2 documents match');
        expect(html).toContain('Centre: Task: Light the lamp · 4 documents within 1 hop');
        expect(html).toContain('2 documents link here');
        expect(html).toContain('links to 1 document');
        expect(html).toContain(':ID: C');
        expect(html).toContain('href="/compass/docs/C"');
        expect(html).toContain(
            '1 document with an id: link that no document of the environment holds.',
        );
        expect(html).toContain('5 nodes, 4 edges');
        expect(html).toContain('laid out at sync in 440 iterations');
        expect(html).not.toContain('graph-truncated');
        expect(html).not.toContain('graph-waiting');
    });

    it('draws the laid-out documents, says how many wait and how many the graph holds beyond them', () => {
        const html = drawScreen('/compass/graph', {
            ...unplace(answer, 4),
            total: 9000,
            truncated: true,
            layout: null,
        });
        expect(html).toContain('data-testid="graph-stage"');
        expect(html).toContain('4 nodes, 4 edges');
        expect(html).toContain('Showing the 5 best-linked of 9000 documents.');
        expect(html).toContain('1 document is waiting for layout and is not drawn.');
        expect(html).not.toContain('laid out at sync');
    });
});

describe('the renderer the browser gives WebGL', () => {
    it.each([
        ['Google SwiftShader', true],
        [
            'ANGLE (Google, Vulkan 1.3.0 (SwiftShader Device (Subzero) (0x0000C0DE)), SwiftShader driver)',
            true,
        ],
        ['llvmpipe (LLVM 17.0.6, 256 bits)', true],
        ['softpipe', true],
        ['ANGLE (Microsoft, Microsoft Basic Render Driver Direct3D11 vs_5_0 ps_5_0, D3D11)', true],
        ['ANGLE (NVIDIA, NVIDIA GeForce RTX 3070 Direct3D11 vs_5_0 ps_5_0, D3D11)', false],
        ['ANGLE (Intel, Mesa Intel(R) UHD Graphics 620 (KBL GT2), OpenGL 4.6)', false],
        ['ANGLE (Apple, ANGLE Metal Renderer: Apple M2, Unspecified Version)', false],
        ['AMD Radeon RX 6800 XT (radeonsi, navi21, LLVM 17.0.6, DRM 3.54)', false],
    ])('%s is drawn in software: %s', (renderer, software) => {
        expect(isSoftwareRenderer(renderer)).toBe(software);
    });
});

const UNMASKED_RENDERER_WEBGL = 0x9246;

/** A stand-in for sigma that records what the screen asks of it. */
class FakeSigma {
    static renderer = '';
    static made: FakeSigma[] = [];
    readonly refreshes: unknown[][] = [];
    readonly handlers = new Map<string, (event: unknown) => void>();
    killed = false;
    private view = { x: 0.5, y: 0.5, angle: 0, ratio: 1 };
    private readonly camera = {
        getState: () => ({ ...this.view }),
        setState: (state: Partial<typeof this.view>) => {
            this.view = { ...this.view, ...state };
        },
        animate: () => Promise.resolve(),
    };

    constructor() {
        FakeSigma.made.push(this);
    }

    on(event: string, handler: (event: unknown) => void): this {
        this.handlers.set(event, handler);
        return this;
    }

    getCanvases() {
        const gl = {
            RENDERER: 0x1f01,
            getExtension: () => ({ UNMASKED_RENDERER_WEBGL }),
            getParameter: (p: number) => (p === UNMASKED_RENDERER_WEBGL ? FakeSigma.renderer : ''),
        };
        return { nodes: { getContext: () => gl } };
    }

    refresh(...args: unknown[]): void {
        this.refreshes.push(args);
    }

    kill(): void {
        this.killed = true;
    }

    getCamera() {
        return this.camera;
    }

    getNodeDisplayData(): undefined {
        return undefined;
    }

    setSetting(): void {}
}

const FakeSigmaClass = FakeSigma as unknown as typeof Sigma;
const CONTAINER = {} as HTMLElement;

describe('the stage that draws the graph', () => {
    const model = ready();
    const failures: string[] = [];

    beforeEach(() => {
        vi.stubGlobal('requestAnimationFrame', (frame: (at: number) => void) => {
            frame(0);
            return 0;
        });
    });

    afterEach(() => {
        expect(failures).toEqual([]);
        FakeSigma.made = [];
        vi.unstubAllGlobals();
    });

    function staged() {
        const scene = { current: sceneOf(model) };
        const stage = new Stage(FakeSigmaClass, CONTAINER, model, scene);
        const sigma = stage.sigma as unknown as FakeSigma;
        const to = (changes: Partial<GraphState>) => {
            scene.current = sceneOf(model, changes, scene.current);
            stage.draw();
        };
        return { sigma, to };
    }

    it('refreshes only the changed nodes, without reindexing, when none shows or sizes anew', () => {
        const { sigma, to } = staged();
        to({ focus: 'B' });
        expect(sigma.refreshes).toEqual([
            [{ partialGraph: { nodes: ['B'] }, skipIndexation: true }],
        ]);
        to({ focus: 'B' });
        expect(sigma.refreshes).toHaveLength(1);
    });

    it('refreshes in full when a node shows, hides or sizes anew', () => {
        const { sigma, to } = staged();
        to({ focus: 'D', local: true });
        expect(sigma.refreshes).toEqual([[]]);
        to({ focus: 'D', local: true, size: 'uniform' });
        expect(sigma.refreshes).toEqual([[], []]);
    });

    function mountOf(
        environment: string,
        camera: { current: SavedCamera | null },
        drawn: GraphMetrics[] = [],
    ): StageMount {
        return {
            load: () => Promise.resolve(FakeSigmaClass),
            container: CONTAINER,
            environment,
            model: ready({ ...answer }),
            scene: { current: sceneOf(model) },
            stage: { current: null },
            camera,
            events: {
                current: {
                    select: () => undefined,
                    open: () => undefined,
                    drawn: (m) => drawn.push(m),
                    failed: (reason) => failures.push(reason),
                },
            },
        };
    }

    const settle = () => new Promise((resolve) => setTimeout(resolve, 0));

    it('kills sigma when the screen lets the stage go, and never builds one it let go first', async () => {
        const camera = { current: null };
        const close = openStage(mountOf('compass', camera));
        await settle();
        const [sigma] = FakeSigma.made;
        expect(sigma?.killed).toBe(false);
        close();
        expect(sigma?.killed).toBe(true);
        openStage(mountOf('compass', camera))();
        await settle();
        expect(FakeSigma.made).toHaveLength(1);
    });

    it("keeps the reader's pan and zoom when a refetch redraws the same environment, not another", async () => {
        const camera: { current: SavedCamera | null } = { current: null };
        const close = openStage(mountOf('compass', camera));
        await settle();
        FakeSigma.made[0]?.getCamera().setState({ x: 0.2, y: 0.8, ratio: 0.25 });
        close();
        openStage(mountOf('compass', camera));
        await settle();
        expect(FakeSigma.made[1]?.getCamera().getState()).toEqual({
            x: 0.2,
            y: 0.8,
            angle: 0,
            ratio: 0.25,
        });
        openStage(mountOf('elsewhere', camera));
        await settle();
        expect(FakeSigma.made[2]?.getCamera().getState()).toMatchObject({ x: 0.5, ratio: 1 });
    });

    async function warningFor(renderer: string): Promise<string> {
        FakeSigma.renderer = renderer;
        const drawn: GraphMetrics[] = [];
        openStage(mountOf('compass', { current: null }, drawn));
        await settle();
        expect(drawn).toHaveLength(1);
        return renderToStaticMarkup(
            <TranslationProvider>
                <GpuWarning metrics={drawn[0] ?? null} />
            </TranslationProvider>,
        );
    }

    it('warns that the graph draws without the GPU on a software renderer, and not on a GPU', async () => {
        const software = await warningFor('Google SwiftShader');
        expect(software).toContain('data-testid="gpu-warning"');
        expect(software).toContain('a software renderer, Google SwiftShader');
        expect(await warningFor('ANGLE (NVIDIA, NVIDIA GeForce RTX 3070 Direct3D11)')).toBe('');
    });
});
