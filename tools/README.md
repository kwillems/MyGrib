# Offline maps

Select **Offline world** for worldwide context. MyGrib uses the bundled
Dutch detail map wherever the visible area intersects its footprint at a
view width of at most 6° longitude and height of at most 5° latitude.
The overview stays visible beyond the footprint and when the regional
package is missing or fails verification. **Offline NL** still selects the
Dutch extract directly. Neither mode requests tiles. Unsupported views
fall back to Classic. The maps are not for navigation.

## Regional detail

Register trusted regional OSM packages in `src/OfflineNL.cpp` with a
`Package` (file, block count, checksum offset, digest and dated label)
and a `Region` (package, maximum spans, closed longitude/latitude outline).
Use the same encoding and layer conventions as the Netherlands index.
Check the coverage against any artificial sea closures before enabling a
region. Later entries draw over earlier entries where footprints overlap.
Update the data notices and add tests for the interior and both sides of
each boundary. No files are discovered or downloaded automatically.

The Dutch footprint in `src/NetherlandsCoverage.h` comes from
[Geofabrik](https://download.geofabrik.de/europe/netherlands.poly).
It was inset by 0.001° with mitred joins, simplified at 0.0009° with
topology preservation, clipped at 7.22° E and rounded to five decimals.
It describes extract coverage and is unsuitable for identifying national borders.

Run `ctest --test-dir build-qt6-arm64 -R '^offline_auto$' -V` on Apple Silicon
to check switching, composite rendering and fallback at 1× and 2×.
The standalone benchmarks below measure each source independently.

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
