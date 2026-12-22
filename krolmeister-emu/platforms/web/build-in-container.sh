#!/bin/bash
# Part of the Krolmeister Project (2019-2026).
# Builds the WebAssembly side of Krolmeister (DD-019).
#
# Run inside the Emscripten container with the workspace (the folder that holds the repository folder krolmeister)
# mounted at /work:
#
#   docker run --rm -v "<workspace>:/work" emscripten/emsdk:6.0.12 bash /work/krolmeister/krolmeister-emu/platforms/web/build-in-container.sh
#
# Output: build-dirs/web/dist/ at the top of the workspace, the browser client (objects in build-dirs/web/build/).
# With KROL_TEST_TOOLS=1 in the environment (-e KROL_TEST_TOOLS=1; krolmeister-engine/tools/build_test_tools.py web
# does this), the build for tests instead: the test tools for Node (krolassets, kroltouch, krolreplies, krolrun, krollua,
# krolneo) in build-dirs/web/dist-tests/ (objects in build-dirs/web/build-tests/). Nothing the build makes stays inside
# the repository folder.
# With KROL_WEB_SITE=1 (-e KROL_WEB_SITE=1; krolmeister-emu/tools/build_clients.py web-site does this), the player
# for the project's web site instead: the same engines as the browser client (the original games' packages and NEO
# games), the typefaces fetched by the worker as a game opens, the engine's WebAssembly beside a compressed copy
# (make_site_player.py), in build-dirs/web/dist-site/; and within it, in neo/, the NEO player (NEO alone, from which
# the NEO editor's Export page makes a game's own site). Objects in build-dirs/web/build-site/ and build-site-neo/.
# KROL_WEB_OUT, when set, names another folder for that build's output.
# With KROL_WEB_AUTHORING=1 (-e KROL_WEB_AUTHORING=1; krolmeister-emu/tools/build_clients.py web-authoring does this),
# the authoring build the NEO editor opens instead: NEO alone with its authoring aids (KROL_AUTHORING: the editor's
# link to the game playing) and the shell's authoring parts (shell_files.py --authoring), in build-dirs/web/
# dist-authoring/ (objects in build-dirs/web/build-authoring/; KROL_WEB_OUT, when set, names another folder). Every
# other build here is for players: KROL_AUTHORING off, and the shell's authoring parts left out.
#
# Nothing is fetched or sent anywhere by this script.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$(cd "$HERE/../../../.." && pwd)/build-dirs/web"
mkdir -p "$OUT"
cd "$HERE"
if [ "${KROL_WEB_AUTHORING:-}" = "1" ]; then
    AUTHOR_OUT="${KROL_WEB_OUT:-$OUT}"
    mkdir -p "$AUTHOR_OUT/build-authoring"
    emcmake cmake -S . -B "$AUTHOR_OUT/build-authoring" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_EMULATION=OFF -DKROL_NEO=ON \
        -DKROL_AUTHORING=ON > "$AUTHOR_OUT/build-authoring/configure.log" 2>&1 \
        || emcmake cmake -S . -B "$AUTHOR_OUT/build-authoring" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_EMULATION=OFF \
            -DKROL_NEO=ON -DKROL_AUTHORING=ON
    cmake --build "$AUTHOR_OUT/build-authoring" -j "${KROL_JOBS:-$(nproc)}" --target krolweb
    mkdir -p "$AUTHOR_OUT/dist-authoring"
    cp "$AUTHOR_OUT/build-authoring/krolweb.js" "$AUTHOR_OUT/build-authoring/krolweb.wasm" "$AUTHOR_OUT/build-authoring/krolweb.data" "$AUTHOR_OUT/dist-authoring/"
    python3 shell_files.py --authoring "$AUTHOR_OUT/dist-authoring"
    sed -i "s/@KROL_VERSION@/${KROL_VERSION:-(not numbered)} (authoring)/" "$AUTHOR_OUT/dist-authoring/index.html"
    sed -i 's/<html lang="en">/<html lang="en" class="neo">/' "$AUTHOR_OUT/dist-authoring/index.html"
    echo "built: $(ls "$AUTHOR_OUT/dist-authoring" | tr '\n' ' ')"
    exit 0
