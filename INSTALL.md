# Building MyGrib with Qt 6

This branch requires CMake 3.22 or later, C++17 and Qt 6.4 or later.
The earlier XyGrib Qt 5 source remains available at tag `v1.3.0-beta.1`.
For the retired XyGrib packaging scripts, see commit `efbd97a` in the Git history.

## Apple Silicon

Use a native arm64 terminal with Xcode Command Line Tools and Homebrew.
From the root of the checkout, run

```sh
brew install cmake pkgconf libnova libaec openjpeg libpng qtbase qttools qtsvg proj
./mac-arm64.sh
ctest --test-dir build-qt6-arm64 --output-on-failure
open -n build-qt6-arm64/src/MyGrib.app
```

For more detailed coastlines, use `./mac-arm64.sh --high-res`. The first run
downloads the optional OpenGribs map archive (68 MB) into the build directory.
The script verifies its SHA-256 checksum and installs the 200 m and 100 m
levels in the app before signing. Existing map preferences are retained.
Choose Map → Map quality → Resolution 5 and zoom in to see the finest detail.
GRIB resolution is unchanged. Use a fresh build directory for a standard
bundle after a high-resolution build.

The development app uses Homebrew libraries and the checked-in translations.
Its separate build directory preserves the Qt 5 build. Both apps use the same
preferences, so quit one before opening the other.

To create a disk image, run `./mac-dmg.sh`. The script packages a temporary
copy with Qt, projection data and libraries. It verifies the mounted image
before replacing `build-qt6-arm64/MyGrib-1.0.0-beta.2-arm64.dmg`. Keep the working Qt 5
app in Applications until you have tested the new one.

This test build has an ad-hoc signature. It has no Developer ID signature
or Apple notarization. Gatekeeper may block downloaded copies. Before
distribution, review third-party licenses and test on a Mac without Homebrew.

## Linux

On Debian 13, install the build dependencies with

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-tools-dev qt6-l10n-tools qt6-qpa-plugins libpng-dev libopenjp2-7-dev libnova-dev libaec-dev libproj-dev zlib1g-dev libbz2-dev
```

Build and test from the repository root

```sh
cmake -S . -B build-qt6 -DCMAKE_BUILD_TYPE=Release
cmake --build build-qt6 --parallel 4
ctest --test-dir build-qt6 --output-on-failure
./build-qt6/src/MyGrib
```

For installation, use `cmake --install build-qt6 --prefix /your/path`.
Configure with `-DGNU_PACKAGE=ON` for standard GNU directories and set
`CMAKE_INSTALL_PREFIX` at configure time. To use the bundled translations
without Qt Linguist tools, configure with `-DGEN_TRANSLATIONS=OFF`.
The optional `translations_update` target rewrites the source TS files.

## Windows

Use a Qt 6 installation and a matching MinGW C++17 toolchain. Set the
`EXTERNLIBS` environment variable to the root containing `include` and `lib`
for libnova, OpenJPEG, PROJ, bzip2, zlib and libpng. The Windows CMake
configuration looks for MinGW archives such as `libproj.a`. Configure with
`cmake -S . -B build-qt6 -DCMAKE_PREFIX_PATH=<Qt-install-prefix>` and run
`cmake --build build-qt6 --config Release`. Windows packaging has not been
verified for this branch.

## Optional ICON-D2 downloads via Open-Meteo

Install libaec and a current Rust toolchain with Cargo before configuring
a native Linux or Apple Silicon build. On macOS run `brew install libaec rust`.
CMake enables this feature by default when both dependencies are detected.
The first configure downloads a pinned, SHA-256 verified copy of the MIT
OM decoder. Cargo builds it offline. End users do not need Rust.

For an existing build directory, configure with `-DMYGRIB_OPEN_METEO=ON`
to override a cached OFF setting. Use `-DMYGRIB_OPEN_METEO=OFF` to build
without the decoder or avoid the source download.
