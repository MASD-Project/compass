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

import { useEffect, useRef, useState, type ReactNode } from 'react';
import { LANGUAGE_NAMES, useTranslation } from '@compass/pages';
import { TOP_BAR_BUTTON } from './ThemeToggle.js';

/**
 * The language menu of the top bar, as ores.web's LanguageMenu: a globe that
 * opens the languages compass.web speaks, each named in itself, the one in
 * force marked. It closes on a choice, a click elsewhere or Escape.
 */
export function LanguageMenu(): ReactNode {
    const { t, language, languages, setLanguage } = useTranslation();
    const [open, setOpen] = useState(false);
    const root = useRef<HTMLDivElement>(null);

    useEffect(() => {
        if (!open) {
            return undefined;
        }
        const outside = (event: MouseEvent): void => {
            if (root.current !== null && !root.current.contains(event.target as Node)) {
                setOpen(false);
            }
        };
        const escape = (event: KeyboardEvent): void => {
            if (event.key === 'Escape') {
                setOpen(false);
            }
        };
        document.addEventListener('mousedown', outside);
        document.addEventListener('keydown', escape);
        return () => {
            document.removeEventListener('mousedown', outside);
            document.removeEventListener('keydown', escape);
        };
    }, [open]);

    if (setLanguage === undefined) {
        return null;
    }
    return (
        <div ref={root} className="relative">
            <button
                type="button"
                aria-haspopup="menu"
                aria-expanded={open}
                aria-label={t('shell.language')}
                title={t('shell.language')}
                className={TOP_BAR_BUTTON}
                onClick={() => {
                    setOpen(!open);
                }}
            >
                <svg
                    viewBox="0 0 24 24"
                    aria-hidden="true"
                    className="size-4.5 fill-none stroke-current"
                    strokeWidth={1.75}
                    strokeLinecap="round"
                    strokeLinejoin="round"
                >
                    <circle cx="12" cy="12" r="9" />
                    <path d="M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18" />
                </svg>
            </button>
            <div
                role="menu"
                aria-label={t('shell.language')}
                hidden={!open}
                className="absolute right-0 z-30 mt-2 w-44 rounded-md border border-line bg-surface-overlay p-1 shadow-xl"
            >
                {languages.map((code) => (
                    <button
                        key={code}
                        type="button"
                        role="menuitemradio"
                        aria-checked={code === language}
                        lang={code}
                        className={
                            'flex w-full items-center justify-between gap-2 rounded px-2 py-1.5 text-left text-sm text-ink hover:bg-surface-hover' +
                            (code === language ? ' bg-surface-hover' : '')
                        }
                        onClick={() => {
                            setLanguage(code);
                            setOpen(false);
                        }}
                    >
                        <span>{LANGUAGE_NAMES[code]}</span>
                        {code === language ? <span aria-hidden="true">✓</span> : null}
                    </button>
                ))}
            </div>
        </div>
    );
}
