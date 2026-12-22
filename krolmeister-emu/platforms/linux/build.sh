#!/bin/sh
# Part of the Krolmeister Project (2019-2026).
#
# Builds the Linux client with GCC (or Clang), CMake and the X11 headers (on Debian and Ubuntu: g++, cmake,
# libx11-dev and libxext-dev). Run on Linux, or under WSL on Windows (tools/build_clients.py linux does so).
#
#   build.sh [VERSION]       the client for players: build-dirs/linux/dist/Krolmeister
#
# The flavor (DD-049) is MONO, both the emulation and NEO, unless KROL_FLAVOR says EMU (emulation alone) or NEO (NEO
# alone); a flavor other than MONO builds in folders of its own, their names ending "-emu" or "-neo".
#
# build-dirs is at the top of the workspace, beside the repository folder: nothing a build makes stays inside the
# repository. (KROL_BUILD_DIR and KROL_DIST_DIR, when set, name a build folder and an output folder of one's own;
# unset, the folders are those above.)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUTSIDE=$(cd "$HERE/../../../.." && pwd)/build-dirs/linux
BUILD=$OUTSIDE/build
DIST=$OUTSIDE/dist
VERSION=${1:-0.0.0}
EMULATION=ON
NEO=ON
case "$KROL_FLAVOR" in
    EMU|emu) NEO=OFF; BUILD=$BUILD-emu; DIST=$DIST-emu ;;
    NEO|neo) EMULATION=OFF; BUILD=$BUILD-neo; DIST=$DIST-neo ;;
esac
[ -n "$KROL_BUILD_DIR" ] && BUILD=$KROL_BUILD_DIR
[ -n "$KROL_DIST_DIR" ] && DIST=$KROL_DIST_DIR
cmake -S "$HERE" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DKROL_VERSION="$VERSION" -DKROL_EMULATION=$EMULATION -DKROL_NEO=$NEO
cmake --build "$BUILD" -- -j"$(nproc 2>/dev/null || echo 4)"
mkdir -p "$DIST"
cp "$BUILD/Krolmeister" "$DIST/Krolmeister"
echo "built: $DIST"
