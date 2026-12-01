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
import { groupBacklinks, groupForwardLinks } from './links.js';
import { downloadName, ORG_CLASSES, renderOrg, type OrgHeading } from './org.js';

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

/**
 * The heading the reader is in: the last one whose top has reached the line a
 * link to it lands on, its scroll margin below the window's top.
 */
function useCurrentHeading(headings: readonly OrgHeading[]): string {
    const [current, setCurrent] = useState('');
    useEffect(() => {
        let frame = 0;
        const find = (): void => {
            frame = 0;
            let found = '';
            for (const h of headings) {
                const element = document.getElementById(h.anchor);
                if (element === null) continue;
                const landing = Number.parseFloat(getComputedStyle(element).scrollMarginTop);
                if (element.getBoundingClientRect().top > landing + 8) break;
                found = h.anchor;
            }
            setCurrent(found);
        };
        const schedule = (): void => {
            if (frame === 0) frame = requestAnimationFrame(find);
        };
        find();
        globalThis.addEventListener('scroll', schedule, { passive: true });
        globalThis.addEventListener('resize', schedule, { passive: true });
        return () => {
            cancelAnimationFrame(frame);
            globalThis.removeEventListener('scroll', schedule);
            globalThis.removeEventListener('resize', schedule);
        };
    }, [headings]);
    return current;
}

/** Keeps the outline's current entry in view inside the box that scrolls it, when one does. */
function revealIn(entry: HTMLElement): void {
    let box = entry.parentElement;
    while (
        box !== null &&
        !(
            box.scrollHeight > box.clientHeight &&
            /auto|scroll/.test(getComputedStyle(box).overflowY)
        )
    )
        box = box.parentElement;
    if (box === null) return;
    const e = entry.getBoundingClientRect();
    const b = box.getBoundingClientRect();
    if (e.top < b.top || e.bottom > b.bottom) box.scrollTop += e.top - b.top - b.height / 3;
}

type CardTone = 'outline' | 'backlinks' | 'forward';

const CARD_TONES: Record<CardTone, { readonly edge: string; readonly icon: string }> = {
    outline: { edge: 'border-t-line-strong', icon: 'text-ink-muted' },
    backlinks: { edge: 'border-t-accent', icon: 'text-accent' },
    forward: { edge: 'border-t-flow', icon: 'text-flow' },
};

const CARD_ICONS: Record<CardTone, string> = {
    outline: 'M4 6h16M8 12h12M12 18h8',
    backlinks: 'M17 7 7 17M7 9v8h8',
    forward: 'M7 17 17 7M9 7h8v8',
};

/** A card of the document's side columns: a coloured edge, an icon, a title and a count, folding open and shut. */
function SideCard({
    tone,
    id,
    title,
    count,
    children,
}: {
    readonly tone: CardTone;
    readonly id: string;
    readonly title: string;
    readonly count?: number;
    readonly children: ReactNode;
}): ReactNode {
    return (
        <details
            open
            className={`group rounded-card border border-t-2 border-line bg-surface-raised ${CARD_TONES[tone].edge}`}
            data-card={tone}
        >
            <summary className="flex cursor-pointer list-none items-center gap-2 px-3 py-2 select-none [&::-webkit-details-marker]:hidden">
                <svg
                    viewBox="0 0 24 24"
                    aria-hidden="true"
                    className={`size-4 shrink-0 fill-none stroke-current ${CARD_TONES[tone].icon}`}
                    strokeWidth="2"
                    strokeLinecap="round"
                    strokeLinejoin="round"
                >
                    <path d={CARD_ICONS[tone]} />
                </svg>
                <h2
                    id={id}
                    className="text-micro font-semibold uppercase tracking-label text-ink-muted"
                >
                    {title}
                </h2>
                {count === undefined ? null : (
                    <span className="rounded-full bg-surface-overlay px-1.5 text-micro text-ink-muted tabular-nums">
                        {count}
                    </span>
                )}
                <svg
                    viewBox="0 0 24 24"
                    aria-hidden="true"
                    className="ml-auto size-3.5 fill-none stroke-current text-ink-faint transition-transform group-open:rotate-90"
                    strokeWidth="2"
                >
                    <path d="m9 6 6 6-6 6" />
                </svg>
            </summary>
            <div className="border-t border-line-subtle px-3 py-2.5">{children}</div>
        </details>
    );
}

