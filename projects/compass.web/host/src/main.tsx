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

import { StrictMode, useSyncExternalStore, type ReactNode } from 'react';
import { createRoot } from 'react-dom/client';
import {
    NavLink,
    Route,
    RouterProvider,
    Routes,
    createBrowserRouter,
    useRoutes,
} from 'react-router';
import { QueryClient, QueryClientProvider } from '@tanstack/react-query';
import {
    CompassPagesProvider,
    EnvironmentPicker,
    LastSync,
    compassRoutes,
    linkTo,
    type CompassInputs,
    type CompassRequestError,
} from '@compass/pages';
import './styles.css';

/*
 * The shape of ores.web read at ORE Studio's main (cf4c3679): main.tsx gives
 * one data route that takes every address to ConnectedApp, whose <Routes>
 * draw each screen inside AppShell, and AppShell's menu is a NavLink for each
 * entry of MENU. The pages mount as a descendant route of that table.
 */
const MOUNT = '/compass';

const MENU = [
    { name: 'Home', to: '/' },
    { name: 'Documentation', to: `${MOUNT}/` },
];

const SESSION_ENDED = new Set(['not-authenticated', 'session-expired']);

let denied: CompassRequestError | undefined;
const listeners = new Set<() => void>();

const inputs: CompassInputs = {
    httpBase: '/api/compass/',
    linkTo: (place) => MOUNT + linkTo(place),
    onDenied: (refusal) => {
        denied = refusal;
        for (const listener of listeners) listener();
    },
    requestHeaders: { 'X-Ores-Request': '1' },
};

const PAGES = compassRoutes();

function HostDeniedNotice(): ReactNode {
    const refusal = useSyncExternalStore(
        (listener) => {
            listeners.add(listener);
            return () => listeners.delete(listener);
        },
        () => denied,
    );
    if (refusal === undefined) return null;
    const told = `The host was told of a ${refusal.status} ${refusal.code}`;
    return refusal.status === 401 && SESSION_ENDED.has(refusal.code) ? (
        <p role="status" data-testid="host-denied" className="px-5 py-2 text-sm text-ink">
            {told} and would send you to sign in. <a href="/sign-in?as=reader">Sign in</a>
        </p>
    ) : (
        <p role="status" data-testid="host-denied" className="px-5 py-2 text-sm text-ink">
            {told} and leaves it to the page.
        </p>
    );
}

function AppShell({ children }: { readonly children: ReactNode }): ReactNode {
    return (
        <div className="flex min-h-full flex-col bg-bg-primary">
            <header className="flex items-center gap-4 border-b border-line px-5 py-3 text-sm text-ink">
                <span data-testid="host-shell">A host shaped like ores.web</span>
                <nav aria-label="Areas" className="flex items-center gap-1">
                    {MENU.map((item) => (
                        <NavLink
                            key={item.to}
                            to={item.to}
                            end={item.to === '/'}
                            className="rounded-md px-2 py-1 text-xs text-ink-muted aria-[current=page]:text-ink"
                        >
                            {item.name}
                        </NavLink>
                    ))}
                </nav>
            </header>
            <HostDeniedNotice />
            <main className="flex-1">{children}</main>
        </div>
    );
}

function DocumentationArea(): ReactNode {
    const pages = useRoutes(PAGES);
    return (
        <CompassPagesProvider inputs={inputs}>
            <div className="flex items-center border-b border-line px-5 py-2">
                <EnvironmentPicker />
                <LastSync />
            </div>
            <div className="p-5">{pages}</div>
        </CompassPagesProvider>
    );
}

function ConnectedApp(): ReactNode {
    return (
        <Routes>
            <Route
                path="/"
                element={
                    <AppShell>
                        <p className="p-5">Home</p>
                    </AppShell>
                }
            />
            <Route
                path={`${MOUNT}/*`}
                element={
                    <AppShell>
                        <DocumentationArea />
                    </AppShell>
                }
            />
        </Routes>
    );
}

const router = createBrowserRouter([{ path: '*', element: <ConnectedApp /> }]);

const container = document.getElementById('root');
if (container === null) {
    throw new Error('missing #root element');
}

createRoot(container).render(
    <StrictMode>
        <QueryClientProvider client={new QueryClient()}>
            <RouterProvider router={router} />
        </QueryClientProvider>
    </StrictMode>,
);
