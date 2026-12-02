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

import { useQuery } from '@tanstack/react-query';
import { useEffect, useRef, useState, type ReactNode } from 'react';
import { Link, useNavigate, useSearchParams } from 'react-router';
import {
    answerBlocks,
    citedPassage,
    clipQuestion,
    contextUsageOf,
    formatSeconds,
    sources,
    statusText,
    type ContextUsage,
    type Inline,
    type Turn,
    type TurnEnd,
} from './agent.js';
import {
    CompassRequestError,
    retryable,
    UNREADABLE,
    type AgentSessionSummary,
    type AgentStatus,
    type DoneEvent,
    type Passage,
    type PassagesEvent,
} from './client.js';
import { useCompass } from './context.js';
import { agentStatusKey, useConversation } from './conversation.js';
import { useTranslation } from './i18n/Provider.js';
import { linkTo } from './pages.js';

const STATUS_POLL_MS = 5000;

const TICK_MS = 100;

/**
 * The compass agent, as the agent panel prototype signed off: its model and
 * the health of its llama-server, the conversation so far, oldest first, and
 * a box for the next question. The Agent screen draws it beside a sessions
 * panel; a host's shell draws it alone with a compact conversation bar.
 * @p onClose, when given, draws a button that closes the panel,
 * @p onFollow is called when the person follows a link to a document, and
 * @p initialQuestion, when given, is asked once as the panel mounts.
 * @p sessionsBar draws the compact bar that names, makes and deletes a
 * conversation; the Agent screen turns it off for its sessions panel.
 */
export function AgentPanel({
    environment,
    initialQuestion,
    onClose,
    onFollow,
    sessionsBar = true,
}: {
    readonly environment: string;
    readonly initialQuestion?: string;
    readonly onClose?: () => void;
    readonly onFollow?: () => void;
    readonly sessionsBar?: boolean;
}): ReactNode {
    const { t } = useTranslation();
    const { turns, ask, missing, environment: openEnvironment, open } = useConversation();
    const [draft, setDraft] = useState('');
    const started = useRef(false);

    // The AI mode hands the panel its question in the address. Ask it once,
    // even when a re-render gives the same question again. StrictMode mounts
    // and unmounts the panel twice, and an ask started in the first mount is
    // aborted by its cleanup, so the ask waits for the remount.
    useEffect(() => {
        const question = initialQuestion?.trim() ?? '';
        if (started.current || question === '') {
            return undefined;
        }
        const timer = setTimeout(() => {
            started.current = true;
            ask(environment, clipQuestion(question));
        }, 0);
        return () => {
            clearTimeout(timer);
        };
    }, [ask, environment, initialQuestion]);

    // The panel belongs to the screen's environment. Opening it beside a
    // screen of another environment lists that environment's conversations
    // and leaves the one open before, which belongs to the other.
    useEffect(() => {
        if (openEnvironment !== environment) {
            open(environment, null);
        }
    }, [environment, openEnvironment, open]);

    return (
        <section
            className="grid content-start gap-5"
            aria-label={t('agent.panel')}
            data-testid="agent-panel"
        >
            <AgentHeader {...(onClose === undefined ? {} : { onClose })} />
            {sessionsBar ? <SessionBar environment={environment} /> : null}
            {missing ? (
                <p role="alert" className="text-sm text-down" data-testid="agent-session-missing">
                    {t('agent.sessions.missing')}
                </p>
            ) : null}
            {turns.length === 0 ? (
                <p className="text-sm text-ink-muted">{t('agent.home')}</p>
            ) : (
                <ol className="grid gap-6">
                    {turns.map((turn, i) => (
                        <TurnView
                            key={turn.id}
                            turn={turn}
                            latest={i === turns.length - 1}
                            {...(onFollow === undefined ? {} : { onFollow })}
                        />
                    ))}
                </ol>
            )}
            <div className="sticky bottom-0 bg-bg-primary pt-2 pb-4">
                <form
                    className="flex items-center gap-2 rounded-tile border border-line bg-surface-raised py-2 pr-2 pl-4 focus-within:border-accent-line focus-within:shadow-glow"
                    onSubmit={(event) => {
                        event.preventDefault();
                        const question = draft.trim();
                        if (question !== '') {
                            ask(environment, question);
                            setDraft('');
                        }
                    }}
                >
                    <input
                        name="question"
                        value={draft}
                        aria-label={t('agent.question')}
                        placeholder={t('agent.question')}
                        autoComplete="off"
                        autoFocus
                        className="min-w-0 flex-1 bg-transparent text-[15px] outline-none placeholder:text-ink-faint"
                        onChange={(event) => {
                            setDraft(clipQuestion(event.target.value));
                        }}
                    />
                    <button
                        type="submit"
                        className="rounded-chip border border-accent-line bg-accent-dim px-3 py-1 text-accent-bright"
                    >
                        {t('agent.ask')}
                    </button>
                </form>
            </div>
        </section>
    );
}

