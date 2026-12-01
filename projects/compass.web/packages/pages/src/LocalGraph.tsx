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
import { useMemo, useState, type ReactNode } from 'react';
import { Link } from 'react-router';
import { retryable, type GraphResponse } from './client.js';
import { useCompass } from './context.js';
import { graphKey, MAX_HOPS, typeColours } from './graph.js';
import { useTranslation } from './i18n/Provider.js';

const WIDTH = 256;
const HEIGHT = 192;
const PAD = 10;

interface Dot {
    readonly id: string;
    readonly title: string;
    readonly x: number;
    readonly y: number;
    readonly r: number;
    readonly colour: string;
}

/** What the local graph draws of an answer. */
export type LocalPicture =
    | { readonly kind: 'unplaced' }
    | { readonly kind: 'alone' }
    | {
          readonly kind: 'drawn';
          readonly dots: readonly Dot[];
          readonly lines: readonly { readonly from: Dot; readonly to: Dot }[];
          /** The documents answered, of `total` within the hops. */
          readonly answered: number;
          readonly total: number;
          readonly truncated: boolean;
          /** The answered documents without a position yet, which the picture leaves out. */
          readonly waiting: number;
      };

/**
 * The picture of @p response around @p centre at compass's positions, scaled
 * to the box: the answered documents that have a position, each coloured by
 * type and sized by its links within the answer. One dot is no picture, so
 * fewer than two laid-out documents are unplaced.
 */
export function localPicture(response: GraphResponse, centre: string): LocalPicture {
    const nodes = response.nodes;
    if (nodes.length <= 1) return { kind: 'alone' };
    const degree = new Array<number>(nodes.length).fill(0);
    for (const e of response.edges) {
        degree[e.source] = (degree[e.source] ?? 0) + 1;
        degree[e.target] = (degree[e.target] ?? 0) + 1;
    }
    const kept = nodes.flatMap((n, i) =>
        n.x == null || n.y == null ? [] : [{ n, i, x: n.x, y: n.y, d: degree[i] ?? 0 }],
    );
    if (kept.length < 2) return { kind: 'unplaced' };
    const xs = kept.map((k) => k.x);
    const ys = kept.map((k) => k.y);
    const [x0, x1, y0, y1] = [Math.min(...xs), Math.max(...xs), Math.min(...ys), Math.max(...ys)];
    const scale = Math.min((WIDTH - 2 * PAD) / (x1 - x0 || 1), (HEIGHT - 2 * PAD) / (y1 - y0 || 1));
    const offsetX = (WIDTH - (x1 - x0) * scale) / 2;
    const offsetY = (HEIGHT - (y1 - y0) * scale) / 2;
    const { colour } = typeColours(kept.map((k) => k.n.type));
    const dots = new Map<number, Dot>();
    for (const { n, i, x, y, d } of kept) {
        dots.set(i, {
            id: n.id,
            title: n.title === '' ? n.path : n.title,
            x: offsetX + (x - x0) * scale,
            y: HEIGHT - offsetY - (y - y0) * scale,
            r: n.id === centre ? 5 : 2 + Math.log2(1 + d) * 0.8,
            colour: colour.get(n.type) ?? '',
        });
    }
    const lines = response.edges.flatMap((e) => {
        const from = dots.get(e.source);
        const to = dots.get(e.target);
        return from === undefined || to === undefined ? [] : [{ from, to }];
    });
    return {
        kind: 'drawn',
        dots: [...dots.values()],
        lines,
        answered: nodes.length,
        total: response.total,
        truncated: response.truncated,
        waiting: nodes.length - kept.length,
    };
}

/**
 * The open document's local graph in the document view: the documents within
 * a few links of it, at the positions compass laid them out at, each opening
 * its document. Drawn in SVG, not WebGL, as it shows on every document.
 */
export function LocalGraph({
    environment,
    id,
}: {
    readonly environment: string;
    readonly id: string;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const [hops, setHops] = useState(1);
    const answer = useQuery({
        queryKey: graphKey(inputs.httpBase, environment, { around: { id, hops } }),
        queryFn: () => client.graph(environment, { around: { id, hops } }),
        retry: retryable,
    });
    const picture = useMemo(
        () => (answer.data === undefined ? undefined : localPicture(answer.data, id)),
        [answer.data, id],
    );
    return (
        <section aria-labelledby="document-graph" className="grid grid-cols-[minmax(0,1fr)] gap-1">
            <div className="flex items-center justify-between gap-2">
                <h2
                    id="document-graph"
                    className="text-micro font-semibold uppercase tracking-label text-ink-faint"
                >
                    {t('graph.localTitle')}
                </h2>
                <select
                    aria-label={t('graph.hopsLabel')}
                    className="rounded-chip border border-line bg-bg-primary px-1 text-micro text-ink-muted"
                    value={hops}
                    onChange={(event) => setHops(Number(event.target.value))}
                >
                    {Array.from({ length: MAX_HOPS }, (_, i) => i + 1).map((n) => (
                        <option key={n} value={n}>
                            {plural('graph.hops', n)}
                        </option>
                    ))}
                </select>
            </div>
            {answer.isPending ? (
                <p className="text-ink-faint">{t('graph.loading')}</p>
            ) : answer.isError ? (
                <p role="alert">{t('graph.failed', { reason: answer.error.message })}</p>
            ) : picture === undefined || picture.kind === 'alone' ? (
                <p className="text-ink-faint">{t('graph.localAlone')}</p>
            ) : picture.kind === 'unplaced' ? (
                <p className="text-ink-faint">{t('graph.localUnplaced')}</p>
            ) : (
                <>
                    <svg
                        viewBox={`0 0 ${WIDTH} ${HEIGHT}`}
                        className="w-full rounded-card border border-line bg-bg-secondary"
                        role="img"
                        aria-label={t('graph.localTitle')}
                        data-testid="local-graph"
                    >
                        <g className="stroke-line" strokeWidth={0.6}>
                            {picture.lines.map(({ from, to }) => (
                                <line
                                    key={`${from.id} ${to.id}`}
                                    x1={from.x}
                                    y1={from.y}
                                    x2={to.x}
                                    y2={to.y}
                                />
                            ))}
                        </g>
                        {picture.dots.map((dot) => (
                            <Link
                                key={dot.id}
                                to={inputs.linkTo({
                                    environment,
                                    screen: 'documents',
                                    document: dot.id,
                                })}
                                data-node={dot.id}
                            >
                                <title>{dot.title}</title>
                                <circle
                                    cx={dot.x}
                                    cy={dot.y}
                                    r={dot.r}
                                    fill={dot.colour}
                                    className={
                                        dot.id === id
                                            ? 'stroke-accent'
                                            : 'stroke-transparent hover:stroke-ink'
                                    }
                                    strokeWidth={dot.id === id ? 2 : 1.5}
                                />
                            </Link>
                        ))}
                    </svg>
                    <p className="text-ink-faint" data-testid="local-graph-count">
                        {picture.truncated
                            ? t('graph.shown', {
                                  shown: picture.answered,
                                  documents: plural('graph.documents', picture.total),
                              })
                            : plural('graph.documents', picture.total)}
                    </p>
                    {picture.waiting === 0 ? null : (
                        <p className="text-ink-faint" data-testid="local-graph-waiting">
                            {plural('graph.waiting', picture.waiting)}
                        </p>
                    )}
                </>
            )}
        </section>
    );
}
