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

import { defineConfig } from 'vitest/config';
import react from '@vitejs/plugin-react';
import tailwindcss from '@tailwindcss/vite';
import { resolve } from 'node:path';

/**
 * compass.web on its own.
 *
 * compass serve serves the build from share/compass/web, so the build asks
 * compass.http at its own origin. The development server proxies `/v1` to a
 * running compass serve instead, named by COMPASS_HTTP (by default the
 * developer's service on 8433), so both ask the same routes.
 *
 * The logo is the repository's own `assets/images/compass_rose.svg`, taken at
 * build time through the `@compass-images` alias, so the repository keeps one
 * copy of it. The build writes it as a file of its own, never inlined, so the
 * top bar and the page's icon load the same file.
 */
const repository = resolve(import.meta.dirname, '../../../..');
const images = resolve(repository, 'assets/images');

export default defineConfig(() => {
    const compassHttp = process.env['COMPASS_HTTP'] ?? 'http://127.0.0.1:8433';
    return {
        plugins: [react(), tailwindcss()],
        resolve: {
            alias: { '@compass-images': images },
        },
        server: {
            port: Number(process.env['COMPASS_WEB_DEV_PORT'] ?? '5173'),
            strictPort: true,
            fs: { allow: [repository] },
            proxy: {
                // The Host header stays the dev server's, localhost, which a
                // compass serve with no gateway accepts.
                '/v1': { target: compassHttp, changeOrigin: false },
            },
        },
        build: {
            outDir: 'dist',
            sourcemap: true,
            assetsInlineLimit: 0,
        },
        test: {
            include: ['src/**/*.test.ts', 'src/**/*.test.tsx'],
            environment: 'node',
        },
    };
});