fi
if [ "${KROL_WEB_SITE:-}" = "1" ]; then
    SITE_OUT="${KROL_WEB_OUT:-$OUT}"
    # The NEO player first, in neo/, so that the site's player names it in its list.
    mkdir -p "$SITE_OUT/build-site-neo"
    emcmake cmake -S . -B "$SITE_OUT/build-site-neo" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_EMULATION=OFF -DKROL_NEO=ON \
        -DKROL_AUTHORING=OFF -DKROL_WEB_FONTS_FETCHED=ON > "$SITE_OUT/build-site-neo/configure.log" 2>&1 \
        || emcmake cmake -S . -B "$SITE_OUT/build-site-neo" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_EMULATION=OFF \
            -DKROL_NEO=ON -DKROL_AUTHORING=OFF -DKROL_WEB_FONTS_FETCHED=ON
    cmake --build "$SITE_OUT/build-site-neo" -j "${KROL_JOBS:-$(nproc)}" --target krolweb
    python3 make_site_player.py "$SITE_OUT/build-site-neo" "$SITE_OUT/dist-site/neo" --neo
    mkdir -p "$SITE_OUT/build-site"
    emcmake cmake -S . -B "$SITE_OUT/build-site" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_EMULATION=ON -DKROL_NEO=ON \
        -DKROL_AUTHORING=OFF -DKROL_WEB_FONTS_FETCHED=ON > "$SITE_OUT/build-site/configure.log" 2>&1 \
        || emcmake cmake -S . -B "$SITE_OUT/build-site" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_EMULATION=ON \
            -DKROL_NEO=ON -DKROL_AUTHORING=OFF -DKROL_WEB_FONTS_FETCHED=ON
    cmake --build "$SITE_OUT/build-site" -j "${KROL_JOBS:-$(nproc)}" --target krolweb
    python3 make_site_player.py "$SITE_OUT/build-site" "$SITE_OUT/dist-site"
    exit 0
fi
if [ "${KROL_TEST_TOOLS:-}" = "1" ]; then
    mkdir -p "$OUT/build-tests"
    emcmake cmake -S . -B "$OUT/build-tests" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=ON > "$OUT/build-tests/configure.log" 2>&1 || emcmake cmake -S . -B "$OUT/build-tests" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=ON
    cmake --build "$OUT/build-tests" -j "$(nproc)" --target krolassets kroltouch krolreplies krolrun krollua krolneo
    mkdir -p "$OUT/dist-tests"
    for tool in krolassets kroltouch krolreplies krolrun krollua krolneo; do
        cp "$OUT/build-tests/core/$tool.js" "$OUT/build-tests/core/$tool.wasm" "$OUT/dist-tests/"
    done
    echo "built: $(ls "$OUT/dist-tests" | tr '\n' ' ')"
    exit 0
fi

mkdir -p "$OUT/build"
emcmake cmake -S . -B "$OUT/build" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_AUTHORING=OFF > "$OUT/build/configure.log" 2>&1 || { mkdir -p "$OUT/build"; emcmake cmake -S . -B "$OUT/build" -DCMAKE_BUILD_TYPE=Release -DKROL_TEST_TOOLS=OFF -DKROL_AUTHORING=OFF; }
cmake --build "$OUT/build" -j "$(nproc)"

mkdir -p "$OUT/dist"
# The page: its engine with the typefaces, and the page's own files beside them.
cp "$OUT/build/krolweb.js" "$OUT/build/krolweb.wasm" "$OUT/build/krolweb.data" "$OUT/dist/"
python3 shell_files.py "$OUT/dist"
# The version (DD-018) on the page's first screen: given by krolmeister-emu/tools/build_clients.py, or "(not numbered)".
sed -i "s/@KROL_VERSION@/${KROL_VERSION:-(not numbered)}/" "$OUT/dist/index.html"
# The browser client as one file (dist/krolmeister.html): the engine with its WebAssembly inside, the page, the
# worker and the typefaces with their licenses.
cp "$OUT/build/krolweb_single.js" "$OUT/dist/"
python3 make_single.py "$OUT/dist"
echo "built: $(ls "$OUT/dist" | tr '\n' ' ')"
