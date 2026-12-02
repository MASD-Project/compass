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

import { useQuery, useQueryClient } from '@tanstack/react-query';
import {
    createContext,
    use,
    useCallback,
    useEffect,
    useMemo,
    useReducer,
    useRef,
    useState,
    type ReactNode,
} from 'react';
import { conversationReducer, stillStreaming, turnsOf, type Turn } from './agent.js';
import {
    CompassRequestError,
    retryable,
    type AgentEvent,
    type AgentSessionSummary,
    type CompassClient,
} from './client.js';

export function agentStatusKey(httpBase: string): readonly unknown[] {
    return ['compass', httpBase, 'agent'];
}

export function agentSessionsKey(httpBase: string, environment: string): readonly unknown[] {
    return ['compass', httpBase, 'agent', 'sessions', environment];
}

export function agentSessionKey(
    httpBase: string,
    environment: string,
    session: number,
): readonly unknown[] {
    return ['compass', httpBase, 'agent', 'session', environment, session];
}

/** The conversation a person has open: its environment and session, if any. */
interface Opened {
    readonly environment: string | null;
    readonly session: number | null;
}

interface ConversationValue {
    /** The environment the open conversation belongs to; null until one is made or restored. */
    readonly environment: string | null;
    /** The conversation open in this provider; null until one is made or restored. */
    readonly session: number | null;
    /** The caller's conversations in the open environment, most recent first. */
    readonly sessions: readonly AgentSessionSummary[];
    readonly turns: readonly Turn[];
    /** True when the address named a conversation this caller does not own. */
    readonly missing: boolean;
    readonly ask: (environment: string, question: string) => void;
    readonly open: (environment: string, session: number | null) => void;
    /** Makes and opens an empty conversation. */
    readonly create: (environment: string) => Promise<void>;
    /** Deletes the open conversation and starts a new, empty one. */
    readonly remove: () => Promise<void>;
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
    const [opened, setOpened] = useState<Opened>({ environment: null, session: null });
    const [owned, setOwned] = useState<number | null>(null);
    const [missing, setMissing] = useState(false);
    const running = useRef<{
        readonly id: number;
        readonly session: number;
        readonly abort: AbortController;
    } | null>(null);
    const current = useRef<Opened>({ environment: null, session: null });
    const next = useRef(-1);

    const sessions = useQuery({
        queryKey: agentSessionsKey(httpBase, opened.environment ?? ''),
        queryFn: () => client.listAgentSessions(opened.environment!),
        enabled: opened.environment !== null,
        retry: retryable,
    });

    const sessionQuery = useQuery({
        queryKey: agentSessionKey(httpBase, opened.environment ?? '', opened.session ?? 0),
        queryFn: () => client.getAgentSession(opened.environment!, opened.session!),
        // A conversation this provider streamed is never refetched under the
        // live turns: the terminal write is asynchronous, and a read of it
        // could race that write and restore a turn the person is watching.
        enabled: opened.environment !== null && opened.session !== null && owned !== opened.session,
        retry: retryable,
        refetchInterval: (query) => {
            const data = query.state.data;
            if (data === undefined) {
                return false;
            }
            return data.turns.some((turn) => stillStreaming(turn)) ? 2_000 : false;
        },
    });

    useEffect(
        () => () => {
            running.current?.abort.abort();
            running.current = null;
        },
        [],
    );

    useEffect(() => {
        const data = sessionQuery.data;
        if (data === undefined || data.session !== opened.session || opened.session === null) {
            return;
        }
        if (running.current?.session === data.session || owned === data.session) {
            return;
        }
        dispatch({ type: 'restore', turns: turnsOf(data) });
    }, [sessionQuery.data, opened.session, owned]);

    useEffect(() => {
        if (
            opened.session !== null &&
            sessionQuery.error instanceof CompassRequestError &&
            sessionQuery.error.status === 404
        ) {
            setMissing(true);
        }
    }, [sessionQuery.error, opened.session]);

