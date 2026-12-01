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

import {
    expect,
    request as requests,
    test,
    type APIRequestContext,
    type APIResponse,
} from '@playwright/test';

const GATEWAY = process.env['COMPASS_GATEWAY_URL'] ?? '';
const COMPASS = process.env['COMPASS_HTTP_URL'] ?? '';
const SECRET = process.env['COMPASS_SECRET'] ?? '';
const ENVIRONMENT = process.env['COMPASS_ENVIRONMENT'] ?? '';
const STUB = process.env['COMPASS_AGENT_STUB'] ?? '';

const HELLO = '5A0C1F3E-2B47-4D8E-9C61-7E3F0A9B2D14';
const MANUAL = '7C1D9E52-6A3B-4F80-B2C7-1E8D4A6F9B30';
const SPRINT = '479C5308-916C-427A-977E-6636A60EF141';
const STORY = '05FB229B-937C-4934-9644-A21C3726D4A4';
const TASK = '8B3E2D71-0C5A-4F96-A1D4-6E2B9C7F3A58';
const BACKLOG = '2E6F4A19-8D3C-4B71-9A05-C3F7E1D2B864';

const SPRINT_PAGES = [
    [SPRINT, 'doc/agile/sprint_1.org', 'Sprint 1'],
    [STORY, 'doc/agile/story_keep_the_light.org', 'Story: Keep the light'],
    [TASK, 'doc/agile/task_light_the_lamp.org', 'Task: Light the lamp'],
    [
        BACKLOG,
        'doc/agile/product_backlog/inbox/polish_the_brass/story.org',
        'Story: Polish the brass',
    ],
] as const;
const SPRINT_NAMES = new Set<string>([...SPRINT_PAGES.flat(), 'sprint', 'story', 'task']);
const SPRINT_WORDS = /trim its\s+wick|polish the brass\s+rail/i;

const MEMBERS_QUOTING_A_PAGES_ORG = new Set(['body', 'written']);

function stringsOutsideQuotedOrg(value: unknown, out: string[] = []): string[] {
    if (typeof value === 'string') out.push(value);
    else if (Array.isArray(value)) for (const v of value) stringsOutsideQuotedOrg(v, out);
    else if (value !== null && typeof value === 'object')
        for (const [k, v] of Object.entries(value))
            if (!MEMBERS_QUOTING_A_PAGES_ORG.has(k)) stringsOutsideQuotedOrg(v, out);
    return out;
}

function sprintPagesIn(answer: unknown): string[] {
    return stringsOutsideQuotedOrg(answer).filter(
        (s) => SPRINT_NAMES.has(s) || SPRINT_WORDS.test(s),
    );
}

function as(person: 'developer' | 'reader' | 'agent'): Promise<APIRequestContext> {
    return requests.newContext({
        baseURL: `${GATEWAY}/api/compass/`,
        extraHTTPHeaders: { Cookie: `ores_session=${person}` },
    });
}

async function json(response: APIResponse): Promise<unknown> {
    return JSON.parse(await response.text()) as unknown;
}

function sprintPagesNamedIn(text: string): string[] {
    const named = SPRINT_PAGES.flat().filter((name) => name !== 'Sprint 1' && text.includes(name));
    return SPRINT_WORDS.test(text) ? [...named, 'its words'] : named;
}

const v1 = (path: string) => `v1/${ENVIRONMENT}/${path}`;

const READS: readonly { readonly what: string; readonly path: string }[] = [
    { what: 'search', path: v1('search?q=lighthouse&limit=50') },
    { what: 'facets', path: v1('facets?q=lighthouse') },
    { what: 'facets of every page', path: v1('facets?q=') },
    { what: 'list', path: v1('documents?limit=100') },
    { what: "the knowledge page's links", path: v1(`documents/${HELLO}`) },
    { what: 'backlinks', path: v1(`documents/${MANUAL}/backlinks`) },
    { what: 'the graph', path: v1('graph') },
    { what: 'the local graph', path: v1(`graph?around=${MANUAL}&hops=3`) },
    { what: 'the sprint', path: v1('sprint') },
    { what: 'the sprint by its :ID:', path: v1(`sprint?sprint=${SPRINT}`) },
    { what: 'the charts', path: v1('sprint/charts') },
    { what: 'what needs testing', path: v1('testing') },
    { what: 'the backlog', path: v1('backlog') },
    { what: 'the environments', path: 'v1/environments' },
];

