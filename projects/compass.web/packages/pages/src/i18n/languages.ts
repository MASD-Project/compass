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

/**
 * The languages compass.web speaks: ores.web's three, so a page mounted in
 * ORE Studio speaks the languages around it.
 */
export const LANGUAGES = ['en', 'pt', 'fr'] as const;

export type Language = (typeof LANGUAGES)[number];

/** The language the messages are written in first, and the fallback for the rest. */
export const SOURCE_LANGUAGE: Language = 'en';

/** Each language named in itself, which is how a person recognises the one they read. */
export const LANGUAGE_NAMES: Readonly<Record<Language, string>> = {
    en: 'English',
    pt: 'Português',
    fr: 'Français',
};

export function isLanguage(value: string): value is Language {
    return (LANGUAGES as readonly string[]).includes(value);
}

/**
 * The first of the browser's @p preferred languages compass.web speaks,
 * matched by primary subtag so `pt-BR` finds `pt`; else the source.
 */
export function detectLanguage(preferred: readonly string[]): Language {
    for (const tag of preferred) {
        const primary = tag.split('-')[0]?.toLowerCase();
        if (primary !== undefined && isLanguage(primary)) {
            return primary;
        }
    }
    return SOURCE_LANGUAGE;
}

const STORAGE_KEY = 'compass.web.language';

export function storeLanguage(language: Language): void {
    try {
        globalThis.localStorage?.setItem(STORAGE_KEY, language);
    } catch {
        // Storage can be unavailable, in a private window or by policy; the
        // choice then simply does not persist.
    }
}

/** The language to start in: the one chosen in this browser, then the browser's own. */
export function initialLanguage(): Language {
    try {
        const stored = globalThis.localStorage?.getItem(STORAGE_KEY);
        if (stored !== null && stored !== undefined && isLanguage(stored)) {
            return stored;
        }
    } catch {
        // As above.
    }
    const preferred = globalThis.navigator?.languages ?? [];
    return detectLanguage(preferred);
}
