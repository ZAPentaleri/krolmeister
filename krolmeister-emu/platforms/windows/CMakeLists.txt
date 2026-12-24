# Part of the Krolmeister Project (2019-2026).

# The Windows build of Krolmeister: the same portable core as the Android and browser clients, compiled with
# Microsoft's compiler (Visual Studio Build Tools). Built by build.cmd, in the flavor it is asked for (DD-049: the
# core's KROL_EMULATION and KROL_NEO; both on, MONO, unless told otherwise). It gives the Windows client (DD-022:
# classic view, keyboard and mouse) and, in a build for tests (KROL_TEST_TOOLS, see core/CMakeLists.txt), the
# command-line test tools, which run natively here and not under Node.
cmake_minimum_required(VERSION 3.22.1)

project(krolmeister_windows LANGUAGES C CXX)

if(NOT MSVC)
    message(FATAL_ERROR "This project is built with Microsoft's compiler; see build.cmd")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# One program file each, needing nothing beside it: the C runtime is put into the program and not looked for
# in a library of the system's.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# (Exceptions as standard C++ has them; the core reports its errors by throwing.)
add_compile_options(/EHsc)

# The emulator part of the repository (this file is in platforms/windows), and the engine beside it.
set(KROL_TOP "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(KROL_ENGINE "${KROL_TOP}/../krolmeister-engine")
set(KROL_VERSION "0.0.0" CACHE STRING "The app's version, put into the client")

add_subdirectory(${KROL_ENGINE}/core ${CMAKE_CURRENT_BINARY_DIR}/core)

# The command-line tools, for running the tests: as the browser build's, with a stack as large as theirs (the
# games' scripts go deep).
if(KROL_TEST_TOOLS)
    foreach(tool krolassets kroltouch krolreplies krolrun krollua krolneo)
        if(TARGET ${tool})
            target_link_options(${tool} PRIVATE /STACK:8388608)
        endif()
    endforeach()
endif()

# The client: one program, its dialogs and the stand-in typefaces the Lua-engine games use put inside it as
# resources (each named for its file under krolmeister-engine/core/third_party/fonts with every character but a letter, a digit or "_"
# as "_", as krolwin.cpp's fontResource looks for it). The name is written without quotes: the resource compiler
# keeps quotes as part of a quoted name, and FindResource would then not find it.
set(KROL_FONTS_DIR "${KROL_ENGINE}/core/third_party/fonts")
file(GLOB_RECURSE KROL_FONT_FILES RELATIVE "${KROL_FONTS_DIR}" "${KROL_FONTS_DIR}/*.ttf" "${KROL_FONTS_DIR}/*.otf")
set(KROL_FONTS_RC "// Made by the build: the typefaces as resources.\n")
foreach(font ${KROL_FONT_FILES})
    string(MAKE_C_IDENTIFIER "${font}" name)
    string(APPEND KROL_FONTS_RC "${name} RCDATA \"${KROL_FONTS_DIR}/${font}\"\n")
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/fonts.rc" "${KROL_FONTS_RC}")

add_executable(Krolmeister WIN32 krolwin.cpp ../desktop/desktop.cpp krolwin.rc "${CMAKE_CURRENT_BINARY_DIR}/fonts.rc")
target_link_libraries(Krolmeister PRIVATE krolclient user32 gdi32 winmm comdlg32 comctl32 shell32 ole32)
target_include_directories(Krolmeister PRIVATE "${KROL_ENGINE}/core/src" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../desktop")
target_compile_definitions(Krolmeister PRIVATE KROL_VERSION="${KROL_VERSION}" UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(Krolmeister PRIVATE /W3 /utf-8)
target_link_options(Krolmeister PRIVATE /STACK:8388608 /MANIFEST:NO)
