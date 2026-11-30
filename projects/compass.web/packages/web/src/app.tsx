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

import type { RouteObject } from 'react-router';
import { compassRoutes, type CompassInputs, type Place } from '@compass/pages';
import { Shell } from './Shell.js';

/**
 * compass.web's address of a place: /{environment}/{screen}, for a document
 * /{environment}/docs/{id}#{anchor}, by its :ID:, never its path, for a
 * sprint other than the present one /{environment}/{screen}?sprint={id}, and
 * for a scenario /{environment}/scenarios/{id}?tab={tab}&run={run}.
 */
export function linkTo(place: Place): string {
    const environment = `/${encodeURIComponent(place.environment)}`;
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

/**
 * The pages' inputs on their own: compass.http serves compass.web, so its
 * routes are at this origin's root. compass on its own has no sign-in, so a
 * refusal has nowhere to send the person; the page shows compass.http's
 * reason instead.
 */
export const standalone: CompassInputs = {
    httpBase: '/',
    linkTo,
    onDenied: () => undefined,
};

/** The application's routes: the pages' own, inside the shell. */
export function routes(): RouteObject[] {
    return [{ path: '/', element: <Shell />, children: compassRoutes() }];
}
