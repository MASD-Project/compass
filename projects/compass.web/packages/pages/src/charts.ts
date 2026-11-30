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

/**
 * The geometry of the sprint charts, in SVG units, as ores.web's charts.ts
 * draws them by hand: no chart library, so nothing but the numbers here
 * reaches the page.
 */
export const CHART = { width: 560, height: 230, top: 16, right: 12, bottom: 26, left: 34 } as const;

const INNER_WIDTH = CHART.width - CHART.left - CHART.right;
const INNER_HEIGHT = CHART.height - CHART.top - CHART.bottom;
export const BASELINE = CHART.top + INNER_HEIGHT;

/** The top of the value axis: @p value itself up to 5, else the next 1, 2, 2.5 or 5 times a power of ten. */
export function niceMax(value: number): number {
    if (value <= 5) return Math.max(1, value);
    const step = 10 ** Math.floor(Math.log10(value));
    return ([1, 2, 2.5, 5, 10].find((k) => k * step >= value) ?? 10) * step;
}

export interface Tick {
    readonly value: number;
    readonly y: number;
}

/** Every whole value up to a top of 5, else zero, the middle and the top. */
export function ticks(max: number): Tick[] {
    const values = max <= 5 ? Array.from({ length: max + 1 }, (_, i) => i) : [0, max / 2, max];
    return values.map((value) => ({ value, y: BASELINE - (INNER_HEIGHT * value) / max }));
}

export interface ColumnPoint {
    readonly label: string;
    readonly value: number;
    readonly tip: string;
    readonly future?: boolean;
}

export interface Column extends ColumnPoint {
    /** The slot the column stands in, the whole height, which carries its tooltip. */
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

/** The columns of a column chart: the tallest value under the axis's top, at most 24 units wide. */
export function columnsOf(points: readonly ColumnPoint[]): Columns {
    const max = niceMax(Math.max(1, ...points.map((p) => p.value)));
    const slotWidth = INNER_WIDTH / Math.max(1, points.length);
    const width = Math.min(24, Math.max(2, slotWidth - 2));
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
    /** The step line of the running total, one step for each day. */
    readonly line: string;
    /** The line closed down to the baseline, for the wash under it. */
    readonly area: string;
    readonly scopeY: number;
    readonly steps: readonly BurnupStep[];
}

/**
 * The burn-up as a step line over every day from the sprint's start, or its
 * first finished task, to the last day of the sprint's days, or its last
 * finished task, against the scope; undefined while no task is finished.
 */
export function burnupOf(charts: SprintChartsResponse): Burnup | undefined {
    const firstDone = charts.burnup[0];
    const lastDone = charts.burnup[charts.burnup.length - 1];
    if (firstDone === undefined || lastDone === undefined) return undefined;
    const first = charts.sprint.start_date === '' ? firstDone.date : charts.sprint.start_date;
    const last = charts.per_day[charts.per_day.length - 1]?.date ?? lastDone.date;
    const max = niceMax(Math.max(charts.scope, lastDone.done));
    const y = (value: number): number => BASELINE - (INNER_HEIGHT * value) / max;
    const days = Math.max(1, Math.round((time(last) - time(first)) / DAY) + 1);
    const width = INNER_WIDTH / days;
    const doneBy = new Map(charts.burnup.map((p) => [p.date, p.done]));
    let running = 0;
    const steps = Array.from({ length: days }, (_, i) => {
        const date = new Date(time(first) + i * DAY).toISOString().slice(0, 10);
        running = doneBy.get(date) ?? running;
        return { date, done: running, x: CHART.left + i * width, width, y: y(running) };
    });
    const line = steps.reduce(
        (path, s) => `${path}V${s.y}H${s.x + width}`,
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

/** The date as the axis prints it: 2026-11-03 is 11-03. */
export function monthDay(date: string): string {
    return date.slice(5);
}
