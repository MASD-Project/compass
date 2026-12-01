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
import { QueryClient } from '@tanstack/react-query';
import { CompassRequestError, createClient, retryable, UNREADABLE } from './client.js';
import { environmentsQuery } from './environments.js';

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

    it("reads a document's image through the HTTP base, at the address compass.http gave", async () => {
        const asked: string[] = [];
        const client = createClient(
            { httpBase: '/gateway/compass/', onDenied: () => undefined },
            answering(200, { media_type: 'image/png', bytes: 'iVBORw0KGgo=' }, asked),
        );
        const image = await client.image('/v1/compass/documents/A-1/images/3');
        expect(asked).toEqual(['/gateway/compass/v1/compass/documents/A-1/images/3']);
        expect(image.media_type).toBe('image/png');
    });

    it('refuses an image answer whose media type is not an image', async () => {
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(200, { media_type: 'text/html', bytes: 'PHNjcmlwdD4=' }),
        );
        await expect(client.image('/v1/compass/documents/A-1/images/3')).rejects.toMatchObject({
            code: UNREADABLE,
        });
    });

    it('refuses an answer that is not the shape compass.http states', async () => {
        const client = createClient(
            { httpBase: '/', onDenied: () => undefined },
            answering(200, { environments: [{ name: 'compass', documents: '742' }] }),
        );
        await expect(client.environments()).rejects.toMatchObject({
            status: 200,
            code: UNREADABLE,
        });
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

describe('the environments query', () => {
    /** Runs the query against @p status and @p body, and counts what it asked. */
    async function run(status: number, body: unknown) {
        const asked: string[] = [];
        const denied: number[] = [];
        const client = createClient(
            { httpBase: '/', onDenied: (s) => denied.push(s) },
            answering(status, body, asked),
        );
        const failure = await new QueryClient()
            .fetchQuery({ ...environmentsQuery('/', client), retryDelay: 0 })
            .catch((e: unknown) => e);
        return { asked: asked.length, denied, failure };
    }

    it.each([401, 403, 404])('asks once when compass.http answers %i', async (status) => {
        const { asked, denied, failure } = await run(status, {
            code: 'forbidden',
            message: 'No.',
        });
        expect(asked).toBe(1);
        expect(denied.length).toBe(status === 404 ? 0 : 1);
        expect(failure).toBeInstanceOf(CompassRequestError);
    });

    it('asks once when the answer is not the shape compass.http states', async () => {
        const { asked, failure } = await run(200, { environments: [{ name: 'x' }] });
        expect(asked).toBe(1);
        expect(failure).toMatchObject({ code: UNREADABLE });
    });

    it('asks again, twice, when compass.http fails', async () => {
        const { asked } = await run(503, { code: 'internal', message: 'Down.' });
        expect(asked).toBe(3);
    });
});

describe('a failure', () => {
    it('is asked again only while it may pass', () => {
        const refused = new CompassRequestError(403, 'forbidden', 'No.');
        const unreadable = new CompassRequestError(200, UNREADABLE, 'Bad shape.');
        const down = new CompassRequestError(502, 'unexpected', 'Down.');
        const offline = new TypeError('Failed to fetch');
        expect(retryable(0, refused)).toBe(false);
        expect(retryable(0, unreadable)).toBe(false);
        expect([0, 1, 2].map((n) => retryable(n, down))).toEqual([true, true, false]);
        expect([0, 1, 2].map((n) => retryable(n, offline))).toEqual([true, true, false]);
    });
});
