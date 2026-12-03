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

import { expect, test, type Page } from '@playwright/test';

const HELLO = '5A0C1F3E-2B47-4D8E-9C61-7E3F0A9B2D14';
const STUB = process.env['COMPASS_AGENT_STUB'] ?? '';

async function environmentOf(page: Page): Promise<string> {
    await page.goto('/');
    await expect(page.getByTestId('search-home')).toBeVisible();
    return new URL(page.url()).pathname.split('/')[1] ?? '';
}

async function ask(page: Page, question: string): Promise<void> {
    const box = page.getByRole('textbox', { name: 'Ask the compass agent' });
    await box.fill(question);
    await box.press('Enter');
}

test('the Agent screen names the model and says llama-server is ready', async ({ page }) => {
    const environment = await environmentOf(page);
    await page.goto(`/${environment}/agent`);
    const panel = page.getByTestId('agent-panel');
    await expect(panel.getByTestId('agent-health')).toHaveAttribute('data-health', 'ready');
    await expect(panel.getByTestId('agent-model')).not.toBeEmpty();
    await expect(panel.getByTestId('agent-health-detail')).toHaveCount(0);
});

test('the sessions panel makes, switches and deletes conversations', async ({ page }) => {
    const environment = await environmentOf(page);
    await page.goto(`/${environment}/agent`);
    const panel = page.getByTestId('agent-sessions');
    await expect(panel.getByTestId('agent-sessions-empty')).toBeVisible();

    await panel.getByTestId('agent-session-new').click();
    await expect(page).toHaveURL(new RegExp(`/${environment}/agent\\?session=\\d+$`));
    const rows = panel.getByTestId('agent-session');
    await expect(rows).toHaveCount(1);
    await expect(rows.first()).toHaveAttribute('data-selected', '');

    await panel.getByTestId('agent-session-new').click();
    await expect(rows).toHaveCount(2);
    await expect(rows.first()).toHaveAttribute('data-selected', '');

    await rows.last().click();
    await expect(rows.last()).toHaveAttribute('data-selected', '');
    await expect(rows.first()).not.toHaveAttribute('data-selected');

    page.on('dialog', (dialog) => void dialog.accept());
    await panel.getByTestId('agent-session-delete').click();
    await expect(page).toHaveURL(`/${environment}/agent`);
    await expect(rows).toHaveCount(1);
});

