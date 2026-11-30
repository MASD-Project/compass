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
import { useEffect, type ReactNode } from 'react';
import { Link, Navigate, useLocation, useParams, type RouteObject } from 'react-router';
import { CompassRequestError, retryable, UNREADABLE, type Environment } from './client.js';
import { useCompass } from './context.js';
import {
    defaultEnvironment,
    rememberEnvironment,
    rememberedEnvironment,
    useEnvironments,
} from './environments.js';
import { useTranslation } from './i18n/Provider.js';
import { FIRST_SCREEN, isScreenKey, SCREEN_PAGES, type ScreenKey } from './screens.js';

/**
 * The pages' routes, relative, for the host to mount where it likes:
 * compass.web at its root, ores.web under its own menu.
 */
export function compassRoutes(): RouteObject[] {
    return [
        { index: true, element: <EnvironmentIndex /> },
        { path: ':environment', element: <EnvironmentHome /> },
        { path: ':environment/:screen', element: <ScreenPage /> },
        {
            path: ':environment/documents/:id',
            element: <DocumentPage />,
            handle: { screen: 'documents' },
        },
    ];
}

function Notice({ children }: { readonly children: ReactNode }): ReactNode {
    return <div className="grid max-w-160 gap-2 p-6">{children}</div>;
}

function isUnreadable(error: Error): boolean {
    return error instanceof CompassRequestError && error.code === UNREADABLE;
}

/**
 * Waits for the environments, then renders @p children with them, or says why
 * there are none to show.
 */
function WithEnvironments({
    children,
}: {
    readonly children: (environments: Environment[]) => ReactNode;
}): ReactNode {
    const { t } = useTranslation();
    const environments = useEnvironments();
    if (environments.isPending) {
        return <Notice>{t('environments.loading')}</Notice>;
    }
    if (environments.isError) {
        return (
            <Notice>
                <p role="alert">
                    {isUnreadable(environments.error)
                        ? t('environments.unreadable')
                        : t('environments.failed', { reason: environments.error.message })}
                </p>
            </Notice>
        );
    }
    if (environments.data.length === 0) {
        return (
            <Notice>
                <h1 className="text-xl font-semibold">{t('environments.none')}</h1>
                <p className="text-ink-muted">{t('environments.noneFix')}</p>
            </Notice>
        );
    }
    return children(environments.data);
}

/** Opens the environment the person chose last, else the one synced last. */
function EnvironmentIndex(): ReactNode {
    const { inputs } = useCompass();
    return (
        <WithEnvironments>
            {(environments) => {
                const chosen = defaultEnvironment(environments, rememberedEnvironment());
                return chosen === undefined ? null : (
                    <Navigate
                        replace
                        to={inputs.linkTo({ environment: chosen.name, screen: FIRST_SCREEN })}
                    />
                );
            }}
        </WithEnvironments>
    );
}

/**
 * A document opened from a result, at the heading the address's fragment
 * names. Read a document in the browser draws its body; until then the page
 * names the document compass.http answered and the section it was opened at.
 */
function DocumentPage(): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const { environment = '', id = '' } = useParams();
    const anchor = decodeURIComponent(useLocation().hash.replace(/^#/, ''));
    const document = useQuery({
        queryKey: ['compass', inputs.httpBase, 'document', environment, id],
        queryFn: () => client.document(environment, id),
        retry: retryable,
    });
    return (
        <WithEnvironments>
            {() => (
                <section className="grid max-w-184 gap-3" aria-labelledby="document-title">
                    {document.isPending ? (
                        <p className="text-xs text-ink-faint">{t('document.loading')}</p>
                    ) : document.isError ? (
                        <p role="alert">
                            {t('document.failed', { reason: document.error.message })}
                        </p>
                    ) : (
                        <>
                            <div className="flex min-w-0 items-center gap-2 text-xs text-ink-faint">
                                <span className="shrink-0 rounded-chip border border-line px-1.5">
                                    {document.data.type}
                                </span>
                                <span className="truncate font-mono">{document.data.path}</span>
                            </div>
                            <h1 id="document-title" className="text-xl font-semibold">
                                {document.data.title}
                            </h1>
                            <p className="text-ink-muted">{document.data.description}</p>
                        </>
                    )}
                    {anchor === '' ? null : (
                        <p className="text-xs text-ink-faint" data-testid="opened-at">
                            {t('document.openedAt', { anchor })}
                        </p>
                    )}
                    <div className="grid gap-2 rounded-tile border border-dashed border-roadmap-line bg-roadmap-dim p-6">
                        <span className="text-micro font-semibold uppercase tracking-label text-roadmap">
                            {t('screen.notBuilt')}
                        </span>
                        <p className="text-ink-muted">
                            {t('screen.builtBy', {
                                task: t('screens.documents.task'),
                                what: t('screens.documents.what'),
                            })}
                        </p>
                    </div>
                </section>
            )}
        </WithEnvironments>
    );
}

function EnvironmentHome(): ReactNode {
    const { inputs } = useCompass();
    const { environment = '' } = useParams();
    return <Navigate replace to={inputs.linkTo({ environment, screen: FIRST_SCREEN })} />;
}

function ScreenPage(): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const { environment = '', screen = '' } = useParams();
    return (
        <WithEnvironments>
            {(environments) => {
                if (!environments.some((e) => e.name === environment)) {
                    const instead = defaultEnvironment(environments, rememberedEnvironment());
                    return (
                        <Notice>
                            <h1 className="text-xl font-semibold">
                                {t('environments.unknown', { environment })}
                            </h1>
                            {instead === undefined ? null : (
                                <Link
                                    className="text-accent"
                                    to={inputs.linkTo({ environment: instead.name })}
                                >
                                    {t('environments.openDefault', {
                                        environment: instead.name,
                                    })}
                                </Link>
                            )}
                        </Notice>
                    );
                }
                if (!isScreenKey(screen)) {
                    return (
                        <Notice>
                            <h1 className="text-xl font-semibold">
                                {t('screen.unknown', { screen })}
                            </h1>
                        </Notice>
                    );
                }
                return <Screen environment={environment} screen={screen} />;
            }}
        </WithEnvironments>
    );
}

/**
 * A screen of an environment. Every screen names the environment it shows, and
 * a screen not built yet names the task that builds it.
 */
export function Screen({
    environment,
    screen,
}: {
    readonly environment: string;
    readonly screen: ScreenKey;
}): ReactNode {
    const { t } = useTranslation();
    useEffect(() => rememberEnvironment(environment), [environment]);
    const Page = SCREEN_PAGES[screen];
    return (
        <section className="grid gap-3" aria-labelledby="screen-title">
            <header className="flex flex-wrap items-center gap-3">
                <h1 id="screen-title" className="text-xl font-semibold">
                    {t(`screens.${screen}.title`)}
                </h1>
                <span
                    className="rounded-full border border-line px-2 font-mono text-micro text-ink-muted"
                    data-testid="screen-environment"
                >
                    {t('screen.environment', { environment })}
                </span>
            </header>
            {Page !== undefined ? (
                <Page environment={environment} />
            ) : (
                <div className="grid max-w-160 gap-2 rounded-tile border border-dashed border-roadmap-line bg-roadmap-dim p-6">
                    <span className="text-micro font-semibold uppercase tracking-label text-roadmap">
                        {t('screen.notBuilt')}
                    </span>
                    <p className="text-ink-muted">
                        {t('screen.builtBy', {
                            task: t(`screens.${screen}.task`),
                            what: t(`screens.${screen}.what`),
                        })}
                    </p>
                </div>
            )}
        </section>
    );
}
