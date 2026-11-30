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

import { useSyncExternalStore } from 'react';

/**
 * The palettes compass.web reads in, as ores.web's theme module has them: the
 * stylesheet states each role token for both, and the document's data-theme
 * attribute picks one. The palette is one fact about the document, so it lives
 * in a module store the stylesheet and the toggle both read, not in a context.
 */
export const THEMES = ['light', 'dark'] as const;

export type Theme = (typeof THEMES)[number];

/** The palette before any choice, when the system states no preference. */
export const DEFAULT_THEME: Theme = 'dark';

/** The key index.html's script reads before the first paint, so it never flashes. */
export const THEME_STORAGE_KEY = 'compass.web.theme';

function isTheme(value: string): value is Theme {
    return (THEMES as readonly string[]).includes(value);
}

function storedTheme(): Theme | undefined {
    try {
        const stored = globalThis.localStorage?.getItem(THEME_STORAGE_KEY);
        return stored === null || stored === undefined || !isTheme(stored) ? undefined : stored;
    } catch {
        // Storage can be unavailable, in a private window or by policy.
        return undefined;
    }
}

function systemTheme(): Theme | undefined {
    const query = globalThis.matchMedia?.('(prefers-color-scheme: light)');
    return query === undefined ? undefined : query.matches ? 'light' : 'dark';
}

/** The palette to start in: the one chosen in this browser, then the system's, then dark. */
export function initialTheme(): Theme {
    return storedTheme() ?? systemTheme() ?? DEFAULT_THEME;
}

function applyTheme(theme: Theme): void {
    const root = globalThis.document?.documentElement;
    if (root === undefined) {
        return;
    }
    root.setAttribute('data-theme', theme);
    root.style.colorScheme = theme;
}

let current: Theme | undefined;
const listeners = new Set<() => void>();

export function getTheme(): Theme {
    if (current === undefined) {
        current = initialTheme();
        applyTheme(current);
    }
    return current;
}

/** Puts @p theme in force, remembers it in this browser and tells whoever draws it. */
export function setTheme(theme: Theme): void {
    if (theme === current) {
        return;
    }
    current = theme;
    try {
        globalThis.localStorage?.setItem(THEME_STORAGE_KEY, theme);
    } catch {
        // As above: the choice simply does not persist.
    }
    applyTheme(theme);
    for (const listener of listeners) {
        listener();
    }
}

function subscribe(listener: () => void): () => void {
    listeners.add(listener);
    return () => {
        listeners.delete(listener);
    };
}

export function useTheme(): Theme {
    return useSyncExternalStore(subscribe, getTheme, getTheme);
}
