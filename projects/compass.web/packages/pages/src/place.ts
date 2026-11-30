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

import { useMatches } from 'react-router';
import { isScreenKey, type ScreenKey } from './screens.js';

export interface CurrentPlace {
    readonly environment?: string;
    readonly screen?: ScreenKey;
}

/**
 * The environment and screen the address names, read from the deepest route
 * matched, so a host's shell above the pages' routes knows them too: the
 * screen is the address's, or the route's handle names it, as a document's
 * route does. Needs a data router, as ores.web and compass.web both use.
 */
export function usePlace(): CurrentPlace {
    const deepest = useMatches().at(-1);
    const params = deepest?.params ?? {};
    const environment = params['environment'];
    const handle: unknown = deepest?.handle;
    const screen =
        params['screen'] ??
        (typeof handle === 'object' && handle !== null && 'screen' in handle
            ? String(handle.screen)
            : undefined);
    return {
        ...(environment === undefined ? {} : { environment }),
        ...(screen !== undefined && isScreenKey(screen) ? { screen } : {}),
    };
}
