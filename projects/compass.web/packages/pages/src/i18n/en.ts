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
 * English, the source catalogue every other language is checked against. Keys
 * are grouped by area and named for what the message is, not where it shows.
 */
export const en: Catalogue = {
    app: {
        name: 'compass',
    },
    shell: {
        mainNav: 'Main',
        environment: 'Environment',
        later: 'later',
        language: 'Language',
        theme: {
            toLight: 'Switch to the light theme',
            toDark: 'Switch to the dark theme',
        },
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
    search: {
        label: 'Search the documents',
        hint: 'Type words, "a phrase", or, or -a word to leave out.',
        count: {
            one: '{count} section matches',
            other: '{count} sections match',
        },
        showing: 'showing {from} to {to}, closest first',
        searching: 'Searching…',
        none: 'No section matches {query}.',
        noneFix: 'Try fewer words, or clear a filter.',
        failed: 'compass.http did not answer the search: {reason}',
        unreadable:
            'compass.http answered the search in a shape this compass.web cannot read. Rebuild compass.web with the compass that serves it.',
        crumbs: 'Where the link sits',
        top: 'Top of the page',
        noId: 'This document has no :ID:, so compass.web cannot open it.',
        otherSections: 'Other sections that match',
        filters: 'Filters',
        any: 'Any',
        clear: 'Clear the filters',
        removeTag: 'Remove the tag {tag}',
        facet: {
            type: 'Type',
            state: 'State',
            sprint: 'Sprint',
            tag: 'Tag',
            level: 'Level',
            audience: 'Audience',
        },
        option: '{value} ({count})',
        kind: {
            knowledge: 'Knowledge',
            work_history: 'Work history',
        },
        kindTitle: {
            knowledge: 'A page of the knowledge base',
            work_history: 'The history of the work: a page under doc/agile/',
        },
        pages: 'Pages of results',
        previous: 'Previous',
        next: 'Next',
        page: 'Page {page} of {pages}',
    },
    documents: {
        loading: 'Listing the documents…',
        failed: 'compass.http did not answer the documents: {reason}',
        count: { one: '{count} document, by path', other: '{count} documents, by path' },
        pages: 'Pages of documents',
    },
    document: {
        loading: 'Reading the document…',
        failed: 'compass.http did not answer the document: {reason}',
        updated: 'Updated {date}',
        outline: 'On this page',
        backlinks: 'Backlinks',
        forwardLinks: 'Forward links',
        noBacklinks: 'Nothing links here.',
        noForwardLinks: 'This document links to no other.',
        backlinksFailed: 'compass.http did not answer what links here: {reason}',
        top: 'Top',
        notInView: 'Not in this view',
        linkCount: { one: '{count} link', other: '{count} links' },
        linksFrom: 'Links from {title}',
        expandAll: 'Expand all',
        collapseAll: 'Collapse all',
        excerptLink: 'Open the source document to follow this link',
        headingLink: 'Link to this heading',
        unresolved: '{link} is not a document this view holds.',
        noImage: 'No image at {path}',
        imageLink: 'Downloads the image {path}',
        imageFailed: 'compass.http did not answer the image {path}: {reason}',
    },
    sprint: {
        loading: 'Reading the sprint…',
        failed: 'compass.http did not answer the sprint: {reason}',
        noneStarted: 'No sprint is STARTED in {environment}. Choose one above.',
        picker: 'Sprint',
        day: 'Day {day}',
        started: 'started {date}',
        ends: 'ends {date}',
        noEnd: 'no end date',
        openPage: "Open the sprint's page",
        views: 'Sprint views',
        board: 'Board',
        backlog: 'Backlog',
        stories: 'Stories',
        inFlight: 'In flight',
        blocked: 'Blocked',
        tasksDone: 'Tasks done',
        filter: 'Search stories and tasks',
        filterLabel: 'Search the board',
        shown: '{shown} of {total} stories',
        clear: 'Clear',
        empty: 'Nothing here',
        tasks: { one: '{count} task, {done} done', other: '{count} tasks, {done} done' },
        progress: '{done} of {count} tasks done',
        scenarios: { one: '{count} scenario', other: '{count} scenarios' },
        toTest: '{count} to test',
        tested: 'tested',
        openNotes: { one: '{count} open note', other: '{count} open notes' },
    },
    backlog: {
        loading: 'Reading the backlog…',
        failed: 'compass.http did not answer the backlog: {reason}',
        bucket: {
            inbox: 'Inbox',
            next: 'Next',
            deferred: 'Deferred',
            discarded: 'Discarded',
        },
        item: 'Item',
        kind: 'Kind',
        description: 'Description',
        updated: 'Updated',
        capture: 'Capture',
        story: { one: 'Story, {count} task', other: 'Story, {count} tasks' },
        emptyBucket: 'Nothing in this bucket.',
    },
    workItem: {
        failed: 'compass.http did not answer the work item: {reason}',
        testingFailed: 'compass.http did not answer the test scenarios: {reason}',
        trail: 'Where this sits',
        noSprint: 'In no sprint',
        tasks: 'Tasks',
        done: '{done} of {count} done',
        task: 'Task',
        state: 'State',
        start: 'Start',
        end: 'End',
        story: 'Story',
        branch: 'Branch',
        pr: 'Pull request',
        blockedOn: 'Blocked on',
        none: 'None',
        scenarios: 'Test scenarios',
        noStoryScenarios: 'This story has no test scenarios.',
        noTaskScenarios: 'No test scenario verifies this task.',
        scenario: 'Scenario',
        verifies: 'Verifies',
        lastRun: 'Last run',
        notes: 'Notes',
        neverRun: 'Never run',
        run: 'Run {id}, {outcome}',
        runBy: 'by {tester}, {when}',
        changedSince: 'steps changed since',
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