test.describe('a request naming the knowledge view', () => {
    for (const { what, path } of READS) {
        test(`finds no sprint page in ${what}`, async () => {
            const reader = await as('reader');
            const developer = await as('developer');
            const read = await reader.get(path);
            expect(read.status(), await read.text()).toBeLessThan(500);
            expect(sprintPagesIn(await json(read))).toEqual([]);
            const team = await developer.get(path);
            if (what !== 'the environments')
                expect(
                    sprintPagesIn(await json(team)),
                    `the team view sees them in ${what}`,
                ).not.toEqual([]);
        });
    }

    for (const id of [SPRINT, STORY, TASK, BACKLOG]) {
        test(`reads no sprint page by its :ID:, ${id}`, async () => {
            const reader = await as('reader');
            for (const path of [
                v1(`documents/${id}`),
                v1(`documents/${id}/backlinks`),
                v1(`work_items/${id}`),
            ]) {
                const read = await reader.get(path);
                expect(read.status(), path).toBe(404);
                expect(sprintPagesIn(await json(read))).toEqual([]);
            }
            expect((await (await as('developer')).get(v1(`documents/${id}`))).status()).toBe(200);
        });
    }

    test("resolves a knowledge page's link to a sprint page to nothing", async () => {
        const target = async (person: 'reader' | 'developer') => {
            const answer = (await json(await (await as(person)).get(v1(`documents/${HELLO}`)))) as {
                links: { written: string; target: { org_id: string } | null }[];
            };
            return answer.links.find((l) => l.written.includes(SPRINT))?.target ?? null;
        };
        expect(await target('reader')).toBeNull();
        expect(await target('developer')).toMatchObject({ org_id: SPRINT });
    });

    test("keeps the task's backlink, its heading path and its paragraph, to the team", async () => {
        const backlinks = async (person: 'reader' | 'developer') =>
            (
                (await json(await (await as(person)).get(v1(`documents/${MANUAL}/backlinks`)))) as {
                    backlinks: { document: { org_id: string } }[];
                }
            ).backlinks.map((b) => b.document.org_id);
        expect(await backlinks('reader')).toEqual([HELLO]);
        expect((await backlinks('developer')).sort()).toEqual([HELLO, TASK].sort());
    });

    test("gives the agent's model no passage of a sprint page, and streams none", async () => {
        const ask = async (person: 'reader' | 'developer') => {
            const answer = await (
                await as(person)
            ).get(v1(`agent?${new URLSearchParams({ q: 'lighthouse lamp wick brass' })}`), {
                headers: { Accept: 'text/event-stream' },
            });
            expect(answer.status()).toBe(200);
            const stream = await answer.text();
            const passages = stream
                .split('\n\n')
                .filter((frame) => frame.startsWith('event: passages'))
                .map((frame) => JSON.parse(frame.slice(frame.indexOf('data: ') + 6)) as unknown);
            const asked = (await (await fetch(`${STUB}/__last`)).json()) as {
                messages: { content: string }[];
            };
            const prompt = asked.messages.map((m) => m.content).join('\n');
            return { stream, passages, prompt };
        };
        const reader = await ask('reader');
        expect(reader.passages).not.toEqual([]);
        expect(sprintPagesIn(reader.passages)).toEqual([]);
        expect(reader.prompt).not.toMatch(SPRINT_WORDS);
        expect(sprintPagesNamedIn(reader.stream)).toEqual([]);
        const developer = await ask('developer');
        expect(sprintPagesIn(developer.passages)).not.toEqual([]);
        expect(developer.prompt).toMatch(SPRINT_WORDS);
        expect(sprintPagesNamedIn(developer.stream)).not.toEqual([]);
    });

    test('is the view the gateway names, whatever view the browser names', async () => {
        const reader = await as('reader');
        const read = await reader.get(v1(`documents/${TASK}`), {
            headers: { 'Compass-View': 'team', 'Compass-Secret': SECRET },
        });
        expect(read.status()).toBe(404);
    });
});

