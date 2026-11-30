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

import { QueryClient, QueryClientProvider } from '@tanstack/react-query';
import { renderToStaticMarkup } from 'react-dom/server';
import { createMemoryRouter, RouterProvider } from 'react-router';
import { describe, expect, it } from 'vitest';
import type { Backlink, CompassInputs, DocumentResponse, Environment } from './client.js';
import { CompassPagesProvider } from './context.js';
import { environmentsKey } from './environments.js';
import { compassRoutes } from './pages.js';

const inputs: CompassInputs = {
    httpBase: '/',
    linkTo: (place) =>
        'document' in place
            ? `/${place.environment}/docs/${place.document}${place.anchor === undefined ? '' : `#${place.anchor}`}`
            : `/${place.environment}/${place.screen ?? ''}`,
    onDenied: () => undefined,
};

const environments: Environment[] = [
    { name: 'compass', kind: 'worktree', synced_at: '2026-11-30T09:00:00Z', documents: 3 },
];

const STORY = 'STORY-1';

const story: DocumentResponse = {
    document: {
        org_id: STORY,
        title: 'Story: Keep the light',
        type: 'story',
        description: 'Keep the lamp lit.',
        path: 'doc/agile/story_keep_the_light.org',
        tags: ['lamp'],
        updated: '2026-11-30',
    },
    format: 'org',
    body: [
        ':PROPERTIES:',
        ':ID: STORY-1',
        ':END:',
        '#+title: Story: Keep the light',
        '#+type: story',
        '',
        'This story is in [[id:SPRINT-1][Sprint 1]].',
        '',
        '* Tasks',
        '',
        '- [[id:TASK-1][Light the lamp]], see [[id:STEP-1][its first step]].',
        '- [[./notes.org][The notes]] and [[proj:doc/agile/plan.org][the plan]].',
        '- [[*Detail][Back to the detail]] and [[id:DETAIL-ID][the detail by id]].',
        '- [[javascript:alert(1)][Do not run]] and [[https://example.org][a web page]].',
        '- missing_overview and H_{2}O stay names, as ^:nil says.',
        '',
        '* Detail',
        '  :PROPERTIES:',
        '  :ID: DETAIL-ID',
        '  :END:',
        '',
        '[[proj:assets/lamp.png]] and [[file:gone.png]]',
        '',
        '#+begin_export html',
        '<script>window.ran = true</script>',
        '#+end_export',
        '',
        '* Left out :noexport:',
        '** Under it',
        '',
        '* Detail',
    ].join('\n'),
    anchors: ['tasks', 'DETAIL-ID', 'left-out', 'left-out-under-it', 'detail-2'],
    links: [
        { written: 'id:SPRINT-1', target: null },
        { written: 'id:TASK-1', target: { org_id: 'TASK-1', anchor: '', title: 'Light the lamp' } },
        {
            written: 'id:STEP-1',
            target: { org_id: 'TASK-1', anchor: 'STEP-1', title: 'Light the lamp' },
        },
        { written: 'file:./notes.org', target: { org_id: 'NOTES-1', anchor: '', title: 'Notes' } },
        { written: 'proj:doc/agile/plan.org', target: null },
        { written: 'id:DETAIL-ID', target: { org_id: STORY, anchor: 'DETAIL-ID', title: 'Story' } },
    ],
    images: [
        { written: 'proj:assets/lamp.png', address: '/v1/compass/documents/STORY-1/images/9' },
        { written: 'file:gone.png', address: null },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

const backlinks: Backlink[] = [
    {
        document: { ...story.document, org_id: 'TASK-1', title: 'Light the lamp' },
        anchor: 'goal',
        text: 'the story',
    },
    {
        document: { ...story.document, org_id: 'TASK-1', title: 'Light the lamp' },
        anchor: 'notes',
        text: 'again',
    },
];

function draw(address: string): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    queries.setQueryData(['compass', '/', 'document', 'compass', STORY], story);
    queries.setQueryData(['compass', '/', 'backlinks', 'compass', STORY], backlinks);
    queries.setQueryData(['compass', '/', 'image', '/v1/compass/documents/STORY-1/images/9'], {
        media_type: 'image/png',
        bytes: 'iVBORw0KGgo=',
    });
    const router = createMemoryRouter(compassRoutes(), { initialEntries: [address] });
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

const html = draw(`/compass/docs/${STORY}#DETAIL-ID`);

describe('the document view', () => {
    it("heads the page with the document's metadata and the environment", () => {
        expect(html).toContain('<h1 id="document-title"');
        expect(html).toContain('Story: Keep the light</h1>');
        expect(html).toContain('doc/agile/story_keep_the_light.org');
        expect(html).toContain('Environment compass');
        expect(html).not.toContain('#+title');
    });

    it('gives the n-th heading the n-th anchor compass stores, never its own slug', () => {
        expect(html).toContain('<h2 id="tasks">');
        expect(html).toContain('<h2 id="DETAIL-ID">');
        expect(html).toContain('<h2 id="detail-2">');
        expect(html).toContain('href="#DETAIL-ID"');
    });

    it('skips the anchors of a heading uniorg leaves out, and of the headings under it', () => {
        expect(html).not.toContain('Left out');
        expect(html).not.toContain('left-out');
    });

    it('opens a link the view holds inside compass.web, at the anchor compass resolved', () => {
        expect(html).toMatch(
            /<a title="Light the lamp" href="\/compass\/docs\/TASK-1"[^>]*>Light the lamp<\/a>/,
        );
        expect(html).toContain('href="/compass/docs/TASK-1#STEP-1"');
        expect(html).toMatch(
            /<a title="Notes" href="\/compass\/docs\/NOTES-1"[^>]*>The notes<\/a>/,
        );
    });

    it('keeps a link to a heading of this document on the page', () => {
        expect(html).toContain('href="#DETAIL-ID" title="Story">the detail by id</a>');
        expect(html).toContain('href="#DETAIL-ID">Back to the detail</a>');
    });

    it('draws a link the view does not hold as plain text, resolving no :ID: itself', () => {
        expect(html).toMatch(
            /<span class="org-unresolved" title="[^"]*id:SPRINT-1[^"]*">Sprint 1<\/span>/,
        );
        expect(html).toMatch(/<span class="org-unresolved"[^>]*>the plan<\/span>/);
        expect(html).not.toContain('SPRINT-1"');
        expect(html).not.toMatch(/href="[^"]*SPRINT-1/);
    });

    it('runs no link of another scheme, and keeps a web link', () => {
        expect(html).not.toMatch(/href="javascript:/);
        expect(html).toMatch(/<span class="org-unresolved"[^>]*>Do not run<\/span>/);
        expect(html).toContain('href="https://example.org" rel="noreferrer">a web page</a>');
    });

    it("makes no subscript of A_B or A_{B}, as the documents' ^:nil says", () => {
        expect(html).toContain('missing_overview and H_{2}O stay names');
        expect(html).not.toContain('<sub>');
    });

    it('shows raw HTML as text and never as markup', () => {
        expect(html).not.toContain('<script');
        expect(html).toContain('&lt;script&gt;window.ran = true&lt;/script&gt;');
        expect(html).toContain('class="org-raw-html"');
    });

    it('draws an image from the bytes compass.http read, and names one it has no address for', () => {
        expect(html).toContain(
            'src="data:image/png;base64,iVBORw0KGgo=" alt="proj:assets/lamp.png"',
        );
        expect(html).toContain('No image at file:gone.png');
        expect(html).not.toContain('src="proj:');
    });

    it('lists the outline from the anchors and each document that links here once', () => {
        expect(html).toContain('On this page');
        expect(html).toContain('Linked from (1)');
        expect(html).toMatch(
            /title="the story" href="\/compass\/docs\/TASK-1#goal"[^>]*>Light the lamp<\/a>/,
        );
        expect(html).not.toContain('title="again"');
    });
});

describe('the documents screen', () => {
    it('lists a page of documents by path with the total, each opening by its :ID:', () => {
        const queries = new QueryClient();
        queries.setQueryData(environmentsKey(inputs.httpBase), environments);
        queries.setQueryData(['compass', '/', 'documents', 'compass', { type: 'story', page: 2 }], {
            documents: [
                story.document,
                { ...story.document, org_id: '', title: 'No id', path: 'doc/agile/no_id.org' },
            ],
            total: 52,
            synced_at: '2026-11-30T09:00:00Z',
        });
        const router = createMemoryRouter(compassRoutes(), {
            initialEntries: ['/compass/documents?type=story&page=2'],
        });
        const html = renderToStaticMarkup(
            <QueryClientProvider client={queries}>
                <CompassPagesProvider inputs={inputs}>
                    <RouterProvider router={router} />
                </CompassPagesProvider>
            </QueryClientProvider>,
        );
        expect(html).toContain('52 documents, by path');
        expect(html).toMatch(/href="\/compass\/docs\/STORY-1"[^>]*>Story: Keep the light<\/a>/);
        expect(html).not.toMatch(/href="[^"]*no_id/);
        expect(html).toContain('Page 2 of 2');
    });
});
