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

import { createServer } from 'node:http';

const FIRST_TOKEN_MS = 1000;
const BETWEEN_TOKENS_MS = 50;

const CITING = [
    "The lighthouse keeper's log",
    ' records the weather, the ships that passed,',
    ' the oil burnt and the hours the lamp was lit [1].',
    ' It also keeps the tides [7].',
];
const THINKING = ['I look for', ' the lighthouse keeper.'];
const NO_MATCH = [
    'No compass document matched',
    ' the question, so I cannot answer it',
    ' from the documents.',
];

let last = null;
let firstTokenMs = FIRST_TOKEN_MS;
let betweenMs = BETWEEN_TOKENS_MS;

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

function readBody(request) {
    return new Promise((resolve, reject) => {
        const chunks = [];
        request.on('data', (chunk) => chunks.push(chunk));
        request.on('end', () => resolve(Buffer.concat(chunks).toString('utf8')));
        request.on('error', reject);
    });
}

function json(response, status, body) {
    response.writeHead(status, { 'Content-Type': 'application/json' });
    response.end(JSON.stringify(body));
}

const timings = { prompt_n: 120, predicted_n: 12, predicted_per_second: 5.0 };

async function complete(request, response) {
    const text = await readBody(request);
    last = JSON.parse(text);
    const system = (last.messages ?? [])
        .filter((m) => m.role === 'system')
        .map((m) => (typeof m.content === 'string' ? m.content : JSON.stringify(m.content)))
        .join('\n');
    const pieces = /no document matched/i.test(system) ? NO_MATCH : CITING;
    if (last.stream !== true) {
        json(response, 200, {
            choices: [
                {
                    index: 0,
                    message: { role: 'assistant', content: pieces.join('') },
                    finish_reason: 'stop',
                },
            ],
            timings,
        });
        return;
    }
    response.writeHead(200, {
        'Content-Type': 'text/event-stream',
        'Cache-Control': 'no-cache',
        Connection: 'keep-alive',
    });
    const send = (chunk) => response.write(`data: ${JSON.stringify(chunk)}\n\n`);
    await wait(firstTokenMs);
    for (const piece of THINKING) {
        send({
            choices: [{ index: 0, delta: { reasoning_content: piece }, finish_reason: null }],
        });
        await wait(betweenMs);
    }
    for (const piece of pieces) {
        send({ choices: [{ index: 0, delta: { content: piece }, finish_reason: null }] });
        await wait(betweenMs);
    }
    send({ choices: [{ index: 0, delta: {}, finish_reason: 'stop' }], timings });
    send({
        choices: [],
        usage: { prompt_tokens: 668, completion_tokens: 12, total_tokens: 680 },
        timings,
    });
    response.end('data: [DONE]\n\n');
}

const server = createServer((request, response) => {
    const route = `${request.method} ${new URL(request.url, 'http://stub').pathname}`;
    switch (route) {
        case 'POST /v1/chat/completions':
            complete(request, response).catch((error) => {
                json(response, 500, { error: { message: String(error) } });
            });
            return;
        case 'GET /health':
            json(response, 200, { status: 'ok' });
            return;
        case 'GET /__last':
            json(response, 200, last);
            return;
        case 'POST /__slow':
            firstTokenMs = 500;
            betweenMs = 700;
            json(response, 200, { slow: true });
            return;
        case 'POST /__fast':
            firstTokenMs = FIRST_TOKEN_MS;
            betweenMs = BETWEEN_TOKENS_MS;
            json(response, 200, { slow: false });
            return;
        case 'POST /__quit':
            json(response, 200, { quitting: true });
            server.close();
            server.closeAllConnections();
            return;
        default:
            json(response, 404, { error: { message: `no route ${route}` } });
    }
});

server.listen(0, '127.0.0.1', () => {
    console.log(`llama stub on ${server.address().port}`);
});
