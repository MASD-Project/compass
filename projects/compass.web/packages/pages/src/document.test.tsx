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
import { BacklinkGroup } from './DocumentScreen.js';
import { environmentsKey } from './environments.js';
import { groupBacklinks } from './links.js';
import { downloadName } from './org.js';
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
        excerpt: 'The lamp is lit at dusk, and the keeper writes it down.',
    },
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
        headings: [{ title: 'Goal', anchor: 'goal' }],
        excerpt: 'Read [[id:STORY-1][the story]] and [[id:ELSEWHERE][elsewhere]] first.',
    },
    {
        document: { ...story.document, org_id: 'TASK-1', title: 'Light the lamp' },
        anchor: 'notes-later',
        text: 'again',
        headings: [
            { title: 'Notes', anchor: 'notes' },
            { title: 'Later', anchor: 'notes-later' },
        ],
        excerpt: '| Again | [[id:STORY-1][again]] |',
    },
];

function draw(
    address: string,
    response: DocumentResponse = story,
    linkers: Backlink[] = backlinks,
    images: Record<string, string> = { '/v1/compass/documents/STORY-1/images/9': 'iVBORw0KGgo=' },
): string {
    const queries = new QueryClient();
    queries.setQueryData(environmentsKey(inputs.httpBase), environments);
    const id = response.document.org_id;
    queries.setQueryData(['compass', '/', 'document', 'compass', id], response);
    queries.setQueryData(['compass', '/', 'backlinks', 'compass', id], linkers);
    for (const [at, bytes] of Object.entries(images)) {
        queries.setQueryData(['compass', '/', 'image', at], { media_type: 'image/png', bytes });
    }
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

/** The backlinks of TASK-1 as one row of the card, folded or open. */
function drawGroup(open: boolean): string {
    const router = createMemoryRouter(
        [
            {
                path: '*',
                element: (
                    <ul>
                        <BacklinkGroup
                            environment="compass"
                            target={STORY}
                            group={groupBacklinks(backlinks)[0]!}
                            open={open}
                            onToggle={() => undefined}
                        />
                    </ul>
                ),
            },
        ],
        { initialEntries: ['/'] },
    );
    const queries = new QueryClient();
    return renderToStaticMarkup(
        <QueryClientProvider client={queries}>
            <CompassPagesProvider inputs={inputs}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>,
    );
}

const opened = drawGroup(true);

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

    it('lists the outline, and each document that links here once, folded to its title, type and count', () => {
        expect(html).toContain('On this page');
        expect(html).toMatch(/Backlinks<\/h2><span[^>]*>1<\/span>/);
        expect(html).toMatch(/href="\/compass\/docs\/TASK-1"[^>]*>Light the lamp<\/a>/);
        expect(html).toContain('2 links');
        expect(html.match(/data-testid="backlink-group"/g)).toHaveLength(1);
        expect(html).toMatch(/aria-expanded="false"[^>]*aria-label="Links from Light the lamp"/);
        expect(html).toContain('>Expand all<');
        expect(html).not.toContain('data-testid="backlink"');
        expect(html).not.toContain('data-testid="crumbs"');
        expect(html).not.toContain('data-testid="excerpt"');
    });

    it('opens a linking document to every link under it', () => {
        expect(opened).toMatch(/aria-expanded="true"/);
        expect(opened.match(/data-testid="backlink"/g)).toHaveLength(2);
        expect(opened).toMatch(/aria-controls="([^"]+)"[^]*<ol id="\1"/);
    });

    it('gives each backlink the headings down to it, each opening the linking document there', () => {
        expect(opened).toMatch(/href="\/compass\/docs\/TASK-1#goal"[^>]*>Goal<\/a>/);
        expect(opened).toMatch(
            /href="\/compass\/docs\/TASK-1#notes"[^>]*>Notes<\/a>.*›.*href="\/compass\/docs\/TASK-1#notes-later"[^>]*>Later<\/a>/s,
        );
    });

    it('renders the paragraph that holds a backlink, its link opening the source there and the others plain', () => {
        const excerpts = opened.split('data-testid="excerpt"').slice(1);
        expect(excerpts[0]).toMatch(/href="\/compass\/docs\/TASK-1#goal"[^>]*>the story<\/a>/);
        expect(excerpts[0]).toMatch(/<span class="org-unresolved"[^>]*>elsewhere<\/span>/);
        expect(excerpts[1]).toMatch(
            /<td>[^]*href="\/compass\/docs\/TASK-1#notes-later"[^>]*>again<\/a>/,
        );
    });

    it('lists the documents this one links to once each, and marks the links the view does not hold', () => {
        const forward = html.slice(html.indexOf('id="document-forward-links"'));
        expect(forward).toMatch(/Forward links<\/h2><span[^>]*>\d+<\/span>/);
        expect(forward).not.toContain('>Story<');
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
        expect(html).toContain('The lamp is lit at dusk, and the keeper writes it down.');
        expect(html).not.toMatch(/href="[^"]*no_id/);
        expect(html).toContain('Page 2 of 2');
    });
});

