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
import {
    useCallback,
    useEffect,
    useMemo,
    useRef,
    useState,
    useSyncExternalStore,
    type ReactNode,
    type RefObject,
} from 'react';
import { Link, useLocation, useNavigate, useSearchParams } from 'react-router';
import type Sigma from 'sigma';
import type { NodeHoverDrawingFunction } from 'sigma/rendering';
import type { CameraState } from 'sigma/types';
import { retryable, type GraphQuery } from './client.js';
import { useCompass } from './context.js';
import {
    bestLinked,
    buildModel,
    deriveScene,
    edgeLook,
    graphKey,
    graphParams,
    hoverRepaint,
    hoverScene,
    isSoftwareRenderer,
    lookKey,
    MAX_HOPS,
    nodeLook,
    OTHER,
    OVERLAYS,
    readGraphState,
    repaint,
    SEARCH_DEBOUNCE_MS,
    SIZES,
    THEMES,
    type EdgeAttributes,
    type GraphModel,
    type GraphState,
    type GraphTheme,
    type NodeAttributes,
    type Scene,
    WHOLE_GRAPH_LIMIT,
} from './graph.js';
import { useTranslation } from './i18n/Provider.js';

/** What the screen measured, which the footer shows and the measurement script reads. */
export interface GraphMetrics {
    /** performance.now() at the first frame after sigma drew the graph: from navigation start. */
    readonly firstFrameMs: number;
    /** The WebGL renderer the browser reports. */
    readonly renderer: string;
    readonly software: boolean;
}

/**
 * What the measurement script reads, as window.compassGraph: sigma, the graph
 * it draws and the metrics. The Graph screen sets it while it shows.
 */
interface GraphHook {
    readonly sigma: Sigma<NodeAttributes, EdgeAttributes>;
    readonly graph: GraphModel['graph'];
    metrics?: GraphMetrics;
}

declare global {
    var compassGraph: GraphHook | undefined;
}

const LABEL_FONT = "'Inter', -apple-system, 'Segoe UI', Roboto, Helvetica, Arial, sans-serif";

const SELF_WRITTEN_STATE = { compassGraph: 'written' } as const;

function writtenByScreen(state: unknown): boolean {
    return (
        typeof state === 'object' &&
        state !== null &&
        'compassGraph' in state &&
        state.compassGraph === SELF_WRITTEN_STATE.compassGraph
    );
}

function themeOf(root: HTMLElement): GraphTheme {
    return root.dataset['theme'] === 'light' ? THEMES.light : THEMES.dark;
}

function useGraphTheme(): GraphTheme {
    return useSyncExternalStore(
        (changed) => {
            const watch = new MutationObserver(changed);
            watch.observe(document.documentElement, { attributeFilter: ['data-theme'] });
            return () => watch.disconnect();
        },
        () => themeOf(document.documentElement),
        () => THEMES.dark,
    );
}

/** sigma's own hover box is white, which hides a light label; this one takes the palette. */
function hoverDrawer(
    theme: () => GraphTheme,
): NodeHoverDrawingFunction<NodeAttributes, EdgeAttributes> {
    return (context, data, settings) => {
        const palette = theme();
        const size = settings.labelSize;
        context.font = `600 ${size}px ${settings.labelFont}`;
        const label = data.label ?? '';
        const width = context.measureText(label).width;
        const pad = 4;
        const x = data.x + data.size + 3;
        context.beginPath();
        context.arc(data.x, data.y, data.size + 2, 0, Math.PI * 2);
        context.fillStyle = palette.tip;
        context.fill();
        context.strokeStyle = palette.edgeLit;
        context.lineWidth = 1.5;
        context.stroke();
        if (label === '') return;
        context.fillStyle = palette.tip;
        context.strokeStyle = palette.tipLine;
        context.lineWidth = 1;
        context.beginPath();
        context.roundRect(x, data.y - size / 2 - pad, width + pad * 2, size + pad * 2, 4);
        context.fill();
        context.stroke();
        context.fillStyle = palette.label;
        context.fillText(label, x + pad, data.y + size / 3);
    };
}

