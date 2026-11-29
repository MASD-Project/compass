// Opens compass serve's /swagger in headless Chromium with every request to a
// host other than the server's refused, and fails unless the page renders the
// document's tags and asks for nothing beyond the server.
//
// Usage: NODE_PATH=<dir holding playwright> node swagger_offline_check.cjs \
//            http://127.0.0.1:<port> <screenshot.png>
const { chromium } = require('playwright');

(async () => {
    const [base, screenshot] = process.argv.slice(2);
    const server = new URL(base).host;
    const requested = [];
    const refused = [];
    const browser = await chromium.launch();
    const page = await browser.newPage();
    await page.route('**/*', (route) => {
        const url = route.request().url();
        requested.push(url);
        if (new URL(url).host === server)
            return route.continue();
        refused.push(url);
        return route.abort();
    });
    const answer = await page.goto(`${base}/swagger`);
    await page.waitForSelector('.opblock-tag-section', { timeout: 15000 });
    const title = (await page.textContent('.info .title')).trim();
    const tags = await page.$$eval('.opblock-tag-section h3', (hs) =>
        hs.map((h) => h.getAttribute('data-tag')));
    await page.click('.opblock-tag-section h3[data-tag="documents"]');
    await page.waitForSelector('.opblock', { timeout: 15000 });
    const operations = await page.$$eval('.opblock .opblock-summary-path', (ps) =>
        ps.map((p) => p.getAttribute('data-path')));
    await page.screenshot({ path: screenshot, fullPage: true });
    await browser.close();

    console.log(`GET /swagger: ${answer.status()}`);
    console.log(`title: ${title}`);
    console.log(`tags: ${tags.join(', ')}`);
    console.log(`operations under documents: ${operations.length}`);
    console.log(`requests: ${requested.length}`);
    for (const url of requested)
        console.log(`  ${url}`);
    console.log(`requests beyond ${server}: ${refused.length}`);
    for (const url of refused)
        console.log(`  ${url}`);
    process.exit(answer.ok() && tags.length > 0 && operations.length > 0 && refused.length === 0
        ? 0 : 1);
})();
