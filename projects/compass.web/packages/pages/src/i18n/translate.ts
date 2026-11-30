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
 * Translation, as ores.web does it: a nested catalogue whose dot paths are the
 * keys, `{name}` placeholders and plural forms chosen by `Intl.PluralRules`.
 *
 * English is the only language for now; the story leaves translations to a
 * later story, so there is no language choice and no check of one catalogue
 * against another yet.
 */

export type Catalogue = {
    readonly [key: string]: string | Catalogue;
};

export function flatten(catalogue: Catalogue, prefix = ''): Record<string, string> {
    const flat: Record<string, string> = {};
    for (const [key, value] of Object.entries(catalogue)) {
        const path = prefix.length === 0 ? key : `${prefix}.${key}`;
        if (typeof value === 'string') {
            flat[path] = value;
        } else {
            Object.assign(flat, flatten(value, path));
        }
    }
    return flat;
}

export interface InterpolationValues {
    readonly [name: string]: string | number;
}

/**
 * Substitutes `{name}` placeholders, leaving one with no value as written so a
 * missing value shows rather than leaving a hole in the sentence.
 */
export function interpolate(message: string, values: InterpolationValues): string {
    return message.replace(/\{(\w+)\}/g, (match, name: string) => {
        const value = values[name];
        return value === undefined ? match : String(value);
    });
}

export interface Translator {
    readonly language: string;
    /** The message of a key, or the key itself, so a missing message is reported, not blank. */
    readonly t: (key: string, values?: InterpolationValues) => string;
    /** The message for a count: `key.one`, `key.other` and so on, then `key`. */
    readonly plural: (key: string, count: number, values?: InterpolationValues) => string;
}

export function createTranslator(language: string, catalogue: Record<string, string>): Translator {
    const rules = new Intl.PluralRules(language);
    return {
        language,
        t: (key, values) => {
            const message = catalogue[key] ?? key;
            return values === undefined ? message : interpolate(message, values);
        },
        plural: (key, count, values) => {
            const chosen =
                catalogue[`${key}.${rules.select(count)}`] ??
                catalogue[`${key}.other`] ??
                catalogue[key] ??
                key;
            return interpolate(chosen, { count, ...values });
        },
    };
}
