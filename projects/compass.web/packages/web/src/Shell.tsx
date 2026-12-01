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

import { useEffect, useRef, useState, type ReactNode } from 'react';
import { NavLink, Outlet } from 'react-router';
import {
    AgentPanel,
    EnvironmentPicker,
    isPlaceholder,
    LastSync,
    SCREEN_KEYS,
    useCompass,
    usePlace,
    useTranslation,
} from '@compass/pages';
import compassRose from '@compass-images/compass_rose.svg';
import { LanguageMenu } from './LanguageMenu.js';
import { ThemeToggle } from './ThemeToggle.js';

/**
 * Publishes the sticky header's height as --shell-header, so a page's sticky
 * column and its headings' landing line sit below the header however many rows
 * it wraps to.
 */
function useShellHeight() {
    const header = useRef<HTMLElement>(null);
    useEffect(() => {
        const element = header.current;
        if (element === null) return;
        const root = document.documentElement.style;
        const observer = new ResizeObserver(() => {
            root.setProperty('--shell-header', `${element.offsetHeight}px`);
        });
        observer.observe(element);
        return () => {
            observer.disconnect();
            root.removeProperty('--shell-header');
        };
    }, []);
    return header;
}

/**
 * compass.web's shell, with ores.web's header: compass's mark and name, the
 * menu of the six screens beside them as text items, and the environment
 * picker, the environment's last sync, the language menu and the theme toggle
 * at the right; the screen below it at
 * the full width of the window. The product owner moved the screens from the
 * signed-off prototype's side rail into a top menu like ORE Studio's on
 * 2026-11-30, to leave the width to the screen. Narrower than lg the menu
 * becomes its own row that scrolls sideways. ores.web mounts the pages in its
 * own shell instead, so this one belongs to the application, not the pages.
 */
export function Shell(): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const place = usePlace();
    const [agentOpen, setAgentOpen] = useState(false);
    const beside =
        place.environment !== undefined && place.screen !== 'agent' ? place.environment : undefined;
    const sidePanel = agentOpen && beside !== undefined;
    const header = useShellHeight();

    return (
        <div
            className={
                'flex min-h-full flex-col bg-bg-primary' + (sidePanel ? ' lg:mr-[28rem]' : '')
            }
        >
            <header ref={header} className="sticky top-0 z-10 border-b border-line bg-bg-primary">
                <div className="flex flex-wrap items-center gap-x-3 gap-y-2 px-5 py-4">
                    <div className="flex items-center gap-3">
                        <img className="h-7 w-auto" src={compassRose} alt="" data-testid="logo" />
                        <span className="text-sm font-semibold tracking-tight text-ink">
                            {t('app.name')}
                        </span>
                    </div>
                    <nav
                        aria-label={t('shell.mainNav')}
                        className="order-last -mx-5 flex basis-full items-center gap-1 overflow-x-auto px-5 lg:order-none lg:mx-0 lg:basis-auto lg:px-0"
                    >
                        {SCREEN_KEYS.map((screen) =>
                            place.environment === undefined ? (
                                <span
                                    key={screen}
                                    className="shrink-0 rounded-md px-2 py-1 text-xs whitespace-nowrap text-ink-faint"
                                >
                                    {t(`screens.${screen}.title`)}
                                </span>
                            ) : (
                                <NavLink
                                    key={screen}
                                    to={inputs.linkTo({ environment: place.environment, screen })}
                                    title={isPlaceholder(screen) ? t('shell.later') : undefined}
                                    className={({ isActive }) =>
                                        'shrink-0 rounded-md px-2 py-1 text-xs whitespace-nowrap hover:text-ink ' +
                                        (isActive
                                            ? 'bg-surface-overlay text-ink'
                                            : 'text-ink-muted')
                                    }
                                >
                                    {t(`screens.${screen}.title`)}
                                </NavLink>
                            ),
                        )}
                    </nav>
                    <div className="ml-auto flex flex-wrap items-center gap-x-4 gap-y-1">
                        <EnvironmentPicker />
                        <LastSync />
                        <div className="flex items-center gap-1">
                            {beside === undefined ? null : (
                                <button
                                    type="button"
                                    aria-pressed={agentOpen}
                                    title={agentOpen ? t('shell.agentClose') : t('shell.agentOpen')}
                                    className={
                                        'rounded-md px-2 py-1 text-xs hover:text-ink ' +
                                        (agentOpen
                                            ? 'bg-surface-overlay text-ink'
                                            : 'text-ink-muted')
                                    }
                                    onClick={() => {
                                        setAgentOpen(!agentOpen);
                                    }}
                                    data-testid="agent-toggle"
                                >
                                    {t('shell.agent')}
                                </button>
                            )}
                            <LanguageMenu />
                            <ThemeToggle />
                        </div>
                    </div>
                </div>
            </header>
            <main className="min-w-0 flex-1 px-5 py-6 md:px-8 2xl:px-12">
                <Outlet />
            </main>
            {sidePanel ? (
                <aside
                    className="fixed inset-y-0 right-0 z-20 w-full overflow-y-auto border-l border-line bg-bg-primary px-5 pt-4 shadow-glow sm:w-[28rem]"
                    data-testid="agent-side"
                >
                    <AgentPanel
                        environment={beside}
                        onClose={() => {
                            setAgentOpen(false);
                        }}
                        onFollow={() => {
                            if (!globalThis.matchMedia?.('(min-width: 64rem)').matches) {
                                setAgentOpen(false);
                            }
                        }}
                    />
                </aside>
            ) : null}
        </div>
    );
}
