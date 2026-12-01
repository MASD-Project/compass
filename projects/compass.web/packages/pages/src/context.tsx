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
import { createClient, type CompassClient, type CompassInputs } from './client.js';
import { ConversationProvider } from './conversation.js';
import type { Language } from './i18n/languages.js';
import { TranslationProvider } from './i18n/Provider.js';

interface CompassContextValue {
    readonly inputs: CompassInputs;
    readonly client: CompassClient;
}

const CompassContext = createContext<CompassContextValue | undefined>(undefined);

/**
 * The pages' inputs, their client and the conversation with the compass agent,
 * for every page below. The host wraps its router in this, inside its own
 * QueryClientProvider. A host with a language of its own, as ores.web has,
 * gives it, and the pages speak it and follow it when it changes.
 */
export function CompassPagesProvider({
    inputs,
    language,
    children,
}: {
    readonly inputs: CompassInputs;
    readonly language?: Language | undefined;
    readonly children: ReactNode;
}): ReactNode {
    const value = useMemo(() => ({ inputs, client: createClient(inputs) }), [inputs]);
    return (
        <CompassContext value={value}>
            <TranslationProvider language={language}>
                <ConversationProvider client={value.client} httpBase={inputs.httpBase}>
                    {children}
                </ConversationProvider>
            </TranslationProvider>
        </CompassContext>
    );
}

export function useCompass(): CompassContextValue {
    const value = use(CompassContext);
    if (value === undefined) {
        throw new Error('useCompass called outside CompassPagesProvider');
    }
    return value;
}
