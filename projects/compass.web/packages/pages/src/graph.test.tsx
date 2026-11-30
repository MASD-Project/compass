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
    graphResponseSchema,
    type CompassInputs,
    type Environment,
    type GraphResponse,
} from './client.js';
import { CompassPagesProvider } from './context.js';
import { environmentsKey } from './environments.js';
import {
    buildModel,
    deriveScene,
    edgeLook,
    graphKey,
    graphParams,
    hoverRepaint,
    hoverScene,
    nodeLook,
    OTHER,
    PALETTE,
    readGraphState,
    repaint,
    THEMES,
    type GraphModel,
    type GraphState,
    type Scene,
} from './graph.js';
import { enFlat } from './i18n/en.js';
import { LOCAL_GRAPH_LIMIT, localPicture } from './LocalGraph.js';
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

/**
 * A -> B -> C -> D, A -> C, and E alone: A links out only, D is a dead end,
 * E an orphan with a broken link. A sprint and a lamp share a word with
 * nothing else.
 */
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
    layout: LAYOUT,
};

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

/** What a scene repaints after @p before was drawn, the painted record starting from @p before. */
function repaintFrom(model: GraphModel, before: Scene, after: Scene) {
    const painted = new Map<string, string>();
    repaint(model.graph, painted, before);
    return repaint(model.graph, painted, after);
}

describe("the graph route's answer", () => {
    it('parses the contract, with positions and layout or with null for either', () => {
        expect(graphResponseSchema.parse(answer).nodes).toHaveLength(5);
        const unplaced = {
            nodes: answer.nodes.map((n) => ({ ...n, x: null, y: null })),
            edges: answer.edges,
            layout: null,
        };
        const parsed = graphResponseSchema.parse(unplaced);
        expect(parsed.layout).toBeNull();
        expect(parsed.nodes[0]).toMatchObject({ x: null, y: null, state: null });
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

    it('is asked for whole, or around a document with its hops', async () => {
        const asked: string[] = [];
        const client = createClient(
            { httpBase: '/gateway/', onDenied: () => undefined },
            (input) => {
                asked.push(String(input));
                return Promise.resolve(new Response(JSON.stringify(answer)));
            },
        );
        await client.graph('compass');
        await client.graph('compass', { id: 'A B', hops: 2 });
        expect(asked).toEqual([
            '/gateway/v1/compass/graph',
            '/gateway/v1/compass/graph?around=A+B&hops=2',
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
        expect(buildModel({ nodes: [], edges: [] }, 'untyped').kind).toBe('empty');
        const noLayout = { ...answer, layout: null };
        expect(buildModel(noLayout, 'untyped')).toEqual({ kind: 'unplaced', documents: 5 });
        const oneMissing = {
            ...answer,
            nodes: answer.nodes.map((n, i) => (i === 3 ? { ...n, x: null } : n)),
        };
        expect(buildModel(oneMissing, 'untyped')).toEqual({ kind: 'unplaced', documents: 5 });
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
        const model = ready({ nodes, edges: [], layout: LAYOUT });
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
        expect(localPicture({ ...answer, layout: null }, 'A').kind).toBe('unplaced');
        expect(localPicture({ nodes: [node('A')], edges: [], layout: LAYOUT }, 'A').kind).toBe(
            'alone',
        );
    });

    it('draws at most the limit, keeping the centre and the best-linked, upward as compass lays out', () => {
        const nodes = [node('HUB', { x: 0, y: 0 })];
        const edges: GraphResponse['edges'] = [];
        for (let i = 1; i <= LOCAL_GRAPH_LIMIT + 20; i += 1) {
            nodes.push(node(`N${i}`, { x: i, y: i }));
            edges.push({ source: i, target: 0, links: 1 });
        }
        nodes.push(node('CENTRE', { x: -5, y: 50 }));
        edges.push({ source: nodes.length - 1, target: 1, links: 1 });
        const picture = localPicture({ nodes, edges, layout: LAYOUT }, 'CENTRE');
        if (picture.kind !== 'drawn') throw new Error(picture.kind);
        expect(picture.dots).toHaveLength(LOCAL_GRAPH_LIMIT);
        expect(picture.total).toBe(nodes.length);
        const ids = picture.dots.map((d) => d.id);
        expect(ids).toContain('CENTRE');
        expect(ids).toContain('HUB');
        const hub = picture.dots.find((d) => d.id === 'HUB');
        const above = picture.dots.find((d) => d.id === 'N10');
        expect(above?.y).toBeLessThan(hub?.y ?? 0);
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

function drawScreen(address: string, response: GraphResponse): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    queries.setQueryData(graphKey(inputs.httpBase, 'compass'), response);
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
        const html = drawScreen('/compass/graph', { ...answer, layout: null });
        expect(html).toContain('The graph of compass has not been laid out yet.');
        expect(html).toContain('Its 5 documents have no positions');
        expect(html).toContain('Run compass sync in the worktree of compass');
        expect(html).not.toContain('data-testid="graph-stage"');
    });

    it('says so when no document has an :ID:', () => {
        const html = drawScreen('/compass/graph', { nodes: [], edges: [] });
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
    });
});
