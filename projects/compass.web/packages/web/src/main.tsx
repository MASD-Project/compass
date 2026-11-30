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

import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { RouterProvider, createBrowserRouter } from 'react-router';
import { QueryClient, QueryClientProvider } from '@tanstack/react-query';
import { CompassPagesProvider } from '@compass/pages';
import compassRose from '@compass-images/compass_rose.svg';
import { routes, standalone } from './app.js';
import './styles.css';

const icon = document.createElement('link');
icon.rel = 'icon';
icon.type = 'image/svg+xml';
icon.href = compassRose;
document.head.append(icon);

const queryClient = new QueryClient();
const router = createBrowserRouter(routes());

const container = document.getElementById('root');
if (container === null) {
    throw new Error('missing #root element');
}

createRoot(container).render(
    <StrictMode>
        <QueryClientProvider client={queryClient}>
            <CompassPagesProvider inputs={standalone}>
                <RouterProvider router={router} />
            </CompassPagesProvider>
        </QueryClientProvider>
    </StrictMode>,
);
