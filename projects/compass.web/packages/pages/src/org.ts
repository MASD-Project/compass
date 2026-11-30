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

import type { Element, ElementContent, Root } from 'hast';
import rehypeSanitize, { defaultSchema, type Options as SanitizeSchema } from 'rehype-sanitize';
import { unified } from 'unified';
import uniorgParse from 'uniorg-parse';
import uniorg2rehype from 'uniorg-rehype';
import type { DocumentResponse, LinkTarget } from './client.js';

/**
 * A document's org rendered as @ores/org renders it, with uniorg, but from
 * what compass.http resolved: each link's target and each image's address
 * come from the response, never from the browser, and each heading takes the
 * anchor compass stores for it.
 */
export interface RenderedOrg {
    /** The body as HTML's tree, sanitised. */
    readonly tree: Root;
    /** Each heading drawn, in document order, for the outline. */
    readonly headings: readonly OrgHeading[];
}

export interface OrgHeading {
    readonly anchor: string;
    /** 1 for a top-level heading. */
    readonly level: number;
    readonly text: string;
}

/** What the page needs to name a link it could not resolve, in the reader's language. */
export interface RenderLabels {
    readonly unresolved: (written: string) => string;
    readonly noImage: (written: string) => string;
    readonly headingLink: string;
}

/** The class names the rendered tree carries, which the stylesheet draws. */
export const ORG_CLASSES = {
    unresolved: 'org-unresolved',
    missingImage: 'org-missing-image',
    rawHtml: 'org-raw-html',
    headingAnchor: 'org-heading-anchor',
} as const;

const SCHEMA: SanitizeSchema = {
    ...defaultSchema,
    attributes: {
        ...defaultSchema.attributes,
        span: [...(defaultSchema.attributes?.['span'] ?? []), 'className', 'title'],
        pre: [...(defaultSchema.attributes?.['pre'] ?? []), 'className'],
        img: [...(defaultSchema.attributes?.['img'] ?? []), 'dataAddress'],
        a: [...(defaultSchema.attributes?.['a'] ?? []), 'title'],
    },
};

const HEADER_KEYWORD = /^#\+[A-Za-z_][A-Za-z0-9_-]*:/;

/**
 * Takes away the file-level drawer and the #+keyword lines that open the
 * document, which the page shows as its metadata, as @ores/org does.
 */
export function stripHeader(source: string): string {
    const text = source.replace(/^﻿/, '').replace(/^:PROPERTIES:\r?\n(?:.*\r?\n)*?:END:\r?\n/, '');
    const lines = text.split('\n');
    let at = 0;
    while (at < lines.length) {
        const line = lines[at] ?? '';
        if (!HEADER_KEYWORD.test(line) && line.trim() !== '') break;
        at += 1;
    }
    const head = lines.slice(0, at).filter((line) => !HEADER_KEYWORD.test(line));
    return [...head, ...lines.slice(at)].join('\n');
}

const SCHEME = /^([a-z][a-z0-9+.-]*):/i;
const INTERNAL_SCHEMES = new Set(['id', 'file', 'proj']);
const WEB_SCHEMES = new Set(['http', 'https', 'mailto']);

/**
 * The key compass.http writes a link under, `type:path`, for the address
 * uniorg gives it: an id:, file: or proj: link as written, and a bare path
 * such as `./other.org` as a file: link. Undefined for a link that is not to
 * a document or a file, such as a web address or a heading of this document.
 */
export function linkKey(href: string): string | undefined {
    const scheme = SCHEME.exec(href);
    if (scheme !== null) {
        const name = (scheme[1] ?? '').toLowerCase();
        return INTERNAL_SCHEMES.has(name) ? `${name}:${href.slice(scheme[0].length)}` : undefined;
    }
    if (href.startsWith('#') || href.startsWith('*')) return undefined;
    return `file:${href}`;
}

function text(value: string): ElementContent {
    return { type: 'text', value };
}

