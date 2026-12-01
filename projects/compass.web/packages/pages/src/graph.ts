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

import Graph from 'graphology';
import type { EdgeDisplayData, NodeDisplayData } from 'sigma/types';
import type { GraphQuery, GraphResponse } from './client.js';

export const OVERLAYS = ['none', 'orphans', 'deadends', 'broken'] as const;
export type Overlay = (typeof OVERLAYS)[number];

export const SIZES = ['inbound', 'uniform'] as const;
export type SizeBy = (typeof SIZES)[number];

export const MAX_HOPS = 4;

/** The most documents the Graph screen asks for: every document of any environment compass holds. */
export const WHOLE_GRAPH_LIMIT = 20000;

/** The query key of an environment's graph as @p query asks it. */
export function graphKey(
    httpBase: string,
    environment: string,
    query: GraphQuery = {},
): readonly unknown[] {
    return [
        'compass',
        httpBase,
        'graph',
        environment,
        query.around?.id ?? null,
        query.around?.hops ?? null,
        query.limit ?? null,
    ];
}

/** The Graph screen's state, each member a parameter of its address. */
export interface GraphState {
    readonly q: string;
    /** The selected document's :ID:, the centre of the local graph, or empty. */
    readonly focus: string;
    readonly local: boolean;
    readonly hops: number;
    readonly overlay: Overlay;
    readonly size: SizeBy;
}

export function readGraphState(params: URLSearchParams): GraphState {
    const hops = Math.trunc(Number(params.get('hops')));
    return {
        q: params.get('q') ?? '',
        focus: params.get('focus') ?? '',
        local: params.get('local') === '1',
        hops: Number.isFinite(hops) ? Math.min(MAX_HOPS, Math.max(1, hops)) : 1,
        overlay: OVERLAYS.find((o) => o === params.get('overlay')) ?? 'none',
        size: SIZES.find((s) => s === params.get('size')) ?? 'inbound',
    };
}

/** The address of @p state, naming only what differs from a fresh screen. */
export function graphParams(state: GraphState): URLSearchParams {
    const out = new URLSearchParams();
    if (state.q !== '') out.set('q', state.q);
    if (state.focus !== '') out.set('focus', state.focus);
    if (state.focus !== '' && state.local) {
        out.set('local', '1');
        out.set('hops', String(state.hops));
    }
    if (state.overlay !== 'none') out.set('overlay', state.overlay);
    if (state.size !== 'inbound') out.set('size', state.size);
    return out;
}

/** Ten hues that hold on both palettes, given to the commonest types; the rest share OTHER. */
export const PALETTE = [
    '#4e9cf5',
    '#f0883e',
    '#3fb950',
    '#a371f7',
    '#2dd4bf',
    '#f778ba',
    '#e3b341',
    '#f85149',
    '#79c0ff',
    '#56d364',
] as const;
export const OTHER = '#8b949e';

export interface GraphTheme {
    readonly dim: string;
    readonly edge: string;
    readonly edgeLit: string;
    readonly label: string;
    readonly tip: string;
    readonly tipLine: string;
}

export const THEMES: Readonly<Record<'dark' | 'light', GraphTheme>> = {
    dark: {
        dim: '#2a2c33',
        edge: '#30363d',
        edgeLit: '#58a6ff',
        label: '#e3e3e6',
        tip: '#26262b',
        tipLine: '#4a5568',
    },
    light: {
        dim: '#dcdfe4',
        edge: '#c3c8cf',
        edgeLit: '#0b62c4',
        label: '#17191c',
        tip: '#ffffff',
        tipLine: '#9aa3ad',
    },
};

/** The search waits this long after the last key, so typing a word searches once. */
export const SEARCH_DEBOUNCE_MS = 120;

const MAX_NEIGHBOUR_LABELS = 30;

const MAX_MATCH_LABELS = 40;

const SOFTWARE_RENDERERS = /swiftshader|llvmpipe|softpipe|software|basic render/i;

/** Whether a WebGL renderer draws on the CPU, so the graph will be slow. */
export function isSoftwareRenderer(renderer: string): boolean {
    return SOFTWARE_RENDERERS.test(renderer);
}

