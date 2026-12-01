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
import { useState, type ReactNode } from 'react';
import { Link } from 'react-router';
import {
    DISAGREEMENT_KINDS,
    retryable,
    type Disagreement,
    type SprintChartsResponse,
} from './client.js';
import {
    BASELINE,
    CHART,
    burnupOf,
    columnsOf,
    dayLabelEvery,
    ellipsized,
    monthDay,
    ticks,
    type ColumnPoint,
} from './charts.js';
import { useCompass } from './context.js';
import { useTranslation } from './i18n/Provider.js';
import { shortTitle } from './sprint.js';

interface Tip {
    readonly text: string;
    readonly x: number;
    readonly y: number;
    readonly fractionAcross: number;
}

type ShowTip = (mark: SVGElement) => void;

function Axis({ max }: { readonly max: number }): ReactNode {
    return (
        <>
            {ticks(max).map((tick) => (
                <g key={tick.value}>
                    <line
                        className="stroke-line-subtle"
                        x1={CHART.left}
                        x2={CHART.width - CHART.right}
                        y1={tick.y}
                        y2={tick.y}
                    />
                    <text
                        className="fill-ink-faint"
                        x={CHART.left - 6}
                        y={tick.y + 3.5}
                        textAnchor="end"
                    >
                        {tick.value.toLocaleString('en')}
                    </text>
                </g>
            ))}
            <line
                className="stroke-line"
                x1={CHART.left}
                x2={CHART.width - CHART.right}
                y1={BASELINE}
                y2={BASELINE}
            />
        </>
    );
}

const CORNER_RADIUS = 4;

function columnPath(x: number, y: number, width: number, height: number): string {
    const r = Math.min(CORNER_RADIUS, width / 2, height);
    return `M${x},${BASELINE}V${y + r}q0,-${r} ${r},-${r}h${width - 2 * r}q${r},0 ${r},${r}V${BASELINE}z`;
}

function ColumnChart({
    points,
    labelEvery = 1,
    values = true,
    showTip,
    labelledBy,
}: {
    readonly points: readonly ColumnPoint[];
    readonly labelEvery?: number;
    readonly values?: boolean;
    readonly showTip: ShowTip;
    readonly labelledBy: string;
}): ReactNode {
    const { max, columns } = columnsOf(points);
    return (
        <svg viewBox={`0 0 ${CHART.width} ${CHART.height}`} role="img" aria-labelledby={labelledBy}>
            <Axis max={max} />
            {columns.map((c, i) => (
                <g key={`${c.label}-${i}`} className="group" data-value={c.value}>
                    <rect
                        className="cursor-crosshair fill-transparent"
                        x={c.slotX}
                        y={CHART.top}
                        width={c.slotWidth}
                        height={BASELINE - CHART.top}
                        data-tip={c.tip}
                        onPointerEnter={(event) => showTip(event.currentTarget)}
                    />
                    {c.future ? (
                        <rect
                            className="pointer-events-none fill-none stroke-accent [stroke-dasharray:2_2]"
                            x={c.x}
                            y={BASELINE - Math.max(6, c.height)}
                            width={c.width}
                            height={Math.max(6, c.height)}
                        />
                    ) : c.height > 0 ? (
                        <path
                            className="pointer-events-none fill-accent group-hover:fill-accent-bright"
                            d={columnPath(c.x, c.y, c.width, c.height)}
                        />
                    ) : null}
                    {c.label !== '' && i % labelEvery === 0 ? (
                        <text
                            className="fill-ink-faint"
                            x={c.x + c.width / 2}
                            y={CHART.height - 8}
                            textAnchor="middle"
                        >
                            {ellipsized(c.label, c.slotWidth * labelEvery)}
                        </text>
                    ) : null}
                    {values && c.value > 0 ? (
                        <text
                            className="fill-ink-muted font-semibold"
                            x={c.x + c.width / 2}
                            y={c.y - 4}
                            textAnchor="middle"
                        >
                            {c.value}
                        </text>
                    ) : null}
                </g>
            ))}
        </svg>
    );
}