const NOTES = 'NOTES-1';

const notes: DocumentResponse = {
    document: { ...story.document, org_id: NOTES, title: 'Notes', path: 'doc/notes.org' },
    body: [
        '* TODO [#A] Archive :ARCHIVE:',
        '******* Deep seven',
        '* Bee',
        ':PROPERTIES:',
        ':CUSTOM_ID: bee',
        ':END:',
        '',
        'See [[*Archive][the archive]], [[#bee][the bee by its custom id]] and a note[fn:1].',
        '[[#nope][no such place]].',
        '',
        'Read [[file:a b.org][the spaced page]] and [[file:é.org][the accented page]].',
        '',
        '[[file:a b.png]]',
        '',
        '[[file:é.png]]',
        '',
        'Keep [[file:pic.png][the described image]] and [[file:gone.png][the gone image]].',
        '',
        '[fn:1] The note.',
    ].join('\n'),
    anchors: ['archive', 'archive-deep-seven', 'bee'],
    links: [
        { written: 'file:a b.org', target: { org_id: 'SPACED', anchor: '', title: 'Spaced' } },
        { written: 'file:é.org', target: { org_id: 'ACCENT', anchor: '', title: 'Accented' } },
    ],
    images: [
        { written: 'file:a b.png', address: '/v1/compass/documents/NOTES-1/images/4' },
        { written: 'file:é.png', address: '/v1/compass/documents/NOTES-1/images/5' },
        { written: 'file:pic.png', address: '/v1/compass/documents/NOTES-1/images/6' },
        { written: 'file:gone.png', address: null },
    ],
    synced_at: '2026-11-30T09:00:00Z',
};

const loose: Backlink[] = [
    {
        document: { ...story.document, org_id: '', title: 'Loose A', path: 'a.org' },
        anchor: '',
        text: 'a',
        headings: [],
        excerpt: '',
    },
    {
        document: { ...story.document, org_id: '', title: 'Loose B', path: 'b.org' },
        anchor: '',
        text: 'b',
        headings: [],
        excerpt: '',
    },
    {
        document: { ...story.document, org_id: '', title: 'Loose B', path: 'b.org' },
        anchor: '',
        text: 'c',
        headings: [],
        excerpt: '',
    },
];

const notesHtml = draw(`/compass/docs/${NOTES}`, notes, loose, {
    '/v1/compass/documents/NOTES-1/images/4': 'c3BhY2U=',
    '/v1/compass/documents/NOTES-1/images/5': 'YWNjZW50',
});

