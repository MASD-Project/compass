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

import {
    createContext,
    use,
    useCallback,
    useEffect,
    useMemo,
    useState,
    type ReactNode,
} from 'react';
import { enFlat } from './en.js';
import { frFlat } from './fr.js';
import { initialLanguage, LANGUAGES, storeLanguage, type Language } from './languages.js';
import { ptFlat } from './pt.js';
import { createTranslator, type Translator } from './translate.js';

const CATALOGUES: Readonly<Record<Language, Record<string, string>>> = {
    en: enFlat,
    pt: ptFlat,
    fr: frFlat,
};

export interface TranslationContextValue extends Translator {
    readonly language: Language;
    readonly languages: readonly Language[];
    /**
     * Speaks @p language from now on, and remembers it in this browser; none
     * when the host gives the language, which the pages then follow.
     */
    readonly setLanguage: ((language: Language) => void) | undefined;
}

const TranslationContext = createContext<TranslationContextValue | undefined>(undefined);

export function TranslationProvider({
    language: hostLanguage,
    children,
}: {
    readonly language?: Language | undefined;
    readonly children: ReactNode;
}): ReactNode {
    const [chosen, setLanguageState] = useState<Language>(initialLanguage);
    const language = hostLanguage ?? chosen;

    const setLanguage = useCallback((next: Language) => {
        setLanguageState(next);
        storeLanguage(next);
    }, []);

    // The document states its language, so a screen reader pronounces it and
    // the browser offers the right dictionary.
    useEffect(() => {
        if (hostLanguage === undefined) {
            globalThis.document?.documentElement.setAttribute('lang', language);
        }
    }, [hostLanguage, language]);

    const value = useMemo<TranslationContextValue>(
        () => ({
            ...createTranslator(language, enFlat, CATALOGUES[language]),
            language,
            languages: LANGUAGES,
            setLanguage: hostLanguage === undefined ? setLanguage : undefined,
        }),
        [hostLanguage, language, setLanguage],
    );
    return <TranslationContext value={value}>{children}</TranslationContext>;
}

export function useTranslation(): TranslationContextValue {
    const value = use(TranslationContext);
    if (value === undefined) {
        throw new Error('useTranslation called outside TranslationProvider');
    }
    return value;
}
