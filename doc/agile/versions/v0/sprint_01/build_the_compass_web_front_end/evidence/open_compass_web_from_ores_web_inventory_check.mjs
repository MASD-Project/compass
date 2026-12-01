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
 * Checks that every address the inventory's compass.web page column names is
 * a page of @compass/pages: its path matches compassRoutes() and names a
 * screen the pages have, a view or tab in its query is one the page reads,
 * and linkTo writes the same address for the same place. Takes the
 * inventory's .org file and projects/compass.web, whose pages' dist and
 * react-router it reads, and prints one line per address.
 */
import { readFileSync } from "node:fs";
import { createRequire } from "node:module";
import { join } from "node:path";
import { pathToFileURL } from "node:url";

const [inventory, workspace] = process.argv.slice(2);
const { matchRoutes } = await import(
  pathToFileURL(
    createRequire(join(workspace, "package.json")).resolve("react-router"),
  ).href
);
const dist = (file) =>
  pathToFileURL(join(workspace, "packages/pages/dist", file)).href;
const { compassRoutes, linkTo, SCENARIO_TABS, SCREEN_KEYS } = await import(
  dist("index.js")
).then(async (index) => ({ ...index, ...(await import(dist("client.js"))) }));
const { readSprintPlace } = await import(dist("SprintScreen.js"));

const isPagesAddress = (a) =>
  a === "/" ||
  a.startsWith("/{environment}") ||
  a.startsWith("/docs/") ||
  a.startsWith("?");

const SAMPLE = {
  environment: "compass",
  id: "A-1",
  anchor: "detail",
  run: "7",
};
const rows = readFileSync(inventory, "utf8")
  .split("\n")
  .filter((line) => /^\| \d+ \| (screen|route|link|library) \|/.test(line));
let failures = 0;
let checked = 0;
for (const row of rows) {
  const cells = row.split(" | ");
  const number = cells[0].replace("| ", "");
  const page = cells.at(-1).replace(/ \|$/, "");
  const addresses = [...page.matchAll(/=(\/\S*?|\?\S*?)=(?=[\s.,;:)']|$)/g)]
    .map((m) => m[1])
    .filter(isPagesAddress);
  let last = "";
  for (const written of addresses) {
    const address = written.startsWith("?")
      ? last.split("?")[0] + written
      : written;
    last = address;
    const concrete = address
      .replace(/\{environment\}/g, SAMPLE.environment)
      .replace(/\{id\}/g, SAMPLE.id)
      .replace(/\{anchor\}/g, SAMPLE.anchor)
      .replace(/\{run\}/g, SAMPLE.run);
    const url = new URL(concrete, "http://host");
    const match = matchRoutes(compassRoutes(), url.pathname)?.at(-1);
    const problems = [];
    if (match === undefined) problems.push("no route");
    const screen = match?.params.screen;
    if (screen !== undefined && !SCREEN_KEYS.includes(screen))
      problems.push(`no screen ${screen}`);
    const view = url.searchParams.get("view");
    if (view !== null && readSprintPlace(url.searchParams).view !== view)
      problems.push(`the sprint page reads no view ${view}`);
    const tab = url.searchParams.get("tab");
    if (tab !== null && !SCENARIO_TABS.includes(tab))
      problems.push(`no scenario tab ${tab}`);
    const params = match?.params ?? {};
    const place =
      params.id !== undefined && params.environment !== undefined
        ? url.pathname.includes("/scenarios/")
          ? {
              environment: params.environment,
              screen: "testing",
              scenario: params.id,
              ...(tab === null ? {} : { tab }),
              ...(url.searchParams.get("run") === null
                ? {}
                : { run: Number(url.searchParams.get("run")) }),
            }
          : {
              environment: params.environment,
              screen: "documents",
              document: params.id,
              ...(url.hash === "" ? {} : { anchor: url.hash.slice(1) }),
            }
        : params.screen !== undefined && view === null && url.search === ""
          ? { environment: params.environment, screen: params.screen }
          : undefined;
    if (
      place !== undefined &&
      linkTo(place) !== url.pathname + url.search + url.hash
    )
      problems.push(`linkTo writes ${linkTo(place)}`);
    checked += 1;
    failures += problems.length === 0 ? 0 : 1;
    console.log(
      `${number}\t${address}\t${problems.length === 0 ? "ok" : problems.join("; ")}`,
    );
  }
}
console.log(`${checked} addresses in ${rows.length} rows, ${failures} failing`);
process.exit(failures === 0 ? 0 : 1);
