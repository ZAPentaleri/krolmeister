# Part of the Krolmeister Project (2019-2026).

# The Linux build of Krolmeister: the same portable core as the other clients, compiled with GCC (or Clang). Built by
# build.sh, in the flavor it is asked for (DD-049: the core's KROL_EMULATION and KROL_NEO; both on, MONO, unless told
# otherwise). It gives the Linux client (DD-022: classic view, keyboard and mouse): one program, needing beside it only
# the X Window System's libraries (libX11 and libXext), which every Linux desktop has. Its C++ library is put into the
# program, and its sound libraries are looked for as it runs (krollinux.cpp), so that one build runs on many systems:
# built on an older system, it runs on that one and on those after it.
cmake_minimum_required(VERSION 3.16...3.22.1)

project(krolmeister_linux LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The emulator part of the repository (this file is in platforms/linux), and the engine beside it.
set(KROL_TOP "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(KROL_ENGINE "${KROL_TOP}/../krolmeister-engine")
set(KROL_VERSION "0.0.0" CACHE STRING "The app's version, put into the client")

add_subdirectory(${KROL_ENGINE}/core ${CMAKE_CURRENT_BINARY_DIR}/core)

# (Box2D's sources use the C string functions without naming their header, which an older C++ library does not bring
# in through its others: the header is given to them.)
foreach(target krolbox2d)
    if(TARGET ${target})
        target_compile_options(${target} PRIVATE -include cstring)
    endif()
endforeach()

find_package(X11 REQUIRED)
if(NOT X11_Xext_LIB)
    message(FATAL_ERROR "The X11 extension library's headers (libXext) are needed")
endif()

# The stand-in typefaces the Lua-engine games use, put into the program: each file's bytes, and a table of their names
# under krolmeister-engine/core/third_party/fonts with where each lies (krollinux.cpp's krol_embedded_fonts).
set(KROL_FONTS_DIR "${KROL_ENGINE}/core/third_party/fonts")
file(GLOB_RECURSE KROL_FONT_FILES RELATIVE "${KROL_FONTS_DIR}" "${KROL_FONTS_DIR}/*.ttf" "${KROL_FONTS_DIR}/*.otf")
set(KROL_FONTS_S "/* Made by the build: the typefaces put into the program. */\n    .section .rodata\n")
set(KROL_FONTS_TABLE "    .section .data.rel.ro\n    .balign 8\n    .globl krol_embedded_fonts\nkrol_embedded_fonts:\n")
set(KROL_FONTS_NAMES "    .section .rodata\n")
set(index 0)
foreach(font ${KROL_FONT_FILES})
    string(APPEND KROL_FONTS_S "    .balign 16\nkrol_font_${index}:\n    .incbin \"${KROL_FONTS_DIR}/${font}\"\nkrol_font_${index}_end:\n")
    string(APPEND KROL_FONTS_TABLE "    .quad krol_font_name_${index}, krol_font_${index}, krol_font_${index}_end\n")
    string(APPEND KROL_FONTS_NAMES "krol_font_name_${index}:\n    .asciz \"${font}\"\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${KROL_FONTS_DIR}/${font}")
    math(EXPR index "${index} + 1")
endforeach()
string(APPEND KROL_FONTS_TABLE "    .quad 0, 0, 0\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/fonts.S"
     "${KROL_FONTS_S}${KROL_FONTS_TABLE}${KROL_FONTS_NAMES}    .section .note.GNU-stack,\"\",@progbits\n")

add_executable(Krolmeister krollinux.cpp ../desktop/desktop.cpp "${CMAKE_CURRENT_BINARY_DIR}/fonts.S")
target_link_libraries(Krolmeister PRIVATE krolclient ${X11_X11_LIB} ${X11_Xext_LIB} ${CMAKE_DL_LIBS} pthread)
target_include_directories(Krolmeister PRIVATE "${KROL_ENGINE}/core/src" "${CMAKE_CURRENT_SOURCE_DIR}/../desktop" ${X11_INCLUDE_DIR})
target_compile_definitions(Krolmeister PRIVATE KROL_VERSION="${KROL_VERSION}")
target_compile_options(Krolmeister PRIVATE -Wall -Wextra)
# (The C++ library and GCC's own put into the program; its symbols left out.)
target_link_options(Krolmeister PRIVATE -static-libstdc++ -static-libgcc -s)
