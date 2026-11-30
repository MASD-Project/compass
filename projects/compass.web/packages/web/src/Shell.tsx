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

import type { ReactNode } from 'react';
import { NavLink, Outlet } from 'react-router';
import {
    EnvironmentPicker,
    LastSync,
    PLACEHOLDER,
    SCREEN_KEYS,
    ScreenIcon,
    useCompass,
    usePlace,
    useTranslation,
} from '@compass/pages';
import compassRose from '@compass-images/compass_rose.svg';

/**
 * compass.web's shell, as the shell prototype signed off: a top bar with
 * compass's mark, the environment picker and the environment's last sync; a
 * rail of the six screens; and the screen. ores.web mounts the pages in its
 * own shell instead, so this one belongs to the application, not the pages.
 */
export function Shell(): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const place = usePlace();

    return (
        <div className="grid min-h-full grid-cols-[13rem_minmax(0,1fr)] grid-rows-[auto_1fr]">
            <header className="sticky top-0 z-10 col-span-2 flex items-center gap-6 border-b border-line bg-surface-raised px-4 py-2">
                <div className="flex items-center gap-2 font-bold tracking-wide">
                    <img className="block size-6" src={compassRose} alt="" data-testid="logo" />
                    {t('app.name')}
                </div>
                <EnvironmentPicker />
                <LastSync />
            </header>
            <nav
                aria-label={t('shell.mainNav')}
                className="grid content-start gap-0.5 border-r border-line px-2 py-4"
            >
                {SCREEN_KEYS.map((screen) =>
                    place.environment === undefined ? (
                        <span
                            key={screen}
                            className="flex items-center gap-2.5 rounded-chip px-3 py-1.5 text-ink-faint"
                        >
                            <ScreenIcon screen={screen} />
                            {t(`screens.${screen}.title`)}
                        </span>
                    ) : (
                        <NavLink
                            key={screen}
                            to={inputs.linkTo({ environment: place.environment, screen })}
                            className={({ isActive }) =>
                                'flex items-center gap-2.5 rounded-chip px-3 py-1.5 ' +
                                (isActive
                                    ? 'bg-accent-dim text-accent-bright shadow-[inset_2px_0_0_var(--color-accent)]'
                                    : 'text-ink-muted hover:bg-surface-hover hover:text-ink')
                            }
                        >
                            <ScreenIcon screen={screen} />
                            {t(`screens.${screen}.title`)}
                            {PLACEHOLDER[screen] ? (
                                <span className="ml-auto text-[10px] text-roadmap">
                                    {t('shell.later')}
                                </span>
                            ) : null}
                        </NavLink>
                    ),
                )}
            </nav>
            <main className="min-w-0 px-8 py-6">
                <Outlet />
            </main>
        </div>
    );
}
