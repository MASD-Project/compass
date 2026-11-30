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

import type { StoryState, SprintSummary, WorkItem } from './client.js';

/**
 * The board's columns, in ORE Studio's order of compass's states. A
 * DISCOVERED story sits in the BACKLOG column, as on ores.web; a story in a
 * state outside these gets a column of its own after them.
 */
export const BOARD_COLUMNS = ['BACKLOG', 'STARTED', 'BLOCKED', 'DONE', 'ABANDONED'] as const;

const COLUMN_OF: Readonly<Record<string, string>> = { DISCOVERED: 'BACKLOG' };

export interface BoardColumn {
    readonly state: string;
    readonly stories: readonly StoryState[];
}

/** Whether @p story's title, path or one of its tasks' titles holds @p needle, ignoring case. */
export function storyMatches(story: StoryState, needle: string): boolean {
    const n = needle.trim().toLowerCase();
    if (n === '') return true;
    return [story.story.title, story.story.path, ...story.tasks.map((t) => t.title)].some((v) =>
        v.toLowerCase().includes(n),
    );
}

/**
 * The board of @p stories: every column of BOARD_COLUMNS, empty or not,
 * then a column for each other state a story is in, each holding the
 * stories @p needle matches in the order given.
 */
export function boardColumns(stories: readonly StoryState[], needle: string): BoardColumn[] {
    const columnOf = (s: StoryState) => COLUMN_OF[s.story.state] ?? s.story.state;
    const states: string[] = [...BOARD_COLUMNS];
    for (const s of stories) {
        if (!states.includes(columnOf(s))) states.push(columnOf(s));
    }
    const shown = stories.filter((s) => storyMatches(s, needle));
    return states.map((state) => ({
        state,
        stories: shown.filter((s) => columnOf(s) === state),
    }));
}

export interface Progress {
    readonly done: number;
    readonly count: number;
}

export function progress(items: readonly WorkItem[]): Progress {
    return { done: items.filter((i) => i.state === 'DONE').length, count: items.length };
}

export function percent({ done, count }: Progress): number {
    return count === 0 ? 0 : Math.round((100 * done) / count);
}

const DAY = 24 * 60 * 60 * 1000;

/**
 * The day of @p sprint that @p today is, counting its start as day 1, while
 * it is STARTED and today is on or after its start; undefined otherwise.
 */
export function sprintDay(sprint: SprintSummary, today: Date): number | undefined {
    if (sprint.state !== 'STARTED') return undefined;
    const start = Date.parse(`${sprint.start_date}T00:00:00Z`);
    if (Number.isNaN(start)) return undefined;
    const now = Date.UTC(today.getUTCFullYear(), today.getUTCMonth(), today.getUTCDate());
    return now < start ? undefined : Math.floor((now - start) / DAY) + 1;
}

const TITLE_PREFIX = /^(Story|Task|Test Scenario|Capture|Sprint):\s*/;

/** A work item's title without the type its page title opens with, as a card shows it. */
export function shortTitle(title: string): string {
    return title.replace(TITLE_PREFIX, '');
}

/** The document types the document view shows as work items, with their sprint and tasks. */
export const WORK_ITEM_TYPES: ReadonlySet<string> = new Set(['story', 'task']);