function rendererName(sigma: Sigma<NodeAttributes, EdgeAttributes>): string {
    const canvas = sigma.getCanvases()['nodes'];
    const gl = canvas?.getContext('webgl2') ?? canvas?.getContext('webgl');
    if (gl == null) return '';
    const info = gl.getExtension('WEBGL_debug_renderer_info');
    return String(
        info === null
            ? gl.getParameter(gl.RENDERER)
            : gl.getParameter(info.UNMASKED_RENDERER_WEBGL),
    );
}

export class Stage {
    readonly sigma: Sigma<NodeAttributes, EdgeAttributes>;
    private readonly model: GraphModel;
    private readonly scene: RefObject<Scene>;
    private readonly painted = new Map<string, string>();

    constructor(
        SigmaClass: typeof Sigma,
        container: HTMLElement,
        model: GraphModel,
        scene: RefObject<Scene>,
    ) {
        this.model = model;
        this.scene = scene;
        this.sigma = new SigmaClass<NodeAttributes, EdgeAttributes>(model.graph, container, {
            nodeReducer: (key, attrs) => nodeLook(key, attrs, this.scene.current),
            edgeReducer: (_key, attrs) => edgeLook(attrs, this.scene.current),
            renderEdgeLabels: false,
            labelFont: LABEL_FONT,
            labelSize: 12,
            labelDensity: 0.35,
            labelGridCellSize: 120,
            labelRenderedSizeThreshold: 7,
            labelColor: { color: scene.current.theme.label },
            defaultDrawNodeHover: hoverDrawer(() => this.scene.current.theme),
            zIndex: true,
        });
        repaint(model.graph, this.painted, scene.current);
    }

    draw(): void {
        const changed = repaint(this.model.graph, this.painted, this.scene.current);
        if (changed.full) this.sigma.refresh();
        else if (changed.nodes.length > 0) {
            this.sigma.refresh({
                partialGraph: { nodes: [...changed.nodes] },
                skipIndexation: true,
            });
        }
    }

    hover(key: string | null): void {
        const graph = this.model.graph;
        const before = this.scene.current;
        const after = hoverScene(graph, before, key);
        this.scene.current = after;
        const { nodes, edges } = hoverRepaint(graph, before, after);
        for (const n of nodes) {
            this.painted.set(n, lookKey(nodeLook(n, graph.getNodeAttributes(n), after)));
        }
        this.sigma.refresh({ partialGraph: { nodes, edges }, skipIndexation: true });
    }

    retheme(): void {
        this.sigma.setSetting('labelColor', { color: this.scene.current.theme.label });
        this.painted.clear();
        repaint(this.model.graph, this.painted, this.scene.current);
        this.sigma.refresh();
    }

    fit(keys: Iterable<string>, duration = 500): void {
        const points = [...keys]
            .map((k) => this.sigma.getNodeDisplayData(k))
            .filter((p) => p !== undefined);
        if (points.length === 0) return;
        const xs = points.map((p) => p.x);
        const ys = points.map((p) => p.y);
        const [x0, x1, y0, y1] = [
            Math.min(...xs),
            Math.max(...xs),
            Math.min(...ys),
            Math.max(...ys),
        ];
        const ratio = Math.min(1.2, Math.max(0.04, 1.3 * Math.max(x1 - x0, y1 - y0)));
        void this.sigma
            .getCamera()
            .animate({ x: (x0 + x1) / 2, y: (y0 + y1) / 2, ratio }, { duration });
    }
}

/** The camera a stage left, which the next stage of the same environment takes up. */
export interface SavedCamera {
    readonly environment: string;
    readonly state: CameraState;
}

/** What a stage tells the screen. */
export interface StageEvents {
    readonly select: (key: string) => void;
    readonly open: (key: string) => void;
    readonly drawn: (metrics: GraphMetrics) => void;
    readonly failed: (reason: string) => void;
}

export interface StageMount {
    readonly load: () => Promise<typeof Sigma>;
    readonly container: HTMLElement;
    readonly environment: string;
    readonly model: GraphModel;
    readonly scene: RefObject<Scene>;
    readonly stage: RefObject<Stage | null>;
    readonly camera: RefObject<SavedCamera | null>;
    readonly events: RefObject<StageEvents>;
}