test('an answer streams with its citations, and a citation opens the document at its heading', async ({
    page,
    request,
}) => {
    const environment = await environmentOf(page);
    await page.goto(`/${environment}/agent`);
    await ask(page, "What does the lighthouse keeper's log record?");

    const turn = page.getByTestId('agent-turn').last();
    await expect(turn.getByTestId('agent-status')).toContainText(/Reading \d+ sections? · /);
    await expect(turn.getByTestId('agent-answer')).toContainText(
        "The lighthouse keeper's log records the weather",
    );
    await expect(turn.getByTestId('agent-status')).toContainText('Answered in');
    await expect(page).toHaveURL(new RegExp(`/${environment}/agent\\?session=\\d+$`));

    const thinking = turn.getByTestId('agent-thinking');
    await expect(thinking).toBeVisible();
    await expect(thinking.locator('summary')).toContainText(/Thought for .* s/);
    await expect(thinking).not.toHaveAttribute('open');
    await thinking.locator('summary').click();
    await expect(thinking.getByTestId('agent-thought')).toContainText(
        'I look for the lighthouse keeper.',
    );

    const context = page.getByTestId('agent-context');
    await expect(context.getByTestId('agent-context-window')).toContainText('token window');
    await expect(context.getByTestId('agent-context-last')).toContainText('Last answer used');
    await expect(context.getByTestId('agent-context-detail')).toContainText('reasoning included');
    await expect(context.getByTestId('agent-context-history')).toContainText('History kept');

    const asked = await (await request.get(`${STUB}/__last`)).json();
    expect(JSON.stringify(asked)).toContain("the lighthouse keeper's log records the weather");

    const answer = turn.getByTestId('agent-answer');
    await expect(answer.locator('[data-testid="cite"][data-state="dropped"]')).toHaveText('7');
    await expect(answer.locator('[data-testid="cite"][data-state="dropped"]')).toHaveAttribute(
        'title',
        'No passage 7 was given to the model, so this citation points nowhere.',
    );
    const sources = turn.getByTestId('agent-source');
    await expect(sources).toHaveCount(1);
    await expect(sources.first()).toContainText('Hello');
    await expect(sources.first()).toContainText('Knowledge');
    await expect(sources.first()).toContainText('The log');
    await expect(sources.first()).toContainText('doc/hello.org');
    await expect(turn.getByTestId('agent-times')).toContainText('first token after');

    await answer.locator('a[data-testid="cite"]', { hasText: '1' }).click();
    await expect(page).toHaveURL(new RegExp(`/docs/${HELLO}#the-log$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Hello');
    await expect(page.locator('#the-log')).toHaveAttribute('data-landed', '');

    await page.goBack();
    await expect(page.getByTestId('agent-turn')).toHaveCount(1);
    await ask(page, 'zebra quasar');
    const second = page.getByTestId('agent-turn').last();
    await expect(second.getByTestId('agent-status')).toContainText(
        'No document matched; asking the model anyway · ',
    );
    await expect(second.getByTestId('agent-answer')).toContainText('No compass document matched');
    await expect(second.getByTestId('agent-no-sources')).toBeVisible();
    await expect(second.locator('[data-testid="cite"]')).toHaveCount(0);
    await expect(page.getByTestId('agent-turn')).toHaveCount(2);
    await expect(page.getByTestId('agent-turn').first()).toContainText(
        "What does the lighthouse keeper's log record?",
    );

    const with_history = await (await request.get(`${STUB}/__last`)).json();
    const messages = with_history.messages as { role: string; content: string }[];
    const first = messages.find(
        (m) => m.role === 'user' && m.content === "What does the lighthouse keeper's log record?",
    );
    expect(first).toBeDefined();
    expect(
        messages.some((m) => m.role === 'assistant' && m.content.includes('[cited earlier]')),
    ).toBe(true);
});

test('a reload restores the conversation, and deleting it removes it', async ({ page }) => {
    const environment = await environmentOf(page);
    await page.goto(`/${environment}/agent`);
    await ask(page, "What does the lighthouse keeper's log record?");
    const turn = page.getByTestId('agent-turn').last();
    await expect(turn.getByTestId('agent-status')).toContainText('Answered in');
    const saved = page.url();
    expect(saved).toMatch(/\?session=\d+$/);

    await page.reload();
    const restored = page.getByTestId('agent-turn').last();
    await expect(restored.getByTestId('agent-answer')).toContainText(
        "The lighthouse keeper's log records the weather",
    );
    await expect(restored.getByTestId('agent-source')).toHaveCount(1);
    await expect(restored.getByTestId('agent-times')).toContainText('first token after');
    await expect(restored.getByTestId('agent-thinking').locator('summary')).toContainText(
        /Thought for .* s/,
    );

    page.on('dialog', (dialog) => void dialog.accept());
    await page.getByRole('button', { name: 'Delete conversation' }).click();
    await expect(page).toHaveURL(`/${environment}/agent`);
    await expect(page.getByTestId('agent-turn')).toHaveCount(0);

    await page.reload();
    await expect(page.getByTestId('agent-turn')).toHaveCount(0);
});

test('an abandoned answer restores as stopped with its partial text', async ({ page, request }) => {
    expect((await request.post(`${STUB}/__slow`)).ok()).toBe(true);
    const environment = await environmentOf(page);
    await page.goto(`/${environment}/agent`);
    await ask(page, "What does the lighthouse keeper's log record?");
    const turn = page.getByTestId('agent-turn').last();
    await expect(turn.getByTestId('agent-answer')).toContainText("The lighthouse keeper's log");
    await expect(page).toHaveURL(new RegExp(`/${environment}/agent\\?session=\\d+$`));

    await page.reload();
    const restored = page.getByTestId('agent-turn').last();
    await expect(restored.getByTestId('agent-status')).toContainText('Stopped', {
        timeout: 15_000,
    });
    await expect(restored.getByTestId('agent-answer')).toContainText("The lighthouse keeper's log");
    await expect(restored.getByTestId('agent-failure')).toHaveCount(0);
    expect((await request.post(`${STUB}/__fast`)).ok()).toBe(true);
});

test('the agent beside another screen keeps its conversation as the person moves', async ({
    page,
}) => {
    const environment = await environmentOf(page);
    await page.goto(`/${environment}/search`);
    await page.getByTestId('agent-toggle').click();
    const side = page.getByTestId('agent-side');
    await expect(side.getByTestId('agent-health')).toHaveAttribute('data-health', 'ready');
    await ask(page, "What does the lighthouse keeper's log record?");
    await expect(side.getByTestId('agent-status')).toContainText('Answered in');

    await page
        .getByRole('navigation', { name: 'Main' })
        .getByRole('link', { name: 'Documents' })
        .click();
    await expect(page).toHaveURL(`/${environment}/documents`);
    await expect(side.getByTestId('agent-turn')).toHaveCount(1);
    await expect(side.getByTestId('agent-answer')).toContainText("The lighthouse keeper's log");

    await side
        .getByTestId('agent-answer')
        .locator('a[data-testid="cite"]', { hasText: '1' })
        .click();
    await expect(page).toHaveURL(new RegExp(`/docs/${HELLO}#the-log$`));
    await expect(page.getByRole('heading', { level: 1 })).toHaveText('Hello');
    await expect(side.getByTestId('agent-turn')).toHaveCount(1);

    await side.getByRole('button', { name: 'Close the compass agent' }).click();
    await expect(side).toHaveCount(0);
    await page.getByTestId('agent-toggle').click();
    await expect(page.getByTestId('agent-side').getByTestId('agent-turn')).toHaveCount(1);
});

test('with llama-server gone, the panel says how to start it and a question says it failed', async ({
    page,
    request,
}) => {
    expect((await request.post(`${STUB}/__quit`)).ok()).toBe(true);
    const environment = await environmentOf(page);
    await page.goto(`/${environment}/agent`);
    const panel = page.getByTestId('agent-panel');
    await expect(panel.getByTestId('agent-health')).toHaveAttribute('data-health', 'not_running');
    await expect(panel.getByTestId('agent-health-detail')).toContainText(
        'llama-server is not running at',
    );
    await expect(panel.getByTestId('agent-start')).toContainText('llama-server');

    await ask(page, "What does the lighthouse keeper's log record?");
    const failure = page.getByTestId('agent-turn').last().getByTestId('agent-failure');
    await expect(failure).toBeVisible();
    await expect(failure).toContainText('llama-server');
});
