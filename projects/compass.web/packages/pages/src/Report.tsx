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
import { useEffect, useState, type ReactNode } from 'react';
import { Link } from 'react-router';
import {
    retryable,
    STEP_OUTCOMES,
    type AttachmentResponse,
    type RunAttachment,
    type RunResponse,
    type ScenarioResponse,
} from './client.js';
import { useCompass } from './context.js';
import { OrgFragment } from './DocumentScreen.js';
import { useTranslation } from './i18n/Provider.js';
import { StateTag } from './SprintScreen.js';

/** A blob URL of @p image's bytes: Chrome refuses to open a data: URL in a new tab. */
function useBlobUrl(image: AttachmentResponse | undefined): string | undefined {
    const [url, setUrl] = useState<string>();
    useEffect(() => {
        if (image === undefined) return undefined;
        const bytes = Uint8Array.from(atob(image.bytes), (c) => c.charCodeAt(0));
        const made = URL.createObjectURL(new Blob([bytes], { type: image.media_type }));
        setUrl(made);
        return () => URL.revokeObjectURL(made);
    }, [image]);
    return url;
}

/** An attached screenshot, read from compass.http by its address. */
export function Shot({
    attachment,
    large = false,
}: {
    readonly attachment: RunAttachment;
    readonly large?: boolean;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const image = useQuery({
        queryKey: ['compass', inputs.httpBase, 'attachment', attachment.address],
        queryFn: () => client.attachment(attachment.address),
        retry: retryable,
        staleTime: Infinity,
    });
    const url = useBlobUrl(image.data);
    const caption = attachment.caption ?? attachment.attachment.slice(0, 12);
    return (
        <figure
            className={`grid gap-1 ${large ? '' : 'w-36'}`}
            data-testid="screenshot"
            data-attached={attachment.attached}
        >
            {image.isError ? (
                <span role="alert" className="text-xs">
                    {t('run.shotFailed', { reason: image.error.message })}
                </span>
            ) : url === undefined ? (
                <span className="text-xs text-ink-faint">{t('run.shotLoading')}</span>
            ) : (
                <a href={url} target="_blank" rel="noopener">
                    <img
                        className="max-w-full rounded-chip border border-line"
                        src={url}
                        alt={caption}
                    />
                </a>
            )}
            <figcaption className="truncate font-mono text-micro text-ink-faint">
                {caption}
            </figcaption>
        </figure>
    );
}

const OUTCOME_TONES: Readonly<Record<string, string>> = {
    pass: 'border-up text-up',
    fail: 'border-down text-down',
    blocked: 'border-warn text-warn',
    skipped: 'border-line text-ink-muted',
};

export function OutcomeTag({ outcome }: { readonly outcome: string | null }): ReactNode {
    const { t } = useTranslation();
    if (outcome === null) {
        return <span className="text-micro text-ink-faint">{t('run.unmarked')}</span>;
    }
    return (
        <span
            className={`inline-block rounded-full border px-2 text-micro font-semibold uppercase tracking-label ${OUTCOME_TONES[outcome] ?? 'border-line'}`}
        >
            {t(`run.outcome.${outcome}`)}
        </span>
    );
}

function Notes({
    environment,
    campaign,
    scenario,
}: {
    readonly environment: string;
    readonly campaign: number;
    readonly scenario: string;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const notes = useQuery({
        queryKey: ['compass', inputs.httpBase, 'notes', environment, campaign],
        queryFn: () => client.notes(environment, campaign),
        retry: retryable,
    });
    if (notes.isPending) return null;
    if (notes.isError) {
        return <p role="alert">{t('run.notesFailed', { reason: notes.error.message })}</p>;
    }
    const mine = notes.data.notes.filter(
        (n) => n.scenario_id === null || n.scenario_id === scenario,
    );
    return mine.length === 0 ? (
        <p className="text-sm text-ink-faint">{t('run.noNotes')}</p>
    ) : (
        <ul className="grid gap-1 text-sm" data-testid="campaign-notes">
            {mine.map((n) => (
                <li key={n.id}>
                    <span className="font-semibold">{n.kind}</span>: {n.text}{' '}
                    <span className="text-xs text-ink-faint">
                        {t('run.noteBy', { author: n.author, when: n.created_at })}
                        {n.step_ord === null
                            ? ''
                            : `, ${t('run.atStep', { step: n.step_ord + 1 })}`}
                        {n.addressed === null ? '' : `, ${t('run.addressed')}`}
                    </span>
                </li>
            ))}
        </ul>
    );
}

/**
 * A run of a scenario, step by step: each step's outcome, notes and
 * screenshots, the run's own screenshots, the campaign's notes on the
 * scenario, and every run of it to open instead.
 */
export function Report({
    environment,
    scenario,
    run,
}: {
    readonly environment: string;
    readonly scenario: ScenarioResponse;
    readonly run: RunResponse;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const current = scenario.runs.find((r) => r.id === run.id)?.current_definition ?? false;
    const runShots = run.attachments.filter((a) => a.step_ord === null);
    return (
        <div className="grid gap-4" data-testid="run-report">
            <section className="grid gap-2 rounded-card border border-line bg-surface-raised p-4">
                <div className="flex flex-wrap items-center gap-2">
                    <h2 className="font-semibold">{t('run.title', { id: run.id })}</h2>
                    {run.finished === null ? (
                        <span className="text-xs text-ink-muted">{t('run.open')}</span>
                    ) : (
                        <StateTag state={run.finished.outcome} />
                    )}
                    {STEP_OUTCOMES.map((o) => {
                        const n = run.steps.filter((s) => s.outcome === o).length;
                        return n === 0 ? null : (
                            <span key={o} className="text-xs text-ink-muted">
                                {t(`run.count.${o}`, { count: n })}
                            </span>
                        );
                    })}
                </div>
                <dl className="grid grid-cols-[auto_1fr] gap-x-4 gap-y-1 text-sm">
                    <dt className="text-ink-faint">{t('run.tester')}</dt>
                    <dd>{run.tester}</dd>
                    <dt className="text-ink-faint">{t('run.started')}</dt>
                    <dd>{run.started_at}</dd>
                    <dt className="text-ink-faint">{t('run.finished')}</dt>
                    <dd>{run.finished === null ? t('run.notYet') : run.finished.at}</dd>
                    <dt className="text-ink-faint">{t('run.definition')}</dt>
                    <dd className="font-mono text-xs">
                        {run.definition.slice(0, 12)}{' '}
                        {current ? t('run.currentSteps') : t('run.changedSince')}
                    </dd>
                </dl>
            </section>
            {run.steps.map((s, i) => (
                <section
                    key={s.ord}
                    className="grid gap-2 rounded-card border border-line p-4"
                    data-testid="report-step"
                >
                    <h3 className="flex flex-wrap items-center gap-2 font-semibold">
                        {i + 1}. {s.title} <OutcomeTag outcome={s.outcome} />
                    </h3>
                    {s.notes === null ? null : <p className="text-sm">{s.notes}</p>}
                    <div className="flex flex-wrap gap-3">
                        {run.attachments
                            .filter((a) => a.step_ord === s.ord)
                            .map((a) => (
                                <Shot key={a.attached} attachment={a} large />
                            ))}
                    </div>
                    <details>
                        <summary className="cursor-pointer text-xs text-ink-faint">
                            {t('run.instructions')}
                        </summary>
                        <OrgFragment environment={environment} org={s.body} />
                    </details>
                </section>
            ))}
            {runShots.length === 0 ? null : (
                <section className="grid gap-2 rounded-card border border-line p-4">
                    <h3 className="font-semibold">{t('run.runShots')}</h3>
                    <div className="flex flex-wrap gap-3">
                        {runShots.map((a) => (
                            <Shot key={a.attached} attachment={a} large />
                        ))}
                    </div>
                </section>
            )}
            <section className="grid gap-2 rounded-card border border-line p-4">
                <h3 className="font-semibold">{t('run.notes')}</h3>
                <Notes
                    environment={environment}
                    campaign={run.campaign}
                    scenario={scenario.org_id}
                />
            </section>
            <section className="grid gap-2">
                <h3 className="font-semibold">{t('run.all')}</h3>
                <ul className="grid gap-1 text-sm" data-testid="scenario-runs">
                    {scenario.runs.map((r) => (
                        <li key={r.id} className="flex flex-wrap items-center gap-2">
                            <Link
                                className="text-accent hover:underline"
                                aria-current={r.id === run.id ? 'page' : undefined}
                                to={inputs.linkTo({
                                    environment,
                                    screen: 'testing',
                                    scenario: scenario.org_id,
                                    tab: 'report',
                                    run: r.id,
                                })}
                            >
                                {t('run.title', { id: r.id })}
                            </Link>
                            <span className="text-xs text-ink-faint">
                                {r.finished === null
                                    ? t('run.openBy', { tester: r.tester, when: r.started_at })
                                    : t('run.finishedBy', {
                                          outcome: r.finished.outcome,
                                          tester: r.tester,
                                          when: r.finished.at,
                                      })}
                            </span>
                        </li>
                    ))}
                </ul>
            </section>
        </div>
    );
}