export interface NodeAttributes {
    readonly label: string;
    readonly kind: string;
    readonly colour: string;
    readonly tags: readonly string[];
    readonly state: string | null;
    readonly path: string;
    readonly broken: number;
    readonly inbound: number;
    readonly outbound: number;
    readonly haystack: string;
    readonly x: number;
    readonly y: number;
}

export interface EdgeAttributes {
    readonly links: number;
    readonly from: string;
    readonly to: string;
}

export type LinkGraph = Graph<NodeAttributes, EdgeAttributes>;

export interface LegendEntry {
    readonly type: string;
    readonly count: number;
    readonly colour: string;
}

export interface GraphModel {
    readonly graph: LinkGraph;
    readonly overlays: Readonly<Record<Exclude<Overlay, 'none'>, ReadonlySet<string>>>;
    /** Every type, commonest first; those past the palette share OTHER. */
    readonly legend: readonly LegendEntry[];
    /** How compass laid the graph out, answered only to a view that sees every document. */
    readonly layout?: NonNullable<GraphResponse['layout']>;
    /** The answered documents without a position yet, which the graph leaves out. */
    readonly waiting: number;
    /** The documents the environment holds, of which the answer is the best-linked when truncated. */
    readonly total: number;
    readonly truncated: boolean;
}

/** What an answer lets the screen draw. */
export type Drawable =
    | { readonly kind: 'empty' }
    | { readonly kind: 'unplaced'; readonly documents: number }
    | { readonly kind: 'ready'; readonly model: GraphModel };

/** The colour of each type: the ten commonest a hue each, by count then name, the rest OTHER. */
export function typeColours(types: readonly string[]): {
    readonly colour: ReadonlyMap<string, string>;
    readonly legend: readonly LegendEntry[];
} {
    const counts = new Map<string, number>();
    for (const t of types) counts.set(t, (counts.get(t) ?? 0) + 1);
    const ranked = [...counts.entries()].sort((a, b) => b[1] - a[1] || (a[0] < b[0] ? -1 : 1));
    const colour = new Map(ranked.map(([t], i) => [t, PALETTE[i] ?? OTHER]));
    return {
        colour,
        legend: ranked.map(([type, count]) => ({ type, count, colour: colour.get(type) ?? OTHER })),
    };
}

/**
 * The graph of @p response's laid-out documents and the links between them,
 * with each document's inbound and outbound links within the answer and the
 * overlays' members, or why there is nothing to draw: no documents, or none
 * laid out. A type left blank is @p untyped.
 */
export function buildModel(response: GraphResponse, untyped: string): Drawable {
    if (response.nodes.length === 0) return { kind: 'empty' };
    const placed = response.nodes.flatMap((n, i) =>
        n.x == null || n.y == null ? [] : [{ n, i, x: n.x, y: n.y }],
    );
    if (placed.length === 0) return { kind: 'unplaced', documents: response.nodes.length };
    const kinds = placed.map(({ n }) => (n.type === '' ? untyped : n.type));
    const { colour, legend } = typeColours(kinds);
    const graph: LinkGraph = new Graph({ type: 'directed', multi: false, allowSelfLoops: false });
    const inbound = new Array<number>(response.nodes.length).fill(0);
    const outbound = new Array<number>(response.nodes.length).fill(0);
    for (const e of response.edges) {
        inbound[e.target] = (inbound[e.target] ?? 0) + 1;
        outbound[e.source] = (outbound[e.source] ?? 0) + 1;
    }
    const overlays = {
        orphans: new Set<string>(),
        deadends: new Set<string>(),
        broken: new Set<string>(),
    };
    placed.forEach(({ n, i, x, y }, at) => {
        const kind = kinds[at] ?? untyped;
        const label = n.title === '' ? n.path : n.title;
        const into = inbound[i] ?? 0;
        const out = outbound[i] ?? 0;
        graph.addNode(n.id, {
            label,
            kind,
            colour: colour.get(kind) ?? OTHER,
            tags: n.tags,
            state: n.state,
            path: n.path,
            broken: n.broken_links,
            inbound: into,
            outbound: out,
            haystack: `${label}\n${n.path}\n${n.id}\n${n.tags.join(' ')}`.toLowerCase(),
            x,
            y,
        });
        if (into === 0 && out === 0) overlays.orphans.add(n.id);
        else if (out === 0) overlays.deadends.add(n.id);
        if (n.broken_links > 0) overlays.broken.add(n.id);
    });
    for (const e of response.edges) {
        const from = response.nodes[e.source]?.id ?? '';
        const to = response.nodes[e.target]?.id ?? '';
        if (graph.hasNode(from) && graph.hasNode(to)) {
            graph.addEdge(from, to, { links: e.links, from, to });
        }
    }
    const model: GraphModel = {
        graph,
        overlays,
        legend,
        waiting: response.nodes.length - placed.length,
        total: response.total,
        truncated: response.truncated,
        ...(response.layout == null ? {} : { layout: response.layout }),
    };
    return { kind: 'ready', model };
}