function Outline({
    headings,
    id,
    sharesColumn = false,
}: {
    readonly headings: readonly OrgHeading[];
    readonly id: string;
    readonly sharesColumn?: boolean;
}): ReactNode {
    const { t } = useTranslation();
    const current = useCurrentHeading(headings);
    const list = useRef<HTMLOListElement>(null);
    useEffect(() => {
        const entry = list.current?.querySelector<HTMLElement>('[aria-current]');
        if (entry) revealIn(entry);
    }, [current]);
    return (
        <nav aria-labelledby={id}>
            <SideCard tone="outline" id={id} title={t('document.outline')} count={headings.length}>
                <ol
                    ref={list}
                    className={`grid grid-cols-[minmax(0,1fr)] ${sharesColumn ? 'lg:max-h-[45vh] lg:overflow-y-auto lg:overscroll-contain' : ''}`}
                    data-testid="outline"
                >
                    {headings.map((h) => (
                        <li
                            key={h.anchor}
                            className={h.level === 1 ? 'mt-1.5 first:mt-0' : ''}
                            style={{ marginLeft: `${(h.level - 1) * 0.875}rem` }}
                        >
                            <a
                                className={
                                    'block border-l-2 py-0.5 pl-2.5 leading-snug break-words hover:text-ink ' +
                                    (h.anchor === current
                                        ? 'border-accent text-accent'
                                        : h.level === 1
                                          ? 'border-transparent text-ink'
                                          : 'border-line-subtle text-ink-muted')
                                }
                                href={`#${encodeURIComponent(h.anchor)}`}
                                {...(h.anchor === current
                                    ? { 'aria-current': 'location' as const }
                                    : {})}
                            >
                                {h.text}
                            </a>
                        </li>
                    ))}
                </ol>
            </SideCard>
        </nav>
    );
}

/**
 * The paragraph that holds a backlink, rendered as the body is, its own link
 * opening the source document at the heading it sits under and every other
 * link plain text.
 */
function Excerpt({
    link,
    target,
    at,
}: {
    readonly link: Backlink;
    readonly target: string;
    readonly at: string;
}): ReactNode {
    const { t } = useTranslation();
    const rendered = useMemo(() => {
        const excerpt = renderOrg(
            {
                document: link.document,
                format: 'org',
                body: link.excerpt,
                anchors: [],
                links: [
                    {
                        written: `id:${target}`,
                        target: { org_id: target, anchor: '', title: link.text },
                    },
                ],
                images: [],
                synced_at: '',
            },
            () => at,
            {
                unresolved: () => t('document.excerptLink'),
                noImage: (written) => t('document.noImage', { path: written }),
                imageLink: (written) => t('document.imageLink', { path: written }),
                headingLink: t('document.headingLink'),
            },
        );
        return toJsxRuntime(excerpt.tree, { Fragment, jsx, jsxs, components: EXCERPT_COMPONENTS });
    }, [link, target, at, t]);
    return (
        <div className="compass-org compass-excerpt" data-testid="excerpt">
            {rendered}
        </div>
    );
}

const EXCERPT_COMPONENTS: Partial<Components> = { a: OrgLink };

/** A link to @p org_id at @p anchor, or plain text when the document has no :ID: to open it by. */
function DocumentLink({
    environment,
    org_id,
    anchor,
    className,
    children,
}: {
    readonly environment: string;
    readonly org_id: string;
    readonly anchor: string;
    readonly className: string;
    readonly children: ReactNode;
}): ReactNode {
    const { inputs } = useCompass();
    if (org_id === '') return <span className={className}>{children}</span>;
    return (
        <Link
            className={`${className} hover:text-ink`}
            to={inputs.linkTo({
                environment,
                screen: 'documents',
                document: org_id,
                ...(anchor === '' ? {} : { anchor }),
            })}
        >
            {children}
        </Link>
    );
}

