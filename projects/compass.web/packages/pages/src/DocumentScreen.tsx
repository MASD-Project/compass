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

import { useQuery } from '@tanstack/react-query';
import { toJsxRuntime, type Components } from 'hast-util-to-jsx-runtime';
import {
    createContext,
    use,
    useCallback,
    useEffect,
    useMemo,
    useRef,
    useState,
    type ComponentProps,
    type ReactNode,
} from 'react';
import { Fragment, jsx, jsxs } from 'react/jsx-runtime';
import { Link, useLocation } from 'react-router';
import { retryable, type Backlink, type DocumentResponse, type ImageResponse } from './client.js';
import { useCompass } from './context.js';
import { useTranslation } from './i18n/Provider.js';
import { LocalGraph } from './LocalGraph.js';
import { downloadName, ORG_CLASSES, renderOrg, type OrgHeading } from './org.js';
import { WORK_ITEM_TYPES } from './sprint.js';
import { WorkItemPanel } from './WorkItemPanel.js';

/** The anchor an address's fragment names, decoded, or empty. */
export function anchorOf(hash: string): string {
    const raw = hash.replace(/^#/, '');
    try {
        return decodeURIComponent(raw);
    } catch {
        return raw;
    }
}

const RelandContext = createContext<() => void>(() => undefined);

const READER_MOVES = ['wheel', 'touchmove', 'keydown', 'pointerdown'] as const;

function useImage(address: string) {
    const { inputs, client } = useCompass();
    return useQuery({
        queryKey: ['compass', inputs.httpBase, 'image', address],
        queryFn: () => client.image(address),
        retry: retryable,
        staleTime: Infinity,
    });
}

/**
 * Hands the browser @p image as a file to save, never to open: an SVG opened
 * here would run its script with the page's origin.
 */
function saveImage(image: ImageResponse, name: string): void {
    const bytes = Uint8Array.from(atob(image.bytes), (c) => c.charCodeAt(0));
    const url = URL.createObjectURL(new Blob([bytes], { type: image.media_type }));
    const a = document.createElement('a');
    a.href = url;
    a.download = name;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 40_000);
}

/** A described image link, which reads the image only when the reader asks for it. */
function ImageDownloadLink({
    address,
    path,
    title,
    children,
}: {
    readonly address: string;
    readonly path: string;
    readonly title: string | undefined;
    readonly children: ReactNode;
}): ReactNode {
    const { t } = useTranslation();
    const { client } = useCompass();
    const [failed, setFailed] = useState<string>();
    if (failed !== undefined) {
        return (
            <span
                className={ORG_CLASSES.unresolved}
                title={t('document.imageFailed', { path, reason: failed })}
            >
                {children}
            </span>
        );
    }
    return (
        <button
            type="button"
            className={ORG_CLASSES.imageLink}
            title={title}
            onClick={() => {
                client.image(address).then(
                    (image) => saveImage(image, downloadName(path)),
                    (error: unknown) =>
                        setFailed(error instanceof Error ? error.message : String(error)),
                );
            }}
        >
            {children}
        </button>
    );
}

function OrgLink({
    href,
    children,
    ...rest
}: ComponentProps<'a'> & {
    readonly 'data-image'?: string;
    readonly 'data-path'?: string;
}): ReactNode {
    const { 'data-image': image, 'data-path': path, ...attributes } = rest;
    if (image !== undefined) {
        return (
            <ImageDownloadLink address={image} path={path ?? ''} title={attributes.title}>
                {children}
            </ImageDownloadLink>
        );
    }
    if (href?.startsWith('/') === true) {
        return (
            <Link to={href} {...attributes}>
                {children}
            </Link>
        );
    }
    return (
        <a
            href={href}
            {...(href?.startsWith('#') === true ? {} : { rel: 'noreferrer' })}
            {...attributes}
        >
            {children}
        </a>
    );
}

/** An image a document shows, read through compass.http under the caller's view. */
function OrgImage(props: ComponentProps<'img'> & { readonly 'data-address'?: string }): ReactNode {
    const { t } = useTranslation();
    const land = use(RelandContext);
    const image = useImage(props['data-address'] ?? '');
    if (image.isPending) {
        return <span className={ORG_CLASSES.missingImage}>{props.alt}</span>;
    }
    if (image.isError) {
        return (
            <span className={ORG_CLASSES.missingImage} role="alert">
                {t('document.imageFailed', { path: props.alt ?? '', reason: image.error.message })}
            </span>
        );
    }
    return (
        <img
            src={`data:${image.data.media_type};base64,${image.data.bytes}`}
            alt={props.alt}
            onLoad={land}
        />
    );
}

