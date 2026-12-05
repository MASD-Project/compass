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

import type { ComponentType, ReactNode } from 'react';
import { AgentScreen } from './AgentPanel.js';
import { BlamesScreen } from './BlamesScreen.js';
import { DocumentsScreen } from './DocumentsScreen.js';
import { GraphScreen } from './GraphScreen.js';
import { SearchScreen } from './SearchScreen.js';
import { SprintScreen } from './SprintScreen.js';
import { TestingScreen } from './TestingScreen.js';

/**
 * The screens of compass.web, in the menu's order, as the shell prototype
 * signed off. The menu, the routes and the screens' titles all read this
 * table; a screen's catalogue entries are `screens.<key>.title`, `.task` (the
 * task that builds it) and `.what` (what that task builds).
 */
export const SCREEN_KEYS = [
    'search',
    'documents',
    'blames',
    'sprint',
    'testing',
    'graph',
    'agent',
] as const;

export type ScreenKey = (typeof SCREEN_KEYS)[number];

export function isScreenKey(value: string): value is ScreenKey {
    return (SCREEN_KEYS as readonly string[]).includes(value);
}

/** The screen an environment opens at. */
export const FIRST_SCREEN: ScreenKey = 'search';

/**
 * The screens built so far, each drawn for the environment the address names.
 * A screen not here is a placeholder naming the task that builds it; each task
 * that builds a screen adds it.
 */
export const SCREEN_PAGES: Readonly<
    Partial<Record<ScreenKey, ComponentType<{ readonly environment: string }>>>
> = {
    search: SearchScreen,
    documents: DocumentsScreen,
    blames: BlamesScreen,
    sprint: SprintScreen,
    testing: TestingScreen,
    graph: GraphScreen,
    agent: AgentScreen,
};

export function isPlaceholder(screen: ScreenKey): boolean {
    return SCREEN_PAGES[screen] === undefined;
}

const ICON_PATHS: Readonly<Record<ScreenKey, ReactNode>> = {
    search: (
        <>
            <circle cx="11" cy="11" r="7" />
            <path d="m20 20-4-4" />
        </>
    ),
    documents: (
        <>
            <path d="M14 3H6v18h12V7z" />
            <path d="M14 3v4h4M9 12h6M9 16h6" />
        </>
    ),
    blames: (
        <>
            <path d="M5 21V4" />
            <path d="M5 5h11l-2 4 2 4H5" />
        </>
    ),
    sprint: (
        <>
            <rect x="3" y="4" width="5" height="16" rx="1" />
            <rect x="10" y="4" width="5" height="10" rx="1" />
            <rect x="17" y="4" width="4" height="13" rx="1" />
        </>
    ),
    testing: <path d="M9 3h6M10 3v6l-5 9a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-9V3" />,
    graph: (
        <>
            <circle cx="6" cy="6" r="2.5" />
            <circle cx="18" cy="8" r="2.5" />
            <circle cx="10" cy="18" r="2.5" />
            <path d="m8.2 7.2 7.5.6M7 8.4l2.2 7.2M16.5 10l-5 6" />
        </>
    ),
    agent: (
        <>
            <path d="M4 5h16v11H9l-5 4z" />
            <path d="M9 10h.01M12 10h.01M15 10h.01" />
        </>
    ),
};

export function ScreenIcon({ screen }: { readonly screen: ScreenKey }): ReactNode {
    return (
        <svg
            viewBox="0 0 24 24"
            aria-hidden="true"
            className="size-4 flex-none fill-none stroke-current"
            strokeWidth={1.75}
            strokeLinecap="round"
            strokeLinejoin="round"
        >
            {ICON_PATHS[screen]}
        </svg>
    );
}
