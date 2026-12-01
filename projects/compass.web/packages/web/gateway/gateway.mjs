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

import { createServer, request as forward } from 'node:http';
import { readFile } from 'node:fs/promises';
import { extname, join } from 'node:path';

const upstream = new URL(process.env['COMPASS_HTTP'] ?? '');
const secret = process.env['COMPASS_SECRET'] ?? '';
const hostDist = process.env['GATEWAY_HOST_DIST'] ?? '';

const PREFIX = '/api/compass/';
const SESSION = 'ores_session';

const PEOPLE = {
    developer: { subject: 'developer@ores', view: 'team' },
    reader: { subject: 'reader@ores', view: 'knowledge' },
    agent: { subject: 'reader@ores', actor: 'agent:grant-7', view: 'knowledge' },
    archivist: { subject: 'archivist@ores', view: 'archive' },
};

const HEADERS_COMPASS_NEVER_SEES =
    /^(compass-.*|cookie|authorization|host|connection|keep-alive|transfer-encoding)$/i;

const MEDIA = {
    '.html': 'text/html; charset=utf-8',
    '.js': 'text/javascript',
    '.css': 'text/css',
    '.svg': 'image/svg+xml',
    '.map': 'application/json',
};

function refuse(response, status, code, message, headers = {}) {
    response.writeHead(status, { 'Content-Type': 'application/json', ...headers });
    response.end(JSON.stringify({ code, message }));
}

function personOf(request) {
    const cookie = request.headers.cookie ?? '';
    const match = new RegExp(`(?:^|;\\s*)${SESSION}=([a-z]+)`).exec(cookie);
    return match === null ? undefined : PEOPLE[match[1]];
}

function csrfRefusal(request) {
    if (['GET', 'HEAD', 'OPTIONS'].includes(request.method ?? 'GET')) return undefined;
    if ((request.headers['x-ores-request'] ?? '') === '')
        return 'A session request must carry the X-Ores-Request header';
    const origin = (request.headers.origin ?? '').toLowerCase();
    if (origin === '') return 'A session request must carry an Origin';
    if (origin === `http://${(request.headers.host ?? '').toLowerCase()}`) return undefined;
    return 'The Origin does not match this deployment';
}

function toCompass(request, response, person) {
    const headers = {};
    for (const [name, value] of Object.entries(request.headers)) {
        if (!HEADERS_COMPASS_NEVER_SEES.test(name)) headers[name] = value;
    }
    headers['compass-secret'] = secret;
    headers['compass-view'] = person.view;
    headers['compass-subject'] = person.subject;
    if (person.actor !== undefined) headers['compass-actor'] = person.actor;
    const outgoing = forward(
        {
            host: upstream.hostname,
            port: upstream.port,
            method: request.method,
            path: `/${request.url.slice(PREFIX.length)}`,
            headers,
        },
        (answer) => {
            response.writeHead(answer.statusCode ?? 502, answer.headers);
            answer.pipe(response);
        },
    );
    outgoing.on('error', () => {
        if (response.headersSent) {
            response.destroy();
            return;
        }
        refuse(response, 503, 'upstream-unavailable', 'compass is not answering.', {
            'Retry-After': '5',
        });
    });
    request.pipe(outgoing);
}

async function hostPage(response, path) {
    const file = path.startsWith('/assets/')
        ? join(hostDist, path)
        : join(hostDist, 'gateway', 'index.html');
    try {
        const body = await readFile(file);
        response.writeHead(200, {
            'Content-Type': MEDIA[extname(file)] ?? 'application/octet-stream',
        });
        response.end(body);
    } catch {
        refuse(response, 404, 'not_found', `The stand-in has no ${path}.`);
    }
}

const server = createServer((request, response) => {
    const url = new URL(request.url ?? '/', 'http://gateway');
    if (url.pathname === '/sign-in') {
        const as = url.searchParams.get('as') ?? '';
        if (!(as in PEOPLE)) {
            refuse(response, 400, 'invalid', `The stand-in signs in no ${as}.`);
            return;
        }
        response.writeHead(303, {
            'Set-Cookie': `${SESSION}=${as}; Path=/; HttpOnly; SameSite=Strict`,
            Location: '/compass/',
        });
        response.end();
        return;
    }
    if (url.pathname.startsWith(PREFIX)) {
        const person = personOf(request);
        if (person === undefined) {
            refuse(
                response,
                401,
                'not-authenticated',
                'A bearer token or a session cookie is required',
            );
            return;
        }
        const why = csrfRefusal(request);
        if (why !== undefined) {
            refuse(response, 403, 'forbidden', why);
            return;
        }
        toCompass(request, response, person);
        return;
    }
    if (url.pathname === '/compass' || url.pathname.startsWith('/compass/')) {
        void hostPage(response, '/');
        return;
    }
    if (url.pathname.startsWith('/assets/')) {
        void hostPage(response, url.pathname);
        return;
    }
    refuse(response, 404, 'not_found', `The stand-in has no ${url.pathname}.`);
});

server.listen(Number(process.env['GATEWAY_PORT'] ?? 0), '127.0.0.1', () => {
    console.log(`gateway on ${server.address().port}`);
});