function whenLabel(language: string, iso: string): string {
    const at = new Date(iso);
    return Number.isNaN(at.getTime())
        ? iso
        : new Intl.DateTimeFormat(language, {
              dateStyle: 'short',
              timeStyle: 'short',
          }).format(at);
}

/**
 * The compact conversation bar a host's shell and a phone use: a select of
 * the caller's conversations and controls that make a new one or delete the
 * open one. The Agent screen replaces it with the sessions panel at the
 * width that fits one.
 */
function SessionBar({ environment }: { readonly environment: string }): ReactNode {
    const { t, language } = useTranslation();
    const { session, sessions, open, create, remove } = useConversation();
    const [error, setError] = useState<string | null>(null);
    const [busy, setBusy] = useState(false);

    const created = async () => {
        setBusy(true);
        setError(null);
        try {
            await create(environment);
        } catch (failure) {
            setError(
                t('agent.sessions.failed', {
                    reason: failure instanceof Error ? failure.message : String(failure),
                }),
            );
        } finally {
            setBusy(false);
        }
    };

    const deleted = async () => {
        if (session === null || !globalThis.confirm(t('agent.sessions.confirmDelete'))) {
            return;
        }
        setBusy(true);
        setError(null);
        try {
            await remove();
        } catch (failure) {
            setError(
                t('agent.sessions.failed', {
                    reason: failure instanceof Error ? failure.message : String(failure),
                }),
            );
        } finally {
            setBusy(false);
        }
    };

    const when = (iso: string): string => whenLabel(language, iso);

    return (
        <div className="grid gap-2" data-testid="agent-sessions">
            <div className="flex flex-wrap items-center gap-2">
                <label className="text-xs text-ink-muted" htmlFor="agent-session">
                    {t('agent.sessions.label')}
                </label>
                <select
                    id="agent-session"
                    className="min-w-0 flex-1 rounded-md border border-line bg-surface-raised px-2 py-1 text-sm"
                    value={session ?? ''}
                    onChange={(event) => {
                        const value = event.target.value;
                        open(environment, value === '' ? null : Number(value));
                    }}
                >
                    <option value="">{t('agent.sessions.none')}</option>
                    {sessions.map((s) => (
                        <option key={s.session} value={s.session}>
                            {s.title === '' ? t('agent.sessions.untitled') : s.title} —{' '}
                            {when(s.updated_at)}
                        </option>
                    ))}
                </select>
                <button
                    type="button"
                    disabled={busy}
                    className="rounded-chip border border-accent-line bg-accent-dim px-3 py-1 text-accent-bright"
                    onClick={() => void created()}
                >
                    {t('agent.sessions.create')}
                </button>
                <button
                    type="button"
                    disabled={busy || session === null}
                    className="rounded-chip border border-line px-3 py-1 text-ink-muted hover:text-ink"
                    onClick={() => void deleted()}
                >
                    {t('agent.sessions.delete')}
                </button>
            </div>
            {error === null ? null : (
                <p role="alert" className="text-xs text-down">
                    {error}
                </p>
            )}
        </div>
    );
}

