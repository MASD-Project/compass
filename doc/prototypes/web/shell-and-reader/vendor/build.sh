#!/usr/bin/env bash
# Builds uniorg.js and LICENCES.txt beside this script, in a scratch
# directory outside the repository: build.sh <scratch dir>
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
scratch="${1:?usage: build.sh <scratch dir>}"
mkdir -p "$scratch"
cp "$here/package.json" "$here/entry.js" "$here/licences.mjs" "$scratch/"
cd "$scratch"
npm install --no-audit --no-fund --save-exact
./node_modules/.bin/esbuild entry.js --bundle --format=iife --global-name=uniorg \
    --minify --legal-comments=none --target=es2020 --platform=browser \
    --metafile=meta.json --outfile=uniorg.js
node licences.mjs meta.json LICENCES.txt
cp uniorg.js LICENCES.txt "$here/"
sha256sum "$here/uniorg.js"
