// Writes the licence notice for every package esbuild put into the bundle.
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [meta, out] = process.argv.slice(2);
const inputs = Object.keys(JSON.parse(readFileSync(meta, 'utf8')).inputs);
const names = new Set();
for (const input of inputs) {
    const match = [...input.matchAll(/node_modules\/((?:@[^/]+\/)?[^/]+)/g)].pop();
    if (match) names.add(match[1]);
}
const parts = [
    'uniorg.js bundles the packages below, each under its own licence.',
    'The licence text of each follows its name.',
    '',
];
for (const name of [...names].sort()) {
    const dir = join('node_modules', name);
    const pkg = JSON.parse(readFileSync(join(dir, 'package.json'), 'utf8'));
    const file = readdirSync(dir).find((f) => /^licen[cs]e/i.test(f));
    parts.push('='.repeat(78), `${name} ${pkg.version} (${pkg.license})`, '='.repeat(78));
    parts.push(file ? readFileSync(join(dir, file), 'utf8').trim() : `No licence file; package.json says ${pkg.license}.`, '');
}
writeFileSync(out, parts.join('\n') + '\n');