function AgentHeader({ onClose }: { readonly onClose?: () => void }): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const status = useQuery({
        queryKey: agentStatusKey(inputs.httpBase),
        queryFn: client.agent,
        retry: retryable,
        refetchInterval: (query) => (query.state.data?.health === 'ready' ? false : STATUS_POLL_MS),
    });
    return (
        <header className="grid gap-2" data-testid="agent-header">
            <div className="flex items-start gap-2">
                <div className="flex flex-1 flex-wrap items-center gap-2">
                    <span className="font-semibold">{t('agent.name')}</span>
                    {status.data === undefined ? null : (
                        <span
                            className="rounded-full border border-line px-2 font-mono text-micro text-ink-muted"
                            data-testid="agent-model"
                        >
                            {status.data.model}
                        </span>
                    )}
                    {status.data === undefined ? null : <HealthChip health={status.data.health} />}
                </div>
                {onClose === undefined ? null : (
                    <button
                        type="button"
                        aria-label={t('agent.close')}
                        title={t('agent.close')}
                        className="rounded-md px-2 text-ink-muted hover:text-ink"
                        onClick={onClose}
                    >
                        ×
                    </button>
                )}
            </div>
            {status.isPending ? (
                <p className="text-xs text-ink-faint">{t('agent.statusReading')}</p>
            ) : status.isError ? (
                <p role="alert" className="text-xs text-down">
                    {status.error instanceof CompassRequestError && status.error.code === UNREADABLE
                        ? t('agent.statusUnreadable')
                        : t('agent.statusFailed', { reason: status.error.message })}
                </p>
            ) : (
                <HealthDetail status={status.data} />
            )}
        </header>
    );
}

const HEALTH_DOT = {
    ready: 'bg-up',
    loading: 'bg-warn animate-pulse',
    not_running: 'bg-down',
    failing: 'bg-down',
} as const;

function HealthChip({ health }: { readonly health: AgentStatus['health'] }): ReactNode {
    const { t } = useTranslation();
    return (
        <span
            className="flex items-center gap-1.5 text-xs text-ink-muted"
            data-testid="agent-health"
            data-health={health}
        >
            <span className={`size-2 rounded-full ${HEALTH_DOT[health]}`} aria-hidden="true" />
            {t(`agent.health.${health}`)}
        </span>
    );
}

function HealthDetail({ status }: { readonly status: AgentStatus }): ReactNode {
    const { t } = useTranslation();
    if (status.health !== 'ready' && status.server === '') {
        const unnamed = {
            loading: 'agent.loadingUnnamed',
            failing: 'agent.failingUnnamed',
            not_running: 'agent.notRunningUnnamed',
        } as const;
        return (
            <p
                className={`text-xs ${status.health === 'loading' ? 'text-warn' : 'text-down'}`}
                data-testid="agent-health-detail"
            >
                {t(unnamed[status.health])}
            </p>
        );
    }
    switch (status.health) {
        case 'ready':
            return null;
        case 'loading':
            return (
                <p className="text-xs text-warn" data-testid="agent-health-detail">
                    {t('agent.loading', { server: status.server })}
                </p>
            );
        case 'failing':
            return (
                <p className="text-xs text-down" data-testid="agent-health-detail">
                    {t('agent.failing', { server: status.server, detail: status.detail })}
                </p>
            );
        case 'not_running':
            return (
                <div className="grid gap-1 text-xs" data-testid="agent-health-detail">
                    <p className="text-down">{t('agent.notRunning', { server: status.server })}</p>
                    <StartCommand command={status.start} />
                </div>
            );
    }
}

function StartCommand({ command }: { readonly command: string }): ReactNode {
    const { t } = useTranslation();
    const [copied, setCopied] = useState(false);
    return (
        <div className="flex items-start gap-2">
            <code
                className="min-w-0 flex-1 rounded-chip bg-surface-overlay px-2 py-1 font-mono text-[11px] [overflow-wrap:anywhere] select-all"
                data-testid="agent-start"
            >
                {command}
            </code>
            <button
                type="button"
                className="shrink-0 rounded-chip border border-line px-2 py-0.5 text-ink-muted hover:text-ink"
                onClick={() => {
                    void globalThis.navigator?.clipboard?.writeText(command).then(() => {
                        setCopied(true);
                    });
                }}
            >
                {copied ? t('agent.copied') : t('agent.copy')}
            </button>
        </div>
    );
}

