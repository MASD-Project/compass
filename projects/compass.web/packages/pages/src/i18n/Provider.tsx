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

import { createContext, use, useMemo, type ReactNode } from 'react';
import { enFlat } from './en.js';
import { createTranslator, type Translator } from './translate.js';

const TranslationContext = createContext<Translator | undefined>(undefined);

export function TranslationProvider({ children }: { readonly children: ReactNode }): ReactNode {
    const translator = useMemo(() => createTranslator('en', enFlat), []);
    return <TranslationContext value={translator}>{children}</TranslationContext>;
}

export function useTranslation(): Translator {
    const value = use(TranslationContext);
    if (value === undefined) {
        throw new Error('useTranslation called outside TranslationProvider');
    }
    return value;
}