function BurnupChart({
    charts,
    showTip,
    labelledBy,
}: {
    readonly charts: SprintChartsResponse;
    readonly showTip: ShowTip;
    readonly labelledBy: string;
}): ReactNode {
    const { t } = useTranslation();
    const burnup = burnupOf(charts);
    if (burnup === undefined)
        return <p className="text-xs text-ink-faint">{t('charts.noneDone')}</p>;
    const end = burnup.steps[burnup.steps.length - 1];
    const endX = end === undefined ? CHART.left : end.x + end.width;
    return (
        <svg viewBox={`0 0 ${CHART.width} ${CHART.height}`} role="img" aria-labelledby={labelledBy}>
            <Axis max={burnup.max} />
            <line
                className="stroke-ink-faint [stroke-dasharray:5_4] [stroke-width:1.5]"
                x1={CHART.left}
                x2={CHART.width - CHART.right}
                y1={burnup.scopeY}
                y2={burnup.scopeY}
            />
            <text className="fill-ink-faint" x={CHART.left + 4} y={burnup.scopeY - 5}>
                {t('charts.scopeOf', { scope: charts.scope })}
            </text>
            <path className="fill-accent opacity-10" d={burnup.area} />
            <path
                className="fill-none stroke-accent [stroke-linejoin:round] [stroke-width:2]"
                d={burnup.line}
            />
            {end === undefined ? null : (
                <>
                    <circle
                        className="fill-accent stroke-surface-raised [stroke-width:2]"
                        cx={endX}
                        cy={end.y}
                        r={4}
                    />
                    <text
                        className="fill-ink-muted font-semibold"
                        x={endX - 8}
                        y={end.y - 10}
                        textAnchor="end"
                    >
                        {t('charts.doneAtEnd', { done: end.done })}
                    </text>
                </>
            )}
            <text className="fill-ink-faint" x={CHART.left} y={CHART.height - 8}>
                {monthDay(burnup.first)}
            </text>
            <text
                className="fill-ink-faint"
                x={CHART.width - CHART.right}
                y={CHART.height - 8}
                textAnchor="end"
            >
                {monthDay(burnup.last)}
            </text>
            {burnup.steps.map((s) => (
                <rect
                    key={s.date}
                    className="cursor-crosshair fill-transparent"
                    x={s.x}
                    y={CHART.top}
                    width={s.width}
                    height={BASELINE - CHART.top}
                    data-tip={t('charts.burnupTip', {
                        date: s.date,
                        done: s.done,
                        scope: charts.scope,
                    })}
                    onPointerEnter={(event) => showTip(event.currentTarget)}
                />
            ))}
        </svg>
    );
}