export function TurnView({
    turn,
    latest = false,
    onFollow,
}: {
    readonly turn: Turn;
    readonly latest?: boolean;
    readonly onFollow?: () => void;
}): ReactNode {
    const item = useRef<HTMLLIElement>(null);
    useEffect(() => {
        if (latest) {
            item.current?.scrollIntoView({ block: 'nearest' });
        }
    }, [latest]);
    const follow = onFollow === undefined ? {} : { onFollow };
    return (
        <li ref={item} className="grid scroll-mb-24 gap-3" data-testid="agent-turn">
            <p className="max-w-[85%] justify-self-end rounded-tile rounded-br-chip border border-accent-line bg-accent-dim px-3.5 py-2 [overflow-wrap:anywhere]">
                {turn.question}
            </p>
            <TurnStatus turn={turn} />
            <Thinking turn={turn} />
            {turn.text === '' ? null : <Answer turn={turn} {...follow} />}
            {turn.end === null ? null : <Ending turn={turn} end={turn.end} {...follow} />}
            {turn.end !== null && turn.retrieval !== null ? (
                <Given retrieval={turn.retrieval} />
            ) : null}
        </li>
    );
}

/**
 * The model's reasoning, collapsed: a one-line summary while it thinks and
 * after it settles, which opens to the whole reasoning. It is never part of
 * the answer and never cites anything.
 */
function Thinking({ turn }: { readonly turn: Turn }): ReactNode {
    const { t, language } = useTranslation();
    if (turn.thought === '') {
        return null;
    }
    const live = turn.end === null && turn.text === '';
    const summary = live
        ? t('agent.thinking')
        : turn.end?.kind === 'done'
          ? t('agent.thought', {
                seconds: formatSeconds(turn.end.done.first_token_ms, language),
            })
          : t('agent.thoughts');
    return (
        <details
            className="border-l-2 border-line pl-3 text-xs text-ink-muted"
            data-testid="agent-thinking"
            data-live={live ? '' : undefined}
        >
            <summary className="cursor-pointer select-none">
                <span className={live ? 'animate-pulse' : undefined}>{summary}</span>
            </summary>
            <div
                className="mt-2 max-h-64 overflow-y-auto whitespace-pre-wrap [overflow-wrap:anywhere] text-ink-faint"
                data-testid="agent-thought"
            >
                {turn.thought}
            </div>
        </details>
    );
}

function Ending({
    turn,
    end,
    onFollow,
}: {
    readonly turn: Turn;
    readonly end: TurnEnd;
    readonly onFollow?: () => void;
}): ReactNode {
    const { t } = useTranslation();
    switch (end.kind) {
        case 'done':
            return (
                <Finished
                    turn={turn}
                    done={end.done}
                    {...(onFollow === undefined ? {} : { onFollow })}
                />
            );
        case 'stopped':
            return null;
        case 'failure':
        case 'error':
        case 'cut':
            return (
                <p role="alert" className="text-down" data-testid="agent-failure">
                    {end.kind === 'failure'
                        ? end.failure.message
                        : end.kind === 'error'
                          ? t('agent.failed', { reason: end.message })
                          : t('agent.cut')}
                </p>
            );
    }
}

function TurnStatus({ turn }: { readonly turn: Turn }): ReactNode {
    const translator = useTranslation();
    const waiting = turn.end === null && turn.text === '';
    const [now, setNow] = useState(() => Date.now());
    useEffect(() => {
        if (!waiting) {
            return undefined;
        }
        const timer = setInterval(() => {
            setNow(Date.now());
        }, TICK_MS);
        return () => {
            clearInterval(timer);
        };
    }, [waiting]);
    const text = statusText(turn, Math.max(0, now - turn.asked), translator);
    if (text === null) {
        return null;
    }
    return (
        <p
            className="flex items-center gap-2 text-xs text-ink-faint"
            data-testid="agent-status"
            aria-live="polite"
        >
            <span
                aria-hidden="true"
                className={
                    'size-2 rounded-full ' +
                    (turn.end === null
                        ? 'animate-pulse bg-flow'
                        : turn.end.kind === 'done'
                          ? 'bg-up'
                          : 'bg-ink-faint')
                }
            />
            {text}
        </p>
    );
}

function documentLink(
    linkTo: ReturnType<typeof useCompass>['inputs']['linkTo'],
    environment: string,
    passage: Passage,
): string {
    return linkTo({
        environment,
        screen: 'documents',
        document: passage.org_id,
        ...(passage.anchor === '' ? {} : { anchor: passage.anchor }),
    });
}

