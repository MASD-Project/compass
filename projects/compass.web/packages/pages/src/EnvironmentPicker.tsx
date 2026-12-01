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
import { useLocation, useNavigate } from 'react-router';
import { useCompass } from './context.js';
import { useEnvironments } from './environments.js';
import { useTranslation } from './i18n/Provider.js';
import { usePlace } from './place.js';

/**
 * Every environment compass.http lists, the one the address names chosen.
 * Choosing another opens the same screen in it.
 */
export function EnvironmentPicker(): ReactNode {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    const navigate = useNavigate();
    const { search } = useLocation();
    const place = usePlace();
    const environments = useEnvironments();
    const names = (environments.data ?? []).map((e) => e.name);
    const current = place.environment ?? '';
    if (current !== '' && !names.includes(current)) {
        names.unshift(current);
    }

    return (
        <label className="flex items-center gap-2 border-l border-line pl-6 lg:pl-4 xl:pl-6">
            <span className="text-micro font-semibold uppercase tracking-label text-ink-faint lg:hidden xl:inline">
                {t('shell.environment')}
            </span>
            <select
                aria-label={t('shell.environment')}
                className="max-w-64 rounded-chip border border-line bg-bg-primary px-2 py-0.5 font-mono text-xs"
                value={current}
                onChange={(event) => {
                    // A search is asked again in the environment chosen.
                    void navigate(
                        inputs.linkTo({
                            environment: event.target.value,
                            ...(place.screen === undefined ? {} : { screen: place.screen }),
                        }) + (place.screen === 'search' ? search : ''),
                    );
                }}
            >
                {names.map((name) => (
                    <option key={name} value={name}>
                        {name}
                    </option>
                ))}
            </select>
        </label>
    );
}

/**
 * When the environment the address names was last synced, to the minute, and
 * what it holds; the full time is the label's title.
 */
export function LastSync(): ReactNode {
    const { plural } = useTranslation();
    const place = usePlace();
    const environments = useEnvironments();
    const shown = environments.data?.find((e) => e.name === place.environment);
    if (shown === undefined) {
        return null;
    }
    return (
        <span
            className="text-xs whitespace-nowrap text-ink-faint"
            data-testid="last-sync"
            title={shown.synced_at}
        >
            {plural('environments.lastSync', shown.documents, {
                when: shown.synced_at.slice(0, 16).replace('T', ' '),
            })}
        </span>
    );
}
