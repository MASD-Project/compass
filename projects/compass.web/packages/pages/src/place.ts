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

import { matchRoutes, useLocation, useParams, useResolvedPath } from 'react-router';
import { compassRoutes } from './pages.js';
import { isScreenKey, type ScreenKey } from './screens.js';

export interface CurrentPlace {
    readonly environment?: string;
    readonly screen?: ScreenKey;
}

const PAGES = compassRoutes();

/**
 * The part of the address below where the host mounts the pages, as the
 * address writes it: the splat of a splat route, which the router has decoded
 * and matchRoutes would decode again, or what follows the mounting route's own
 * path.
 */
function usePagesPath(): string {
    const { pathname } = useLocation();
    const mount = useResolvedPath('.').pathname;
    const splat = useParams()['*'];
    if (splat !== undefined) return `/${splat.split('/').map(encodeURIComponent).join('/')}`;
    return mount === '/' ? pathname : pathname.slice(mount.replace(/\/$/, '').length) || '/';
}

/**
 * The environment and screen the address names, matched against the pages'
 * routes from where the host mounts them, as children of a data route or as
 * descendant routes of its own route table: the screen is the address's, or
 * the route's handle names it, as a document's route does. Call it in the
 * element that mounts the pages.
 */
export function usePlace(): CurrentPlace {
    const deepest = matchRoutes(PAGES, usePagesPath())?.at(-1);
    const params = deepest?.params ?? {};
    const environment = params['environment'];
    const handle: unknown = deepest?.route.handle;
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