/**
 * Draws the model once sigma loads, at the camera the last stage of the same
 * environment left, else fitted to the local graph when one shows, so a
 * refetch keeps the reader's pan and zoom. Answers the teardown, which keeps
 * the camera and kills sigma.
 */
export function openStage(mount: StageMount): () => void {
    let stage: Stage | null = null;
    let cancelled = false;
    mount
        .load()
        .then((SigmaClass) => {
            if (cancelled) return;
            stage = new Stage(SigmaClass, mount.container, mount.model, mount.scene);
            mount.stage.current = stage;
            const sigma = stage.sigma;
            sigma.on('clickNode', ({ node }) => mount.events.current.select(node));
            sigma.on('doubleClickNode', (event) => {
                event.preventSigmaDefault();
                mount.events.current.open(event.node);
            });
            sigma.on('enterNode', ({ node }) => stage?.hover(node));
            sigma.on('leaveNode', () => stage?.hover(null));
            const hook: GraphHook = { sigma, graph: mount.model.graph };
            globalThis.compassGraph = hook;
            const renderer = rendererName(sigma);
            requestAnimationFrame(() => {
                if (cancelled) return;
                hook.metrics = {
                    firstFrameMs: performance.now(),
                    renderer,
                    software: isSoftwareRenderer(renderer),
                };
                mount.events.current.drawn(hook.metrics);
            });
            const saved = mount.camera.current;
            const { state, local } = mount.scene.current;
            if (saved !== null && saved.environment === mount.environment) {
                sigma.getCamera().setState(saved.state);
            } else if (state.local && local !== null) stage.fit(local, 0);
        })
        .catch((error: unknown) => {
            if (!cancelled) {
                mount.events.current.failed(error instanceof Error ? error.message : String(error));
            }
        });
    return () => {
        cancelled = true;
        if (stage !== null) {
            mount.camera.current = {
                environment: mount.environment,
                state: stage.sigma.getCamera().getState(),
            };
            stage.sigma.kill();
        }
        mount.stage.current = null;
        if (globalThis.compassGraph?.graph === mount.model.graph)
            globalThis.compassGraph = undefined;
    };
}

const loadSigma = (): Promise<typeof Sigma> => import('sigma').then((m) => m.default);

const WHOLE_GRAPH: GraphQuery = { limit: WHOLE_GRAPH_LIMIT };

/**
 * The Graph screen: the environment's ID-link graph as compass laid it out at
 * sync, drawn in WebGL with sigma.js, coloured by type and sized by inbound
 * links, with a search that lights its matches, a local graph around the
 * selected document, the orphans, dead ends and broken links as overlays and
 * the selected document's card, which opens it in the document view.
 */
export function GraphScreen({ environment }: { readonly environment: string }): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const [opened] = useState(() => performance.now());
    const answer = useQuery({
        queryKey: graphKey(inputs.httpBase, environment, WHOLE_GRAPH),
        queryFn: () => client.graph(environment, WHOLE_GRAPH),
        retry: retryable,
        refetchOnWindowFocus: false,
    });
    const untyped = t('graph.untyped');
    const drawable = useMemo(
        () => (answer.data === undefined ? undefined : buildModel(answer.data, untyped)),
        [answer.data, untyped],
    );
    if (answer.isPending) return <p className="text-xs text-ink-faint">{t('graph.loading')}</p>;
    if (answer.isError) {
        return <p role="alert">{t('graph.failed', { reason: answer.error.message })}</p>;
    }
    if (drawable === undefined || drawable.kind === 'empty') {
        return <p className="text-ink-muted">{t('graph.empty', { environment })}</p>;
    }
    if (drawable.kind === 'unplaced') {
        return <Unplaced environment={environment} documents={drawable.documents} />;
    }
    return <Explorer environment={environment} model={drawable.model} opened={opened} />;
}

function Unplaced({
    environment,
    documents,
}: {
    readonly environment: string;
    readonly documents: number;
}): ReactNode {
    const { t, plural } = useTranslation();
    return (
        <div className="grid max-w-160 gap-2 rounded-tile border border-line p-6" role="status">
            <h2 className="text-lg font-semibold">{t('graph.unplaced', { environment })}</h2>
            <p className="text-ink-muted">
                {plural('graph.unplacedDocuments', documents, { environment })}
            </p>
            <p className="text-ink-muted">{t('graph.unplacedFix', { environment })}</p>
            <pre className="rounded-card border border-line bg-surface-raised px-3 py-2 font-mono text-xs">
                compass sync
            </pre>
        </div>
    );
}

