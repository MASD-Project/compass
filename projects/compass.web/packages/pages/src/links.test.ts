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
import type { Backlink } from './client.js';
import { groupBacklinks, groupForwardLinks } from './links.js';

const summary = (path: string): Backlink['document'] => ({
    org_id: path.toUpperCase(),
    title: path,
    type: 'task',
    description: '',
    path,
    tags: [],
    updated: '',
});

const link = (path: string, text: string): Backlink => ({
    document: summary(path),
    anchor: '',
    text,
    headings: [],
    excerpt: '',
});

describe('groupBacklinks', () => {
    it('keeps each linking document once, in the order answered, with its links in order', () => {
        const groups = groupBacklinks([link('a', '1'), link('b', '2'), link('a', '3')]);
        expect(groups.map((g) => [g.document.path, g.links.map((l) => l.text)])).toEqual([
            ['a', ['1', '3']],
            ['b', ['2']],
        ]);
    });
});

describe('groupForwardLinks', () => {
    it('counts the links to each document, leaves out links to itself and keeps the unresolved', () => {
        const target = (org_id: string, anchor = '') => ({ org_id, anchor, title: org_id });
        expect(
            groupForwardLinks(
                [
                    { written: 'id:B', target: target('B') },
                    { written: 'id:SELF', target: target('SELF') },
                    { written: 'id:B-PART', target: target('B', 'part') },
                    { written: 'id:GONE', target: null },
                    { written: 'id:C', target: target('C') },
                ],
                'SELF',
            ),
        ).toEqual({
            documents: [
                { org_id: 'B', title: 'B', links: 2 },
                { org_id: 'C', title: 'C', links: 1 },
            ],
            unresolved: ['id:GONE'],
        });
    });
});