function where(passage: Passage, top: string): string {
    return passage.heading_path.length === 0 ? top : passage.heading_path.join(' › ');
}

const CHIP =
    'mx-px inline-grid h-[1.15rem] min-w-[1.15rem] place-items-center rounded-chip border px-1 align-[0.15em] text-[11px] leading-none font-semibold';

function Cite({
    turn,
    number,
    onFollow,
}: {
    readonly turn: Turn;
    readonly number: number;
    readonly onFollow?: () => void;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const passage = citedPassage(turn, number);
    if (passage === undefined) {
        return (
            <s
                className={`${CHIP} border-dashed border-line text-ink-faint`}
                title={t('agent.dropped', { number })}
                data-testid="cite"
                data-state="dropped"
            >
                {number}
            </s>
        );
    }
    const title = `${passage.title} › ${where(passage, t('search.top'))}`;
    const given = `${CHIP} border-accent-line bg-accent-dim text-accent-bright`;
    if (passage.org_id === '') {
        return (
            <span className={given} title={title} data-testid="cite" data-state="given">
                {number}
            </span>
        );
    }
    return (
        <Link
            className={`${given} hover:border-accent`}
            to={documentLink(inputs.linkTo, turn.environment, passage)}
            title={title}
            data-testid="cite"
            data-state="given"
            {...(onFollow === undefined ? {} : { onClick: onFollow })}
        >
            {number}
        </Link>
    );
}

function InlineView({
    part,
    turn,
    onFollow,
}: {
    readonly part: Inline;
    readonly turn: Turn;
    readonly onFollow?: () => void;
}): ReactNode {
    switch (part.kind) {
        case 'text':
            return part.text;
        case 'strong':
            return <strong>{part.text}</strong>;
        case 'code':
            return (
                <code className="rounded-chip bg-surface-overlay px-1 font-mono text-xs">
                    {part.text}
                </code>
            );
        case 'cite':
            return (
                <Cite
                    turn={turn}
                    number={part.number}
                    {...(onFollow === undefined ? {} : { onFollow })}
                />
            );
    }
}

function Answer({
    turn,
    onFollow,
}: {
    readonly turn: Turn;
    readonly onFollow?: () => void;
}): ReactNode {
    const follow = onFollow === undefined ? {} : { onFollow };
    const line = (parts: readonly Inline[]) =>
        parts.map((part, i) => <InlineView key={i} part={part} turn={turn} {...follow} />);
    return (
        <div className="grid gap-2.5 leading-[1.7]" data-testid="agent-answer">
            {answerBlocks(turn.text).map((block, b) =>
                block.kind === 'paragraph' ? (
                    <p key={b}>
                        {block.lines.map((parts, l) => (
                            <span key={l}>
                                {l > 0 ? <br /> : null}
                                {line(parts)}
                            </span>
                        ))}
                    </p>
                ) : block.ordered ? (
                    <ol key={b} className="list-decimal pl-5">
                        {block.items.map((parts, i) => (
                            <li key={i}>{line(parts)}</li>
                        ))}
                    </ol>
                ) : (
                    <ul key={b} className="list-disc pl-5">
                        {block.items.map((parts, i) => (
                            <li key={i}>{line(parts)}</li>
                        ))}
                    </ul>
                ),
            )}
        </div>
    );
}

function Finished({
    turn,
    done,
    onFollow,
}: {
    readonly turn: Turn;
    readonly done: DoneEvent;
    readonly onFollow?: () => void;
}): ReactNode {
    const { t, language } = useTranslation();
    const { inputs } = useCompass();
    const cited = sources(turn);
    const follow = onFollow === undefined ? {} : { onClick: onFollow };
    return (
        <div className="grid gap-3">
            <span className="text-micro font-semibold uppercase tracking-label text-ink-faint">
                {t('agent.sources')}
            </span>
            {cited.length === 0 ? (
                <p className="text-xs text-ink-faint" data-testid="agent-no-sources">
                    {t('agent.noSources')}
                </p>
            ) : (
                <ul className="grid gap-2" data-testid="agent-sources">
                    {cited.map((passage) => (
                        <li
                            key={passage.number}
                            className="grid grid-cols-[auto_minmax(0,1fr)] gap-x-2.5 gap-y-0.5 rounded-card border border-line bg-surface-raised px-3 py-2"
                            data-testid="agent-source"
                            data-kind={passage.kind}
                        >
                            <span className="row-span-3 mt-0.5 self-start">
                                <Cite
                                    turn={turn}
                                    number={passage.number}
                                    {...(onFollow === undefined ? {} : { onFollow })}
                                />
                            </span>
                            {passage.org_id === '' ? (
                                <span className="font-semibold [overflow-wrap:anywhere]">
                                    {passage.title}
                                </span>
                            ) : (
                                <Link
                                    className="font-semibold text-accent-bright [overflow-wrap:anywhere] hover:underline"
                                    to={documentLink(inputs.linkTo, turn.environment, passage)}
                                    {...follow}
                                >
                                    {passage.title}
                                </Link>
                            )}
                            <span className="flex flex-wrap items-center gap-2 text-xs text-ink-muted">
                                <span
                                    className={
                                        'rounded-chip border px-1.5 text-micro font-semibold uppercase tracking-label ' +
                                        (passage.kind === 'work_history'
                                            ? 'border-roadmap-line bg-roadmap-dim text-roadmap'
                                            : 'border-flow-line bg-flow-dim text-flow')
                                    }
                                >
                                    {t(`search.kind.${passage.kind}`)}
                                </span>
                                {where(passage, t('search.top'))}
                            </span>
                            <span className="font-mono text-[11px] text-ink-faint [overflow-wrap:anywhere]">
                                {passage.path}
                            </span>
                        </li>
                    ))}
                </ul>
            )}
            <p
                className="flex flex-wrap gap-x-4 gap-y-1 text-xs text-ink-faint"
                data-testid="agent-times"
            >
                <span>
                    {t('agent.firstToken', {
                        seconds: formatSeconds(done.first_token_ms, language),
                    })}
                </span>
                <span>
                    {t('agent.tokensPerSecond', {
                        rate: new Intl.NumberFormat(language, { maximumFractionDigits: 1 }).format(
                            done.tokens_per_second,
                        ),
                    })}
                </span>
                <span>{t('agent.promptTokens', { count: done.prompt_tokens })}</span>
                <span>{t('agent.generatedTokens', { count: done.generated_tokens })}</span>
                {done.finish_reason === 'length' ? (
                    <span className="text-warn" data-testid="agent-truncated">
                        {t('agent.truncated')}
                    </span>
                ) : null}
            </p>
        </div>
    );
}

function Given({ retrieval }: { readonly retrieval: PassagesEvent }): ReactNode {
    const { t } = useTranslation();
    return (
        <details className="border-t border-line-subtle pt-2 text-xs" data-testid="agent-given">
            <summary className="cursor-pointer text-ink-muted">{t('agent.given')}</summary>
            <p className="mt-2 text-ink-faint">
                {retrieval.queries.length === 0
                    ? t('agent.noQueries')
                    : t('agent.queries', {
                          queries: retrieval.queries.map((q) => `“${q}”`).join(', '),
                      })}
            </p>
            {retrieval.passages.length === 0 ? (
                <p className="mt-1 text-ink-faint">{t('agent.noPassages')}</p>
            ) : (
                <ol className="mt-2 grid list-decimal gap-1 pl-5">
                    {retrieval.passages.map((passage) => (
                        <li key={passage.number} value={passage.number}>
                            <b>{passage.title}</b> › {where(passage, t('search.top'))}{' '}
                            <span className="text-ink-faint">
                                ({t(`search.kind.${passage.kind}`)})
                            </span>
                        </li>
                    ))}
                </ol>
            )}
        </details>
    );
}

/**
 * The conversations panel beside the Agent screen, as Gemini's sidebar: a
 * new-conversation control at the top, the caller's conversations with the
 * open one highlighted, a delete for it, and what the last answer used of
 * the model's context. At phone width it stacks above the transcript.
 */
export function SessionsPanel({
    environment,
    onDeleted,
}: {
    readonly environment: string;
    readonly onDeleted?: () => void;
}): ReactNode {
    const { t, language } = useTranslation();
    const { inputs, client } = useCompass();
    const { session, sessions, turns, open, create, remove } = useConversation();
    const [error, setError] = useState<string | null>(null);
    const [busy, setBusy] = useState(false);
    const status = useQuery({
        queryKey: agentStatusKey(inputs.httpBase),
        queryFn: client.agent,
        retry: retryable,
        refetchInterval: (query) => (query.state.data?.health === 'ready' ? false : STATUS_POLL_MS),
    });
    const usage = contextUsageOf(turns);
    const contextTokens = usage?.context_tokens ?? status.data?.context_tokens ?? 0;

    const created = async () => {
        setBusy(true);
        setError(null);
        try {
            await create(environment);
        } catch (failure) {
            setError(
                t('agent.sessions.failed', {
                    reason: failure instanceof Error ? failure.message : String(failure),
                }),
            );
        } finally {
            setBusy(false);
        }
    };

    const deleted = async () => {
        if (session === null || !globalThis.confirm(t('agent.sessions.confirmDelete'))) {
            return;
        }
        setBusy(true);
        setError(null);
        try {
            await remove();
            onDeleted?.();
        } catch (failure) {
            setError(
                t('agent.sessions.failed', {
                    reason: failure instanceof Error ? failure.message : String(failure),
                }),
            );
        } finally {
            setBusy(false);
        }
    };

    return (
        <aside
            className="grid content-start gap-3 xl:sticky xl:top-[calc(var(--shell-header,0px)+1.5rem)]"
            aria-label={t('agent.sessions.title')}
            data-testid="agent-sessions"
        >
            <h2 className="text-micro font-semibold uppercase tracking-label text-ink-faint">
                {t('agent.sessions.title')}
            </h2>
            <button
                type="button"
                disabled={busy}
                className="flex items-center gap-2 rounded-tile border border-line bg-surface-raised px-3 py-2 text-sm text-ink hover:border-accent-line hover:text-accent-bright"
                data-testid="agent-session-new"
                onClick={() => void created()}
            >
                <span aria-hidden="true" className="text-base leading-none">
                    +
                </span>
                {t('agent.sessions.create')}
            </button>
            <ul
                className="grid max-h-56 gap-0.5 overflow-y-auto xl:max-h-[calc(100vh-24rem)]"
                data-testid="agent-session-list"
            >
                {sessions.map((summary) => (
                    <SessionRow
                        key={summary.session}
                        summary={summary}
                        selected={summary.session === session}
                        language={language}
                        onOpen={() => {
                            open(environment, summary.session);
                        }}
                        {...(summary.session === session
                            ? { onDelete: () => void deleted(), busy }
                            : {})}
                    />
                ))}
            </ul>
            {sessions.length === 0 ? (
                <p className="text-xs text-ink-faint" data-testid="agent-sessions-empty">
                    {t('agent.sessions.empty')}
                </p>
            ) : null}
            {error === null ? null : (
                <p role="alert" className="text-xs text-down">
                    {error}
                </p>
            )}
            <ContextPanel usage={usage} contextTokens={contextTokens} />
        </aside>
    );
}

function SessionRow({
    summary,
    selected,
    language,
    onOpen,
    onDelete,
    busy = false,
}: {
    readonly summary: AgentSessionSummary;
    readonly selected: boolean;
    readonly language: string;
    readonly onOpen: () => void;
    readonly onDelete?: () => void;
    readonly busy?: boolean;
}): ReactNode {
    const { t } = useTranslation();
    return (
        <li className="flex min-w-0 items-center gap-1">
            <button
                type="button"
                className={
                    'flex min-w-0 flex-1 items-baseline gap-2 rounded-chip border px-2 py-1.5 text-left text-sm ' +
                    (selected
                        ? 'border-accent-line bg-accent-dim text-accent-bright'
                        : 'border-transparent text-ink-muted hover:bg-surface-overlay hover:text-ink')
                }
                aria-current={selected ? 'true' : undefined}
                data-testid="agent-session"
                data-selected={selected ? '' : undefined}
                onClick={onOpen}
            >
                <span className="min-w-0 flex-1 truncate">
                    {summary.title === '' ? t('agent.sessions.untitled') : summary.title}
                </span>
                <span className="shrink-0 font-mono text-[10px] text-ink-faint">
                    {whenLabel(language, summary.updated_at)}
                </span>
            </button>
            {onDelete === undefined ? null : (
                <button
                    type="button"
                    disabled={busy}
                    aria-label={t('agent.sessions.delete')}
                    title={t('agent.sessions.delete')}
                    className="shrink-0 rounded-chip px-1.5 py-1 text-ink-faint hover:bg-surface-overlay hover:text-down"
                    data-testid="agent-session-delete"
                    onClick={onDelete}
                >
                    ×
                </button>
            )}
        </li>
    );
}

/**
 * What the conversation's last answer used and what it left, from
 * llama-server's own token counts and the server's history budget. The
 * history window is the compaction: it keeps the newest eight done turns
 * within the byte budget and drops the rest, and the panel says how many
 * were dropped.
 */
function ContextPanel({
    usage,
    contextTokens,
}: {
    readonly usage: ContextUsage | null;
    readonly contextTokens: number;
}): ReactNode {
    const { t, language, plural } = useTranslation();
    const number = (value: number) => new Intl.NumberFormat(language).format(value);
    if (contextTokens === 0 && usage === null) {
        return null;
    }
    return (
        <section
            className="grid gap-1 border-t border-line pt-3 text-xs text-ink-muted"
            data-testid="agent-context"
        >
            <h2 className="text-micro font-semibold uppercase tracking-label text-ink-faint">
                {t('agent.context.title')}
            </h2>
            <p data-testid="agent-context-window">
                {t('agent.context.window', { tokens: number(contextTokens) })}
            </p>
            {usage === null ? (
                <p className="text-ink-faint">{t('agent.context.none')}</p>
            ) : (
                <>
                    <p data-testid="agent-context-last">
                        {t('agent.context.last', {
                            used: number(usage.used_tokens),
                            left: number(usage.left_tokens),
                        })}
                    </p>
                    <p className="text-ink-faint" data-testid="agent-context-detail">
                        {t('agent.context.lastDetail', {
                            prompt: number(usage.prompt_tokens),
                            generated: number(usage.generated_tokens),
                        })}
                    </p>
                    {usage.history_budget === 0 ? null : (
                        <p data-testid="agent-context-history">
                            {plural('agent.context.history', usage.history_turns, {
                                used: number(usage.history_bytes),
                                budget: number(usage.history_budget),
                            })}
                        </p>
                    )}
                    {usage.dropped_turns === 0 ? null : (
                        <p className="text-warn" data-testid="agent-context-dropped">
                            {plural('agent.context.dropped', usage.dropped_turns)}
                        </p>
                    )}
                </>
            )}
            <p className="text-ink-faint">{t('agent.context.measure')}</p>
        </section>
    );
}

/**
 * The Agent screen: the panel at the width of a reading column and the
 * sessions panel beside it, its conversation in the address as ?session=, so
 * a reload restores it. Opening the address restores that conversation; a
 * conversation made in the panel is put there; a conversation deleted leaves
 * the address without one.
 */
export function AgentScreen({ environment }: { readonly environment: string }): ReactNode {
    const [params] = useSearchParams();
    const navigate = useNavigate();
    const { session, open } = useConversation();
    const wanted = sessionOf(params.get('session'));

    useEffect(() => {
        open(environment, wanted);
    }, [environment, wanted, open]);

    useEffect(() => {
        if (session !== null && session !== wanted) {
            navigate(linkTo({ environment, screen: 'agent', session }), { replace: true });
        }
    }, [session, wanted, environment, navigate]);

    return (
        <div className="grid items-start gap-6 lg:grid-cols-[minmax(0,1fr)_17rem]">
            <div className="order-2 min-w-0 lg:order-1 xl:max-w-3xl">
                <AgentPanel
                    environment={environment}
                    initialQuestion={params.get('q') ?? ''}
                    sessionsBar={false}
                />
            </div>
            <div className="order-1 lg:order-2">
                <SessionsPanel
                    environment={environment}
                    onDeleted={() =>
                        navigate(linkTo({ environment, screen: 'agent' }), { replace: true })
                    }
                />
            </div>
        </div>
    );
}

/** The session an address names, a positive integer, or none for anything else. */
function sessionOf(value: string | null): number | null {
    if (value === null || !/^\d+$/.test(value)) {
        return null;
    }
    const session = Number(value);
    return Number.isSafeInteger(session) && session > 0 ? session : null;
}
