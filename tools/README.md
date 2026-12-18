# Offline maps

Select **Offline NL** for the Dutch extract or **Offline world** for worldwide
context. Neither requires tile requests. The world overview stays generalised
even when zooming in. The renderer falls back to Classic when the view is
unsupported or data are missing. The maps are not for navigation.

## Comparing Dutch contours

On Apple Silicon run `./mac-arm64.sh`, then `./tools/compare-maps.sh`.
The script runs the benchmark on both settings and the world map, saves the
measurements and PNGs in a new directory under `lokaal/`, and opens a local
HTML comparison. No images or measurements are uploaded. Each run uses about
20 MB. The map menu setting for simplified contours is stored independently.
The benchmark ignores that setting and explicitly chooses the mode.

For other builds, from the project root run MyGrib with `--benchmark-nl`,
`--benchmark-nl --original-contours` or `--benchmark-world`. The optional
`--save-map-samples` writes to the current working directory. Existing files
are not replaced. The timers cover background rendering including the margin
reserved for panning. They exclude saving, labels, shadows and weather.
Contour counts compare projected input vertices with those sent to Qt.
Simplification adds work to the projection timer. Thread times overlap.

## Regenerating the world index

Use Python 3, pyshp and Shapely 2. Download the four ZIP files listed in
`make_world.py` from Natural Earth and run
`python3 tools/make_world.py SOURCE_DIRECTORY World.idx`. The last line prints
the index count, checksum-table offset and SHA-256 digest pinned in
`src/OfflineNL.cpp`. Review regenerated content and update those constants
together. Only the matching snapshot is accepted. All coordinates in the
index are little-endian. See THIRD_PARTY_NOTICES.md for provenance.
