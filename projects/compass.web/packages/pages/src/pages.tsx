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

import { useEffect, type ReactNode } from 'react';
import { Link, Navigate, useLocation, useParams, type RouteObject } from 'react-router';
import { CompassRequestError, UNREADABLE, type Environment, type Place } from './client.js';
import { useCompass } from './context.js';
import { anchorOf, DocumentScreen } from './DocumentScreen.js';
import {
    defaultEnvironment,
    rememberEnvironment,
    rememberedEnvironment,
    useEnvironments,
} from './environments.js';
import { useTranslation } from './i18n/Provider.js';
import { ScenarioScreen } from './ScenarioScreen.js';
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
        { path: 'docs/:id', element: <DocumentPermalink />, handle: { screen: 'documents' } },
        {
            path: ':environment/docs/:id',
            element: <DocumentPage />,
            handle: { screen: 'documents' },
        },
        {
            path: ':environment/scenarios/:id',
            element: <ScenarioPage />,
            handle: { screen: 'testing' },
        },
    ];
}

/**
 * The address of a place in compassRoutes(), from where the host mounts them:
 * /{environment}/{screen}, for a document /{environment}/docs/{id}#{anchor},
 * by its :ID:, never its path, for a sprint other than the present one
 * /{environment}/{screen}?sprint={id}, for a scenario
 * /{environment}/scenarios/{id}?tab={tab}&run={run}, and for a conversation
 * with the agent /{environment}/agent?session={id}. A host that mounts the
 * pages under a path of its own puts that path in front.
 */
export function linkTo(place: Place): string {
    const environment = `/${encodeURIComponent(place.environment)}`;
    if ('session' in place) {
        return `${environment}/agent?${new URLSearchParams({ session: String(place.session) })}`;
    }
    if ('document' in place) {
        const anchor = place.anchor === undefined ? '' : `#${encodeURIComponent(place.anchor)}`;
        return `${environment}/docs/${encodeURIComponent(place.document)}${anchor}`;
    }
    if ('scenario' in place) {
        const params = new URLSearchParams();
        if (place.tab !== undefined) params.set('tab', place.tab);
        if (place.run !== undefined) params.set('run', String(place.run));
        const query = params.size === 0 ? '' : `?${params}`;
        return `${environment}/scenarios/${encodeURIComponent(place.scenario)}${query}`;
    }
    if ('sprint' in place) {
        return `${environment}/${place.screen}?${new URLSearchParams({ sprint: place.sprint })}`;
    }
    return place.screen === undefined ? environment : `${environment}/${place.screen}`;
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
 * A document of an environment, at the heading the address's fragment names.
 * The address names the document by its :ID:, never by its path.
 */
function DocumentPage(): ReactNode {
    const { environment = '', id = '' } = useParams();
    useEffect(() => rememberEnvironment(environment), [environment]);
    return (
        <WithEnvironments>
            {() => <DocumentScreen environment={environment} id={id} />}
        </WithEnvironments>
    );
}

function ScenarioPage(): ReactNode {
    const { environment = '', id = '' } = useParams();
    useEffect(() => rememberEnvironment(environment), [environment]);
    return (
        <WithEnvironments>
            {() => <ScenarioScreen environment={environment} id={id} />}
        </WithEnvironments>
    );
}

/**
 * A document's permalink with no environment, /docs/{id}#{anchor}: it opens
 * in the environment the person chose last, else the one synced last.
 */
function DocumentPermalink(): ReactNode {
    const { inputs } = useCompass();
    const { id = '' } = useParams();
    const { hash } = useLocation();
    return (
        <WithEnvironments>
            {(environments) => {
                const chosen = defaultEnvironment(environments, rememberedEnvironment());
                const anchor = anchorOf(hash);
                return chosen === undefined ? null : (
                    <Navigate
                        replace
                        to={inputs.linkTo({
                            environment: chosen.name,
                            screen: 'documents',
                            document: id,
                            ...(anchor === '' ? {} : { anchor }),
                        })}
                    />
                );
            }}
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
