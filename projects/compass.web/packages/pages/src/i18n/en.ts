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

import { flatten, type Catalogue } from './translate.js';

/**
 * English, the source catalogue and for now the only one. Keys are grouped by
 * area and named for what the message is, not where it shows.
 */
export const en: Catalogue = {
    app: {
        name: 'compass',
    },
    shell: {
        mainNav: 'Main',
        environment: 'Environment',
        later: 'later',
    },
    environments: {
        loading: 'Reading the environments from compass.http…',
        lastSync: {
            one: 'synced {when} · {count} document',
            other: 'synced {when} · {count} documents',
        },
        none: 'compass.http holds no environment this view can read.',
        noneFix: 'Run compass sync in a checkout, then reload this page.',
        unknown: 'compass.http holds no environment named {environment}.',
        openDefault: 'Open {environment}',
        failed: 'compass.http did not answer the environments: {reason}',
        unreadable:
            'compass.http answered the environments in a shape this compass.web cannot read. Rebuild compass.web with the compass that serves it.',
    },
    screen: {
        environment: 'Environment {environment}',
        notBuilt: 'Not built yet',
        builtBy: '{task} builds {what}.',
        unknown: 'compass.web has no screen named {screen}.',
    },
    screens: {
        search: {
            title: 'Search',
            task: 'Search the documents in the browser',
            what: 'search as you type, with snippets, facets and filters, each result opening its document at the section that matched',
        },
        documents: {
            title: 'Documents',
            task: 'Read a document in the browser',
            what: 'the document view: its metadata, its org rendered in the browser, its links, anchors, images and backlinks',
        },
        sprint: {
            title: 'Sprint',
            task: 'Show the sprint board, its stories and its tasks',
            what: 'the kanban board of a sprint, the backlog, and the story and task views',
        },
        testing: {
            title: 'Testing',
            task: 'Run test scenarios with screenshots in the browser',
            what: 'what needs testing and the step-by-step scenario runner with screenshots',
        },
        graph: {
            title: 'Graph',
            task: 'Draw the link graph in WebGL',
            what: "the environment's ID-link graph in WebGL, with search, a local graph and the Zettelkasten overlays",
        },
        agent: {
            title: 'Agent',
            task: 'Talk to the compass agent in the browser',
            what: 'a compass agent on llama.cpp that answers from the documents and cites them',
        },
    },
};

export const enFlat = flatten(en);