describe('a document whose headings and links uniorg writes its own way', () => {
    it('gives a heading after one deeper than six its own anchor, and draws the deep one', () => {
        expect(notesHtml).toContain('<h2 id="bee">');
        expect(notesHtml).toMatch(/<h6 id="archive-deep-seven">Deep seven/);
    });

    it('finds a heading by its title without its TODO keyword, priority or tags', () => {
        expect(notesHtml).toContain('href="#archive">the archive</a>');
        const outline = notesHtml.slice(notesHtml.indexOf('data-testid="outline"'));
        expect(outline).toMatch(/href="#archive">Archive<\/a>/);
    });

    it('keeps a link to a CUSTOM_ID or a footnote on the page, and the footnote followable', () => {
        expect(notesHtml).toContain('href="#bee">the bee by its custom id</a>');
        expect(notesHtml).toMatch(/href="#user-content-fn\.1"/);
        expect(notesHtml).toMatch(/id="user-content-fn\.1"/);
        expect(notesHtml).not.toMatch(/org-unresolved"[^>]*>(?:1|the bee)/);
    });

    it('draws a link to an id the page does not hold as plain text', () => {
        expect(notesHtml).toContain(
            '<span class="org-unresolved" title="#nope is not a document this view holds.">no such place</span>',
        );
    });

    it('indents a heading deeper than the page draws as deep as the page draws it', () => {
        expect(notesHtml).toMatch(
            /<li[^>]* style="margin-left:3.5rem"><a [^>]*href="#archive-deep-seven">Deep seven<\/a>/,
        );
    });

    it('finds a link or an image whose path has a space or an accent', () => {
        expect(notesHtml).toMatch(/title="Spaced" href="\/compass\/docs\/SPACED"/);
        expect(notesHtml).toMatch(/title="Accented" href="\/compass\/docs\/ACCENT"/);
        expect(notesHtml).toContain('src="data:image/png;base64,c3BhY2U=" alt="file:a b.png"');
        expect(notesHtml).toContain('src="data:image/png;base64,YWNjZW50" alt="file:é.png"');
    });

    it('offers a described image as a button that reads it on a click, and names one with no file', () => {
        expect(notesHtml).toContain(
            '<button type="button" class="org-image-link" title="Downloads the image file:pic.png">the described image</button>',
        );
        expect(notesHtml).toMatch(
            /<span class="org-unresolved" title="No image at file:gone.png">the gone image<\/span>/,
        );
    });

    it('lists a linker with no :ID: as text, once for each path', () => {
        expect(notesHtml).toMatch(/Backlinks<\/h2><span[^>]*>2<\/span>/);
        expect(notesHtml).toMatch(/<span[^>]*>Loose A<\/span>/);
        expect(notesHtml).toMatch(/<span[^>]*>Loose B<\/span>/);
        expect(notesHtml).not.toContain('href="/compass/docs/"');
    });
});

const KEYWORDS = 'KEYWORDS-1';

const keywords: DocumentResponse = {
    document: { ...story.document, org_id: KEYWORDS, title: 'Keywords', path: 'doc/keywords.org' },
    body: [
        '#+title: Keywords',
        '#+todo: STARTED(s) WAIT+ | DONE(d!)',
        '',
        '* STARTED Work',
        '* WAIT+ Held',
        '* Alpha \\alpha by <2026-01-01 Thu>',
        '',
        'Back to [[*Work][the work]].',
    ].join('\n'),
    anchors: ['work', 'held', 'alpha-by'],
    links: [],
    images: [],
    synced_at: '2026-11-30T09:00:00Z',
};

describe('a document with keywords and markup of its own', () => {
    const keywordsHtml = draw(`/compass/docs/${KEYWORDS}`, keywords, []);
    const outline = keywordsHtml.slice(keywordsHtml.indexOf('data-testid="outline"'));

    it("reads the TODO keywords the document's #+todo: declares", () => {
        expect(keywordsHtml).toContain('href="#work">the work</a>');
        expect(outline).toMatch(/href="#work">Work<\/a>/);
        expect(outline).toMatch(/href="#held">Held<\/a>/);
    });

    it('keeps an entity and a timestamp in the outline', () => {
        expect(outline).toMatch(/href="#alpha-by">Alpha α by &lt;2026-01-01 Thu&gt;<\/a>/);
    });
});

describe('the name a described image downloads under', () => {
    it("is the file's name, without the link's type or search option", () => {
        expect(downloadName('file:doc/pic.png::search')).toBe('pic.png');
        expect(downloadName('proj:assets/a b.svg')).toBe('a b.svg');
    });
});