function Segments<T extends string>({
    label,
    values,
    chosen,
    name,
    attribute,
    disabled = false,
    onChoose,
}: {
    readonly label: string;
    readonly values: readonly T[];
    readonly chosen: T;
    readonly name: (value: T) => string;
    readonly attribute: string;
    readonly disabled?: boolean;
    readonly onChoose: (value: T) => void;
}): ReactNode {
    return (
        <div
            className="inline-flex flex-wrap overflow-hidden rounded-chip border border-line text-xs"
            role="group"
            aria-label={label}
        >
            {values.map((value) => (
                <button
                    key={value}
                    type="button"
                    {...{ [`data-${attribute}`]: value }}
                    aria-pressed={value === chosen}
                    disabled={disabled}
                    className={
                        'px-2 py-0.5 disabled:opacity-50 ' +
                        (value === chosen
                            ? 'bg-accent-dim text-accent'
                            : 'text-ink-muted hover:text-ink')
                    }
                    onClick={() => onChoose(value)}
                >
                    {name(value)}
                </button>
            ))}
        </div>
    );
}

function Heading({ children }: { readonly children: ReactNode }): ReactNode {
    return (
        <h2 className="text-micro font-semibold uppercase tracking-label text-ink-faint">
            {children}
        </h2>
    );
}

