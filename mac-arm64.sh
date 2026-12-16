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
# Qt restricts component discovery to its own prefix by default. Homebrew
# installs QtSvg separately, so a normal CMAKE_PREFIX_PATH alone can fail.
svg_config="$svg/lib/cmake/Qt6Svg"
if [[ ! -f "$svg_config/Qt6SvgConfig.cmake" ]]; then
    echo "Missing $svg_config/Qt6SvgConfig.cmake. Check brew install qtsvg." >&2
    exit 1
fi
cmake -S . -B build-qt6-arm64 -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DGEN_TRANSLATIONS=OFF \
    -DQt6Svg_DIR="$svg_config" -DQT_ADDITIONAL_PACKAGES_PREFIX_PATH="$svg" \
    -DCMAKE_PREFIX_PATH="$qt;$svg;$prefix"
cmake --build build-qt6-arm64 --parallel 4

app=build-qt6-arm64/src/XyGrib.app
resources="$app/Contents/Resources"
lipo "$app/Contents/MacOS/XyGrib" -verify_arch arm64
mkdir -p "$resources/data"
cp LICENSE "$resources/XyGrib-LICENSE.txt"
cp AUTHORS.md THIRD_PARTY_NOTICES.md "$resources/"
for folder in colors fonts gis img maps tr; do
    ditto "data/$folder" "$resources/data/$folder"
done
cp data/img/xyGrib.icns "$resources/"
test -s "$resources/data/tr/xyGrib_nl.qm"
test -s "$resources/data/maps/gshhs/gshhs_2.rim"
if [[ ${1:-} == --high-res ]]; then
    bash ./mac-maps.sh build-qt6-arm64 "$resources/data/maps/gshhs"
fi
codesign --force --sign - "$app"
codesign --verify --strict "$app"
echo "Built $app"
