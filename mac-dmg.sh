#!/bin/bash
# Package a copy of the development build. Never modify the installed app.
set -euo pipefail
trap 'echo "Packaging failed at line $LINENO: $BASH_COMMAND" >&2' ERR
cd "$(dirname "$0")"
[[ $(uname -s) == Darwin && $(uname -m) == arm64 ]] || {
    echo 'Requires an Apple Silicon Mac.' >&2
    exit 1
}
deploy="$(brew --prefix qtbase)/bin/macdeployqt"
if [[ ! -x "$deploy" ]]; then deploy="$(brew --prefix qttools)/bin/macdeployqt"; fi
[[ -x "$deploy" ]] || { echo "Cannot find Qt 6 macdeployqt." >&2; exit 1; }
out="$PWD/build-qt6-arm64"
src="$out/src/MyGrib.app"
[[ -x "$src/Contents/MacOS/MyGrib" ]] || { echo 'Run ./mac-arm64.sh first.' >&2; exit 1; }
stage=$(mktemp -d "$out/package.XXXXXXXX")
mounted=false
cleanup() {
    if $mounted; then hdiutil detach "$stage/mount" || return 1; fi
    rm -rf "$stage"
}
trap cleanup EXIT
mkdir "$stage/image" "$stage/mount"
app="$stage/image/MyGrib.app"
ditto "$src" "$app"
resources="$app/Contents/Resources"
# Projection_libproj.cpp uses WGS84 projection math only. Regional datum
# shift and vertical correction grids are not used by these projections.
proj_data="$(brew --prefix proj)/share/proj"
mkdir "$resources/proj"
for item in proj.db proj.ini; do
    cp -L "$proj_data/$item" "$resources/proj/"
    test -s "$resources/proj/$item"
done
echo "PROJ data on build host and in app (KiB)"
du -sk "$proj_data/" "$resources/proj"
cp LICENSE "$resources/MyGrib-LICENSE.txt"
cp AUTHORS.md THIRD_PARTY_NOTICES.md "$resources/"
svg_lib="$(brew --prefix qtsvg)/lib"
[[ -s "$svg_lib/QtSvg.framework/Versions/A/QtSvg" ]] || {
    echo "Missing QtSvg in $svg_lib. Check brew install qtsvg." >&2
    exit 1
}
"$deploy" "$app" "-libpath=$svg_lib" -always-overwrite -verbose=1
test -s "$app/Contents/Frameworks/QtSvg.framework/Versions/A/QtSvg"
test -s "$app/Contents/PlugIns/platforms/libqcocoa.dylib"
# Qt 6.12 resolves Contents/PlugIns directly and macdeployqt can omit
# qt.conf. Preserve older Qt settings when present, otherwise explicitly
# point Qt to the bundled plugins before signing the staged copy.
if [[ ! -s "$resources/qt.conf" ]]; then
    printf '[Paths]\nPlugins = PlugIns\n' > "$resources/qt.conf"
fi

# macdeployqt can miss indirect @rpath imports such as libbrotlicommon.
# Copy only plain dylib names, dereference Homebrew symlinks, and append
# every new library to the same NUL-delimited work queue for inspection.
prefix=$(brew --prefix)
frameworks="$app/Contents/Frameworks"
bundle_library() {
    local name="$1" source="$2" dest="$frameworks/$1"
    if [[ -f "$dest" ]]; then return; fi
    if [[ ! -f "$source" && "$name" == libbrotli*.dylib ]]; then
        source="$(brew --prefix brotli)/lib/$name"
    fi
    if [[ ! -f "$source" || -L "$dest" ]]; then
        echo "Missing dependency: $binary -> $dep (checked $source)" >&2
        exit 1
    fi
    echo "Bundling $name"
    cp -L "$source" "$dest"
    chmod u+w "$dest"
    install_name_tool -id "@rpath/$name" "$dest"
    printf '%s\0' "$dest" >> "$stage/files"
}

