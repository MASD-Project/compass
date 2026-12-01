/** -*- mode: js; tab-width: 4; indent-tabs-mode: nil -*-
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

/**
 * Fails when two files differ only in case, as macOS and Windows cannot hold
 * both: two modules of packages/{pages,web}/src that tsc and vite emit to the
 * same name, or two entries of the @compass/pages tarball.
 *
 *   node case_fold_check.mjs <compass.web workspace> <@compass/pages tarball>
 */
import { readdirSync, readFileSync } from 'node:fs';
import { join, relative } from 'node:path';
import { gunzipSync } from 'node:zlib';

const [workspace, tarball] = process.argv.slice(2);

/** Groups of @p names that are one name under case folding. */
function collisions(names, emitted = (name) => name) {
    const byFolded = new Map();
    for (const name of names) {
        const folded = emitted(name).toLowerCase();
        byFolded.set(folded, [...(byFolded.get(folded) ?? []), name]);
    }
    return [...byFolded.values()].filter((group) => group.length > 1);
}

const sources = readdirSync(join(workspace, 'packages'), { withFileTypes: true })
    .filter((entry) => entry.isDirectory())
    .flatMap((entry) =>
        readdirSync(join(workspace, 'packages', entry.name, 'src'), { recursive: true }).map(
            (file) => relative(workspace, join(workspace, 'packages', entry.name, 'src', file)),
        ),
    );
const moduleName = (path) => path.replace(/\.(d\.ts|tsx?|jsx?|mjs|cjs)$/, '.js');

/** The paths of a gzipped ustar archive's entries. */
function tarEntries(path) {
    const tar = gunzipSync(readFileSync(path));
    const field = (offset, length) =>
        tar
            .subarray(offset, offset + length)
            .toString('utf8')
            .replace(/\0.*$/s, '');
    const entries = [];
    for (let at = 0; at + 512 <= tar.length && tar[at] !== 0; ) {
        const prefix = field(at + 345, 155);
        const name = field(at, 100);
        entries.push(prefix === '' ? name : `${prefix}/${name}`);
        const size = parseInt(field(at + 124, 12).trim() || '0', 8);
        at += 512 + Math.ceil(size / 512) * 512;
    }
    return entries;
}

const found = [
    ...collisions(sources, moduleName).map((group) => `sources: ${group.join(' ')}`),
    ...collisions(tarEntries(tarball)).map((group) => `tarball: ${group.join(' ')}`),
];
for (const line of found) console.log(`case_fold_check: ${line}`);
console.log(
    `case_fold_check: ${sources.length} sources and the tarball, ${found.length} names equal under case folding`,
);
process.exit(found.length === 0 ? 0 : 1);
