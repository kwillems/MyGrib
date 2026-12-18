# Third-party notices

This inventory covers the Qt 6 build of the independent XyGrib fork.
The [application license](LICENSE) applies to MyGrib. Individual components
retain their own copyright notices and terms. Paths below refer to the source
tree. In the Mac app, look under `Contents/Resources` for the data and notices.

## Maps, fonts and other resources

* **GSHHS** by Paul Wessel and Walter H. F. Smith. The supplied
  [GSHHS 1.9 documentation](data/maps/gshhs/README.gshhs) states GNU Public
  License and describes the WDB borders and rivers. Cite Wessel and Smith
  (1996), *A global, self-consistent, hierarchical, high-resolution shoreline
  database*, [DOI 10.1029/96EO00290](https://doi.org/10.1029/96EO00290).
* **RANGS** by Rainer Feistel derives from GSHHS. See the supplied
  [RANGS documentation](data/maps/gshhs/README.gshhs.rangs).
  [mac-maps.sh](mac-maps.sh) optionally downloads and verifies the
  [OpenGribs 1.0.0 high-resolution archive](https://opengribs.org/repository/mac/org.opengribs.xygrib.maps/1.0.0data.7z).
  Confirm the terms for the actual RANGS and WDB files and optional archive
  before redistribution. The GSHHS readme alone does not establish all of them.
* **Liberation Fonts** by Ascender Corporation and Steve Matteson, distributed
  by Red Hat. This bundled edition uses GPL version 2 with exceptions.
  Keep [AUTHORS](data/fonts/liberation-fonts/AUTHORS),
  [COPYING](data/fonts/liberation-fonts/COPYING) and
  [License.txt](data/fonts/liberation-fonts/License.txt) with the fonts.
* **Place names, METAR station lists and artwork** in `data/gis` and
  `data/img` were inherited from XyGrib. Their individual origins and
  redistribution terms still need verification.

## Software and projection data

| Component | Origin and license information |
| --- | --- |
| g2clib 1.6.0 | [Bundled GRIB2 decoder](src/g2clib-1.6.0/README) from NCEP. Retain the source notices and verify redistribution terms for this copy. |
| Qt 6 | [Qt licensing](https://doc.qt.io/qt-6/licensing.html). Check the licenses of the actual modules, plugins and embedded third-party code deployed by macdeployqt. Open-source options vary by component and include LGPLv3 and GPLv3. |
| PROJ | [PROJ license](https://proj.org/en/stable/about.html#license). The library uses the MIT license. The DMG includes `proj.db` and `proj.ini` from the installed PROJ version. Review the [database attribution and terms](https://proj.org/en/stable/about.html#license) before distribution. Regional transformation grids are excluded. |
| libaec | [Project](https://github.com/Deutsches-Klimarechenzentrum/libaec), BSD-2-Clause, for optional DWD ICON-D2 downloads. |
| libnova | [Project](https://libnova.sourceforge.net/), GNU LGPL. |
| OpenJPEG | [License](https://github.com/uclouvain/openjpeg/blob/master/LICENSE), BSD-style terms. |
| libpng | [License](https://github.com/pnggroup/libpng/blob/libpng16/LICENSE), libpng terms. |
| zlib and bzip2 | [zlib license](https://zlib.net/zlib_license.html) and [bzip2 license](https://sourceware.org/bzip2/). |

## Before distributing a binary

1. Inspect the final app, including frameworks, plugins, indirect libraries
   and data. Homebrew versions and transitive dependencies vary. Retain the
   actual copyright notices and license texts required by those versions.
2. Resolve the data and decoder questions above or omit components whose
   redistribution rights cannot be established. Include corresponding source
   and any required relinking or installation information for bundled libraries.
3. Publish the exact MyGrib source and build scripts next to the binary.
   Include any additional material required by the applicable licenses.
   The repository archive covers tracked files only. This inventory is not
   a complete license clearance for a particular DMG.

## Optional online maritime layers

These layers are fetched at runtime. The application does not ship a copy of the
online tiles. Requests disclose the visible tile coordinates and client IP to
the selected providers. A local cache is for viewing recently visited areas.

* [OpenFreeMap](https://openfreemap.org/), © [OpenMapTiles](https://openmaptiles.org/),
  data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)
  under the Open Database License (ODbL). MyGrib adapts the
  [OpenMapTiles design](https://github.com/openmaptiles/openmaptiles/blob/master/LICENSE.md)
  under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
* [OpenSeaMap](https://www.openseamap.org/) seamark tiles under
  [CC BY-SA 2.0](https://creativecommons.org/licenses/by-sa/2.0/), based on OpenStreetMap.
* [Rijkswaterstaat](https://geo.rijkswaterstaat.nl/services/ogc/gdr/bodemhoogte_ijsselmeergebied/ows?service=WMS&request=GetCapabilities),
  Algemeen Dieptebestand IJsselmeergebied 2022, bed elevation relative to NAP.

Retain map credits on exports. Review provider terms before redistributing
tiles or derivative datasets. The layers are for orientation only.

## libaec 1.1.8

Copyright 2026 Mathis Rosenhauer, Moritz Hanke, Joerg Behrens, Luis Kornblueh
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Optional Open-Meteo downloads

[Deutscher Wetterdienst](https://opendata.dwd.de/) ICON-D2 data via
[Open-Meteo](https://open-meteo.com/) under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
MyGrib selects an area, resamples the native data by nearest neighbour,
converts units, accumulates hourly precipitation and writes GRIB2.

[OM File Format Core](https://github.com/open-meteo/om-file-format-core-rs/tree/fdf8670c60c31132ab838a804d635c892deec9ae)
is statically linked when Open-Meteo is enabled.

MIT License

Copyright (c) 2026 info@open-meteo.com

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Offline NL (experimental)

The derived database `data/maps/Nederland.idx` contains © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)
and is distributed under the [Open Database Licence 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
Source material comes from the [Geofabrik Netherlands extract](https://download.geofabrik.de/europe/netherlands.html)
downloaded on 18 December 2026. The database includes selected water, coast,
land use, harbour features and place labels, with simplified overview levels.
The sea polygon is closed artificially at the edges of the extract.
The simplified coverage outline in `src/NetherlandsCoverage.h` is derived from
[Geofabrik’s Netherlands polygon](https://download.geofabrik.de/europe/netherlands.poly)
and is included under the same ODbL terms. See [offline map notes](tools/README.md).
Coverage outside the European Netherlands is incomplete. Do not use for navigation.

## Offline world

`data/maps/World.idx` is made with [Natural Earth](https://www.naturalearthdata.com/),
public domain data at 1:10 million scale. It contains land, lakes, urban areas
and populated places. The three levels are clipped to 10-degree cells. This is
a generalised overview, unsuitable for navigation or harbour approaches.
The map does not show all channels, islands or waterways.