const COMPONENTS: Partial<Components> = { a: OrgLink, img: OrgImage };

function useOrgBody({
    environment,
    response,
}: {
    readonly environment: string;
    readonly response: DocumentResponse;
}): { readonly body: ReactNode; readonly headings: readonly OrgHeading[] } {
    const { t } = useTranslation();
    const { inputs } = useCompass();
    return useMemo(() => {
        const rendered = renderOrg(
            response,
            (target) =>
                inputs.linkTo({
                    environment,
                    screen: 'documents',
                    document: target.org_id,
                    ...(target.anchor === '' ? {} : { anchor: target.anchor }),
                }),
            {
                unresolved: (written) => t('document.unresolved', { link: written }),
                noImage: (written) => t('document.noImage', { path: written }),
                imageLink: (written) => t('document.imageLink', { path: written }),
                headingLink: t('document.headingLink'),
            },
        );
        return {
            body: toJsxRuntime(rendered.tree, {
                Fragment,
                jsx,
                jsxs,
                components: COMPONENTS,
            }),
            headings: rendered.headings,
        };
    }, [response, environment, inputs, t]);
}

function Outline({ headings }: { readonly headings: readonly OrgHeading[] }): ReactNode {
    const { t } = useTranslation();
    return (
        <section
            aria-labelledby="document-outline"
            className="grid grid-cols-[minmax(0,1fr)] gap-1"
        >
            <h2
                id="document-outline"
                className="text-micro font-semibold uppercase tracking-label text-ink-faint"
            >
                {t('document.outline')}
            </h2>
            <ol className="grid grid-cols-[minmax(0,1fr)] gap-0.5">
                {headings.map((h) => (
                    <li key={h.anchor} style={{ paddingLeft: `${(h.level - 1) * 0.75}rem` }}>
                        <a
                            className="block truncate text-ink-muted hover:text-ink"
                            href={`#${encodeURIComponent(h.anchor)}`}
                        >
                            {h.text}
                        </a>
                    </li>
                ))}
            </ol>
        </section>
    );
}

