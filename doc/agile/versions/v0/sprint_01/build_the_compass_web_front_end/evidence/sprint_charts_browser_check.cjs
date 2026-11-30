const { chromium } = require('@playwright/test');
const out = process.argv[2];
const base = process.argv[3] ?? "http://127.0.0.1:8475";
(async () => {
    const browser = await chromium.launch({ executablePath: '/opt/google/chrome/chrome' });
    const results = [];
    const elsewhere = [];
    const shot = async (name, opts, url, act) => {
        const ctx = await browser.newContext(opts);
        const page = await ctx.newPage();
        page.on('request', (r) => { if (!r.url().startsWith(base) && !r.url().startsWith('data:')) elsewhere.push(r.url()); });
        const errors = [];
        page.on('pageerror', (e) => errors.push(String(e)));
        await page.goto(base + url);
        await page.locator('[data-chart="by-state"] svg').waitFor();
        if (act) await act(page);
        await page.screenshot({ path: `${out}/${name}.png`, fullPage: true });
        const sideways = await page.evaluate(() => document.documentElement.scrollWidth > window.innerWidth);
        results.push(`${name}: charts ${await page.locator('[data-chart]').count()}, page errors ${errors.length}, sideways scroll ${sideways}`);
        await ctx.close();
    };
    const url = `/${process.argv[4] ?? 'sprint-charts'}/sprint?view=charts`;
    await shot('01_charts_dark', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, url);
    await shot('02_charts_hover', { viewport: { width: 1440, height: 1100 }, colorScheme: 'dark' }, url, async (p) => {
        await p.locator('[data-chart="burnup"] rect.cursor-crosshair').nth(20).hover();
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
    await shot('06_charts_phone', { viewport: { width: 375, height: 812 }, colorScheme: 'dark', isMobile: true }, url);
    results.push(`requests off origin: ${elsewhere.length}`);
    console.log(results.join('\n'));
    await browser.close();
})();
