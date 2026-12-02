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

import type {
    AgentEvent,
    AgentTurn,
    DoneEvent,
    FailureEvent,
    GetAgentSessionResponse,
    Passage,
    PassagesEvent,
} from './client.js';
import type { Translator } from './i18n/translate.js';

export type TurnEnd =
    | { readonly kind: 'done'; readonly done: DoneEvent }
    | { readonly kind: 'failure'; readonly failure: FailureEvent }
    | { readonly kind: 'error'; readonly message: string }
    | { readonly kind: 'cut' }
    | { readonly kind: 'stopped' };

export interface Turn {
    readonly id: number;
    readonly environment: string;
    readonly question: string;
    readonly asked: number;
    readonly retrieval: PassagesEvent | null;
    readonly text: string;
    readonly thought: string;
    readonly end: TurnEnd | null;
}

export type ConversationAction =
    | { readonly type: 'ask'; readonly turn: Turn }
    | { readonly type: 'event'; readonly id: number; readonly event: AgentEvent }
    | { readonly type: 'end'; readonly id: number; readonly end: TurnEnd }
    | { readonly type: 'restore'; readonly turns: readonly Turn[] };

function applyEvent(turn: Turn, event: AgentEvent): Turn {
    switch (event.event) {
        case 'passages':
            return { ...turn, retrieval: event.data };
        case 'thought':
            return { ...turn, thought: turn.thought + event.data.text };
        case 'token':
            return { ...turn, text: turn.text + event.data.text };
        case 'done':
            return { ...turn, end: { kind: 'done', done: event.data } };
        case 'failure':
            return { ...turn, end: { kind: 'failure', failure: event.data } };
    }
}

export function conversationReducer(
    turns: readonly Turn[],
    action: ConversationAction,
): readonly Turn[] {
    if (action.type === 'restore') {
        return action.turns;
    }
    if (action.type === 'ask') {
        return [...turns, action.turn];
    }
    return turns.map((turn) => {
        if (turn.id !== action.id || turn.end !== null) {
            return turn;
        }
        return action.type === 'event'
            ? applyEvent(turn, action.event)
            : { ...turn, end: action.end };
    });
}

/** How long a stored stream may stay streaming before it is shown as cut. */
export const UNFINISHED_MS = 15 * 60 * 1000;

/**
 * Whether a stored turn still streams an answer another tab or a just-closed
 * stream wrote: the session query polls while one does, and treats one older
 * than @p now less UNFINISHED_MS as cut, so a lost answer does not poll for
 * ever.
 */
export function stillStreaming(turn: AgentTurn, now: number = Date.now()): boolean {
    return turn.status === 'streaming' && now - Date.parse(turn.asked_at) < UNFINISHED_MS;
}

function endOf(turn: AgentTurn): TurnEnd {
    switch (turn.status) {
        case 'done':
            return turn.done === null ? { kind: 'cut' } : { kind: 'done', done: turn.done };
        case 'failed':
            return turn.failure === null
                ? { kind: 'cut' }
                : { kind: 'failure', failure: turn.failure };
        case 'stopped':
            return { kind: 'stopped' };
        case 'cut':
        case 'streaming':
            return { kind: 'cut' };
    }
}

/**
 * The browser's turns of a stored conversation: each stored exchange rebuilt
 * as it streamed, because =retrieval=, =done= and =failure= are the events
 * the live stream sent. A streaming row shows as cut; the caller polls until
 * it settles.
 */
export function turnsOf(session: GetAgentSessionResponse): Turn[] {
    return session.turns.map((turn) => ({
        id: turn.id,
        environment: session.environment,
        question: turn.question,
        asked: Date.parse(turn.asked_at),
        retrieval: turn.retrieval,
        text: turn.answer,
        thought: turn.thought,
        end: endOf(turn),
    }));
}

/**
 * What the conversation's last answered turn used, from llama-server's own
 * timings: the prompt it read and everything it generated, reasoning
 * included, against the model's context window; and the earlier exchanges
 * that turn's prompt kept, of the session's done exchanges, and the ones the
 * history window left out.
 */
export interface ContextUsage {
    readonly context_tokens: number;
    readonly prompt_tokens: number;
    readonly generated_tokens: number;
    readonly used_tokens: number;
    readonly left_tokens: number;
    readonly history_budget: number;
    readonly history_turns: number;
    readonly history_bytes: number;
    readonly dropped_turns: number;
}

/** The context the last answered turn used, or null before one. */
export function contextUsageOf(turns: readonly Turn[]): ContextUsage | null {
    for (let i = turns.length - 1; i >= 0; --i) {
        const end = turns[i]?.end;
        if (end?.kind !== 'done' || end.done.context_tokens === 0) {
            continue;
        }
        const done = end.done;
        const used = done.prompt_tokens + done.generated_tokens;
        return {
            context_tokens: done.context_tokens,
            prompt_tokens: done.prompt_tokens,
            generated_tokens: done.generated_tokens,
            used_tokens: used,
            left_tokens: Math.max(0, done.context_tokens - used),
            history_budget: done.history_budget,
            history_turns: done.history_turns,
            history_bytes: done.history_bytes,
            dropped_turns: done.dropped_turns,
        };
    }
    return null;
}

