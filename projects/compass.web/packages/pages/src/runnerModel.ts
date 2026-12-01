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

import type { RunOutcome, RunResponse, StepOutcome } from './client.js';

/** A step's mark: its outcome, or none, and the tester's notes, empty for none. */
export interface Mark {
    readonly outcome: StepOutcome | null;
    readonly notes: string;
}

/**
 * A step as the runner holds it: the mark compass.http last acknowledged and
 * the mark on the screen. They differ from the moment the tester marks or
 * types until compass.http acknowledges the write that sends the difference.
 */
export interface RunnerStep {
    readonly ord: number;
    readonly title: string;
    readonly body: string;
    readonly saved: Mark;
    readonly shown: Mark;
    /** Why the last write of this step failed; null when it did not. */
    readonly error: string | null;
}

export interface RunnerState {
    readonly steps: readonly RunnerStep[];
    /** The index of the step on the screen. */
    readonly at: number;
}

export type RunnerEvent =
    | { readonly type: 'go'; readonly to: number }
    | { readonly type: 'mark'; readonly outcome: StepOutcome | null }
    | { readonly type: 'type'; readonly notes: string }
    | { readonly type: 'saved'; readonly ord: number; readonly mark: Mark }
    | { readonly type: 'failed'; readonly ord: number; readonly error: string };

/** What compass.http is asked to make of a step's saved mark, so it matches the shown one. */
export type StepWrite =
    | { readonly kind: 'record'; readonly outcome: StepOutcome; readonly notes: string | null }
    | { readonly kind: 'clear' };

/** The runner of @p run, its marks as compass.http recorded them, at its first unmarked step. */
export function startRunner(run: RunResponse): RunnerState {
    const steps = run.steps.map((s) => {
        const mark: Mark = { outcome: s.outcome, notes: s.notes ?? '' };
        return { ord: s.ord, title: s.title, body: s.body, saved: mark, shown: mark, error: null };
    });
    const first = steps.findIndex((s) => s.saved.outcome === null);
    return { steps, at: first === -1 ? 0 : first };
}

function sameMark(a: Mark, b: Mark): boolean {
    return a.outcome === b.outcome && a.notes === b.notes;
}

function withStep(
    state: RunnerState,
    ord: number,
    change: (s: RunnerStep) => RunnerStep,
): RunnerState {
    return { ...state, steps: state.steps.map((s) => (s.ord === ord ? change(s) : s)) };
}

/**
 * The runner after @p event. A Pass or a Skip moves on to the next step; a
 * Fail or Blocked stays, so the tester writes what they saw first.
 */
export function runner(state: RunnerState, event: RunnerEvent): RunnerState {
    const current = state.steps[state.at];
    switch (event.type) {
        case 'go':
            return { ...state, at: Math.min(state.steps.length - 1, Math.max(0, event.to)) };
        case 'mark': {
            if (current === undefined) return state;
            const marked = withStep(state, current.ord, (s) => ({
                ...s,
                shown: { ...s.shown, outcome: event.outcome },
            }));
            const moves = event.outcome === 'pass' || event.outcome === 'skipped';
            return moves ? runner(marked, { type: 'go', to: state.at + 1 }) : marked;
        }
        case 'type':
            if (current === undefined) return state;
            return withStep(state, current.ord, (s) => ({
                ...s,
                shown: { ...s.shown, notes: event.notes },
            }));
        case 'saved':
            return withStep(state, event.ord, (s) => ({ ...s, saved: event.mark, error: null }));
        case 'failed':
            return withStep(state, event.ord, (s) => ({ ...s, error: event.error }));
    }
}

/**
 * The write that makes @p step's saved mark its shown one; none when they
 * match, or when the shown mark is a note on a step with no outcome, which
 * compass.http cannot record: a step's notes travel with its outcome.
 */
export function writeFor(step: RunnerStep): StepWrite | undefined {
    if (sameMark(step.saved, step.shown)) return undefined;
    if (step.shown.outcome !== null) {
        return {
            kind: 'record',
            outcome: step.shown.outcome,
            notes: step.shown.notes === '' ? null : step.shown.notes,
        };
    }
    return step.saved.outcome === null ? undefined : { kind: 'clear' };
}

/** The mark compass.http holds for a step once @p write is acknowledged. */
export function markAfter(write: StepWrite): Mark {
    return write.kind === 'clear'
        ? { outcome: null, notes: '' }
        : { outcome: write.outcome, notes: write.notes ?? '' };
}

export function withMark(run: RunResponse, ord: number, mark: Mark): RunResponse {
    return {
        ...run,
        steps: run.steps.map((s) =>
            s.ord === ord
                ? { ...s, outcome: mark.outcome, notes: mark.notes === '' ? null : mark.notes }
                : s,
        ),
    };
}

export function failedSteps(state: RunnerState): readonly RunnerStep[] {
    return state.steps.filter((s) => s.error !== null);
}

/** The steps whose shown mark compass.http does not hold yet, so leaving would lose it. */
export function unsavedSteps(state: RunnerState): readonly RunnerStep[] {
    return state.steps.filter((s) => !sameMark(s.saved, s.shown));
}

/** Whether every step has an outcome compass.http holds, so the run can finish. */
export function canFinish(state: RunnerState): boolean {
    return (
        state.steps.length > 0 &&
        unsavedSteps(state).length === 0 &&
        state.steps.every((s) => s.saved.outcome !== null)
    );
}

/**
 * The outcome compass.http gives a run with these marks: failed when a step
 * failed, blocked when one was blocked and none failed, passed otherwise.
 */
export function runOutcomeOf(outcomes: readonly (StepOutcome | null)[]): RunOutcome {
    if (outcomes.includes('fail')) return 'failed';
    if (outcomes.includes('blocked')) return 'blocked';
    return 'passed';
}
