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

import { useQueryClient } from '@tanstack/react-query';
import {
    createContext,
    use,
    useCallback,
    useEffect,
    useMemo,
    useReducer,
    useRef,
    type ReactNode,
} from 'react';
import { conversationReducer, type Turn } from './agent.js';
import type { AgentEvent, CompassClient } from './client.js';

export function agentStatusKey(httpBase: string): readonly unknown[] {
    return ['compass', httpBase, 'agent'];
}

interface ConversationValue {
    readonly turns: readonly Turn[];
    readonly ask: (environment: string, question: string) => void;
}

const ConversationContext = createContext<ConversationValue | undefined>(undefined);

export function ConversationProvider({
    client,
    httpBase,
    children,
}: {
    readonly client: CompassClient;
    readonly httpBase: string;
    readonly children: ReactNode;
}): ReactNode {
    const queries = useQueryClient();
    const [turns, dispatch] = useReducer(conversationReducer, []);
    const running = useRef<{ readonly id: number; readonly abort: AbortController } | null>(null);
    const next = useRef(1);

    useEffect(() => () => running.current?.abort.abort(), []);

    const ask = useCallback(
        (environment: string, question: string) => {
            if (running.current !== null) {
                running.current.abort.abort();
                dispatch({ type: 'end', id: running.current.id, end: { kind: 'stopped' } });
            }
            const id = next.current++;
            const abort = new AbortController();
            running.current = { id, abort };
            dispatch({
                type: 'ask',
                turn: {
                    id,
                    environment,
                    question,
                    asked: Date.now(),
                    retrieval: null,
                    text: '',
                    end: null,
                },
            });
            const refreshStatus = () =>
                queries.invalidateQueries({ queryKey: agentStatusKey(httpBase) });
            void (async () => {
                try {
                    let last: AgentEvent['event'] | undefined;
                    for await (const event of client.askAgent(
                        environment,
                        question,
                        abort.signal,
                    )) {
                        dispatch({ type: 'event', id, event });
                        last = event.event;
                    }
                    if (last !== 'done') {
                        if (last !== 'failure') {
                            dispatch({ type: 'end', id, end: { kind: 'cut' } });
                        }
                        await refreshStatus();
                    }
                } catch (error) {
                    if (abort.signal.aborted) {
                        return;
                    }
                    dispatch({
                        type: 'end',
                        id,
                        end: {
                            kind: 'error',
                            message: error instanceof Error ? error.message : String(error),
                        },
                    });
                    await refreshStatus();
                } finally {
                    if (running.current?.id === id) {
                        running.current = null;
                    }
                }
            })();
        },
        [client, httpBase, queries],
    );

    const value = useMemo(() => ({ turns, ask }), [turns, ask]);
    return <ConversationContext value={value}>{children}</ConversationContext>;
}

export function useConversation(): ConversationValue {
    const value = use(ConversationContext);
    if (value === undefined) {
        throw new Error('useConversation called outside CompassPagesProvider');
    }
    return value;
}
