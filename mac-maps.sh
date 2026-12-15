#!/bin/bash
# Add the optional OpenGribs high-resolution coastline levels before signing.
set -euo pipefail
cache=$1
dest=$2
mkdir -p "$cache" "$dest"
tmp=$(mktemp -d "$cache/maps.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
archive="$cache/opengribs-maps-1.0.0.7z"
expected=3f63c8b95b008a51368bbdd5f7bb13061b02f8ee533255f801ec55930fd7fb80
verify() {
    local sum
    sum=$(shasum -a 256 "$1") || return 1
    [[ ${sum%% *} == "$expected" ]]
}
if [[ ! -f "$archive" ]] || ! verify "$archive"; then
    curl -fsSL --retry 2 -o "$tmp/maps.7z" \
        https://opengribs.org/repository/mac/org.opengribs.xygrib.maps/1.0.0data.7z
    verify "$tmp/maps.7z" || { echo "Invalid OpenGribs map checksum" >&2; exit 1; }
    mv "$tmp/maps.7z" "$archive"
fi
(cd "$tmp" && cmake -E tar xf ../opengribs-maps-1.0.0.7z)
for file in gshhs_{0,1}.rim rangs_{0,1}.{cat,cel} wdb_{rivers,borders}_{f,h}.b; do
    test -s "$tmp/data/maps/gshhs/$file"
    cp "$tmp/data/maps/gshhs/$file" "$dest/"
done