test.describe('compass.http behind the gateway', () => {
    test('refuses a request without the secret, or with another', async () => {
        const direct = await requests.newContext({ baseURL: `${COMPASS}/` });
        for (const headers of [
            { 'Compass-View': 'team', 'Compass-Subject': 'someone' },
            { 'Compass-View': 'team', 'Compass-Subject': 'someone', 'Compass-Secret': 'guess' },
            { 'Compass-View': 'team', 'Compass-Subject': 'someone', Host: 'localhost' },
        ]) {
            const read = await direct.get(v1(`documents/${TASK}`), { headers });
            expect(read.status()).toBe(403);
            expect(await json(read)).toMatchObject({ code: 'forbidden' });
        }
        const allowed = await direct.get(v1(`documents/${TASK}`), {
            headers: { 'Compass-View': 'team', 'Compass-Secret': SECRET },
        });
        expect(allowed.status()).toBe(200);
    });

    test('refuses a write without a subject', async () => {
        const direct = await requests.newContext({ baseURL: `${COMPASS}/` });
        for (const subject of [undefined, ' ']) {
            const write = await direct.post(v1('sync'), {
                headers: {
                    'Compass-View': 'team',
                    'Compass-Secret': SECRET,
                    ...(subject === undefined ? {} : { 'Compass-Subject': subject }),
                },
            });
            expect(write.status()).toBe(401);
            expect(await json(write)).toMatchObject({ code: 'no_subject' });
        }
    });

    test('refuses a view it does not declare', async () => {
        const direct = await requests.newContext({ baseURL: `${COMPASS}/` });
        const read = await direct.get(v1('documents'), {
            headers: { 'Compass-View': 'everything', 'Compass-Secret': SECRET },
        });
        expect(read.status()).toBe(401);
        expect(await json(read)).toMatchObject({ code: 'no_view' });
    });

    test("records the gateway's subject and actor on a write", async () => {
        const agent = await as('agent');
        const write = await agent.post(v1('sync'), {
            headers: { 'X-Ores-Request': '1', Origin: GATEWAY },
        });
        expect(write.status(), await write.text()).toBe(200);
    });
});

test.describe("compass.web's pages, installed from their tarball, in a host shaped like ores.web", () => {
    test("open from the host's menu inside its shell, and know the environment", async ({
        page,
    }) => {
        await page.goto(`${GATEWAY}/sign-in?as=reader`);
        await page.goto(`${GATEWAY}/`);
        const menu = page.getByRole('navigation', { name: 'Areas' });
        await menu.getByRole('link', { name: 'Documentation' }).click();

        await expect(page).toHaveURL(`${GATEWAY}/compass/${ENVIRONMENT}/search`);
        await expect(page.getByTestId('host-shell')).toBeVisible();
        await expect(menu.getByRole('link', { name: 'Documentation' })).toHaveAttribute(
            'aria-current',
            'page',
        );
        await expect(page.getByRole('heading', { level: 1 })).toHaveText('Search');
        await expect(page.getByRole('combobox', { name: 'Environment' })).toHaveValue(ENVIRONMENT);
        await expect(page.getByTestId('last-sync')).toContainText('synced');
    });

    test("draw a document with the pages' own classes and look", async ({ page }) => {
        await page.goto(`${GATEWAY}/sign-in?as=reader`);
        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/docs/${MANUAL}`);
        const title = page.getByRole('heading', { level: 1 });
        await expect(title).toHaveText('The lamp manual');
        await expect(title).toHaveCSS('font-size', '24px');
        const section = page.getByTestId('document-body').getByRole('heading', { level: 2 });
        await expect(section).toContainText('Filling the lamp');
        await expect(section).toHaveCSS('font-size', '20px');
    });

    test('read through the prefix, send no caller header, and show the knowledge view', async ({
        page,
    }) => {
        const sent: Record<string, string>[] = [];
        page.on('request', (r) => {
            if (new URL(r.url()).pathname.startsWith('/api/compass/')) sent.push(r.headers());
        });
        await page.goto(`${GATEWAY}/sign-in?as=reader`);
        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/search?q=lighthouse`);
        await expect(page.getByTestId('result').first()).toBeVisible();
        await expect(page.getByTestId('result')).toHaveCount(2);
        await expect(page.locator('[data-kind="work_history"]')).toHaveCount(0);

        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/docs/${HELLO}`);
        const body = page.getByTestId('document-body');
        await expect(page.getByRole('heading', { level: 1 })).toHaveText('Hello');
        await expect(body.getByRole('link', { name: 'The lamp manual' })).toHaveAttribute(
            'href',
            `/compass/${ENVIRONMENT}/docs/${MANUAL}`,
        );
        await expect(body.locator('.org-unresolved', { hasText: 'Sprint 1' })).toBeVisible();

        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/docs/${TASK}`);
        await expect(page.getByRole('alert')).toContainText(`has no document ${TASK} in this view`);

        expect(sent.length).toBeGreaterThan(0);
        for (const headers of sent) {
            expect(
                Object.keys(headers).filter((n) => /^(compass-|authorization$)/.test(n)),
            ).toEqual([]);
            expect(headers['x-ores-request']).toBe('1');
        }
    });

    test("show the gateway's refusal and tell the host when no one is signed in", async ({
        page,
    }) => {
        await page.goto(`${GATEWAY}/compass/${ENVIRONMENT}/search`);
        await expect(page.getByTestId('host-denied')).toContainText('401');
        await expect(page.getByRole('alert')).toContainText(
            'A bearer token or a session cookie is required',
        );
    });
});