function ChartCard({
    id,
    title,
    note,
    legend,
    head,
    rows,
    children,
}: {
    readonly id: string;
    readonly title: string;
    readonly note: string;
    readonly legend?: ReactNode;
    readonly head: readonly string[];
    readonly rows: readonly (readonly (string | number)[])[];
    readonly children: (showTip: ShowTip, labelledBy: string) => ReactNode;
}): ReactNode {
    const { t } = useTranslation();
    const [table, setTable] = useState(false);
    const [tip, setTip] = useState<Tip | undefined>(undefined);
    const showTip: ShowTip = (mark) => {
        const card = mark.closest('section')?.getBoundingClientRect();
        const at = mark.getBoundingClientRect();
        if (card === undefined || card.width === 0) return;
        const x = at.left + at.width / 2 - card.left;
        setTip({
            text: mark.dataset['tip'] ?? '',
            x,
            y: at.top - card.top,
            fractionAcross: Math.min(1, Math.max(0, x / card.width)),
        });
    };
    const titleId = `chart-${id}`;
    return (
        <section
            aria-labelledby={titleId}
            className="relative grid min-w-0 content-start gap-1.5 rounded-card border border-line bg-surface-raised px-4 pt-3.5 pb-3"
            data-chart={id}
            onPointerLeave={() => setTip(undefined)}
        >
            <h3 className="flex items-baseline gap-2 text-sm font-semibold">
                <span id={titleId}>{title}</span>
                <button
                    type="button"
                    className="ml-auto text-xs font-normal text-ink-muted hover:text-ink"
                    onClick={() => setTable(!table)}
                >
                    {table ? t('charts.chart') : t('charts.table')}
                </button>
            </h3>
            {legend}
            {table ? (
                <div className="overflow-x-auto">
                    <table className="w-full text-left text-sm" data-testid="chart-table">
                        <thead className="text-micro uppercase tracking-label text-ink-faint">
                            <tr>
                                {head.map((h, i) => (
                                    <th
                                        key={h}
                                        className={`py-1 pr-3 font-semibold ${i ? 'text-right' : ''}`}
                                    >
                                        {h}
                                    </th>
                                ))}
                            </tr>
                        </thead>
                        <tbody className="divide-y divide-line-subtle">
                            {rows.map((row, r) => (
                                <tr key={r}>
                                    {row.map((cell, i) => (
                                        <td
                                            key={i}
                                            className={`py-1 pr-3 ${i ? 'text-right font-mono text-xs' : ''}`}
                                        >
                                            {cell}
                                        </td>
                                    ))}
                                </tr>
                            ))}
                        </tbody>
                    </table>
                </div>
            ) : (
                <div className="text-[11px] max-md:text-[17px] [&_svg]:block [&_svg]:h-auto [&_svg]:w-full [&_svg]:overflow-visible">
                    {children(showTip, titleId)}
                </div>
            )}
            <p className="text-xs leading-normal text-ink-faint">{note}</p>
            {tip === undefined || table ? null : (
                <div
                    role="tooltip"
                    className="pointer-events-none absolute z-10 w-max max-w-full rounded-chip border border-line bg-surface-overlay px-2 py-1 text-xs text-ink shadow"
                    style={{
                        left: tip.x,
                        top: tip.y - 6,
                        transform: `translate(${-100 * tip.fractionAcross}%, -100%)`,
                    }}
                >
                    {tip.text}
                </div>
            )}
        </section>
    );
}

function Disagreements({
    environment,
    disagreements,
}: {
    readonly environment: string;
    readonly disagreements: readonly Disagreement[];
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs } = useCompass();
    if (disagreements.length === 0) return null;
    return (
        <details
            className="rounded-card border border-warn/40 px-3.5 py-2.5 text-sm"
            data-testid="chart-disagreements"
        >
            <summary className="cursor-pointer">
                <b>{plural('charts.disagree', disagreements.length)}</b>{' '}
                <span className="text-ink-muted">{t('charts.leftOut')}</span>
            </summary>
            {DISAGREEMENT_KINDS.map((kind) => {
                const of = disagreements.filter((d) => d.kind === kind);
                if (of.length === 0) return null;
                return (
                    <div key={kind} className="mt-2">
                        <p className="text-ink-muted">
                            {t(`charts.kind.${kind}`, { count: of.length })}
                        </p>
                        <ul className="mt-1 list-disc pl-5">
                            {of.map((d, i) => (
                                <li key={`${d.story_id}-${d.task_id}-${i}`}>
                                    <Link
                                        className="text-accent hover:underline"
                                        to={inputs.linkTo({
                                            environment,
                                            screen: 'documents',
                                            document: d.task_id === '' ? d.story_id : d.task_id,
                                        })}
                                    >
                                        {shortTitle(d.task)}
                                    </Link>{' '}
                                    <span className="text-ink-faint">
                                        {t('charts.inStory', { story: shortTitle(d.story) })}
                                        {kind === 'row_state_differs'
                                            ? `: ${t('charts.states', { row: d.row_state, page: d.document_state })}`
                                            : ''}
                                    </span>
                                </li>
                            ))}
                        </ul>
                    </div>
                );
            })}
        </details>
    );
}

const capitalised = (state: string): string => state.charAt(0) + state.slice(1).toLowerCase();

