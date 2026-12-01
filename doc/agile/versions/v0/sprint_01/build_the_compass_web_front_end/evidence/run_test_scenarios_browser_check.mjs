#!/usr/bin/env node
/*
 * Drives compass.web's Testing screen and a scenario's runner and report in
 * Chrome against a running compass serve of this repository, writing a test
 * run through compass.http's run routes. Point it only at a throwaway
 * database: it records a run.
 *
 * Saves a screenshot of each page it checks under run_test_scenarios/,
 * prints what it saw, one fact a line, and exits 1 on the first that does
 * not hold.
 *
 *   node run_test_scenarios_browser_check.mjs <compass.web directory>
 *        --environment NAME [--base URL] [--chrome PATH]
 */

import { mkdirSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

const { values, positionals } = parseArgs({
  allowPositionals: true,
  options: {
    base: { type: "string", default: "http://127.0.0.1:8485" },
    chrome: { type: "string", default: "/opt/google/chrome/chrome" },
    environment: { type: "string" },
  },
});
if (positionals[0] === undefined || values.environment === undefined) {
  console.error(
    "usage: run_test_scenarios_browser_check.mjs <compass.web directory> --environment NAME [--base URL]",
  );
  process.exit(2);
}
const web = resolve(positionals[0]);
const env = values.environment;
const require = createRequire(`${web}/packages/web/package.json`);
const { chromium } = require("@playwright/test");

const SHOTS = resolve(
  dirname(fileURLToPath(import.meta.url)),
  "run_test_scenarios",
);
mkdirSync(SHOTS, { recursive: true });

const SCENARIO = "93E7F7AC-FAD4-43E2-9974-01E55A26C471";

function check(fact, holds, detail = "") {
  console.log(`${holds ? "ok  " : "FAIL"} ${fact}`);
  if (detail !== "") console.log(`     ${detail}`);
  if (!holds) process.exit(1);
}

const api = async (path) => {
  const r = await fetch(`${values.base}${path}`);
  return { status: r.status, body: await r.json() };
};

const testing = (await api(`/v1/${encodeURIComponent(env)}/testing`)).body;
const listed = testing.stories.flatMap((s) => s.scenarios).map((s) => s.org_id);
check(
  `GET /testing lists the scenario among ${listed.length} of ${testing.sprint.title}`,
  listed.includes(SCENARIO),
);
const before = (
  await api(`/v1/${encodeURIComponent(env)}/scenarios/${SCENARIO}`)
).body;
check(
  "GET /scenarios/{id} answers its story, target and step count",
  before.steps === 6 &&
    before.story_title.endsWith("Build the compass web front end"),
  `${before.steps} steps, target "${before.target}", ${before.runs.length} runs, ${before.state}`,
);

const browser = await chromium.launch({ executablePath: values.chrome });
const context = await browser.newContext({
  viewport: { width: 1400, height: 1000 },
});
const page = await context.newPage();
const sent = [];
page.on("request", (r) => {
  if (r.method() !== "GET")
    sent.push(`${r.method()} ${new URL(r.url()).pathname}`);
});
const shot = (name, options = {}) =>
  page.screenshot({ path: `${SHOTS}/${name}`, ...options });
const saved = () =>
  page
    .getByTestId("runner-saving")
    .filter({ hasText: "Every mark is saved." })
    .waitFor();
const mark = async (label) => {
  await page
    .getByRole("group", { name: "Outcome" })
    .getByRole("button", { name: label, exact: true })
    .click();
  await saved();
};

await page.goto(`${values.base}/${env}/testing`);
await page.getByTestId("testing-story").first().waitFor();
const stories = await page.getByTestId("testing-story").count();
check(
  "the Testing screen draws a section for each story with scenarios",
  stories === testing.stories.filter((s) => s.scenarios.length > 0).length,
  `${stories} stories`,
);
await shot("01_testing.png", { fullPage: true });

await page
  .getByTestId("testing-story")
  .filter({ hasText: "Build the compass web front end" })
  .getByRole("link", { name: "Run a scenario in the browser" })
  .click();
await page
  .getByRole("heading", { level: 1, name: "Run a scenario in the browser" })
  .waitFor();
await shot("02_scenario_start.png");

await page.getByRole("button", { name: /Start a (new )?run/ }).click();
await page.waitForURL(/run=\d+/);
const run = Number(new URL(page.url()).searchParams.get("run"));
check(
  "Start a run opens the runner of a new run",
  run > 0,
  `run ${run}, ${page.url()}`,
);

await mark("Pass");
let refuse = true;
await page.route(`**/v1/${env}/runs/${run}/steps/1`, async (route) => {
  if (!refuse) return route.continue();
  refuse = false;
  return route.fulfill({
    status: 503,
    contentType: "application/json",
    body: JSON.stringify({
      code: "unavailable",
      message: "The database is restarting.",
    }),
  });
});
await page
  .getByRole("group", { name: "Outcome" })
  .getByRole("button", { name: "Pass", exact: true })
  .click();
const failed = page.getByTestId("runner-failed");
await failed.waitFor();
const status = await page.getByTestId("runner-saving").textContent();
check(
  "a refused mark is listed above the steps with Retry, marked on the progress bar, and the run cannot finish",
  (await failed.textContent()).includes("The database is restarting.") &&
    (await page
      .getByRole("button", { name: /^Step 2: .*, not saved$/ })
      .count()) === 1 &&
    status === "1 step is not saved." &&
    (await page
      .getByRole("button", { name: "Finish the run", exact: true })
      .isDisabled()),
  status ?? "",
);
await shot("03a_refused_mark.png");
await failed.getByRole("button", { name: "Retry" }).click();
await saved();
check("Retry saves the refused mark", (await failed.count()) === 0);
await mark("Pass");
await mark("Fail");
const where = await page.getByTestId("runner-where").textContent();
check(
  "a Fail stays on its step",
  where === "Step 4 of 6, 4 marked",
  where ?? "",
);
const note = page.getByRole("textbox", { name: "Note" });
await note.fill("The wick smokes when the lamp is lit.");
await note.blur();
await saved();

await page.getByRole("link", { name: "Report", exact: true }).click();
const midway = page.getByTestId("run-report").getByTestId("report-step");
await midway.nth(5).waitFor();
const reported = await midway.allTextContents();
check(
  "the report, opened from the runner, shows the run's marks and note",
  reported[1].includes("Pass") &&
    reported[3].includes("Fail") &&
    reported[4].includes("Not marked"),
);
await page.getByRole("link", { name: "Steps", exact: true }).click();
await page.getByTestId("runner").waitFor();
const back = await page.getByTestId("runner-where").textContent();
await page.getByRole("button", { name: "Back", exact: true }).click();
check(
  "back on Steps with no reload, the runner keeps every mark and the note",
  back === "Step 5 of 6, 4 marked" &&
    (await note.inputValue()) === "The wick smokes when the lamp is lit.",
  back ?? "",
);

const pageShot = await page.screenshot();
await page.getByTestId("drop-zone").evaluate((zone, base64) => {
  const bytes = Uint8Array.from(atob(base64), (c) => c.charCodeAt(0));
  const data = new DataTransfer();
  data.items.add(new File([bytes], "image.png", { type: "image/png" }));
  zone.dispatchEvent(
    new ClipboardEvent("paste", { clipboardData: data, bubbles: true }),
  );
}, pageShot.toString("base64"));
await page
  .getByTestId("runner-step")
  .getByTestId("screenshot")
  .locator("img")
  .waitFor();
check(
  "a pasted screenshot is attached to the step and drawn under it",
  (await page.getByTestId("runner-step").getByTestId("screenshot").count()) ===
    1,
  `${pageShot.length} bytes pasted`,
);
await shot("03_runner_pasted.png", { fullPage: true });

await page.getByRole("button", { name: "Next", exact: true }).click();
await page.getByTestId("drop-zone").evaluate((zone) => {
  const data = new DataTransfer();
  const gif = Uint8Array.from(
    atob("R0lGODlhAQABAIAAAP///wAAACwAAAAAAQABAAACAkQBADs="),
    (c) => c.charCodeAt(0),
  );
  data.items.add(new File([gif], "dropped.gif", { type: "image/gif" }));
  zone.dispatchEvent(
    new DragEvent("drop", { dataTransfer: data, bubbles: true }),
  );
});
await page
  .getByTestId("runner-step")
  .getByTestId("screenshot")
  .locator("img")
  .waitFor();
check(
  "a dropped image is attached to the next step",
  (await page.getByTestId("runner-step").getByText("dropped.gif").count()) ===
    1,
);

await note.fill("Written before the step is marked.");
await page
  .getByRole("navigation", { name: "Main" })
  .getByRole("link", { name: "Testing" })
  .click();
const leave = page.getByRole("alertdialog", { name: "Unsaved marks" });
await leave.waitFor();
check(
  "leaving with a note that is not saved asks first",
  await leave.isVisible(),
);
await shot("04_leave_guard.png");
await leave.getByRole("button", { name: "Stay" }).click();
check("Stay keeps the run open", page.url().includes(`run=${run}`));
await mark("Pass");
await mark("Pass");
await page.getByRole("button", { name: "Clear", exact: true }).click();
await saved();
const finish = page.getByRole("button", {
  name: "Finish the run",
  exact: true,
});
check("a cleared step leaves the run unfinishable", await finish.isDisabled());
await mark("Pass");
await finish.click();
await page.getByTestId("run-read-only").waitFor();
await page.reload();
await page.getByTestId("run-read-only").waitFor();
check(
  "a finished run reopens read-only, with no drop zone and Retest",
  (await page.getByTestId("drop-zone").count()) === 0 &&
    (await page.getByRole("button", { name: "Retest" }).count()) === 1,
);
await shot("05_finished_read_only.png");

await page.getByRole("link", { name: "Report", exact: true }).click();
await page.getByTestId("run-report").waitFor();
await page
  .getByTestId("run-report")
  .getByTestId("screenshot")
  .first()
  .locator("img")
  .waitFor();
await shot("06_report.png", { fullPage: true });
const [opened] = await Promise.all([
  context.waitForEvent("page"),
  page
    .getByTestId("run-report")
    .getByTestId("screenshot")
    .first()
    .locator("a")
    .click(),
]);
await opened.waitForLoadState();
const openedType = await opened.evaluate(() => document.contentType);
check(
  "clicking a screenshot in the report opens it in a new tab",
  opened.url().startsWith("blob:") && openedType === "image/png",
  `${opened.url()}, ${openedType}`,
);
await opened.close();

const got = (await api(`/v1/${encodeURIComponent(env)}/runs/${run}`)).body;
check(
  "GET /runs/{run} answers the run failed, with its notes and both screenshots",
  got.finished?.outcome === "failed" &&
    got.steps[3].notes === "The wick smokes when the lamp is lit." &&
    got.attachments.length === 2,
  got.attachments
    .map((a) => `step ${a.step_ord} ${a.media_type} ${a.address}`)
    .join("; "),
);
const bytes = (await api(got.attachments[0].address)).body;
check(
  "the attachment route answers the pasted screenshot's bytes",
  Buffer.from(bytes.bytes, "base64").equals(pageShot),
  `${bytes.media_type}, ${Buffer.from(bytes.bytes, "base64").length} bytes`,
);
const r = `/v1/${env}/runs/${run}`;
check(
  "the pages sent only the run routes, in order",
  JSON.stringify(sent) ===
    JSON.stringify([
      `POST /v1/${env}/runs`,
      ...[0, 1, 1, 2, 3, 3].map((s) => `PUT ${r}/steps/${s}`),
      `POST /v1/${env}/attachments`,
      `POST /v1/${env}/attachments`,
      `PUT ${r}/steps/4`,
      `PUT ${r}/steps/5`,
      `DELETE ${r}/steps/5`,
      `PUT ${r}/steps/5`,
      `POST ${r}/finish`,
    ]),
  sent.join(", "),
);

await page.getByRole("link", { name: "Story", exact: true }).click();
await page.getByTestId("work-item").waitFor();
check(
  "the Story tab is the story's document view, with its work item panel",
  (await page.locator("#document-title").textContent()) ===
    "Story: Build the compass web front end",
);
await page.getByRole("link", { name: "Task", exact: true }).click();
await page
  .locator("#document-title", { hasText: "Task: Run test scenarios" })
  .waitFor();
check("the Task tab is the task's document view", true);
await shot("07_task_tab.png");
await page.getByRole("link", { name: "Report", exact: true }).click();
await page.getByTestId("run-report").waitFor();
await page.getByRole("button", { name: "Switch to the dark theme" }).click();
await shot("08_report_dark.png");
await page.setViewportSize({ width: 375, height: 800 });
await page.getByRole("link", { name: "Steps", exact: true }).click();
await page.getByTestId("runner").waitFor();
const wide = await page.evaluate(() => document.documentElement.scrollWidth);
check(
  "the runner fits a phone with no sideways scroll",
  wide <= 375,
  `${wide} px`,
);
await shot("09_runner_phone.png", { fullPage: true });
await page.goto(`${values.base}/${env}/testing`);
await page.getByTestId("testing-story").first().waitFor();
await shot("10_testing_phone.png", { fullPage: true });

await browser.close();
