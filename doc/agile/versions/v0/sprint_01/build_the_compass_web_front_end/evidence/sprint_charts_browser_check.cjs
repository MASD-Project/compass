const { chromium } = require('@playwright/test');
const out = process.argv[2];
const base = process.argv[3] ?? 'http://127.0.0.1:8475';
const environment = process.argv[4] ?? 'sprint-charts';
const typo = process.argv[5];
const CHARTS = { velocity: 'Velocity', burnup: 'Burn-up', 'per-day': 'Tasks done each day', 'by-state': 'Tasks by state' };
(async () => {
    const browser = await chromium.launch({ executablePath: '/opt/google/chrome/chrome' });
    const results = [];
    const elsewhere = [];
    const shot = async (name, opts, url, act, ready = '[data-chart="by-state"] svg') => {
        const ctx = await browser.newContext(opts);
        const page = await ctx.newPage();
        page.on('request', (r) => { if (!r.url().startsWith(base) && !r.url().startsWith('data:')) elsewhere.push(r.url()); });
        const errors = [];
        page.on('pageerror', (e) => errors.push(String(e)));
        await page.goto(base + url);
        await page.locator(ready).first().waitFor();
        if (act) await act(page);
        await page.screenshot({ path: `${out}/${name}.png`, fullPage: true });
        const sideways = await page.evaluate(() => document.documentElement.scrollWidth > window.innerWidth);
        results.push(`${name}: charts ${await page.locator('[data-chart]').count()}, story cards ${await page.locator('[data-testid="story-card"]').count()}, page errors ${errors.length}, sideways scroll ${sideways}`);
        await ctx.close();
    };
    const url = `/${environment}/sprint?view=charts`;
    const phone = { viewport: { width: 375, height: 812 }, colorScheme: 'dark', isMobile: true };
    await shot('01_charts_dark', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, url, async (p) => {
        for (const [id, name] of Object.entries(CHARTS)) {
            const named = await p.getByRole('img', { name, exact: true }).count();
            results.push(`chart ${id}: ${named} image named "${name}"`);
        }
        results.push(`buttons with aria-pressed: ${await p.locator('[data-chart] button[aria-pressed]').count()}`);
        results.push(`native titles: ${await p.locator('[data-chart] svg title').count()}`);
    });
    await shot('02_charts_hover', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, url, async (p) => {
        await p.locator('[data-chart="burnup"] rect.cursor-crosshair').last().hover();
        results.push('tooltip: ' + (await p.getByRole('tooltip').textContent()));
    });
    await shot('03_disagreements_open', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, url, async (p) => {
        await p.getByTestId('chart-disagreements').locator('summary').click();
    });
    await shot('04_table', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, url, async (p) => {
        await p.locator('[data-chart="velocity"]').getByRole('button', { name: 'Table' }).click();
    });
    await shot('05_charts_light', { viewport: { width: 1440, height: 1100 }, colorScheme: 'light' }, url, async (p) => {
        await p.evaluate(() => document.documentElement.setAttribute('data-theme', 'light'));
    });
    await shot('06_charts_phone', phone, url);
    await shot('07_phone_tooltips', phone, url, async (p) => {
        for (const id of Object.keys(CHARTS)) {
            for (const which of ['first', 'last']) {
                const card = p.locator(`[data-chart="${id}"]`);
                const mark = card.locator('rect.cursor-crosshair')[which]();
                await mark.scrollIntoViewIfNeeded();
                await mark.hover({ force: true });
                const tip = p.getByRole('tooltip');
                await tip.waitFor();
                const m = await p.evaluate((chart) => {
                    const c = document.querySelector(`[data-chart="${chart}"]`).getBoundingClientRect();
                    const t = document.querySelector('[role="tooltip"]').getBoundingClientRect();
                    return {
                        scrollWidth: document.documentElement.scrollWidth,
                        inside: t.left >= c.left - 0.5 && t.right <= c.right + 0.5,
                    };
                }, id);
                results.push(`${id} ${which} mark at 375 px: scrollWidth ${m.scrollWidth}, tooltip inside its card ${m.inside}`);
            }
        }
        await p.locator('[data-chart="velocity"] rect.cursor-crosshair').last().hover({ force: true });
    });
    if (typo !== undefined) {
        const answer = await fetch(`${base}/v1/${environment}/sprint/charts?sprint=${typo}`);
        const body = await answer.text();
        const charts = JSON.parse(body);
        results.push(`sprint ${typo}: ${body.length} bytes, ${charts.per_day.length} days from ${charts.per_day[0]?.date} to ${charts.per_day.at(-1)?.date}, per_day_truncated ${charts.per_day_truncated}`);
        await shot('08_typo_start', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, `/${environment}/sprint?sprint=${typo}&view=charts`, async (p) => {
            await p.locator('[data-chart="per-day"] svg').waitFor();
            results.push(`per-day note: ${await p.locator('[data-chart="per-day"] p').last().textContent()}`);
            results.push(`burn-up note: ${await p.locator('[data-chart="burnup"] p').last().textContent()}`);
            const labels = await p.locator('[data-chart="per-day"] svg text.fill-ink-faint').allTextContents();
            const days = labels.filter((l) => /^\d\d-\d\d$/.test(l));
            const cut = labels.filter((l) => l.includes('…'));
            results.push(`per-day labels: ${days.length} whole, ${cut.length} cut, first ${days[0]}, last ${days.at(-1)}`);
        });
    }
    const sprint = await (await fetch(`${base}/v1/${environment}/sprint`)).json();
    const dated = sprint.stories.filter((s) => s.story.start_date !== '');
    const doneDated = sprint.stories.filter((s) => s.story.state === 'DONE' && s.story.start_date !== '' && s.story.end_date !== '');
    results.push(`GET /sprint: ${sprint.stories.length} stories, ${dated.length} with a start date, ${doneDated.length} DONE with both dates`);
    await shot('09_board', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, `/${environment}/sprint`, null, '[data-testid="story-card"]');
    results.push(`requests off origin: ${elsewhere.length}`);
    console.log(results.join('\n'));
    await browser.close();
})();
