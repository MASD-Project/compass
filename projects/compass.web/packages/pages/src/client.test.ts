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
import { CompassRequestError, createClient } from './client.js';

/** GET /v1/environments as compass serve answered it on 2026-11-30. */
const answered = {
    environments: [
        { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:12:44Z', documents: 742 },
        {
            name: 'agent-a6b5022b8e99c1f0d',
            kind: 'worktree',
            synced_at: '2026-11-30T10:01:02Z',
            documents: 745,
        },
    ],
};

function answering(status: number, body: unknown, asked: string[] = []): typeof fetch {
    return (input) => {
        asked.push(String(input));
        return Promise.resolve(new Response(JSON.stringify(body), { status }));
    };
}

describe('the client', () => {
    it('reads the environments from the HTTP base it is given', async () => {
        const asked: string[] = [];
        const denied: number[] = [];
        const client = createClient(
            { httpBase: '/gateway/compass/', onDenied: (s) => denied.push(s) },
            answering(200, answered, asked),
        );
        const environments = await client.environments();
        expect(asked).toEqual(['/gateway/compass/v1/environments']);
        expect(environments.map((e) => e.name)).toEqual(['compass', 'agent-a6b5022b8e99c1f0d']);
        expect(denied).toEqual([]);
    });

    it('refuses an answer that is not the shape compass.http states', async () => {
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(200, { environments: [{ name: 'compass', documents: '742' }] }),
        );
        await expect(client.environments()).rejects.toThrow();
    });

    it.each([401, 403] as const)(
        'tells the host of a %i, then fails with compass.http reason',
        async (status) => {
            const denied: number[] = [];
            const client = createClient(
                { httpBase: '/', onDenied: (s) => denied.push(s) },
                answering(status, { code: 'forbidden', message: 'No secret.' }),
            );
            const failure = await client.environments().catch((e: unknown) => e);
            expect(denied).toEqual([status]);
            expect(failure).toBeInstanceOf(CompassRequestError);
            expect(failure).toMatchObject({ status, code: 'forbidden', message: 'No secret.' });
        },
    );

    it('does not tell the host of a refusal that is not about the caller', async () => {
        const denied: number[] = [];
        const client = createClient(
            { httpBase: '/', onDenied: (s) => denied.push(s) },
            answering(500, { code: 'internal', message: 'The service could not answer.' }),
        );
        await expect(client.environments()).rejects.toMatchObject({ status: 500 });
        expect(denied).toEqual([]);
    });
});
