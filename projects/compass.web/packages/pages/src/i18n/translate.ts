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

import { z } from 'zod';

/**
 * Translation, as ores.web does it: a nested catalogue whose dot paths are the
 * keys, `{name}` placeholders and plural forms chosen by `Intl.PluralRules`.
 *
 * English is the source. Every other catalogue is checked against it by
 * `catalogueSchema` when its module loads, so a missing or stray key fails the
 * tests rather than falling back to English in front of someone who cannot
 * read it.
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

function pluralForm(
    catalogue: Record<string, string>,
    key: string,
    category: string,
): string | undefined {
    return catalogue[`${key}.${category}`] ?? catalogue[`${key}.other`] ?? catalogue[key];
}

/** A translator for @p language, falling back to the @p source catalogue. */
export function createTranslator(
    language: string,
    source: Record<string, string>,
    target: Record<string, string>,
): Translator {
    const rules = new Intl.PluralRules(language);
    return {
        language,
        t: (key, values) => {
            const message = target[key] ?? source[key] ?? key;
            return values === undefined ? message : interpolate(message, values);
        },
        plural: (key, count, values) => {
            const category = rules.select(count);
            const chosen =
                pluralForm(target, key, category) ?? pluralForm(source, key, category) ?? key;
            return interpolate(chosen, { count, ...values });
        },
    };
}

/**
 * The schema a translation must pass: every key of the source and no other,
 * since a stray key is one translated after its message was renamed.
 */
export function catalogueSchema(source: Record<string, string>): z.ZodType<Record<string, string>> {
    const keys = Object.keys(source);
    return z.record(z.string(), z.string()).superRefine((value, ctx) => {
        const missing = keys.filter((key) => !(key in value));
        const extra = Object.keys(value).filter((key) => !(key in source));
        if (missing.length > 0) {
            ctx.addIssue({ code: 'custom', message: `Missing key(s): ${missing.join(', ')}` });
        }
        if (extra.length > 0) {
            ctx.addIssue({ code: 'custom', message: `Unknown key(s): ${extra.join(', ')}` });
        }
    });
}
