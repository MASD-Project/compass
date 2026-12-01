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

import type { Backlink, DocumentResponse } from './client.js';

/** A document that links to the one read, with each of its links in document order. */
export interface LinkingDocument {
    readonly document: Backlink['document'];
    readonly links: readonly Backlink[];
}

/** The backlinks compass.http answered, one group a linking document, in the order it answered them. */
export function groupBacklinks(backlinks: readonly Backlink[]): LinkingDocument[] {
    const groups = new Map<string, Backlink[]>();
    for (const b of backlinks) {
        const group = groups.get(b.document.path);
        if (group === undefined) groups.set(b.document.path, [b]);
        else group.push(b);
    }
    return [...groups.values()].map((links) => ({ document: links[0]!.document, links }));
}

type DocumentLink = DocumentResponse['links'][number];

/** A document the one read links to, and how many of its links go there. */
export interface LinkedDocument {
    readonly org_id: string;
    readonly title: string;
    readonly links: number;
}

/** Where a document's links go: the documents the view holds, then each link it does not resolve. */
export interface ForwardLinks {
    readonly documents: readonly LinkedDocument[];
    readonly unresolved: readonly string[];
}

/** The links of a document grouped by the document each opens, leaving out links to itself. */
export function groupForwardLinks(links: readonly DocumentLink[], self: string): ForwardLinks {
    const documents = new Map<string, LinkedDocument>();
    const unresolved: string[] = [];
    for (const { written, target } of links) {
        if (target === null) {
            unresolved.push(written);
        } else if (target.org_id !== self) {
            const seen = documents.get(target.org_id);
            documents.set(target.org_id, {
                org_id: target.org_id,
                title: seen?.title ?? target.title,
                links: (seen?.links ?? 0) + 1,
            });
        }
    }
    return { documents: [...documents.values()], unresolved };
}