function element(
    tagName: string,
    properties: Element['properties'],
    children: ElementContent[],
): Element {
    return { type: 'element', tagName, properties, children };
}

function textOf(node: ElementContent): string {
    if (node.type === 'text') return node.value;
    if (node.type === 'element') return node.children.map(textOf).join('');
    return '';
}

function isRaw(node: unknown): node is { readonly type: 'raw'; readonly value: string } {
    return typeof node === 'object' && node !== null && 'type' in node && node.type === 'raw';
}

const HEADING = /^h([1-6])$/;
const BLOCK_PARENTS = new Set(['section', 'div', 'blockquote', 'li']);

interface Resolver {
    readonly self: string;
    readonly links: ReadonlyMap<string, LinkTarget | null>;
    readonly images: ReadonlyMap<string, string | null>;
    readonly href: (target: LinkTarget) => string;
    readonly labels: RenderLabels;
    readonly anchorByTitle: ReadonlyMap<string, string>;
}

function linkTo(target: LinkTarget, r: Resolver): string {
    return target.org_id === r.self && target.anchor !== ''
        ? `#${encodeURIComponent(target.anchor)}`
        : r.href(target);
}

function unresolved(children: ElementContent[], title: string): Element {
    return element('span', { className: [ORG_CLASSES.unresolved], title }, children);
}

/** The link @p a, pointed where the server resolved it, or plain text. */
function resolveLink(a: Element, r: Resolver): Element {
    const href = a.properties['href'];
    if (typeof href !== 'string') return a;
    const scheme = SCHEME.exec(href)?.[1]?.toLowerCase();
    if (scheme !== undefined && WEB_SCHEMES.has(scheme)) return a;
    if (href.startsWith('*')) {
        const anchor = r.anchorByTitle.get(href.slice(1).trim());
        return anchor === undefined
            ? unresolved(a.children, r.labels.unresolved(href))
            : { ...a, properties: { href: `#${encodeURIComponent(anchor)}` } };
    }
    const key = linkKey(href);
    const target = key === undefined ? undefined : r.links.get(key);
    if (target === undefined || target === null) {
        return unresolved(a.children, r.labels.unresolved(href));
    }
    return { ...a, properties: { href: linkTo(target, r), title: target.title } };
}

/** The image @p img, at the address the server gave, or its path in a box. */
function resolveImage(img: Element, r: Resolver): Element {
    const src = img.properties['src'];
    if (typeof src !== 'string') return img;
    const key = linkKey(src);
    const address = key === undefined ? undefined : r.images.get(key);
    if (typeof address === 'string') {
        return element('img', { dataAddress: address, alt: src }, []);
    }
    if (key === undefined) {
        return element('a', { href: src }, [text(src)]);
    }
    return element('span', { className: [ORG_CLASSES.missingImage] }, [
        text(r.labels.noImage(src)),
    ]);
}

/**
 * Rewrites @p parent's children: links and images to what the server
 * resolved, raw HTML to text, and each heading one level down, since the
 * page's title is the first.
 */
function resolve(parent: Root | Element, r: Resolver): void {
    const block = parent.type === 'root' || BLOCK_PARENTS.has(parent.tagName);
    const children: (typeof parent.children)[number][] = [];
    for (const child of parent.children) {
        const node: unknown = child;
        if (isRaw(node)) {
            const code = element('code', {}, [text(node.value)]);
            children.push(
                block ? element('pre', { className: [ORG_CLASSES.rawHtml] }, [code]) : code,
            );
            continue;
        }
        if (child.type !== 'element') {
            children.push(child);
            continue;
        }
        let next = child;
        const level = HEADING.exec(next.tagName)?.[1];
        if (level !== undefined) {
            next = { ...next, tagName: `h${Math.min(Number(level) + 1, 6)}` };
        } else if (next.tagName === 'a') {
            next = resolveLink(next, r);
        } else if (next.tagName === 'img') {
            next = resolveImage(next, r);
        }
        resolve(next, r);
        children.push(next);
    }
    parent.children = children as typeof parent.children;
}