/**
 * The documents that link here, as org-roam's buffer shows them: each linking
 * document once, and under it each link with the headings down to where it
 * sits and the paragraph that holds it.
 */
function Backlinks({
    environment,
    id,
}: {
    readonly environment: string;
    readonly id: string;
}): ReactNode {
    const { t, plural } = useTranslation();
    const { inputs, client } = useCompass();
    const backlinks = useQuery({
        queryKey: ['compass', inputs.httpBase, 'backlinks', environment, id],
        queryFn: () => client.backlinks(environment, id),
        retry: retryable,
    });
    const groups = useMemo(() => groupBacklinks(backlinks.data ?? []), [backlinks.data]);
    return (
        <section aria-labelledby="document-backlinks">
            <SideCard
                tone="backlinks"
                id="document-backlinks"
                title={t('document.backlinks')}
                {...(backlinks.isSuccess ? { count: groups.length } : {})}
            >
                {backlinks.isPending ? (
                    <p className="text-ink-faint">{t('document.loading')}</p>
                ) : backlinks.isError ? (
                    <p role="alert">
                        {t('document.backlinksFailed', { reason: backlinks.error.message })}
                    </p>
                ) : groups.length === 0 ? (
                    <p className="text-ink-faint">{t('document.noBacklinks')}</p>
                ) : (
                    <ul className="grid grid-cols-[minmax(0,1fr)] gap-4" data-testid="backlinks">
                        {groups.map((g) => (
                            <li
                                key={g.document.path}
                                className="grid grid-cols-[minmax(0,1fr)] gap-2"
                            >
                                <div className="flex items-baseline gap-2">
                                    <DocumentLink
                                        environment={environment}
                                        org_id={g.document.org_id}
                                        anchor=""
                                        className="min-w-0 font-medium break-words text-ink"
                                    >
                                        {g.document.title}
                                    </DocumentLink>
                                    <span className="ml-auto shrink-0 text-micro text-ink-faint">
                                        {plural('document.linkCount', g.links.length)}
                                    </span>
                                </div>
                                <ol className="grid grid-cols-[minmax(0,1fr)] gap-2">
                                    {g.links.map((b, n) => (
                                        <li
                                            key={n}
                                            className="grid grid-cols-[minmax(0,1fr)] gap-1 border-l-2 border-accent-line pl-2.5"
                                            data-testid="backlink"
                                        >
                                            <nav
                                                aria-label={t('document.crumbs')}
                                                className="flex flex-wrap items-center gap-x-1 text-micro text-ink-faint"
                                                data-testid="crumbs"
                                            >
                                                {(b.headings.length === 0
                                                    ? [{ title: t('document.top'), anchor: '' }]
                                                    : b.headings
                                                ).map((h, depth) => (
                                                    <span
                                                        key={depth}
                                                        className="flex items-center gap-x-1"
                                                    >
                                                        {depth === 0 ? null : (
                                                            <span aria-hidden="true">›</span>
                                                        )}
                                                        <DocumentLink
                                                            environment={environment}
                                                            org_id={g.document.org_id}
                                                            anchor={h.anchor}
                                                            className="break-words"
                                                        >
                                                            {h.title}
                                                        </DocumentLink>
                                                    </span>
                                                ))}
                                            </nav>
                                            {b.excerpt === '' ? (
                                                <p className="text-ink-muted">{b.text}</p>
                                            ) : (
                                                <Excerpt
                                                    link={b}
                                                    target={id}
                                                    at={
                                                        g.document.org_id === ''
                                                            ? ''
                                                            : inputs.linkTo({
                                                                  environment,
                                                                  screen: 'documents',
                                                                  document: g.document.org_id,
                                                                  ...(b.anchor === ''
                                                                      ? {}
                                                                      : { anchor: b.anchor }),
                                                              })
                                                    }
                                                />
                                            )}
                                        </li>
                                    ))}
                                </ol>
                            </li>
                        ))}
                    </ul>
                )}
            </SideCard>
        </section>
    );
}

