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

import { queryOptions, useQuery, type UseQueryResult } from '@tanstack/react-query';
import { retryable, type CompassClient, type Environment } from './client.js';
import { useCompass } from './context.js';

/** The query key of the environments, by the HTTP base they were read from. */
export function environmentsKey(httpBase: string): readonly unknown[] {
    return ['compass', httpBase, 'environments'];
}

/** The query of the environments, which asks again only after a failure that may pass. */
export function environmentsQuery(httpBase: string, client: CompassClient) {
    return queryOptions({
        queryKey: environmentsKey(httpBase),
        queryFn: client.environments,
        retry: retryable,
    });
}

export function useEnvironments(): UseQueryResult<Environment[]> {
    const { inputs, client } = useCompass();
    return useQuery(environmentsQuery(inputs.httpBase, client));
}

/**
 * The environment to open when the address names none: the one this browser
 * chose last, while compass.http still holds it, else the one synced most
 * recently, which is the checkout the person worked in last.
 */
export function defaultEnvironment(
    environments: readonly Environment[],
    remembered: string | undefined,
): Environment | undefined {
    const chosen = environments.find((e) => e.name === remembered);
    if (chosen !== undefined) {
        return chosen;
    }
    return environments.reduce<Environment | undefined>(
        (latest, e) => (latest === undefined || e.synced_at > latest.synced_at ? e : latest),
        undefined,
    );
}

const STORAGE_KEY = 'compass.web.environment';

export function rememberedEnvironment(): string | undefined {
    try {
        return globalThis.localStorage?.getItem(STORAGE_KEY) ?? undefined;
    } catch {
        // Storage can be unavailable, in a private window or by policy; the
        // choice then simply is not remembered.
        return undefined;
    }
}

export function rememberEnvironment(name: string): void {
    try {
        globalThis.localStorage?.setItem(STORAGE_KEY, name);
    } catch {
        // As above.
    }
}
