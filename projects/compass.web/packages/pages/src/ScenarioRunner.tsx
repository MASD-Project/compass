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

import { useMutation, useQuery, useQueryClient } from '@tanstack/react-query';
import {
    useEffect,
    useReducer,
    useRef,
    useState,
    type ClipboardEvent,
    type DragEvent,
    type ReactNode,
} from 'react';
import { useBlocker } from 'react-router';
import { retryable, STEP_OUTCOMES, type RunResponse, type StepOutcome } from './client.js';
import { useCompass } from './context.js';
import { OrgFragment } from './DocumentScreen.js';
import { useTranslation } from './i18n/Provider.js';
import { OutcomeTag, Shot } from './Report.js';
import {
    canFinish,
    failedSteps,
    markAfter,
    runner,
    startRunner,
    unsavedSteps,
    withMark,
    writeFor,
    type Mark,
    type RunnerEvent,
} from './runnerModel.js';
import { StateTag } from './SprintScreen.js';

/** The image types compass.http's attach route takes. */
export const IMAGE_TYPES: readonly string[] = [
    'image/png',
    'image/jpeg',
    'image/gif',
    'image/webp',
];

const OUTCOME_BUTTON: Readonly<Record<StepOutcome, string>> = {
    pass: 'aria-pressed:border-up aria-pressed:bg-up aria-pressed:text-bg-primary',
    fail: 'aria-pressed:border-down aria-pressed:bg-down aria-pressed:text-bg-primary',
    blocked: 'aria-pressed:border-warn aria-pressed:bg-warn aria-pressed:text-bg-primary',
    skipped: 'aria-pressed:bg-surface-overlay',
};

function reasonOf(error: unknown): string {
    return error instanceof Error ? error.message : String(error);
}

async function base64Of(file: Blob): Promise<string> {
    const bytes = new Uint8Array(await file.arrayBuffer());
    let binary = '';
    for (let i = 0; i < bytes.length; i += 0x8000) {
        binary += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
    }
    return btoa(binary);
}

function useLeaveGuard(unsaved: boolean) {
    const blocker = useBlocker(
        ({ currentLocation, nextLocation }) =>
            unsaved &&
            (currentLocation.pathname !== nextLocation.pathname ||
                currentLocation.search !== nextLocation.search),
    );
    useEffect(() => {
        if (!unsaved) return undefined;
        const ask = (event: BeforeUnloadEvent) => event.preventDefault();
        globalThis.addEventListener('beforeunload', ask);
        return () => globalThis.removeEventListener('beforeunload', ask);
    }, [unsaved]);
    return blocker;
}

