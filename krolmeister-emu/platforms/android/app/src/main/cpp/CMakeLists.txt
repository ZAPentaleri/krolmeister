# Part of the Krolmeister Project (2019-2026).

cmake_minimum_required(VERSION 3.22.1)

project(krolmeister LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The top of the project: this file is in platforms/android/app/src/main/cpp.
set(KROL_TOP "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../..")
set(KROL_ENGINE "${KROL_TOP}/../krolmeister-engine")

# The test tools a player never reaches (the automatic player, for watched runs on a device, and the engine's test
# aids it asks) go only into a build made for tests: Gradle sets the core's KROL_TEST_TOOLS with
# -PkrolTestTools=true, and the app takes it from the core. Builds for players leave it off.

# The Android app is the MONO flavor (DD-049): the core's KROL_EMULATION and KROL_NEO, both on unless told otherwise,
# so that it plays the supported games and NEO games alike. Gradle's -PkrolFlavor=EMU or NEO (app/build.gradle.kts)
# turns one off: the bridge (game_bridge.cpp, jni_bridge.cpp) then builds without that side's engines.

# The portable core lives outside every platform (DD-006).
add_subdirectory(${KROL_ENGINE}/core ${CMAKE_CURRENT_BINARY_DIR}/core)

add_library(krolmeister SHARED
    game_bridge.cpp
    jni_bridge.cpp
)

target_compile_options(krolmeister PRIVATE -Wall -Wextra)

target_link_libraries(krolmeister PRIVATE krolcore krolclient log jnigraphics android aaudio)