    const open = useCallback((environment: string, session: number | null) => {
        if (current.current.environment === environment && current.current.session === session) {
            return;
        }
        if (running.current !== null) {
            running.current.abort.abort();
            dispatch({ type: 'end', id: running.current.id, end: { kind: 'stopped' } });
            running.current = null;
        }
        current.current = { environment, session };
        setOpened({ environment, session });
        setOwned(null);
        setMissing(false);
        dispatch({ type: 'restore', turns: [] });
    }, []);

    const ask = useCallback(
        (environment: string, question: string) => {
            if (running.current !== null) {
                running.current.abort.abort();
                dispatch({ type: 'end', id: running.current.id, end: { kind: 'stopped' } });
                running.current = null;
            }
            const start = async () => {
                let session = current.current.session;
                if (current.current.environment !== environment || session === null) {
                    try {
                        const created = await client.createAgentSession(environment);
                        session = created.session;
                    } catch (error) {
                        const id = next.current--;
                        dispatch({
                            type: 'ask',
                            turn: {
                                id,
                                environment,
                                question,
                                asked: Date.now(),
                                retrieval: null,
                                text: '',
                                thought: '',
                                end: null,
                            },
                        });
                        dispatch({
                            type: 'end',
                            id,
                            end: {
                                kind: 'error',
                                message: error instanceof Error ? error.message : String(error),
                            },
                        });
                        return;
                    }
                    current.current = { environment, session };
                    setOpened({ environment, session });
                    setOwned(session);
                    setMissing(false);
                    dispatch({ type: 'restore', turns: [] });
                } else {
                    setOwned(session);
                }
                const id = next.current--;
                const abort = new AbortController();
                running.current = { id, session, abort };
                dispatch({
                    type: 'ask',
                    turn: {
                        id,
                        environment,
                        question,
                        asked: Date.now(),
                        retrieval: null,
                        text: '',
                        thought: '',
                        end: null,
                    },
                });
                try {
                    let last: AgentEvent['event'] | undefined;
                    for await (const event of client.askAgentSession(
                        environment,
                        session,
                        question,
                        abort.signal,
                    )) {
                        dispatch({ type: 'event', id, event });
                        last = event.event;
                    }
                    if (last !== 'done' && last !== 'failure') {
                        dispatch({ type: 'end', id, end: { kind: 'cut' } });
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
                } finally {
                    if (running.current?.id === id) {
                        running.current = null;
                        void queries.invalidateQueries({
                            queryKey: agentSessionsKey(httpBase, environment),
                        });
                    }
                }
            };
            void start();
        },
        [client, httpBase, queries],
    );

    const create = useCallback(
        async (environment: string) => {
            const made = await client.createAgentSession(environment);
            open(environment, made.session);
            await queries.invalidateQueries({
                queryKey: agentSessionsKey(httpBase, environment),
            });
        },
        [client, httpBase, open, queries],
    );

    const remove = useCallback(async () => {
        const { environment, session } = current.current;
        if (environment === null || session === null) {
            return;
        }
        if (running.current !== null) {
            running.current.abort.abort();
            dispatch({ type: 'end', id: running.current.id, end: { kind: 'stopped' } });
            running.current = null;
        }
        await client.deleteAgentSession(environment, session);
        current.current = { environment, session: null };
        setOpened({ environment, session: null });
        setOwned(null);
        setMissing(false);
        dispatch({ type: 'restore', turns: [] });
        void queries.invalidateQueries({
            queryKey: agentSessionsKey(httpBase, environment),
        });
    }, [client, httpBase, queries]);

    const value = useMemo(
        () => ({
            environment: opened.environment,
            session: opened.session,
            sessions: sessions.data ?? [],
            turns,
            missing,
            ask,
            open,
            create,
            remove,
        }),
        [
            opened.environment,
            opened.session,
            sessions.data,
            turns,
            missing,
            ask,
            open,
            create,
            remove,
        ],
    );
    return <ConversationContext value={value}>{children}</ConversationContext>;
}

export function useConversation(): ConversationValue {
    const value = use(ConversationContext);
    if (value === undefined) {
        throw new Error('useConversation called outside CompassPagesProvider');
    }
    return value;
}
