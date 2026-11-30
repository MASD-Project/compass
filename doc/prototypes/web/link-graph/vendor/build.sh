#!/usr/bin/env bash
# Builds sigma.js and LICENCES.txt beside this script, in a scratch
# directory outside the repository: build.sh <scratch dir>
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
scratch="${1:?usage: build.sh <scratch dir>}"
mkdir -p "$scratch"
cp "$here/package.json" "$here/entry.js" "$here/licences.mjs" "$scratch/"
cd "$scratch"
npm install --no-audit --no-fund --save-exact
./node_modules/.bin/esbuild entry.js --bundle --format=iife --global-name=graphlib \
    --minify --legal-comments=none --target=es2020 --platform=browser \
    --metafile=meta.json --outfile=sigma.js
node licences.mjs meta.json LICENCES.txt
cp sigma.js LICENCES.txt "$here/"
sha256sum "$here/sigma.js"