function NoteForm({
    environment,
    run,
    step,
}: {
    readonly environment: string;
    readonly run: RunResponse;
    readonly step: number;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const queries = useQueryClient();
    const notes = useQuery({
        queryKey: ['compass', inputs.httpBase, 'notes', environment, run.campaign],
        queryFn: () => client.notes(environment, run.campaign),
        retry: retryable,
    });
    const [kind, setKind] = useState('');
    const [text, setText] = useState('');
    const add = useMutation({
        mutationFn: () =>
            client.addNote(environment, run.campaign, {
                scenario_id: run.scenario_id,
                step_ord: step,
                kind: kind === '' ? (notes.data?.kinds[0] ?? '') : kind,
                text,
            }),
        onSuccess: async () => {
            setText('');
            await queries.invalidateQueries({ queryKey: ['compass', inputs.httpBase] });
        },
    });
    const here = notes.data?.notes.filter(
        (n) => n.scenario_id === run.scenario_id && n.step_ord === step,
    );
    return (
        <details className="grid gap-2 text-sm">
            <summary className="cursor-pointer text-xs text-ink-muted">
                {plural('run.campaignNote', here?.length ?? 0)}
            </summary>
            <ul className="grid gap-1">
                {(here ?? []).map((n) => (
                    <li key={n.id}>
                        <span className="font-semibold">{n.kind}</span>: {n.text}{' '}
                        <span className="text-xs text-ink-faint">{n.author}</span>
                    </li>
                ))}
            </ul>
            <form
                className="flex flex-wrap items-start gap-2"
                onSubmit={(event) => {
                    event.preventDefault();
                    if (text.trim() !== '') add.mutate();
                }}
            >
                <select
                    aria-label={t('run.noteKind')}
                    className="rounded-chip border border-line bg-bg-primary px-1.5 py-1 text-xs"
                    value={kind === '' ? (notes.data?.kinds[0] ?? '') : kind}
                    onChange={(event) => setKind(event.target.value)}
                >
                    {(notes.data?.kinds ?? []).map((k) => (
                        <option key={k} value={k}>
                            {k}
                        </option>
                    ))}
                </select>
                <input
                    aria-label={t('run.noteText')}
                    className="min-w-0 flex-1 rounded-chip border border-line bg-bg-primary px-2 py-1 text-sm"
                    value={text}
                    onChange={(event) => setText(event.target.value)}
                />
                <button
                    type="submit"
                    className="rounded-chip border border-line px-2 py-1 text-xs"
                    disabled={add.isPending || text.trim() === '' || notes.data?.kinds.length === 0}
                >
                    {t('run.addNote')}
                </button>
            </form>
            {add.isError ? (
                <p role="alert" className="text-xs">
                    {t('run.noteFailed', { reason: add.error.message })}
                </p>
            ) : null}
        </details>
    );
}

/**
 * The scenario runner: one run's steps, one at a time, each marked Pass,
 * Fail, Blocked or Skip, with notes and pasted or dropped screenshots. Each
 * mark and note is sent to compass.http as it is made, one write after the
 * other. A finished run is shown read-only, with @p retest to start another.
 */
export function ScenarioRunner({
    environment,
    run,
    retest,
}: {
    readonly environment: string;
    readonly run: RunResponse;
    readonly retest: ReactNode;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const queries = useQueryClient();
    const [store] = useState(() => ({ current: startRunner(run) }));
    const [, rendered] = useReducer((n: number) => n + 1, 0);
    const act = (event: RunnerEvent) => {
        store.current = runner(store.current, event);
        rendered();
    };
    const state = store.current;
    const queue = useRef<Promise<void>>(Promise.resolve());
    const [sending, setSending] = useState(0);
    const [uploading, setUploading] = useState(0);
    const [dropError, setDropError] = useState<string | null>(null);
    const readOnly = run.finished !== null;

    const refresh = () => queries.invalidateQueries({ queryKey: ['compass', inputs.httpBase] });
    const runKey = ['compass', inputs.httpBase, 'run', environment, run.id];

    const saved = (ord: number, mark: Mark) => {
        act({ type: 'saved', ord, mark });
        queries.setQueryData<RunResponse>(runKey, (old) => old && withMark(old, ord, mark));
        void queries.invalidateQueries({ queryKey: runKey });
    };

    const send = (ord: number) => {
        setSending((n) => n + 1);
        queue.current = queue.current.then(async () => {
            const step = store.current.steps.find((s) => s.ord === ord);
            const write = step === undefined ? undefined : writeFor(step);
            try {
                if (write?.kind === 'record') {
                    await client.recordStep(environment, run.id, ord, write.outcome, write.notes);
                } else if (write?.kind === 'clear') {
                    await client.clearStep(environment, run.id, ord);
                }
                if (write !== undefined) saved(ord, markAfter(write));
                else if (step !== undefined) act({ type: 'saved', ord, mark: step.saved });
            } catch (error) {
                act({ type: 'failed', ord, error: reasonOf(error) });
            } finally {
                setSending((n) => n - 1);
            }
        });
    };

    const finish = useMutation({
        mutationFn: () => client.finishRun(environment, run.id),
        onSuccess: refresh,
    });

    const attach = async (file: File | null | undefined, ord: number) => {
        if (file === null || file === undefined || !IMAGE_TYPES.includes(file.type)) {
            setDropError(t('run.notAnImage'));
            return;
        }
        setDropError(null);
        setUploading((n) => n + 1);
        try {
            await client.attach(environment, {
                run: run.id,
                step_ord: ord,
                media_type: file.type,
                bytes: await base64Of(file),
                caption: file.name === '' || file.name === 'image.png' ? null : file.name,
            });
            await refresh();
        } catch (error) {
            setDropError(t('run.attachFailed', { reason: reasonOf(error) }));
        } finally {
            setUploading((n) => n - 1);
        }
    };

    const unsaved = unsavedSteps(state);
    const failed = failedSteps(state);
    const inFlight = sending > 0 || uploading > 0;
    const busy = unsaved.length > 0 || inFlight;
    const blocker = useLeaveGuard(!readOnly && busy);
    const step = state.steps[state.at];
    const marked = state.steps.filter((s) => s.saved.outcome !== null).length;
    if (step === undefined) return <p>{t('run.noSteps')}</p>;
    const noteOnly = step.shown.outcome === null && step.shown.notes !== '';
    const shots = run.attachments.filter((a) => a.step_ord === step.ord);

    return (
        <div className="grid gap-3" data-testid="runner">
            {readOnly && run.finished !== null ? (
                <div className="flex flex-wrap items-center gap-3 rounded-card border border-line bg-surface-raised p-3 text-sm">
                    <p data-testid="run-read-only">
                        {t('run.finishedNotice', { id: run.id, when: run.finished.at })}{' '}
                        <StateTag state={run.finished.outcome} />
                    </p>
                    {retest}
                </div>
            ) : null}
            {blocker.state === 'blocked' ? (
                <div
                    role="alertdialog"
                    aria-label={t('run.leaveTitle')}
                    className="grid gap-2 rounded-card border border-warn p-3 text-sm"
                >
                    <p>{t('run.leaveHint')}</p>
                    <div className="flex gap-2">
                        <button
                            type="button"
                            className="rounded-chip border border-line px-3 py-1"
                            onClick={() => blocker.reset()}
                        >
                            {t('run.stay')}
                        </button>
                        <button
                            type="button"
                            className="rounded-chip border border-warn px-3 py-1 text-warn"
                            onClick={() => blocker.proceed()}
                        >
                            {t('run.leave')}
                        </button>
                    </div>
                </div>
            ) : null}
            <section className="grid gap-2 rounded-card border border-line bg-surface-raised p-3">
                <div
                    className="flex gap-1"
                    role="img"
                    aria-label={t('run.marked', { marked, count: state.steps.length })}
                >
                    {state.steps.map((s, i) => (
                        <button
                            key={s.ord}
                            type="button"
                            aria-label={t(s.error === null ? 'run.goTo' : 'run.goToFailed', {
                                step: i + 1,
                                title: s.title,
                            })}
                            className={`h-1.5 flex-1 rounded-full ${
                                s.saved.outcome === null
                                    ? 'bg-surface-overlay'
                                    : s.saved.outcome === 'fail'
                                      ? 'bg-down'
                                      : s.saved.outcome === 'blocked'
                                        ? 'bg-warn'
                                        : 'bg-up'
                            } ${i === state.at ? 'outline-2 outline-accent' : ''} ${
                                s.error === null ? '' : 'ring-2 ring-down ring-offset-1'
                            }`}
                            onClick={() => act({ type: 'go', to: i })}
                        />
                    ))}
                </div>
                <div className="flex flex-wrap items-center justify-between gap-2 text-sm">
                    <button
                        type="button"
                        className="rounded-chip border border-line px-3 py-1 disabled:opacity-40"
                        disabled={state.at === 0}
                        onClick={() => act({ type: 'go', to: state.at - 1 })}
                    >
                        {t('run.back')}
                    </button>
                    <span data-testid="runner-where">
                        {t('run.where', {
                            step: state.at + 1,
                            count: state.steps.length,
                            marked,
                        })}
                    </span>
                    <button
                        type="button"
                        className="rounded-chip border border-line px-3 py-1 disabled:opacity-40"
                        disabled={state.at === state.steps.length - 1}
                        onClick={() => act({ type: 'go', to: state.at + 1 })}
                    >
                        {t('run.next')}
                    </button>
                </div>
                {readOnly ? null : (
                    <div className="flex flex-wrap items-center gap-3">
                        <button
                            type="button"
                            className="rounded-chip bg-accent px-3 py-1.5 text-sm font-semibold text-bg-primary disabled:opacity-50"
                            disabled={!canFinish(state) || busy || finish.isPending}
                            onClick={() => finish.mutate()}
                        >
                            {t('run.finish')}
                        </button>
                        <span className="text-xs text-ink-faint" data-testid="runner-saving">
                            {inFlight
                                ? t('run.saving')
                                : unsaved.length > 0
                                  ? plural('run.notSaved', unsaved.length)
                                  : t('run.allSaved')}
                        </span>
                        {finish.isError ? (
                            <span role="alert" className="text-xs">
                                {t('run.finishFailed', { reason: finish.error.message })}
                            </span>
                        ) : null}
                    </div>
                )}
                {failed.length === 0 ? null : (
                    <div
                        role="alert"
                        data-testid="runner-failed"
                        className="grid gap-2 rounded-card border border-down p-3 text-sm"
                    >
                        <p>{plural('run.failedSteps', failed.length)}</p>
                        <ul className="grid gap-1 text-xs">
                            {failed.map((s) => {
                                const i = state.steps.indexOf(s);
                                return (
                                    <li key={s.ord}>
                                        <button
                                            type="button"
                                            className="text-accent hover:underline"
                                            onClick={() => act({ type: 'go', to: i })}
                                        >
                                            {t('run.goTo', { step: i + 1, title: s.title })}
                                        </button>{' '}
                                        {s.error}
                                    </li>
                                );
                            })}
                        </ul>
                        <div>
                            <button
                                type="button"
                                className="rounded-chip border border-line px-3 py-1 disabled:opacity-50"
                                disabled={sending > 0}
                                onClick={() => {
                                    for (const s of failed) send(s.ord);
                                }}
                            >
                                {t('run.retry')}
                            </button>
                        </div>
                    </div>
                )}
            </section>
            <section
                className="grid gap-3 rounded-card border border-line p-4"
                data-testid="runner-step"
            >
                <h2 className="flex flex-wrap items-center gap-2 font-semibold">
                    {state.at + 1}. {step.title} <OutcomeTag outcome={step.saved.outcome} />
                </h2>
                <OrgFragment environment={environment} org={step.body} />
                <div
                    className="flex flex-wrap gap-2"
                    role="group"
                    aria-label={t('run.outcomeGroup')}
                >
                    {STEP_OUTCOMES.map((o) => (
                        <button
                            key={o}
                            type="button"
                            aria-pressed={step.shown.outcome === o}
                            disabled={readOnly}
                            className={`rounded-chip border border-line px-3 py-1 text-sm disabled:opacity-60 ${OUTCOME_BUTTON[o]}`}
                            onClick={() => {
                                act({ type: 'mark', outcome: o });
                                send(step.ord);
                            }}
                        >
                            {t(`run.mark.${o}`)}
                        </button>
                    ))}
                    <button
                        type="button"
                        className="px-3 py-1 text-sm text-ink-muted disabled:opacity-40"
                        disabled={readOnly || step.shown.outcome === null}
                        onClick={() => {
                            act({ type: 'mark', outcome: null });
                            send(step.ord);
                        }}
                    >
                        {t('run.clear')}
                    </button>
                </div>
                <label className="grid gap-1 text-xs text-ink-muted">
                    {t('run.note')}
                    <textarea
                        className="min-h-20 rounded-chip border border-line bg-bg-primary p-2 text-sm text-ink"
                        placeholder={t('run.notePlaceholder')}
                        readOnly={readOnly}
                        value={step.shown.notes}
                        onChange={(event) => act({ type: 'type', notes: event.target.value })}
                        onBlur={() => send(step.ord)}
                    />
                </label>
                {noteOnly && !readOnly ? (
                    <p className="text-xs text-warn" data-testid="note-unsent">
                        {t('run.noteNeedsMark')}
                    </p>
                ) : null}
                {step.error === null ? null : (
                    <p role="alert" className="text-xs">
                        {t('run.saveFailed', { reason: step.error })}
                    </p>
                )}
                {readOnly ? null : (
                    <div
                        className="grid gap-2 rounded-card border border-dashed border-line p-3 text-xs text-ink-muted"
                        data-testid="drop-zone"
                        tabIndex={0}
                        onDragOver={(event: DragEvent) => event.preventDefault()}
                        onDrop={(event: DragEvent) => {
                            event.preventDefault();
                            void attach(event.dataTransfer.files[0], step.ord);
                        }}
                        onPaste={(event: ClipboardEvent) => {
                            const item = [...event.clipboardData.items].find(
                                (i) => i.kind === 'file' && IMAGE_TYPES.includes(i.type),
                            );
                            if (item !== undefined) {
                                event.preventDefault();
                                void attach(item.getAsFile(), step.ord);
                            }
                        }}
                    >
                        <span>{t('run.dropHint')}</span>
                        <label className="w-fit cursor-pointer rounded-chip border border-line px-2 py-1 text-ink">
                            {t('run.chooseFile')}
                            <input
                                type="file"
                                accept={IMAGE_TYPES.join(',')}
                                className="sr-only"
                                onChange={(event) => {
                                    void attach(event.target.files?.[0], step.ord);
                                    event.target.value = '';
                                }}
                            />
                        </label>
                        {uploading > 0 ? <span>{t('run.uploading')}</span> : null}
                        {dropError === null ? null : <span role="alert">{dropError}</span>}
                    </div>
                )}
                {shots.length === 0 ? null : (
                    <div className="flex flex-wrap gap-3">
                        {shots.map((a) => (
                            <Shot key={a.attached} attachment={a} />
                        ))}
                    </div>
                )}
                {readOnly ? null : <NoteForm environment={environment} run={run} step={step.ord} />}
            </section>
        </div>
    );
}
