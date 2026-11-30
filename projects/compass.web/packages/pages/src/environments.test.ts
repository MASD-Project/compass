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

import { describe, expect, it } from 'vitest';
import type { Environment } from './client.js';
import { defaultEnvironment } from './environments.js';

function environment(name: string, synced_at: string): Environment {
    return { name, kind: 'worktree', synced_at, documents: 1 };
}

const listed = [
    environment('compass', '2026-11-30T09:00:00Z'),
    environment('agent-b', '2026-11-30T11:00:00Z'),
    environment('agent-a', '2026-11-29T23:00:00Z'),
];

describe('the environment an address with none opens', () => {
    it('is the one this browser chose last', () => {
        expect(defaultEnvironment(listed, 'compass')?.name).toBe('compass');
    });

    it('is the one synced last when the browser chose none, or one compass no longer holds', () => {
        expect(defaultEnvironment(listed, undefined)?.name).toBe('agent-b');
        expect(defaultEnvironment(listed, 'gone')?.name).toBe('agent-b');
    });

    it('is none when compass holds none', () => {
        expect(defaultEnvironment([], 'compass')).toBeUndefined();
    });
});