function Explorer({
    environment,
    model,
    opened,
}: {
    readonly environment: string;
    readonly model: GraphModel;
    readonly opened: number;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs } = useCompass();
    const navigate = useNavigate();
    const location = useLocation();
    const [params, setParams] = useSearchParams();
    const theme = useGraphTheme();
    const graph = model.graph;

    const [scene, setScene] = useState(() => deriveScene(model, readGraphState(params), theme));
    const sceneRef = useRef(scene);
    const stageRef = useRef<Stage | null>(null);
    const camera = useRef<SavedCamera | null>(null);
    const container = useRef<HTMLDivElement>(null);
    const searchBox = useRef<HTMLInputElement>(null);
    const [metrics, setMetrics] = useState<GraphMetrics | null>(null);
    const [failure, setFailure] = useState<string | null>(null);
    const [draft, setDraft] = useState(scene.state.q);
    const timer = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);

    // Draws before setScene so the input's handler ends with the graph repainted.
    const commit = useCallback(
        (changes: Partial<GraphState>, write = true): Scene => {
            const before = sceneRef.current;
            const next = deriveScene(model, { ...before.state, ...changes }, before.theme, before);
            sceneRef.current = next;
            stageRef.current?.draw();
            setScene(next);
            const address = graphParams(next.state);
            if (write && address.toString() !== graphParams(before.state).toString()) {
                setParams(address, { replace: true, state: SELF_WRITTEN_STATE });
            }
            return next;
        },
        [model, setParams],
    );

    const fit = useCallback(
        (keys: Iterable<string>, duration?: number) => stageRef.current?.fit(keys, duration),
        [],
    );

    const select = useCallback(
        (key: string, zoom = false) => {
            const next = commit({ focus: key });
            if (key !== '' && zoom) fit(next.local ?? [key, ...graph.neighbors(key)]);
        },
        [commit, fit, graph],
    );

    const openDocument = useCallback(
        (key: string) =>
            navigate(inputs.linkTo({ environment, screen: 'documents', document: key })),
        [navigate, inputs, environment],
    );

    const stageEvents: StageEvents = {
        select,
        open: (key) => void openDocument(key),
        drawn: setMetrics,
        failed: setFailure,
    };
    const events = useRef(stageEvents);
    events.current = stageEvents;

    useEffect(() => {
        const within = container.current;
        if (within === null) return;
        // A refetched model holds other nodes: the scene's search, overlay and local graph follow it.
        sceneRef.current = deriveScene(model, sceneRef.current.state, sceneRef.current.theme);
        setScene(sceneRef.current);
        return openStage({
            load: loadSigma,
            container: within,
            environment,
            model,
            scene: sceneRef,
            stage: stageRef,
            camera,
            events,
        });
    }, [environment, model]);

    useEffect(() => {
        if (sceneRef.current.theme === theme) return;
        sceneRef.current = { ...sceneRef.current, theme };
        stageRef.current?.retheme();
        setScene(sceneRef.current);
    }, [theme]);

    useEffect(() => {
        if (writtenByScreen(location.state)) return;
        const fromAddress = readGraphState(new URLSearchParams(location.search));
        if (
            graphParams(fromAddress).toString() === graphParams(sceneRef.current.state).toString()
        ) {
            return;
        }
        commit(fromAddress, false);
        setDraft(fromAddress.q);
    }, [location, commit]);

    useEffect(() => {
        const escape = (event: KeyboardEvent): void => {
            if (event.key !== 'Escape' || document.activeElement === searchBox.current) return;
            commit({ focus: '', local: false });
        };
        document.addEventListener('keydown', escape);
        return () => document.removeEventListener('keydown', escape);
    }, [commit]);

    useEffect(() => () => clearTimeout(timer.current), []);

    const search = (value: string): Scene => {
        clearTimeout(timer.current);
        return value === sceneRef.current.state.q ? sceneRef.current : commit({ q: value });
    };

    const { state, matches, local } = scene;
    const focused = state.focus !== '' && graph.hasNode(state.focus) ? state.focus : null;
    const shown = matches === null ? [] : bestLinked(graph, matches, 8);
    const hopsText = plural('graph.hops', state.hops);

    return (
        <div className="grid gap-2">
            <div className="grid grid-cols-[minmax(0,1fr)] gap-3 lg:grid-cols-[minmax(0,1fr)_18rem]">
                <div className="relative h-[calc(100vh-13rem)] min-h-96 overflow-hidden rounded-tile border border-line bg-bg-secondary">
                    <div
                        ref={container}
                        className="absolute inset-0"
                        aria-label={t('graph.stage', { environment })}
                        data-testid="graph-stage"
                    />
                    {metrics === null && failure === null ? (
                        <p className="absolute top-3 left-3 text-xs text-ink-faint">
                            {t('graph.drawing')}
                        </p>
                    ) : null}
                    {failure === null ? null : (
                        <p role="alert" className="absolute top-3 left-3">
                            {t('graph.drawFailed', { reason: failure })}
                        </p>
                    )}
                    <GpuWarning metrics={metrics} />
                </div>
                <aside
                    className="grid content-start grid-cols-[minmax(0,1fr)] gap-5 text-xs lg:h-[calc(100vh-13rem)] lg:overflow-auto"
                    data-testid="graph-panel"
                >
                    <section className="grid grid-cols-[minmax(0,1fr)] gap-1.5">
                        <label htmlFor="graph-search">
                            <Heading>{t('graph.search')}</Heading>
                        </label>
                        <input
                            id="graph-search"
                            ref={searchBox}
                            type="search"
                            value={draft}
                            aria-label={t('graph.searchLabel')}
                            placeholder={t('graph.searchPlaceholder')}
                            autoComplete="off"
                            className="rounded-chip border border-line bg-bg-primary px-2 py-1 text-[13px] outline-none placeholder:text-ink-faint"
                            onChange={(event) => {
                                const value = event.target.value;
                                setDraft(value);
                                clearTimeout(timer.current);
                                timer.current = setTimeout(() => search(value), SEARCH_DEBOUNCE_MS);
                            }}
                            onKeyDown={(event) => {
                                if (event.key !== 'Enter') return;
                                const next = search(event.currentTarget.value);
                                const first =
                                    next.matches === null
                                        ? undefined
                                        : bestLinked(graph, next.matches, 1)[0];
                                if (first !== undefined) select(first, true);
                            }}
                        />
                        {matches === null ? null : (
                            <p className="text-ink-faint" data-testid="graph-match-count">
                                {plural('graph.matches', matches.size)}
                            </p>
                        )}
                        <ol
                            className="grid grid-cols-[minmax(0,1fr)] gap-0.5"
                            data-testid="graph-matches"
                        >
                            {shown.map((key) => (
                                <li key={key}>
                                    <button
                                        type="button"
                                        className="block w-full truncate text-left text-ink-muted hover:text-ink"
                                        title={graph.getNodeAttribute(key, 'path')}
                                        onClick={() => select(key, true)}
                                    >
                                        {graph.getNodeAttribute(key, 'label')}
                                    </button>
                                </li>
                            ))}
                        </ol>
                    </section>
                    <section className="grid grid-cols-[minmax(0,1fr)] gap-1.5">
                        <Heading>{t('graph.local')}</Heading>
                        <p className="text-ink-faint" data-testid="graph-centre">
                            {focused === null
                                ? t('graph.noCentre')
                                : local === null
                                  ? t('graph.centre', {
                                        title: graph.getNodeAttribute(focused, 'label'),
                                    })
                                  : t('graph.centreWithin', {
                                        title: graph.getNodeAttribute(focused, 'label'),
                                        documents: plural('graph.documents', local.size),
                                        hops: hopsText,
                                    })}
                        </p>
                        <div className="flex items-center gap-2">
                            <input
                                type="range"
                                min={1}
                                max={MAX_HOPS}
                                step={1}
                                value={state.hops}
                                disabled={focused === null}
                                aria-label={t('graph.hopsLabel')}
                                className="flex-1"
                                onChange={(event) => {
                                    const next = commit({
                                        hops: Number(event.target.value),
                                        local: focused !== null,
                                    });
                                    if (next.local !== null) fit(next.local);
                                }}
                            />
                            <output className="w-12 text-ink-muted">{hopsText}</output>
                        </div>
                        <Segments
                            label={t('graph.local')}
                            values={['whole', 'local'] as const}
                            chosen={local === null ? 'whole' : 'local'}
                            name={(v) => t(`graph.scope.${v}`)}
                            attribute="local"
                            disabled={focused === null}
                            onChoose={(v) => {
                                const next = commit({ local: v === 'local' });
                                fit(next.local ?? graph.nodes(), 400);
                            }}
                        />
                    </section>
                    <section className="grid grid-cols-[minmax(0,1fr)] gap-1.5">
                        <Heading>{t('graph.overlay')}</Heading>
                        <Segments
                            label={t('graph.overlay')}
                            values={OVERLAYS}
                            chosen={state.overlay}
                            name={(v) => t(`graph.overlays.${v}`)}
                            attribute="overlay"
                            onChoose={(overlay) => commit({ overlay })}
                        />
                        <p className="text-ink-faint" data-testid="graph-overlay-count">
                            {t(`graph.overlayText.${state.overlay}`, {
                                orphans: plural('graph.orphans', model.overlays.orphans.size),
                                deadends: plural('graph.deadends', model.overlays.deadends.size),
                                broken: plural('graph.documents', model.overlays.broken.size),
                            })}
                        </p>
                    </section>
                    <section className="grid grid-cols-[minmax(0,1fr)] gap-1.5">
                        <Heading>{t('graph.size')}</Heading>
                        <Segments
                            label={t('graph.size')}
                            values={SIZES}
                            chosen={state.size}
                            name={(v) => t(`graph.sizes.${v}`)}
                            attribute="size"
                            onChoose={(size) => commit({ size })}
                        />
                    </section>
                    {focused === null ? null : (
                        <DocumentCard environment={environment} model={model} id={focused} />
                    )}
                    <section className="grid grid-cols-[minmax(0,1fr)] gap-1.5">
                        <Heading>{t('graph.colour')}</Heading>
                        <Legend model={model} />
                    </section>
                </aside>
            </div>
            <footer
                className="flex flex-wrap gap-x-4 gap-y-1 text-micro text-ink-faint"
                data-testid="graph-footer"
            >
                <span>
                    {plural('graph.nodes', graph.order)}, {plural('graph.edges', graph.size)}
                </span>
                {metrics === null ? null : (
                    <span>
                        {t('graph.firstFrame', { ms: Math.round(metrics.firstFrameMs - opened) })}
                    </span>
                )}
                {model.truncated ? (
                    <span className="text-warn" data-testid="graph-truncated">
                        {t('graph.shown', {
                            shown: graph.order + model.waiting,
                            documents: plural('graph.documents', model.total),
                        })}
                    </span>
                ) : null}
                {model.waiting === 0 ? null : (
                    <span data-testid="graph-waiting">
                        {plural('graph.waiting', model.waiting)}
                    </span>
                )}
                {model.layout === undefined ? null : (
                    <span>
                        {t(model.layout.settled ? 'graph.laidOut' : 'graph.laidOutUnsettled', {
                            iterations: model.layout.iterations,
                            when: model.layout.laid_out_at,
                        })}
                    </span>
                )}
                {metrics === null ? null : (
                    <span
                        className={metrics.software ? 'text-warn' : undefined}
                        data-testid="graph-renderer"
                    >
                        {metrics.renderer}
                    </span>
                )}
            </footer>
        </div>
    );
}

