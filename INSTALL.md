# XyGrib ver 1.1.1 - Cmake build system

This includes instructions to download sources and build XyGrib yourself. 

There is an option to use pre-build binaries
for all desktops by downloading the appropriate installer for your system. These are found both in
https://gihub.com/opengribs/XyGrib/releases or on https://opengribs.org in the download section.

## Prerequisities

### macOS

- Install [Homebrew](https://brew.sh)
- Install the required packages: `brew install cmake pkgconf libnova openjpeg libpng qt@5 proj`

### Linux

- Install the required libraries
  - Ubuntu (recent editions): `sudo apt-get install build-essential git cmake qt5-default libpng-dev libopenjp2-7-dev libnova-dev libproj-dev zlib1g-dev libbz2-dev`
  - Ubuntu Trusty: `sudo apt-get install build-essential git cmake qt5-default libpng-dev libopenjpeg-dev libnova-dev libproj-dev zlib1g-dev libbz2-dev`
  - Fedora 30:
  	- Build: `sudo dnf install gcc cmake make qt5-devel libpng-devel openjpeg2-devel libnova-devel proj-devel zlib-devel bzip2-devel`
  	- Run: `libnova openjpeg2 qt5-qtbase qt5-qtbase-gui proj`
  - openSUSE Tumbleweed: `sudo zypper install gcc git cmake libqt5-qtbase-devel libpng-devel openjpeg2-devel libnova-devel libproj-devel zlib-devel libbz2-devel`
  - NIXOS: [`nixpkgs` contains a package for XyGrib](https://github.com/NixOS/nixpkgs/tree/master/pkgs/applications/misc/xygrib)
    - To get a a build environment containing all prerequisities run `nix-shell -p xygrib`
    - If you simply want to install it, use `nix-env -i xygrib`

## Build and package
### Options

XyGrib has two CMake options
- GNU_PACKAGE (DEFAULT: OFF)
```
Files will be installed in GNU standard installation directories such as prefix/bin and prefix/share.
Packagers are recommended to test this option.
```
- GEN_TRANSLATION (DEFAULT: ON)
```
Create targets to generate translation files.
Turning this off removes the need for qt-linguist, part of qttools qt5 submodule, during build.
```
### macOS on Apple Silicon

From a native arm64 terminal with the Homebrew dependencies above, run
`./mac-arm64.sh` from the checkout. Open the resulting app with
`open build-arm64/src/XyGrib.app`. It includes maps and translations and
uses Homebrew libraries on this Mac. Keep those dependencies installed.
The script does not install or launch the app. A previously configured
valid data directory still takes precedence.

### Linux

- Get the source
```
git clone https://github.com/opengribs/XyGrib.git
```
- Build
```
git clone https://github.com/opengribs/XyGrib.git
mkdir build
cd build
cmake ..
make
```
- Install
```
cmake -DCMAKE_INSTALL_PREFIX=/wherever ..
sudo make install
```
- Package
 - Debian / Ubuntu (This create 1 deb for the app and 1 deb for the supplementary maps)
```
dpkg-buildpackage -b
```

### Windows

- Get the source
```
git clone https://github.com/opengribs/XyGrib.git
```
- Build
```
git clone https://github.com/opengribs/XyGrib.git
mkdir build
cd build
cmake ..
cmake --build .
```
- Package
 - TBD

### Apple Silicon test disk image

Run `./mac-arm64.sh && ./mac-dmg.sh` from the repository root on Apple
Silicon. The second script works on a temporary copy, bundles Qt and PROJ
data, checks linked libraries and runs the resource test from the mounted
image. It replaces `build-arm64/XyGrib-arm64.dmg` only after successful
verification. The development app remains in place.

Open the DMG and drag XyGrib to Applications. Use a separate folder if an
older copy is already installed. This is an ad-hoc signed test build.
It has no Apple Developer ID or notarization. Gatekeeper may block downloads.
Before public distribution, review third-party licenses, signing and
notarization and test on a clean Mac without Homebrew. The build host
and bundled libraries may limit compatibility with older macOS versions.