/** The documents this one links to, each once with how many links go there, then the links the view does not hold. */
function ForwardLinks({
    environment,
    response,
}: {
    readonly environment: string;
    readonly response: DocumentResponse;
}): ReactNode {
    const { t, plural } = useTranslation();
    const forward = useMemo(
        () => groupForwardLinks(response.links, response.document.org_id),
        [response],
    );
    const total = forward.documents.length + forward.unresolved.length;
    return (
        <section aria-labelledby="document-forward-links">
            <SideCard
                tone="forward"
                id="document-forward-links"
                title={t('document.forwardLinks')}
                count={forward.documents.length}
            >
                {total === 0 ? (
                    <p className="text-ink-faint">{t('document.noForwardLinks')}</p>
                ) : (
                    <ul
                        className="grid grid-cols-[minmax(0,1fr)] gap-1"
                        data-testid="forward-links"
                    >
                        {forward.documents.map((l) => (
                            <li key={l.org_id} className="flex items-baseline gap-2">
                                <DocumentLink
                                    environment={environment}
                                    org_id={l.org_id}
                                    anchor=""
                                    className="min-w-0 break-words text-ink-muted"
                                >
                                    {l.title}
                                </DocumentLink>
                                {l.links === 1 ? null : (
                                    <span className="ml-auto shrink-0 text-micro text-ink-faint">
                                        {plural('document.linkCount', l.links)}
                                    </span>
                                )}
                            </li>
                        ))}
                        {forward.unresolved.map((written) => (
                            <li
                                key={written}
                                className="flex items-baseline gap-2 text-ink-faint"
                                data-testid="unresolved-link"
                            >
                                <span className="min-w-0 font-mono text-micro break-all">
                                    {written}
                                </span>
                                <span className="ml-auto shrink-0 rounded-chip border border-dashed border-line-strong px-1 text-micro">
                                    {t('document.notInView')}
                                </span>
                            </li>
                        ))}
                    </ul>
                )}
            </SideCard>
        </section>
    );
}

const SIDE_COLUMN =
    'grid min-w-0 grid-cols-[minmax(0,1fr)] content-start gap-4 text-[13px] lg:sticky lg:top-[calc(var(--shell-header,0px)+1.5rem)] lg:max-h-[calc(100vh-var(--shell-header,0px)-3rem)] lg:overflow-y-auto lg:overscroll-contain';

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
        <div className="mx-auto grid max-w-[160rem] grid-cols-[minmax(0,1fr)] items-start gap-8 lg:grid-cols-[minmax(0,1fr)_clamp(18rem,26vw,30rem)] 2xl:grid-cols-[clamp(15rem,16vw,22rem)_minmax(0,1fr)_clamp(20rem,22vw,30rem)] 2xl:gap-10">
            {headings.length === 0 ? null : (
                <aside className={`hidden 2xl:grid ${SIDE_COLUMN}`} data-testid="structure">
                    <Outline headings={headings} id="document-outline" />
                </aside>
            )}
            <div className="min-w-0 2xl:col-start-2">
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
                        <p className="max-w-[110ch] text-ink-muted">{d.description}</p>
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
                <RelandContext value={reland}>
                    <article ref={article} className="compass-org" data-testid="document-body">
                        {body}
                    </article>
                </RelandContext>
            </div>
            <aside className={`${SIDE_COLUMN} 2xl:col-start-3`} data-testid="links">
                {headings.length === 0 ? null : (
                    <div className="2xl:hidden">
                        <Outline headings={headings} id="document-outline-folded" sharesColumn />
                    </div>
                )}
                <Backlinks environment={environment} id={d.org_id} />
                <ForwardLinks environment={environment} response={response} />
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
