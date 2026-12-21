# Part of the Krolmeister Project (2019-2026).

# The WebAssembly build of Krolmeister (DD-019): the same portable core as the Android app,
# compiled with Emscripten. Built inside a container by build-in-container.sh, in the flavor the core's switches
# give (DD-049: KROL_EMULATION and KROL_NEO, both on unless told otherwise).
cmake_minimum_required(VERSION 3.22.1)

project(krolmeister_web LANGUAGES C CXX)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "This project is built with Emscripten; see build-in-container.sh")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The core reports its errors by throwing; and it is built here without a second thread
# (a browser page gets threads only from a server that sends special headers).
add_compile_options(-fexceptions)
add_link_options(-fexceptions)
add_compile_definitions(KROL_NO_THREADS=1)

# The emulator part of the repository (this file is in platforms/web), and the engine beside it.
set(KROL_TOP "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(KROL_ENGINE "${KROL_TOP}/../krolmeister-engine")

add_subdirectory(${KROL_ENGINE}/core ${CMAKE_CURRENT_BINARY_DIR}/core)

# The command-line tools, for running the tests under Node, in a build for tests (KROL_TEST_TOOLS, see
# core/CMakeLists.txt): they read the package from the computer's own files.
if(KROL_TEST_TOOLS)
    foreach(tool krolassets kroltouch krolreplies krolrun krollua krolneo)
        if(NOT TARGET ${tool})
            continue()
        endif()
        target_link_options(${tool} PRIVATE
            -sNODERAWFS=1
            -sINITIAL_MEMORY=64MB
            -sALLOW_MEMORY_GROWTH=1
            -sMAXIMUM_MEMORY=4GB
            -sSTACK_SIZE=4MB
            -sEXIT_RUNTIME=1)
    endforeach()
endif()

# The typefaces fetched by the worker (the player for the project's web site, make_site_player.py): the engine
# carries no data file, the worker fetches the faces the page lists into /fonts before the first game opens, and a
# face not listed is left out without a word.
option(KROL_WEB_FONTS_FETCHED "The worker fetches the typefaces the page lists instead of a data file" OFF)

# The page's engine (shell/): run in a worker of the page. It reads the player's package from a file the worker
# mounts and keeps saved games in the browser's storage; the stand-in typefaces go with it in one data file.
add_executable(krolweb shell/krolweb.cpp)
target_link_libraries(krolweb PRIVATE krolclient)
target_include_directories(krolweb PRIVATE ${KROL_ENGINE}/core/src)
target_link_options(krolweb PRIVATE
    -sENVIRONMENT=worker
    -sFORCE_FILESYSTEM=1
    -lworkerfs.js
    -lidbfs.js
    -sINITIAL_MEMORY=64MB
    -sALLOW_MEMORY_GROWTH=1
    -sMAXIMUM_MEMORY=4GB
    -sSTACK_SIZE=4MB
    -sEXIT_RUNTIME=0
    -sEXPORTED_RUNTIME_METHODS=FS,WORKERFS,IDBFS,cwrap,HEAPU8,HEAP16)
if(KROL_WEB_FONTS_FETCHED)
    target_compile_definitions(krolweb PRIVATE KROL_WEB_FONTS_FETCHED=1)
else()
    target_link_options(krolweb PRIVATE "SHELL:--preload-file ${KROL_ENGINE}/core/third_party/fonts@/fonts")
endif()

# The same engine with its WebAssembly inside its script, for the browser client as one file (make_single.py
# puts it, the page, the worker and the typefaces into dist/krolmeister.html).
add_executable(krolweb_single shell/krolweb.cpp)
target_link_libraries(krolweb_single PRIVATE krolclient)
target_include_directories(krolweb_single PRIVATE ${KROL_ENGINE}/core/src)
target_link_options(krolweb_single PRIVATE
    -sENVIRONMENT=worker
    -sSINGLE_FILE=1
    -sFORCE_FILESYSTEM=1
    -lworkerfs.js
    -lidbfs.js
    -sINITIAL_MEMORY=64MB
    -sALLOW_MEMORY_GROWTH=1
    -sMAXIMUM_MEMORY=4GB
    -sSTACK_SIZE=4MB
    -sEXIT_RUNTIME=0
    -sEXPORTED_RUNTIME_METHODS=FS,WORKERFS,IDBFS,cwrap,HEAPU8,HEAP16)
