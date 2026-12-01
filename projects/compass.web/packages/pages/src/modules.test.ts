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

import { readdirSync } from 'node:fs';
import { dirname, extname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

const packages = join(dirname(fileURLToPath(import.meta.url)), '..', '..');

function modules(directory: string): string[] {
    return readdirSync(directory, { withFileTypes: true }).flatMap((entry) => {
        const path = join(directory, entry.name);
        if (entry.isDirectory()) return modules(path);
        return /\.(ts|tsx|js|jsx)$/.test(entry.name) ? [path] : [];
    });
}

describe("compass.web's modules", () => {
    // A case-insensitive file system, as macOS's and Windows's are, resolves
    // './Runner.js' to runner.ts when Runner.tsx sits beside it.
    it('never share a name that differs only in case or extension', () => {
        const byName = Map.groupBy(
            readdirSync(packages).flatMap((p) => modules(join(packages, p, 'src'))),
            (path) => path.slice(0, -extname(path).length).toLowerCase(),
        );
        expect([...byName.values()].filter((paths) => paths.length > 1)).toEqual([]);
    });
});