export function SprintCharts({
    environment,
    sprint,
}: {
    readonly environment: string;
    readonly sprint: string;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const charts = useQuery({
        queryKey: ['compass', inputs.httpBase, 'charts', environment, sprint],
        queryFn: () => client.charts(environment, sprint),
        retry: retryable,
    });
    if (charts.isPending) return <p className="text-xs text-ink-faint">{t('charts.loading')}</p>;
    if (charts.isError) {
        return <p role="alert">{t('charts.failed', { reason: charts.error.message })}</p>;
    }
    const c = charts.data;
    return (
        <div className="grid gap-4">
            <Disagreements environment={environment} disagreements={c.disagreements} />
            <div className="grid gap-4 md:grid-cols-2">
                <ChartCard
                    id="velocity"
                    title={t('charts.velocity')}
                    note={t('charts.velocityNote')}
                    head={[t('charts.sprint'), t('charts.storiesDone')]}
                    rows={c.velocity.map((v) => [v.title, v.done])}
                >
                    {(showTip, labelledBy) => (
                        <ColumnChart
                            showTip={showTip}
                            labelledBy={labelledBy}
                            points={c.velocity.map((v) => ({
                                label: v.title,
                                value: v.done,
                                tip: plural('charts.velocityTip', v.done, { sprint: v.title }),
                            }))}
                        />
                    )}
                </ChartCard>
                <ChartCard
                    id="burnup"
                    title={t('charts.burnup')}
                    note={
                        c.per_day_truncated
                            ? t('charts.burnupTruncated', {
                                  days: c.per_day.length,
                                  from: c.per_day[0]?.date ?? '',
                              })
                            : t('charts.burnupNote')
                    }
                    legend={
                        <div className="flex gap-4 text-xs text-ink-muted">
                            <span className="flex items-center gap-1.5">
                                <i className="inline-block h-0.5 w-3.5 bg-accent" />
                                {t('charts.done')}
                            </span>
                            <span className="flex items-center gap-1.5">
                                <i className="inline-block w-3.5 border-t-[1.5px] border-dashed border-ink-faint" />
                                {t('charts.scope')}
                            </span>
                        </div>
                    }
                    head={[t('charts.date'), t('charts.tasksDone')]}
                    rows={[...c.burnup.map((p) => [p.date, p.done]), [t('charts.scope'), c.scope]]}
                >
                    {(showTip, labelledBy) => (
                        <BurnupChart charts={c} showTip={showTip} labelledBy={labelledBy} />
                    )}
                </ChartCard>
                <ChartCard
                    id="per-day"
                    title={t('charts.perDay')}
                    note={
                        c.per_day.length === 0
                            ? t('charts.noStart')
                            : c.per_day_truncated
                              ? t('charts.perDayTruncated', {
                                    days: c.per_day.length,
                                    from: c.per_day[0]?.date ?? '',
                                    to: c.per_day[c.per_day.length - 1]?.date ?? '',
                                })
                              : t('charts.perDayNote')
                    }
                    head={[t('charts.day'), t('charts.date'), t('charts.done')]}
                    rows={c.per_day.map((p) => [
                        p.day,
                        p.date,
                        p.future ? t('charts.future', { done: p.done }) : p.done,
                    ])}
                >
                    {(showTip, labelledBy) =>
                        c.per_day.length === 0 ? null : (
                            <ColumnChart
                                showTip={showTip}
                                labelledBy={labelledBy}
                                labelEvery={dayLabelEvery(c.per_day.length)}
                                values={false}
                                points={c.per_day.map((p) => ({
                                    label: monthDay(p.date),
                                    value: p.done,
                                    future: p.future,
                                    tip: t(p.future ? 'charts.dayTipFuture' : 'charts.dayTip', {
                                        day: p.day,
                                        date: p.date,
                                        done: p.done,
                                    }),
                                }))}
                            />
                        )
                    }
                </ChartCard>
                <ChartCard
                    id="by-state"
                    title={t('charts.byState')}
                    note={t('charts.byStateNote')}
                    head={[t('charts.state'), t('charts.tasks')]}
                    rows={c.by_state.map((s) => [capitalised(s.state), s.count])}
                >
                    {(showTip, labelledBy) => (
                        <ColumnChart
                            showTip={showTip}
                            labelledBy={labelledBy}
                            points={c.by_state.map((s) => ({
                                label: capitalised(s.state),
                                value: s.count,
                                tip: plural('charts.stateTip', s.count, {
                                    state: capitalised(s.state),
                                }),
                            }))}
                        />
                    )}
                </ChartCard>
            </div>
            <p className="text-xs text-ink-faint" data-testid="charts-computed">
                {t('charts.computed', { today: c.today, synced: c.synced_at })}
            </p>
        </div>
    );
}