/** The warning that the browser draws the graph on the CPU, once the stage has measured it. */
export function GpuWarning({ metrics }: { readonly metrics: GraphMetrics | null }): ReactNode {
    const { t } = useTranslation();
    if (metrics?.software !== true) return null;
    return (
        <p
            role="alert"
            data-testid="gpu-warning"
            className="absolute top-3 right-3 left-3 rounded-card border border-warn bg-surface-overlay p-3 text-xs text-ink-muted"
        >
            <strong className="text-warn">{t('graph.gpuTitle')}</strong>{' '}
            {t('graph.gpu', { renderer: metrics.renderer })}
        </p>
    );
}

function DocumentCard({
    environment,
    model,
    id,
}: {
    readonly environment: string;
    readonly model: GraphModel;
    readonly id: string;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs } = useCompass();
    const a = model.graph.getNodeAttributes(id);
    const chip = 'rounded-chip border border-line px-1.5';
    return (
        <section className="grid grid-cols-[minmax(0,1fr)] gap-1.5" data-testid="graph-card">
            <Heading>{t('graph.document')}</Heading>
            <div className="grid gap-1.5 rounded-card border border-line bg-surface-raised p-3">
                <div className="flex flex-wrap gap-1 text-ink-faint">
                    <span className={chip}>{a.kind}</span>
                    {a.state === null ? null : <span className={chip}>{a.state}</span>}
                </div>
                <h3 className="text-[13px] leading-snug font-semibold text-ink">{a.label}</h3>
                <div className="font-mono break-all text-ink-faint">{a.path}</div>
                <div className="flex flex-wrap gap-x-3 text-ink-muted">
                    <span>{plural('graph.inbound', a.inbound)}</span>
                    <span>{plural('graph.outbound', a.outbound)}</span>
                    {a.broken === 0 ? null : (
                        <span className="text-warn">{plural('graph.brokenLinks', a.broken)}</span>
                    )}
                </div>
                {a.tags.length === 0 ? null : (
                    <div className="flex flex-wrap gap-1 text-ink-faint">
                        {a.tags.map((tag) => (
                            <span key={tag} className={chip}>
                                {tag}
                            </span>
                        ))}
                    </div>
                )}
                <div className="font-mono break-all text-ink-faint">{t('graph.id', { id })}</div>
                <Link
                    className="text-accent hover:underline"
                    to={inputs.linkTo({ environment, screen: 'documents', document: id })}
                    data-testid="graph-open"
                >
                    {t('graph.open')}
                </Link>
            </div>
        </section>
    );
}

function Legend({ model }: { readonly model: GraphModel }): ReactNode {
    const { plural } = useTranslation();
    const named = model.legend.filter((l) => l.colour !== OTHER);
    const rest = model.legend.filter((l) => l.colour === OTHER);
    const row = (key: string, colour: string, name: string, count: number, title?: string) => (
        <li key={key} className="flex items-center gap-2" title={title}>
            <span className="size-2.5 shrink-0 rounded-full" style={{ background: colour }} />
            <span className="min-w-0 flex-1 truncate text-ink-muted">{name}</span>
            <span className="text-ink-faint tabular-nums">{count}</span>
        </li>
    );
    return (
        <ul className="grid gap-0.5" data-testid="graph-legend">
            {named.map((l) => row(l.type, l.colour, l.type, l.count))}
            {rest.length === 0
                ? null
                : row(
                      'other',
                      OTHER,
                      plural('graph.otherTypes', rest.length),
                      rest.reduce((sum, l) => sum + l.count, 0),
                      rest.map((l) => `${l.type} ${l.count}`).join(', '),
                  )}
        </ul>
    );
}
