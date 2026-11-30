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

import type { SprintChartsResponse } from './client.js';

export const CHART = { width: 560, height: 230, top: 16, right: 12, bottom: 26, left: 34 } as const;

const INNER_WIDTH = CHART.width - CHART.left - CHART.right;
const INNER_HEIGHT = CHART.height - CHART.top - CHART.bottom;
const MAX_COLUMN_WIDTH = 24;
export const BASELINE = CHART.top + INNER_HEIGHT;

export function niceMax(value: number): number {
    if (value <= 5) return Math.max(1, value);
    const step = 10 ** Math.floor(Math.log10(value));
    return ([1, 2, 5, 10].find((k) => k * step >= value) ?? 10) * step;
}

export interface Tick {
    readonly value: number;
    readonly y: number;
}

export function ticks(max: number): Tick[] {
    const values = max <= 5 ? Array.from({ length: max + 1 }, (_, i) => i) : [0, max / 2, max];
    return values.map((value) => ({ value, y: BASELINE - (INNER_HEIGHT * value) / max }));
}

const CHARACTER_WIDTH = 10;

export function ellipsized(label: string, room: number): string {
    const fits = Math.max(1, Math.floor(room / CHARACTER_WIDTH));
    return label.length <= fits ? label : `${label.slice(0, Math.max(1, fits - 1))}…`;
}

const DAY_LABEL = 'MM-DD'.length * CHARACTER_WIDTH;

/** Label every this many days, a whole number of weeks, so each label fits whole. */
export function dayLabelEvery(days: number): number {
    const slotWidth = INNER_WIDTH / Math.max(1, days);
    return 7 * Math.max(1, Math.ceil(DAY_LABEL / (7 * slotWidth)));
}

export interface ColumnPoint {
    readonly label: string;
    readonly value: number;
    readonly tip: string;
    readonly future?: boolean;
}

export interface Column extends ColumnPoint {
    readonly slotX: number;
    readonly slotWidth: number;
    readonly x: number;
    readonly y: number;
    readonly width: number;
    readonly height: number;
}

export interface Columns {
    readonly max: number;
    readonly columns: readonly Column[];
}

export function columnsOf(points: readonly ColumnPoint[]): Columns {
    const max = niceMax(Math.max(1, ...points.map((p) => p.value)));
    const slotWidth = INNER_WIDTH / Math.max(1, points.length);
    const width = Math.min(MAX_COLUMN_WIDTH, Math.max(2, slotWidth - 2));
    return {
        max,
        columns: points.map((p, i) => {
            const height = (INNER_HEIGHT * p.value) / max;
            const slotX = CHART.left + i * slotWidth;
            return {
                ...p,
                slotX,
                slotWidth,
                x: slotX + (slotWidth - width) / 2,
                y: BASELINE - height,
                width,
                height,
            };
        }),
    };
}

const DAY = 86_400_000;
const time = (date: string): number => Date.parse(`${date}T00:00:00Z`);

export interface BurnupStep {
    readonly date: string;
    readonly done: number;
    readonly x: number;
    readonly width: number;
    readonly y: number;
}

export interface Burnup {
    readonly max: number;
    readonly first: string;
    readonly last: string;
    readonly line: string;
    readonly area: string;
    readonly scopeY: number;
    readonly steps: readonly BurnupStep[];
}

export function burnupOf(charts: SprintChartsResponse): Burnup | undefined {
    const firstDone = charts.burnup[0];
    const lastDone = charts.burnup[charts.burnup.length - 1];
    if (firstDone === undefined || lastDone === undefined) return undefined;
    const first = charts.per_day[0]?.date ?? firstDone.date;
    const lastDay = charts.per_day[charts.per_day.length - 1]?.date;
    const last = lastDay !== undefined && lastDay > lastDone.date ? lastDay : lastDone.date;
    const max = niceMax(Math.max(charts.scope, lastDone.done));
    const y = (value: number): number => BASELINE - (INNER_HEIGHT * value) / max;
    const span = time(last) - time(first) + DAY;
    const x = (at: number): number => CHART.left + (INNER_WIDTH * (at - time(first))) / span;
    const before = charts.burnup.filter((p) => p.date < first);
    const shown = charts.burnup.filter((p) => p.date >= first);
    const totals =
        shown[0]?.date === first
            ? shown
            : [{ date: first, done: before[before.length - 1]?.done ?? 0 }, ...shown];
    const steps = totals.map((p, i) => {
        const next = totals[i + 1];
        const from = x(time(p.date));
        const to = x(next === undefined ? time(last) + DAY : time(next.date));
        return { date: p.date, done: p.done, x: from, width: to - from, y: y(p.done) };
    });
    const line = steps.reduce(
        (path, s) => `${path}V${s.y}H${s.x + s.width}`,
        `M${CHART.left},${BASELINE}`,
    );
    return {
        max,
        first,
        last,
        line,
        area: `${line}V${BASELINE}Z`,
        scopeY: y(charts.scope),
        steps,
    };
}

export function monthDay(date: string): string {
    return date.slice(5);
}