const QUESTION_LIMIT = 500;

/**
 * @p text cut to the 500 characters compass.http takes in a question. Both
 * count code points, so a letter outside the basic plane is one here too.
 */
export function clipQuestion(text: string): string {
    const characters = Array.from(text);
    return characters.length <= QUESTION_LIMIT
        ? text
        : characters.slice(0, QUESTION_LIMIT).join('');
}

export function citedPassage(turn: Turn, number: number): Passage | undefined {
    if (turn.end?.kind === 'done' && turn.end.done.dropped.includes(number)) {
        return undefined;
    }
    return turn.retrieval?.passages.find((p) => p.number === number);
}

export function sources(turn: Turn): Passage[] {
    if (turn.end?.kind !== 'done') {
        return [];
    }
    return turn.end.done.cited.map((n) => citedPassage(turn, n)).filter((p) => p !== undefined);
}

export type Inline =
    | { readonly kind: 'text'; readonly text: string }
    | { readonly kind: 'strong'; readonly text: string }
    | { readonly kind: 'code'; readonly text: string }
    | { readonly kind: 'cite'; readonly number: number };

export type AnswerBlock =
    | { readonly kind: 'paragraph'; readonly lines: readonly (readonly Inline[])[] }
    | {
          readonly kind: 'list';
          readonly ordered: boolean;
          readonly items: readonly (readonly Inline[])[];
      };

const INLINE = /`([^`]+)`|\*\*([^*]+)\*\*|\[(\d+(?:\s*,\s*\d+)*)\]/g;

function inlines(line: string): Inline[] {
    const out: Inline[] = [];
    let at = 0;
    for (const match of line.matchAll(INLINE)) {
        if (match.index > at) {
            out.push({ kind: 'text', text: line.slice(at, match.index) });
        }
        const [, code, strong, cites] = match;
        if (code !== undefined) {
            out.push({ kind: 'code', text: code });
        } else if (strong !== undefined) {
            out.push({ kind: 'strong', text: strong });
        } else if (cites !== undefined) {
            for (const n of cites.split(',')) {
                out.push({ kind: 'cite', number: Number(n.trim()) });
            }
        }
        at = match.index + match[0].length;
    }
    if (at < line.length) {
        out.push({ kind: 'text', text: line.slice(at) });
    }
    return out;
}

export function answerBlocks(text: string): AnswerBlock[] {
    const blocks: AnswerBlock[] = [];
    let open: { lines: Inline[][] } | { ordered: boolean; items: Inline[][] } | null = null;
    for (const line of text.split('\n')) {
        const item = /^\s*(?:([-*])|\d+\.)\s+(.*)$/.exec(line);
        if (item !== null) {
            const ordered = item[1] === undefined;
            if (open === null || !('items' in open) || open.ordered !== ordered) {
                open = { ordered, items: [] };
                blocks.push({ kind: 'list', ...open });
            }
            open.items.push(inlines(item[2] ?? ''));
        } else if (line.trim() !== '') {
            if (open === null || !('lines' in open)) {
                open = { lines: [] };
                blocks.push({ kind: 'paragraph', ...open });
            }
            open.lines.push(inlines(line));
        } else {
            open = null;
        }
    }
    return blocks;
}

export function formatSeconds(ms: number, language: string): string {
    const digits = ms < 10_000 ? 1 : 0;
    return new Intl.NumberFormat(language, {
        minimumFractionDigits: digits,
        maximumFractionDigits: digits,
    }).format(ms / 1000);
}

export function statusText(
    turn: Turn,
    elapsedMs: number,
    { t, plural, language }: Pick<Translator, 't' | 'plural' | 'language'>,
): string | null {
    const seconds = formatSeconds(elapsedMs, language);
    switch (turn.end?.kind) {
        case 'done':
            return t('agent.answered', {
                seconds: formatSeconds(turn.end.done.total_ms, language),
            });
        case 'stopped':
            return t('agent.stopped');
        case 'failure':
        case 'error':
        case 'cut':
            return null;
        case undefined:
            break;
    }
    if (turn.text !== '') {
        return t('agent.writing');
    }
    if (turn.thought !== '') {
        return t('agent.thinkingStatus', { seconds });
    }
    if (turn.retrieval === null) {
        return t('agent.searching', { seconds });
    }
    const sections = turn.retrieval.passages.length;
    return sections === 0
        ? t('agent.noMatch', { seconds })
        : plural('agent.reading', sections, { seconds });
}