/** The documents whose title, path, :ID: or tags hold @p q, or null for no search. */
export function searchMatches(graph: LinkGraph, q: string): ReadonlySet<string> | null {
    const needle = q.trim().toLowerCase();
    if (needle === '') return null;
    const matches = new Set<string>();
    graph.forEachNode((key, attrs) => {
        if (attrs.haystack.includes(needle)) matches.add(key);
    });
    return matches;
}

/** @p centre and every document within @p hops links of it, in either direction. */
export function neighbourhood(graph: LinkGraph, centre: string, hops: number): ReadonlySet<string> {
    const seen = new Set([centre]);
    let frontier = [centre];
    for (let depth = 0; depth < hops; depth += 1) {
        const next: string[] = [];
        for (const key of frontier) {
            graph.forEachNeighbor(key, (other) => {
                if (!seen.has(other)) {
                    seen.add(other);
                    next.push(other);
                }
            });
        }
        frontier = next;
    }
    return seen;
}

/** The best-linked of @p matches, most inbound links first. */
export function bestLinked(
    graph: LinkGraph,
    matches: ReadonlySet<string>,
    count: number,
): string[] {
    return [...matches]
        .sort((a, b) => graph.getNodeAttribute(b, 'inbound') - graph.getNodeAttribute(a, 'inbound'))
        .slice(0, count);
}

/**
 * Everything a node's or a link's look depends on: the state, what it
 * derives (the search's matches, the overlay's members and the local graph's
 * documents, each null when off), the hovered node with its neighbours, and
 * the palette.
 */
export interface Scene {
    readonly state: GraphState;
    readonly matches: ReadonlySet<string> | null;
    readonly overlay: ReadonlySet<string> | null;
    readonly local: ReadonlySet<string> | null;
    readonly hovered: string | null;
    readonly neighbours: ReadonlySet<string>;
    readonly theme: GraphTheme;
}

const NONE: ReadonlySet<string> = new Set();

/**
 * The scene of @p state, reusing @p before's matches and local graph when the
 * search, or the centre, local switch and hops, are unchanged.
 */
export function deriveScene(
    model: GraphModel,
    state: GraphState,
    theme: GraphTheme,
    before?: Scene,
): Scene {
    const graph = model.graph;
    const matches =
        before !== undefined && before.state.q === state.q
            ? before.matches
            : searchMatches(graph, state.q);
    const sameLocal =
        before !== undefined &&
        before.state.focus === state.focus &&
        before.state.local === state.local &&
        before.state.hops === state.hops;
    const local = sameLocal
        ? before.local
        : state.local && graph.hasNode(state.focus)
          ? neighbourhood(graph, state.focus, state.hops)
          : null;
    return {
        state,
        matches,
        overlay: state.overlay === 'none' ? null : model.overlays[state.overlay],
        local,
        hovered: before?.hovered ?? null,
        neighbours: before?.neighbours ?? NONE,
        theme,
    };
}

/** @p scene with @p key hovered, or none. */
export function hoverScene(graph: LinkGraph, scene: Scene, key: string | null): Scene {
    return {
        ...scene,
        hovered: key,
        neighbours: key === null ? NONE : new Set(graph.neighbors(key)),
    };
}

function sizeOf(attrs: NodeAttributes, size: SizeBy): number {
    return size === 'uniform' ? 2 : 1.5 + 1.2 * Math.log2(1 + attrs.inbound);
}

