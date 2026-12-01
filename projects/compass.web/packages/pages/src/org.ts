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
    /** 1 for a top-level heading, and no deeper than the page draws one. */
    readonly level: number;
    readonly text: string;
}

/** What the page needs to name a link it could not resolve, in the reader's language. */
export interface RenderLabels {
    readonly unresolved: (written: string) => string;
    readonly noImage: (written: string) => string;
    readonly imageLink: (written: string) => string;
    readonly headingLink: string;
}

/** The class names the rendered tree carries, which the stylesheet draws. */
export const ORG_CLASSES = {
    unresolved: 'org-unresolved',
    missingImage: 'org-missing-image',
    rawHtml: 'org-raw-html',
    headingAnchor: 'org-heading-anchor',
    imageLink: 'org-image-link',
} as const;

/**
 * The prefix rehype-sanitize gives every id the document writes, such as a
 * footnote's, so an in-page link to one must carry it too.
 */
const CLOBBER_PREFIX = defaultSchema.clobberPrefix ?? 'user-content-';

const HEADINGS = ['h1', 'h2', 'h3', 'h4', 'h5', 'h6'] as const;

const SCHEMA: SanitizeSchema = {
    ...defaultSchema,
    attributes: {
        ...defaultSchema.attributes,
        span: [...(defaultSchema.attributes?.['span'] ?? []), 'className', 'title'],
        pre: [...(defaultSchema.attributes?.['pre'] ?? []), 'className'],
        img: [...(defaultSchema.attributes?.['img'] ?? []), 'dataAddress'],
        a: [...(defaultSchema.attributes?.['a'] ?? []), 'title', 'dataImage', 'dataPath'],
        ...Object.fromEntries(
            HEADINGS.map((h) => [h, [...(defaultSchema.attributes?.[h] ?? []), 'dataHeading']]),
        ),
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

const TODO_SETTING = /^[ \t]*#\+(?:todo|seq_todo|typ_todo):(.*)$/gim;

/**
 * The TODO keywords @p source declares in its #+todo: lines, without their
 * fast-access keys, or org's own TODO and DONE when it declares none.
 * uniorg-parse joins them into one regular expression, so each is escaped.
 */
function todoKeywords(source: string): string[] {
    const words = [...source.matchAll(TODO_SETTING)]
        .flatMap((m) => (m[1] ?? '').split(/\s+/))
        .filter((w) => w !== '' && w !== '|')
        .map((w) => w.replace(/\(.*\)$/, ''));
    return (words.length === 0 ? ['TODO', 'DONE'] : words).map((w) =>
        w.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'),
    );
}

/** The name a described image link downloads under: its file's, without a search option. */
export function downloadName(written: string): string {
    const path = written.replace(/^[a-z]+:/i, '').replace(/::.*$/, '');
    return path.slice(path.lastIndexOf('/') + 1);
}

const SCHEME = /^([a-z][a-z0-9+.-]*):/i;
const INTERNAL_SCHEMES = new Set(['id', 'file', 'proj']);
const WEB_SCHEMES = new Set(['http', 'https', 'mailto']);

/**
 * The link as the document wrote it, from the address uniorg gives it: uniorg
 * percent-encodes a file: link or a bare path, and compass keys on the link
 * as written.
 */
export function writtenLink(href: string): string {
    const scheme = SCHEME.exec(href)?.[1]?.toLowerCase();
    if (scheme !== undefined && scheme !== 'file') return href;
    try {
        return decodeURI(href);
    } catch {
        return href;
    }
}

/**
 * The key compass.http writes a link under, `type:path`, for the address
 * uniorg gives it: an id:, file: or proj: link as written, and a bare path
 * such as `./other.org` as a file: link. Undefined for a link that is not to
 * a document or a file, such as a web address or a heading of this document.
 */
export function linkKey(href: string): string | undefined {
    const written = writtenLink(href);
    const scheme = SCHEME.exec(written);
    if (scheme !== null) {
        const name = (scheme[1] ?? '').toLowerCase();
        return INTERNAL_SCHEMES.has(name)
            ? `${name}:${written.slice(scheme[0].length)}`
            : undefined;
    }
    if (written.startsWith('#') || written.startsWith('*')) return undefined;
    return `file:${written}`;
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

function isRaw(node: unknown): node is { readonly type: 'raw'; readonly value: string } {
    return typeof node === 'object' && node !== null && 'type' in node && node.type === 'raw';
}

const HEADING = /^h([1-9][0-9]*)$/;
const DEEPEST_DRAWN = 6;
const BLOCK_PARENTS = new Set(['section', 'div', 'blockquote', 'li']);

interface WrittenHeading {
    readonly anchor: string | undefined;
    readonly level: number;
    readonly linkTitle: string;
    readonly outlineText: string;
    readonly customId: string | undefined;
}

interface Resolver {
    readonly self: string;
    readonly links: ReadonlyMap<string, LinkTarget | null>;
    readonly images: ReadonlyMap<string, string | null>;
    readonly href: (target: LinkTarget) => string;
    readonly labels: RenderLabels;
    readonly headings: readonly WrittenHeading[];
    readonly anchorByTitle: ReadonlyMap<string, string>;
    readonly anchorByCustomId: ReadonlyMap<string, string>;
    readonly ids: ReadonlySet<string>;
}

function linkTo(target: LinkTarget, r: Resolver): string {
    return target.org_id === r.self && target.anchor !== ''
        ? `#${encodeURIComponent(target.anchor)}`
        : r.href(target);
}

function unresolved(children: ElementContent[], title: string): Element {
    return element('span', { className: [ORG_CLASSES.unresolved], title }, children);
}

function inPageLink(a: Element, href: string, r: Resolver): Element {
    const name = href.slice(1);
    const anchor = r.anchorByCustomId.get(name);
    if (anchor === undefined && !r.ids.has(name)) {
        return unresolved(a.children, r.labels.unresolved(href));
    }
    const to = anchor ?? `${CLOBBER_PREFIX}${name}`;
    return { ...a, properties: { ...a.properties, href: `#${encodeURIComponent(to)}` } };
}

/** The link @p a, pointed where the server resolved it, or plain text. */
function resolveLink(a: Element, r: Resolver): Element {
    const href = a.properties['href'];
    if (typeof href !== 'string') return a;
    const scheme = SCHEME.exec(href)?.[1]?.toLowerCase();
    if (scheme !== undefined && WEB_SCHEMES.has(scheme)) return a;
    if (href.startsWith('#')) return inPageLink(a, href, r);
    const written = writtenLink(href);
    if (written.startsWith('*')) {
        const anchor = r.anchorByTitle.get(written.slice(1).trim());
        return anchor === undefined
            ? unresolved(a.children, r.labels.unresolved(written))
            : { ...a, properties: { href: `#${encodeURIComponent(anchor)}` } };
    }
    const key = linkKey(href);
    const target = key === undefined ? undefined : r.links.get(key);
    if (target !== undefined && target !== null) {
        return { ...a, properties: { href: linkTo(target, r), title: target.title } };
    }
    const image = key === undefined ? undefined : r.images.get(key);
    if (typeof image === 'string') {
        return element(
            'a',
            { dataImage: image, dataPath: written, title: r.labels.imageLink(written) },
            a.children,
        );
    }
    if (image === null) return unresolved(a.children, r.labels.noImage(written));
    return unresolved(a.children, r.labels.unresolved(written));
}

/** The image @p img, at the address the server gave, or its path in a box. */
function resolveImage(img: Element, r: Resolver): Element {
    const src = img.properties['src'];
    if (typeof src !== 'string') return img;
    const written = writtenLink(src);
    const key = linkKey(src);
    const address = key === undefined ? undefined : r.images.get(key);
    if (typeof address === 'string') {
        return element('img', { dataAddress: address, alt: written }, []);
    }
    if (key === undefined) {
        return element('a', { href: src }, [text(written)]);
    }
    return element('span', { className: [ORG_CLASSES.missingImage] }, [
        text(r.labels.noImage(written)),
    ]);
}

function writtenHeading(node: Element, r: Resolver): WrittenHeading | undefined {
    const at = node.properties['dataHeading'];
    return typeof at === 'string' ? r.headings[Number(at)] : undefined;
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
        const drawn = HEADING.exec(next.tagName)?.[1];
        if (drawn !== undefined) {
            const level = writtenHeading(next, r)?.level ?? Number(drawn);
            next = { ...next, tagName: `h${Math.min(level + 1, DEEPEST_DRAWN)}` };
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

function elements(
    node: Root | Element,
    keep: (e: Element) => boolean,
    out: Element[] = [],
): Element[] {
    for (const child of node.children) {
        if (child.type !== 'element') continue;
        if (keep(child)) out.push(child);
        elements(child, keep, out);
    }
    return out;
}

const isWrittenHeading = (e: Element): boolean => typeof e.properties['dataHeading'] === 'string';

function placeAnchors(
    tree: Root,
    headings: readonly WrittenHeading[],
    label: string,
): OrgHeading[] {
    const out: OrgHeading[] = [];
    for (const heading of elements(tree, isWrittenHeading)) {
        const written = headings[Number(heading.properties['dataHeading'])];
        delete heading.properties['dataHeading'];
        if (written?.anchor === undefined) continue;
        const anchor = written.anchor;
        out.push({
            anchor,
            level: Math.min(written.level, DEEPEST_DRAWN - 1),
            text: written.outlineText,
        });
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
    }
    return out;
}

interface OrgNode {
    readonly type: string;
    readonly children?: readonly OrgNode[];
    readonly level?: number;
    readonly rawValue?: string;
    readonly value?: string;
    readonly rawLink?: string;
    readonly utf8?: string;
    readonly key?: string;
    data?: { hProperties?: Record<string, string> };
}

function orgText(node: OrgNode): string {
    if (node.children !== undefined && node.children.length > 0) {
        return node.children.map(orgText).join('');
    }
    if (node.type === 'entity') return node.utf8 ?? '';
    if (node.type === 'timestamp') return node.rawValue ?? '';
    return node.value ?? node.rawLink ?? '';
}

/**
 * Tags each headline with its position among all the document's headings,
 * which uniorg-rehype carries onto the element it draws, and answers each
 * heading by that position. compass stores an anchor for every heading,
 * while uniorg leaves some out and draws one past level six as no heading at
 * all, so only the tag says which stored anchor a drawn heading takes.
 */
function tagHeadings(root: OrgNode, anchors: readonly string[]): WrittenHeading[] {
    const out: WrittenHeading[] = [];
    const visit = (node: OrgNode): void => {
        if (node.type === 'section') {
            const [headline, ...rest] = node.children ?? [];
            if (headline !== undefined) {
                headline.data = { hProperties: { dataHeading: String(out.length) } };
                const drawer = rest.find((n) => n.type === 'property-drawer');
                out.push({
                    anchor: anchors[out.length],
                    level: headline.level ?? 1,
                    linkTitle: (headline.rawValue ?? '').trim(),
                    outlineText: (headline.children ?? []).map(orgText).join('').trim(),
                    customId: drawer?.children?.find((p) => p.key === 'CUSTOM_ID')?.value?.trim(),
                });
            }
        }
        for (const child of node.children ?? []) visit(child);
    };
    visit(root);
    return out;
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
    const processor = unified()
        .use(uniorgParse, {
            useSubSuperscripts: false,
            todoKeywords: todoKeywords(response.body),
        })
        .use(uniorg2rehype);
    const org = processor.parse(stripHeader(response.body));
    const headings = tagHeadings(org as OrgNode, response.anchors);
    const tree = processor.runSync(org) as Root;

    const anchorByTitle = new Map<string, string>();
    const anchorByCustomId = new Map<string, string>();
    for (const drawn of elements(tree, isWrittenHeading)) {
        const h = headings[Number(drawn.properties['dataHeading'])];
        if (h?.anchor === undefined) continue;
        if (!anchorByTitle.has(h.linkTitle)) anchorByTitle.set(h.linkTitle, h.anchor);
        if (h.customId !== undefined && !anchorByCustomId.has(h.customId)) {
            anchorByCustomId.set(h.customId, h.anchor);
        }
    }
    const ids = new Set(
        elements(tree, (e) => typeof e.properties['id'] === 'string').map((e) =>
            String(e.properties['id']),
        ),
    );
    resolve(tree, {
        self: response.document.org_id,
        links: new Map(response.links.map((l) => [l.written, l.target])),
        images: new Map(response.images.map((i) => [i.written, i.address])),
        href,
        labels,
        headings,
        anchorByTitle,
        anchorByCustomId,
        ids,
    });
    const clean = unified().use(rehypeSanitize, SCHEMA).runSync(tree) as Root;
    return { tree: clean, headings: placeAnchors(clean, headings, labels.headingLink) };
}