# Check each Mach-O, including Qt plugins that load after startup.
find "$app/Contents" -type f -print0 > "$stage/files"
while IFS= read -r -d '' binary; do
    case "$(file -b "$binary")" in *Mach-O*) ;; *) continue ;; esac
    lipo "$binary" -verify_arch arm64
    # otool -L also lists LC_ID_DYLIB, the library's own install name.
    # Inspect load commands instead, including weak and re-exported links.
    otool -arch arm64 -l "$binary" > "$stage/links"
    awk '
        $1 == "cmd" {
            dependency = ($2 ~ /^LC_(LOAD|LOAD_WEAK|REEXPORT|LOAD_UPWARD|LAZY_LOAD)_DYLIB$/)
            if ($2 == "LC_SEGMENT_64") valid = 1
        }
        dependency && $1 == "name" {
            sub(/^[[:space:]]*name[[:space:]]+/, "")
            sub(/ \(offset [0-9]+\)$/, "")
            print
            dependency = 0
        }
        END { if (!valid) exit 1 }
    ' "$stage/links" > "$stage/deps" || {
        echo "Cannot parse Mach-O load commands: $binary" >&2
        exit 1
    }
    while IFS= read -r dep; do
        case "$dep" in
            /System/Library/*|/usr/lib/*) continue ;;
            @rpath/*/*) target="$frameworks/${dep#@rpath/}" ;;
            @rpath/*.dylib|"$prefix"/opt/*/lib/*.dylib|"$prefix"/Cellar/*/lib/*.dylib|"$prefix"/lib/*.dylib)
                name=${dep##*/}
                target="$frameworks/$name"
                source="$dep"
                if [[ "$dep" == @rpath/* ]]; then source="$prefix/lib/$name"; fi
                bundle_library "$name" "$source"
                # Resolve directly inside this app even when the importing
                # library has a Homebrew-only LC_RPATH.
                chmod u+w "$binary"
                replacement="@executable_path/../Frameworks/$name"
                if [[ "${binary%/*}" == "$frameworks" ]]; then replacement="@loader_path/$name"; fi
                install_name_tool -change "$dep" "$replacement" "$binary"
                ;;
            @rpath/*) target="$app/Contents/Frameworks/${dep#@rpath/}" ;;
            @loader_path/*) target="$(dirname "$binary")/${dep#@loader_path/}" ;;
            @executable_path/*) target="$app/Contents/MacOS/${dep#@executable_path/}" ;;
            *) echo "External dependency: $binary -> $dep" >&2; exit 1 ;;
        esac
        [[ -f "$target" ]] || { echo "Missing dependency: $binary -> $dep" >&2; exit 1; }
    done < "$stage/deps"
done < "$stage/files"

codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"
ln -s /Applications "$stage/image/Applications"
version=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleLongVersionString' "$app/Contents/Info.plist")
[[ "$version" =~ ^[0-9]+[.][0-9]+[.][0-9]+(-beta[.][0-9]+)?$ ]] || {
    echo "Unexpected bundle version: $version" >&2
    exit 1
}
name="MyGrib-$version-arm64.dmg"
echo "Application components (KiB)"
du -sk "$app/Contents/"*
hdiutil create -volname MyGrib -srcfolder "$stage/image" -format UDZO "$stage/$name"
echo "DMG bytes: $(stat -f %z "$stage/$name")"
hdiutil verify "$stage/$name"
hdiutil attach -readonly -nobrowse -mountpoint "$stage/mount" "$stage/$name"
mounted=true
(
    cd "$stage/mount"
    codesign --verify --deep --strict MyGrib.app
    for notice in MyGrib-LICENSE.txt AUTHORS.md THIRD_PARTY_NOTICES.md; do
        test -s "MyGrib.app/Contents/Resources/$notice"
    done
    info=$(./MyGrib.app/Contents/MacOS/MyGrib --version 2>&1)
    echo "$info"
    [[ "$info" == *"MyGrib-$version "* && "$info" == *"Qt 6."*"arm64"* ]] || {
        echo 'Unexpected app version, Qt runtime or architecture.' >&2
        exit 1
    }
    env -i HOME="$HOME" TMPDIR="${TMPDIR:-/tmp}" PATH=/usr/bin:/bin \
        DYLD_PRINT_LIBRARIES=1 ./MyGrib.app/Contents/MacOS/MyGrib --check-bundle \
        2>"$stage/loaded" || { cat "$stage/loaded" >&2; exit 1; }
    if grep -E '/opt/homebrew/|/usr/local/(opt|Cellar)/' "$stage/loaded"; then
        echo 'A Homebrew library was loaded from outside the application.' >&2
        exit 1
    fi
)
mkdir "$stage/Applications" "$stage/home"
ditto "$stage/mount/MyGrib.app" "$stage/Applications/MyGrib.app"
hdiutil detach "$stage/mount"
mounted=false
(
    samples="$PWD/tests"
    cd "$stage/Applications"
    codesign --verify --deep --strict MyGrib.app
    for sample in "$samples"/wind.grib{1,2}; do
        env -i HOME="$stage/home" TMPDIR="${TMPDIR:-/tmp}" PATH=/usr/bin:/bin \
            ./MyGrib.app/Contents/MacOS/MyGrib --check-startup --check-meteotable -Ini:appLanguage=nl "$sample"
    done
)
mv -f "$stage/$name" "$out/$name"
echo "Verified $out/$name"