function Backlinks({
    environment,
    id,
}: {
    readonly environment: string;
    readonly id: string;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const backlinks = useQuery({
        queryKey: ['compass', inputs.httpBase, 'backlinks', environment, id],
        queryFn: () => client.backlinks(environment, id),
        retry: retryable,
    });
    const first = useMemo(() => {
        const seen = new Map<string, Backlink>();
        for (const b of backlinks.data ?? []) {
            if (!seen.has(b.document.path)) seen.set(b.document.path, b);
        }
        return [...seen.values()];
    }, [backlinks.data]);
    return (
        <section
            aria-labelledby="document-backlinks"
            className="grid grid-cols-[minmax(0,1fr)] gap-1"
        >
            <h2
                id="document-backlinks"
                className="text-micro font-semibold uppercase tracking-label text-ink-faint"
            >
                {t('document.linkedFrom', { count: first.length })}
            </h2>
            {backlinks.isPending ? (
                <p className="text-ink-faint">{t('document.loading')}</p>
            ) : backlinks.isError ? (
                <p role="alert">
                    {t('document.backlinksFailed', { reason: backlinks.error.message })}
                </p>
            ) : first.length === 0 ? (
                <p className="text-ink-faint">{t('document.noBacklinks')}</p>
            ) : (
                <ul className="grid grid-cols-[minmax(0,1fr)] gap-0.5" data-testid="backlinks">
                    {first.map((b) => (
                        <li key={b.document.path}>
                            {b.document.org_id === '' ? (
                                <span className="block truncate text-ink-faint" title={b.text}>
                                    {b.document.title}
                                </span>
                            ) : (
                                <Link
                                    className="block truncate text-ink-muted hover:text-ink"
                                    title={b.text}
                                    to={inputs.linkTo({
                                        environment,
                                        screen: 'documents',
                                        document: b.document.org_id,
                                        ...(b.anchor === '' ? {} : { anchor: b.anchor }),
                                    })}
                                >
                                    {b.document.title}
                                </Link>
                            )}
                        </li>
                    ))}
                </ul>
            )}
        </section>
    );
}

/**
 * A piece of org that is not a document, such as a test step's body, drawn
 * as the document view draws org. It has no headings of its own to anchor
 * and no links the server resolved, so a link in it is shown unresolved.
 */
export function OrgFragment({
    environment,
    org,
}: {
    readonly environment: string;
    readonly org: string;
}): ReactNode {
    const response = useMemo<DocumentResponse>(
        () => ({
            document: {
                org_id: '',
                title: '',
                type: '',
                description: '',
                path: '',
                tags: [],
                updated: '',
            },
            body: org,
            anchors: [],
            links: [],
            images: [],
            synced_at: '',
        }),
        [org],
    );
    const { body } = useOrgBody({ environment, response });
    return <div className="compass-org">{body}</div>;
}

function Reader({
    environment,
    response,
}: {
    readonly environment: string;
    readonly response: DocumentResponse;
}): ReactNode {
    const { t } = useTranslation();
    const { hash } = useLocation();
    const article = useRef<HTMLElement>(null);
    const { body, headings } = useOrgBody({ environment, response });
    const d = response.document;

    const moved = useRef(false);

    const land = useCallback(() => {
        const anchor = anchorOf(hash);
        const within = article.current;
        if (within === null) return;
        for (const old of within.querySelectorAll('[data-landed]')) {
            old.removeAttribute('data-landed');
        }
        if (anchor === '') return;
        const target = [...within.querySelectorAll('[id]')].find((e) => e.id === anchor);
        if (target === undefined) return;
        target.setAttribute('data-landed', '');
        target.scrollIntoView({ block: 'start' });
    }, [hash]);
    useEffect(() => {
        moved.current = false;
        land();
        const move = (): void => {
            moved.current = true;
        };
        for (const event of READER_MOVES)
            globalThis.addEventListener(event, move, { passive: true });
        return () => {
            for (const event of READER_MOVES) globalThis.removeEventListener(event, move);
        };
    }, [land, body]);
    const reland = useCallback(() => {
        if (!moved.current) land();
    }, [land]);

    return (
        <div className="grid grid-cols-[minmax(0,1fr)] items-start gap-10 lg:grid-cols-[minmax(0,48rem)_16rem]">
            <div className="min-w-0">
                <header className="mb-6 grid gap-2 border-b border-line pb-4">
                    <div className="flex min-w-0 flex-wrap items-center gap-x-3 gap-y-1 text-xs text-ink-faint">
                        <span className="shrink-0 rounded-chip border border-line px-1.5">
                            {d.type}
                        </span>
                        <span
                            className="rounded-full border border-line px-2 font-mono text-micro text-ink-muted"
                            data-testid="screen-environment"
                        >
                            {t('screen.environment', { environment })}
                        </span>
                        <span className="min-w-0 truncate font-mono">{d.path}</span>
                    </div>
                    <h1 id="document-title" className="text-2xl leading-snug font-semibold">
                        {d.title}
                    </h1>
                    {d.description === '' ? null : (
                        <p className="text-ink-muted">{d.description}</p>
                    )}
                    <div className="flex flex-wrap items-center gap-x-3 gap-y-1 text-xs text-ink-faint">
                        {d.updated === '' ? null : (
                            <span>{t('document.updated', { date: d.updated })}</span>
                        )}
                        {d.tags.map((tag) => (
                            <span key={tag} className="rounded-chip border border-line px-1.5">
                                {tag}
                            </span>
                        ))}
                    </div>
                </header>
                {WORK_ITEM_TYPES.has(d.type) ? (
                    <WorkItemPanel environment={environment} id={d.org_id} />
                ) : null}
                <RelandContext value={reland}>
                    <article ref={article} className="compass-org" data-testid="document-body">
                        {body}
                    </article>
                </RelandContext>
            </div>
            <aside className="grid min-w-0 grid-cols-[minmax(0,1fr)] gap-5 text-[13px] lg:sticky lg:top-4 lg:max-h-[calc(100vh-6rem)] lg:overflow-auto">
                {headings.length === 0 ? null : <Outline headings={headings} />}
                <Backlinks environment={environment} id={d.org_id} />
                <LocalGraph environment={environment} id={d.org_id} />
            </aside>
        </div>
    );
}

/**
 * The document view: a document by its :ID: with its metadata, its org
 * rendered here from compass.http's answer, the headings it holds and the
 * documents that link to it, opened at the heading the address's fragment
 * names.
 */
export function DocumentScreen({
    environment,
    id,
}: {
    readonly environment: string;
    readonly id: string;
}): ReactNode {
    const { t } = useTranslation();
    const { inputs, client } = useCompass();
    const document = useQuery({
        queryKey: ['compass', inputs.httpBase, 'document', environment, id],
        queryFn: () => client.document(environment, id),
        retry: retryable,
    });
    if (document.isPending) {
        return <p className="text-xs text-ink-faint">{t('document.loading')}</p>;
    }
    if (document.isError) {
        return <p role="alert">{t('document.failed', { reason: document.error.message })}</p>;
    }
    return <Reader environment={environment} response={document.data} />;
}
