**English** · [Nederlands](README.nl.md)

# MyGrib

MyGrib is an open-source desktop viewer for GRIB weather forecasts. Open a
forecast file, explore how conditions change across a region and compare
wind, gusts and waves at a specific location.

> **Use at your own risk.** MyGrib is a weather forecast viewer. It is not
> intended for navigation. Forecast data and the way MyGrib displays wind,
> waves and currents may be incomplete, outdated or incorrect. Never rely
> solely on MyGrib. Consult up-to-date official nautical charts, notices to
> mariners and weather warnings. Always keep a proper lookout. The author is
> not liable for damage or accidents resulting from the use of MyGrib.

[Download MyGrib 1.0.0-beta.2 (DMG, 56 MB)](https://github.com/kwillems/MyGrib/releases/download/v1.0.0-beta.2/MyGrib-1.0.0-beta.2-arm64.dmg) · [Source and checksums](https://github.com/kwillems/MyGrib/releases/tag/v1.0.0-beta.2)

| Light | Dark |
| --- | --- |
| [![Maritime wind map of the Wadden Sea in light mode](docs/screenshots/map-light-en.png)](docs/screenshots/map-light-en.png) | [![Maritime wind map of the Wadden Sea in dark mode](docs/screenshots/map-dark-en.png)](docs/screenshots/map-dark-en.png) |
| [![Forecast table with wind and gusts in light mode](docs/screenshots/table-light-en.png)](docs/screenshots/table-light-en.png) | [![Forecast table with wind and gusts in dark mode](docs/screenshots/table-dark-en.png)](docs/screenshots/table-dark-en.png) |

*These Linux screenshots show the Maritime map and forecast table with simulated weather data. Click any image to view it at full size.*

## Why this fork exists

[kwillems](https://github.com/kwillems) started this fork to get XyGrib
running on an Apple Silicon Mac after the installer stalled while requesting
administrator privileges. Later changes to the map and forecast table
made wind and wave forecasts easier to read.

For sailors, two questions often go together. What weather is approaching
from across the water or over land? When will it reach a particular spot?
This fork connects the regional map and the forecast table so you can move
between those questions without losing track of the forecast time.

This independent fork is based on
[OpenGribs XyGrib](https://github.com/opengribs/XyGrib), which grew out of
zyGrib 8.0.1. The original contributors are credited in [AUTHORS.md](AUTHORS.md).

## What this fork adds

### Map and timeline

- Switch between wind, waves, temperature and precipitation from the
  toolbar. The available layers depend on the open GRIB file.
- Drag the full-width timeline to update the map as you move forward or
  backward. Larger day and time labels make forecast steps easier to read.
- Follow weather over both land and water. Thin coastlines, subtle shadows
  on the water side, revised wind barbs and clearer place labels help you
  locate a forecast near islands, lakes and harbours.
- Choose Light, Dark or Automatic in the upper-right corner of the map.
  The main window and map change together. The legend follows the same
  wind scale as the map.

### Map style and projection

*Offline maps, the new default projection and greyed-out menu options are not yet in the 1.0.0-beta.2 download.*

Choose a map style below the theme selector in the upper right.
The **Earth** menu greys out options that do not apply to the selected map.
MyGrib remembers your choices when you switch back.

| Map style | Available options |
| --- | --- |
| Classic | **Map quality** and **Rivers**. Resolutions 4 (200 m) and 5 (100 m) require the [optional coastline files](INSTALL.md#apple-silicon). |
| Maritime | **Built-up areas** and **Maritime layers**. The level of detail changes as you zoom. |
| Offline world | World overview with automatic Dutch detail as you zoom in. |
| Offline NL | Select the Dutch detail map directly. |

Choose **Offline world** and zoom in on the IJsselmeer. Look for **Offline NL**
and **Auto** in the bottom left when the local detail map is in use. Outside
its coverage and when zooming out, MyGrib shows the Natural Earth overview.
Both maps are bundled and work without an internet connection.
**Earth → Simplify outlines** also applies to automatic regional detail.
The offline maps are experimental and unsuitable for navigation.

Use **Earth → Projection** to choose how MyGrib displays the Earth on
screen. **Mercator** is the default for all map styles. MyGrib keeps any
previously saved choice. Other options are **Miller**, **Central Cylindric**,
**Equal cylindric** (Plate Carrée) and **Classic (ZyGrib)**. The last of
these also works on the Maritime map.

When you change projections, the map and weather layer change shape together.
Wind, wave and current arrows adjust to the local map scale. The values and
grid resolution in the GRIB file stay the same.

### Maritime map preview

The Maritime vector map uses data from [OpenFreeMap](https://openfreemap.org/).
Select **ⓘ** at the bottom left for map sources and licences. After five seconds
the credit shrinks to OpenMapTiles.org and any layer notices. Exported images
retain the full attribution.

Use the scroll wheel to zoom around the pointer. In **Earth**, toggle
**Built-up areas** and **Coastal shadow** independently.

| Light | Dark |
| --- | --- |
| [![Baai van Van Eesteren near Lelystad without a GRIB file (light)](docs/screenshots/base-light-en.png)](docs/screenshots/base-light-en.png) | [![Baai van Van Eesteren near Lelystad without a GRIB file (dark)](docs/screenshots/base-dark-en.png)](docs/screenshots/base-dark-en.png) |

*Baai van Van Eesteren near Lelystad with built-up areas visible and no GRIB file loaded.*

Under **Earth → Maritime layers**, enable OpenSeaMap seamarks or the Rijkswaterstaat layer
for the IJsselmeer area. Zoom in for details. Hide forecast colours to see
the bed layer and consult its online legend. Bed elevation relative to NAP
(2022) does not give current water depth. Never use these maps for navigation.

Tile providers receive your IP address and the requested map areas.
**Cached maps only** prevents new tile requests. Recently viewed tiles are
cached per zoom level. Missing base tiles and unsupported views fall back to
the default **Classic** map, which works without online map services.

### Wind on the map

Open a GRIB file containing wind data and choose **Earth → Wind style**.

| Style | What you see |
| --- | --- |
| Refined classic | Traditional wind barbs. A short stroke represents 5 knots, a long stroke 10 and a pennant 50. |
| Modern maritime | Compact barbs with an arrowhead pointing in the direction the wind is blowing. |
| Dynamic | Moving particles with fading trails that follow the local wind direction. |

The animation shows the wind field at the selected forecast time. Drag the
timeline to see how the forecast changes. Particle speed has no effect on
the wind values in the map or forecast table.

Use **Earth → Wind style → Settings** to preview changes on the map.
Choose **OK** to save them or **Cancel** to revert. **Restore defaults**
sets density and trail length to normal, motion speed to 100%, transparency
to 0% and the target frame rate to 60 fps. Classic barbs are off by default
during animation. You can overlay them or lower the target to 30 fps.

### Forecast table

- Read the table and chart against a single time marker. Use the left and
  right arrow keys to step through the forecast or let the table follow
  the map timeline.
- Compare wind and gusts on a labelled chart. Set thresholds for gusts
  and wave height to highlight periods of interest.
- Choose Sailing, Sea, General or Personal. Select and reorder rows for
  each profile, then export the displayed order to CSV or PDF.
- Choose **Rows** to show directions. **Wind from** and **Waves from**
  indicate where the wind and waves come from. **Current to** indicates
  where the water is flowing.
- Set units, time zone and the daily almanac. The table has its own theme
  selector and uses the same wind colour scale as the map in matching
  themes. The classic table remains available.

### Map performance and Metal

When you move the timeline, MyGrib reuses fixed layers such as coastlines
and place names. On macOS, **Options** provides separate experimental Metal
controls for wind particles (on by default), wind colours and coastal
shadows (both off by default).

### Building and testing

- The application now uses Qt 6 and C++17. A native arm64 build and DMG
  packaging scripts support Apple Silicon Macs. The packaging script
  checks the mounted app and its bundled libraries and resources.
- Automated tests cover GRIB1 and GRIB2 startup, version reporting and
  ordering, forecast units and profiles, and main window interactions
  including timeline dragging. They also check arrow directions in all
  five projections. On Macs with Metal, the wind test compares GPU and
  CPU wind colours for each projection.
- The macOS workflow pairs the disk image with source from the same
  commit. See [source for binary releases](#source-for-binary-releases).

### Downloading GRIB files in the development version

Choose **File → Download GRIB files…** (⌘D on Mac). MyGrib uses your current
view or an existing map selection. Use **Find place…** to search for another
location. Choose **Draw area** and drag from corner to corner on the preview
map. You can also drag the blue corners.

In **Simple**, choose the model and, for ICON-D2 via DWD or Open-Meteo, the profile,
forecast length and interval. **Advanced** also shows coordinates, the
download source or fixed region and detailed options. Switching views
keeps your choices. Use **Save area…** to name the area for later use.

The blue outline shows your selection. In **Advanced**, **Fit area** shows
the file boundary as a dashed line when the two areas overlap. For HARMONIE via Euros Zeilen, MyGrib suggests
the smallest of eight regions covering your area. Select **HARMONIE** and choose
**Entire model domain** at the bottom left of the map in either view.

MyGrib automatically retries a temporary connection failure up to twice.
For ICON-D2 via DWD, completed parts are kept during the download.
Choose **Retry** to continue with the failed part. HARMONIE and OpenSkiron
each provide one file, which restarts from the beginning on retry.
**Cancel** also stops the wait and discards temporary data.

After saving, the status bar shows the source, elapsed time and received MB
for 30 seconds. Timing starts at the first request and includes processing
and retries until the data is ready to save. The byte count includes response
bodies, model metadata and repeated data. File size and network usage may
differ. MyGrib requests up to four Open-Meteo ranges at a time.

Choose **EWAM · Waves** for significant wave height, mean period (TM10)
and the direction waves come **from**. Arrows point where waves travel.
In the forecast table, enable **Rows → Marine → Waves from** if needed.
The [DWD EWAM grid](https://opendata.dwd.de/weather/maritime/wave_models/ewam/grib/)
extends from 10.5° W to 42° E and 30° to 66° N. Only modelled sea points
have values. Choose 12, 24, 36 or 48 hours from the model start at 1- or
3-hour intervals. MyGrib downloads the full fields and crops them locally.
Expect about 13 MB for 24 hours at hourly intervals.

With **ICON-D2** via DWD or Open-Meteo, select **Include EWAM waves** to save
both models in one GRIB2 file. They retain their own grids and share forecast
times, even when the runs start at different times. MyGrib checks the 00 and
12 UTC EWAM runs up to 18 hours old. If no single run covers all requested
times, the download stops. You can try again without waves.

Choose an **ICON-D2** download source for the Netherlands and surrounding area.

- **DWD** retrieves the latest complete run for your selection, up to 12 hours
  old, from the [German weather service](https://opendata.dwd.de/weather/nwp/v1/m/icon-d2/).
  The defaults are **Sailing, 24 hours, hourly**. Choose 12, 24, 36 or 48 hours
  from the model start at 1- or 3-hour intervals. You can also select individual
  variables.
  - **Compact** includes 10 m wind and gusts.
  - **Sailing** adds mean sea level pressure, 2 m temperature, precipitation
    and total cloud cover.
  - **Extended** adds dew point, relative humidity, CAPE and simulated radar
    reflectivity.

  Gusts show the maximum over the preceding hour even at 3-hour intervals.
  There is no gust value at the model start. Precipitation in mm/h is the
  average over the selected interval.

  The dialog estimates the download size, about 122 MB with the defaults.
  MyGrib saves the Netherlands and surrounding area as a GRIB2 file of about
  16 MB. Each point on the 0.02° grid takes its values from the nearest DWD
  point. Allow for the difference in position, particularly near the coast.
  Install libaec before building to enable this option (`brew install libaec`
  on Mac).
- **Open-Meteo (experimental)** is available under **Advanced → ICON-D2 → Download source**.
  MyGrib remembers your choice in Simple too. DWD remains the default.
  Choose **Compact** or **Sailing**, 12 to 48 hours in 12-hour increments,
  at 1- or 3-hour intervals. Choose DWD for additional fields.
  MyGrib retrieves only the blocks needed for your area from
  [Open-Meteo](https://open-meteo.com/) and the grid coordinates from DWD.
  Each block contains all hours. Reducing the area usually saves more data
  than shortening the forecast. Speed also depends on network latency.
  MyGrib accepts runs up to 12 hours old, rounds bounds outwards and writes
  nearest-neighbour values on a 0.02° GRIB2 grid. Open-Meteo rounds values.
  MyGrib accumulates hourly precipitation for the selected interval.
  If unavailable, switch to DWD manually. DWD data via Open-Meteo is licensed
  under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
  See [installation](INSTALL.md) if this option is missing.
- **OpenSkiron · with EWAM waves** uses the
  [catalog](https://github.com/chartcatalogs/gribcatalog) and
  [OpenSkiron](https://openskiron.org/). MyGrib rejects files whose names
  indicate a run older than 36 hours. If the service is unavailable, you can
  select DWD yourself.

Always check the reference time and forecast validity after opening the file.

Under **Advanced** you can access OpenGribs or request GFS by email via
Saildocs. Use **File → Open** as usual for your own files.

### GRIB files in 1.0.0-beta.2

Choose **File → HARMONIE · Euros Zeilen** for
[KNMI forecasts](https://www.knmidata.nl/open-data/harmonie)
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)) converted by
[Euros Zeilen](https://www.euroszeilen.utwente.nl/weer/grib/).
Choose one of eight regions and optionally select **Wind only**. MyGrib
opens the saved file. Check the forecast reference time before use.

**File → Recent GRIB files** lists the last 15 files you opened. **Forget**
keeps the file on disk. Close the active file before moving it to the Trash.

The [OpenGribs download service](https://github.com/opengribs/XyGrib/issues/326)
reported an outage during testing. Select an area on the map and choose
**File → Request GFS via Saildocs**. Check the coordinates and send the email
yourself. [Saildocs](https://www.saildocs.com/gribinfo) will receive your email
address and selected area. Save the attachment and open it in MyGrib.
The request covers wind and pressure on a 0.5° grid every three hours
through 72 hours.

## Example forecast for the IJsselmeer

Open a forecast covering the IJsselmeer and select **Wind**.
Drag the timeline to see how the wind changes over the lake and the
surrounding land. Right-click a point near your intended route and choose
**Meteotable**. Select **Sailing** and compare the wind and gust curves.
If the file includes wave data, check the wave heights for the same hours.

## Install on Apple Silicon

This beta is ad hoc signed and has not been notarized by Apple.

1. Open the DMG and drag MyGrib to **Applications**.
2. Open MyGrib from **Applications**. If macOS cannot verify the developer, dismiss the alert.
3. If you trust the download, go to **System Settings → Privacy & Security → Open Anyway** and confirm. Do not open the app if macOS reports malware.

Choose **File → HARMONIE · Euros Zeilen** to download a forecast. You can also request GFS data by email via Saildocs.

CircleCI builds and tests the Mac app on `master` and `release/beta-2`. GitHub Actions remains available for manual builds.

## Build and run

See [INSTALL.md](INSTALL.md) for dependencies, Apple Silicon and Linux build
instructions, optional higher-resolution coastlines and DMG packaging.
Build from the same revision as the documentation you are reading.

## License and credits

MyGrib is free software. You may redistribute and modify it under the
**GNU General Public License, version 3 or (at your option) any later version**
(`GPL-3.0-or-later`), as published by the Free Software Foundation.
It comes without any warranty, including merchantability or fitness for a
particular purpose. See the [full GPLv3 text](LICENSE).

Please preserve the original notices, identify and date changes, and provide
corresponding source when distributing binaries under the GPL.
See [authors and contributors](AUTHORS.md) and
[third-party notices](THIRD_PARTY_NOTICES.md) for component-specific terms.

## Source for binary releases

For a published build, use the matching tag or commit from
[GitHub Releases](https://github.com/kwillems/MyGrib/releases).
The macOS workflow pairs its DMG with a source archive from the same commit.
When publishing a release, attach both files and any additional required
dependency sources and notices. See the [release checklist](THIRD_PARTY_NOTICES.md#before-distributing-a-binary).

## Upstream release history

Changes in version 1.2.8
- Chinese translation added. Thanks to 张 树奎

Changes in version 1.2.6
- Macbook touchpad zooming of map issue fixed
- Belgium NMC opendata gribs can now be read by XyGrib
- GFS reflectivity added
- ECMWF ERA5 reanalysis data can now be read
- NOADD GFS Ensemble model can now be read
- Improvements in wave display
- utf-8 characters in file paths should be readable
- Many behind the scenes improvements and bug fixes

Changes in version 1.2.4
- New feature - Arome 0.025 deg regional model has been added covering all of France and neigbouring areas
- Grib grid only shown if there is weather display selected and if zoom factor allows it (no more black out)
- Many code improvements thanks to Didier
- Bug fixes including crashes on closing POI Editor or opening MeteoTable


Changes in version 1.2.2 :
- New feature - Gust color map that can show absolute gust velocity values or relative (delta) values above the wind speed. Absolute gust velocity is the default. This can be changed in the weather options sub-menu.
- Transparency added to lowest color values for Precipitation, CAPE, Reflectivity, Gust (delta) and Snow. This improves the color overlay displays.
- Functionality for viewing non-global model coverage is improved and now zooms on the shaded area.
- Cloud display problems with ICON gribs is fixed.
- Enforcement of minimum area for grib requests is fixed. "Bad Request" errors are no longer returned on very small area requests.
- Several other bugs were fixed and several code stability improvements were included.


Changes in version 1.2.0 :
- Major enhancement to Grib Server and to XyGrib with the addition of large area regional models. These include NAM (CONUS, Central America & Carribean, Pacific & Hawai), ICON-EU and Arpege-EU.
- ECMWF added to global models albeit a limited free public release of the model including some surface and altitude data at 0.5 deg resolution and 24hr temporal resolution.
- Bug fixes
- Many maintenance improvements on stability and speed (Thanks to Didier)


Changes in version 1.1.2 :
- Mainly bug fixes regarding the saving of settings and a few others
- New installer system applied now to Mac OS
- Native menu system now used on Mac OS (Thanks to Theeko)


Changes in version 1.1.1 :
- Build system changed from qmake to cmake (Thanks to Pavel Kalian)
- Major clean up and improvements to code and stability (Thanks to Didier)
- Jpeg2000 compression in Grib files is now working properly. Wave data on the grib server will included this compression soon. (Thanks to Didier)
- Application and data have been separated. The app goes to where application should be installed and static data goes to where applicaiton data needs should be located.
- New installer system for binaries. The installer downloads app and static data from an online repository. Installation includes optional install of high resolution maps. It also installs a maintenance tool that can be used to install updates, add/remove components or uninstall all.


Changes in version 1.1.0 :
- Interactive GRIB downloads is now from the OpenGribs' on-the-fly grib server with
  multiple models to choose from. These include: GFS, ICON and Arpege Global model
  and WW3, GWAM and EWAM wave models.
- Opened the filter logic of accepting only gribs from recognized sources. 
  Now any valid grib file can be read.
- Improvements in the use of alternate parameters for the same result such as
  Total Precipitation and Precipitation Rate.
- A startup check for new versions is now build-in. This can also be performed
  from the help menu group.
- Significant cleaning up of the code
- Hebrew language was added
- Select/Pan toggle (Thanks to Andrew Tseng)


Changes in version 1.0.1 :
- Addition of new meteorological parameter 'Composite Simulated Reflectivity'. This supports visualisation of severe convection
- Inclusion of DWD ICON gribs
- Addition of Grib2 handling for wave data
- Enabling of Gusts at both surface or 10 meters
- Name change of the application to XyGrib
- Inclusion of Norwegian Meteorological Institute and NRK Gribs
- Inclusion of German Hydrographic Office current gribs
- Switchable dark/light skin (in Options menu)
- Help points to Wiki (WIP)

