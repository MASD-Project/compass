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
export {
    CompassRequestError,
    createClient,
    environmentSchema,
    environmentsSchema,
    refusalSchema,
    retryable,
    UNREADABLE,
    type CompassClient,
    type CompassInputs,
    type Environment,
    type Place,
} from './client.js';
export { CompassPagesProvider, useCompass } from './context.js';
export { EnvironmentPicker, LastSync } from './EnvironmentPicker.js';
export {
    defaultEnvironment,
    environmentsKey,
    environmentsQuery,
    useEnvironments,
} from './environments.js';
export { useTranslation } from './i18n/Provider.js';
export { compassRoutes, Screen } from './pages.js';
export { usePlace, type CurrentPlace } from './place.js';
export {
    FIRST_SCREEN,
    isScreenKey,
    PLACEHOLDER,
    SCREEN_KEYS,
    ScreenIcon,
    type ScreenKey,
} from './screens.js';
