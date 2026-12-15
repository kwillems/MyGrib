#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ $(uname -s) != Darwin || $(uname -m) != arm64 ]]; then
    echo "Use a native Apple Silicon terminal on macOS." >&2
    exit 1
fi

qt=$(brew --prefix qtbase)
svg=$(brew --prefix qtsvg)
prefix=$(brew --prefix)
cmake -S . -B build-qt6-arm64 -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DGEN_TRANSLATIONS=OFF \
    -DCMAKE_PREFIX_PATH="$qt;$svg;$prefix"
cmake --build build-qt6-arm64 --parallel 4

app=build-qt6-arm64/src/XyGrib.app
resources="$app/Contents/Resources"
lipo "$app/Contents/MacOS/XyGrib" -verify_arch arm64
mkdir -p "$resources/data"
for folder in colors fonts gis img maps tr; do
    ditto "data/$folder" "$resources/data/$folder"
done
cp data/img/xyGrib.icns "$resources/"
test -s "$resources/data/tr/xyGrib_nl.qm"
test -s "$resources/data/maps/gshhs/gshhs_2.rim"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
echo "Built $app"