function headingElements(node: Root | Element, out: Element[]): Element[] {
    for (const child of node.children) {
        if (child.type !== 'element') continue;
        if (HEADING.test(child.tagName)) out.push(child);
        headingElements(child, out);
    }
    return out;
}

/**
 * Gives the n-th heading the n-th anchor compass stores, with a link to it,
 * and answers each heading for the outline.
 */
function placeAnchors(
    tree: Root,
    anchors: readonly (string | undefined)[],
    label: string,
): OrgHeading[] {
    const out: OrgHeading[] = [];
    headingElements(tree, []).forEach((heading, n) => {
        const anchor = anchors[n];
        if (anchor === undefined) return;
        const level = Number(HEADING.exec(heading.tagName)?.[1] ?? 2) - 1;
        out.push({ anchor, level, text: heading.children.map(textOf).join('').trim() });
        heading.properties['id'] = anchor;
        heading.children.push(
            element(
                'a',
                {
                    href: `#${encodeURIComponent(anchor)}`,
                    className: [ORG_CLASSES.headingAnchor],
                    ariaLabel: label,
                },
                [text('#')],
            ),
        );
    });
    return out;
}

/** The part of uniorg's syntax tree that says which headings it draws. */
interface OrgNode {
    readonly type: string;
    readonly children?: readonly OrgNode[];
    readonly commented?: boolean;
    readonly tags?: readonly string[];
}

/**
 * The position, among all the document's headings, of each heading uniorg
 * draws. compass stores an anchor for every heading, but uniorg leaves out a
 * commented or :noexport: heading and every heading under it, so the n-th
 * heading drawn is not always the n-th heading written.
 */
function drawnHeadings(root: OrgNode): number[] {
    const drawn: number[] = [];
    let written = 0;
    const visit = (node: OrgNode, hidden: boolean): void => {
        if (node.type !== 'section') {
            for (const child of node.children ?? []) visit(child, hidden);
            return;
        }
        const [headline, ...rest] = node.children ?? [];
        const index = written;
        written += 1;
        const leftOut =
            hidden || headline?.commented === true || (headline?.tags ?? []).includes('noexport');
        if (!leftOut) drawn.push(index);
        for (const child of rest) visit(child, leftOut);
    };
    visit(root, false);
    return drawn;
}

/** The body's tree, and the anchor of each heading it draws, in order. */
function parse(
    source: string,
    anchors: readonly string[],
): { tree: Root; anchors: (string | undefined)[] } {
    const processor = unified().use(uniorgParse, { useSubSuperscripts: false }).use(uniorg2rehype);
    const org = processor.parse(source);
    const drawn = drawnHeadings(org as OrgNode);
    return {
        tree: processor.runSync(org) as Root,
        anchors: drawn.map((n) => anchors[n]),
    };
}

/**
 * Renders @p response's org. @p href is the host's address of a link's
 * target in another document; a link to a heading of this one stays on the
 * page.
 */
export function renderOrg(
    response: DocumentResponse,
    href: (target: LinkTarget) => string,
    labels: RenderLabels,
): RenderedOrg {
    const { tree, anchors } = parse(stripHeader(response.body), response.anchors);
    const anchorByTitle = new Map<string, string>();
    headingElements(tree, []).forEach((heading, n) => {
        const anchor = anchors[n];
        const title = heading.children.map(textOf).join('').trim();
        if (anchor !== undefined && !anchorByTitle.has(title)) anchorByTitle.set(title, anchor);
    });
    resolve(tree, {
        self: response.document.org_id,
        links: new Map(response.links.map((l) => [l.written, l.target])),
        images: new Map(response.images.map((i) => [i.written, i.address])),
        href,
        labels,
        anchorByTitle,
    });
    const clean = unified().use(rehypeSanitize, SCHEMA).runSync(tree) as Root;
    return { tree: clean, headings: placeAnchors(clean, anchors, labels.headingLink) };
}