/**
 * How a node looks in @p scene, as sigma's node reducer answers it. Search
 * and overlay light the nodes they name and dim the rest; a hovered node and
 * its neighbours, and the selected node, are always lit. A dimmed node keeps
 * an empty label rather than none, so it stays in sigma's label grid and its
 * label comes back without a full refresh.
 */
export function nodeLook(
    key: string,
    attrs: NodeAttributes,
    scene: Scene,
): Partial<NodeDisplayData> {
    const size = sizeOf(attrs, scene.state.size);
    if (scene.local !== null && !scene.local.has(key)) {
        return { x: attrs.x, y: attrs.y, size, label: '', color: scene.theme.dim, hidden: true };
    }
    const hovered = scene.hovered !== null && (key === scene.hovered || scene.neighbours.has(key));
    const focus = key === scene.state.focus;
    const emphasised =
        (scene.matches === null || scene.matches.has(key)) &&
        (scene.overlay === null || scene.overlay.has(key));
    const lit = hovered || focus || emphasised;
    return {
        x: attrs.x,
        y: attrs.y,
        label: lit ? attrs.label : '',
        size,
        color: lit ? attrs.colour : scene.theme.dim,
        zIndex: focus ? 2 : lit ? 1 : 0,
        highlighted: focus,
        hidden: false,
        forceLabel:
            focus ||
            key === scene.hovered ||
            (hovered && scene.neighbours.size <= MAX_NEIGHBOUR_LABELS) ||
            (scene.matches !== null &&
                scene.matches.size <= MAX_MATCH_LABELS &&
                scene.matches.has(key)),
    };
}

/**
 * How a link looks in @p scene. Links light for hover only: dimming them for
 * a search or an overlay would reprocess every link on every keystroke.
 */
export function edgeLook(attrs: EdgeAttributes, scene: Scene): Partial<EdgeDisplayData> {
    if (scene.local !== null && (!scene.local.has(attrs.from) || !scene.local.has(attrs.to))) {
        return { hidden: true, color: scene.theme.edge, size: 0.5 };
    }
    const lit =
        scene.hovered !== null && (attrs.from === scene.hovered || attrs.to === scene.hovered);
    return {
        color: lit ? scene.theme.edgeLit : scene.theme.edge,
        size: lit ? 1.5 : 0.5,
        zIndex: lit ? 1 : 0,
    };
}

/**
 * A node's look as one string, its first two fields whether it shows and its
 * size: a change in those needs sigma's full refresh, any other a partial one.
 */
export function lookKey(look: Partial<NodeDisplayData>): string {
    return [
        look.hidden === true ? 1 : 0,
        look.size,
        look.color,
        look.label,
        look.forceLabel,
        look.zIndex,
        look.highlighted,
    ].join('|');
}

function shapeOf(key: string): string {
    return key.slice(0, key.indexOf('|', 2));
}

/** What a change of scene repaints: the nodes whose look changed, and whether any shows or sizes anew. */
export interface Repaint {
    readonly nodes: readonly string[];
    readonly full: boolean;
}

/**
 * The nodes of @p graph whose look in @p scene differs from @p painted, what
 * each was last drawn as, which it brings up to date. A node never painted,
 * or one that shows, hides or sizes anew, needs a full refresh: sigma rebuilds
 * its label grid and draw order for those.
 */
export function repaint(graph: LinkGraph, painted: Map<string, string>, scene: Scene): Repaint {
    const nodes: string[] = [];
    let full = false;
    graph.forEachNode((key, attrs) => {
        const now = lookKey(nodeLook(key, attrs, scene));
        const before = painted.get(key);
        if (before === now) return;
        painted.set(key, now);
        nodes.push(key);
        if (before === undefined || shapeOf(before) !== shapeOf(now)) full = true;
    });
    return { nodes, full };
}

/** What a hover from @p before's hovered node to @p after's repaints: both nodes, their neighbours and links. */
export function hoverRepaint(
    graph: LinkGraph,
    before: Scene,
    after: Scene,
): { readonly nodes: string[]; readonly edges: string[] } {
    const nodes: string[] = [];
    const edges: string[] = [];
    for (const scene of [before, after]) {
        if (scene.hovered === null) continue;
        nodes.push(scene.hovered, ...scene.neighbours);
        edges.push(...graph.edges(scene.hovered));
    }
    return { nodes, edges };
}
