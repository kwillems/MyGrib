#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
app="$PWD/build-qt6-arm64/src/MyGrib.app/Contents/MacOS/MyGrib"
test -x "$app" || { echo "Run ./mac-arm64.sh first"; exit 1; }
mkdir -p lokaal
folder=$(mktemp -d "$PWD/lokaal/kaarten.XXXXXX")
cp tools/compare-maps.html "$folder/index.html"
cd "$folder"
"$app" --benchmark-nl --original-contours --save-map-samples 2>&1 | tee origineel.txt
"$app" --benchmark-nl --save-map-samples 2>&1 | tee vereenvoudigd.txt
"$app" --benchmark-world --save-map-samples 2>&1 | tee wereld.txt
echo "$folder"
open "$folder/index.html"
