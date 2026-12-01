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
export { AgentPanel, AgentScreen } from './AgentPanel.js';
export {
    agentEventSchema,
    agentStatusSchema,
    CompassRequestError,
    createClient,
    environmentSchema,
    environmentsSchema,
    facetsResponseSchema,
    HIT_KINDS,
    refusalSchema,
    searchResponseSchema,
    retryable,
    UNREADABLE,
    type AgentEvent,
    type AgentStatus,
    type CompassClient,
    type CompassInputs,
    type Environment,
    type HitKind,
    type Place,
    type SearchHit,
    type SearchResponse,
} from './client.js';
export { CompassPagesProvider, useCompass } from './context.js';
export { EnvironmentPicker, LastSync } from './EnvironmentPicker.js';
export {
    defaultEnvironment,
    environmentsKey,
    environmentsQuery,
    useEnvironments,
} from './environments.js';
export { useTranslation, type TranslationContextValue } from './i18n/Provider.js';
export { LANGUAGE_NAMES, LANGUAGES, type Language } from './i18n/languages.js';
export { compassRoutes, linkTo, Screen } from './pages.js';
export { usePlace, type CurrentPlace } from './place.js';
export {
    FIRST_SCREEN,
    isScreenKey,
    isPlaceholder,
    SCREEN_KEYS,
    SCREEN_PAGES,
    ScreenIcon,
    type ScreenKey,
} from './screens.js';
