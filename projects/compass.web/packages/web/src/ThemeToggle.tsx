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
import { useTranslation } from '@compass/pages';
import { setTheme, useTheme } from './theme.js';

/** The round icon button of the top bar's controls. */
export const TOP_BAR_BUTTON =
    'flex size-8 items-center justify-center rounded-full text-ink-muted hover:bg-surface-hover hover:text-ink';

/**
 * The palette switch of the top bar, as ores.web's ThemeToggle: it draws the
 * palette it switches to, a sun while the page is dark and a moon while it is
 * light, and its label says the same in words.
 */
export function ThemeToggle(): ReactNode {
    const { t } = useTranslation();
    const next = useTheme() === 'dark' ? 'light' : 'dark';
    const label = next === 'light' ? t('shell.theme.toLight') : t('shell.theme.toDark');
    return (
        <button
            type="button"
            aria-label={label}
            title={label}
            className={TOP_BAR_BUTTON}
            data-testid="theme-toggle"
            onClick={() => {
                setTheme(next);
            }}
        >
            <svg
                viewBox="0 0 24 24"
                aria-hidden="true"
                className="size-4.5 fill-none stroke-current"
                strokeWidth={1.75}
                strokeLinecap="round"
                strokeLinejoin="round"
            >
                {next === 'light' ? (
                    <>
                        <circle cx="12" cy="12" r="4" />
                        <path d="M12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4" />
                    </>
                ) : (
                    <path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z" />
                )}
            </svg>
        </button>
    );
}
