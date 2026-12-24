# Part of the Krolmeister Project (2019-2026).
# OTS, the OpenType Sanitizer, version 9.3.0 (BSD 3-clause license; see LICENSE here), which checks the fonts of NEO
# games (src/neo/fontcheck.h). Its sources are as OTS publishes them, without the Graphite tables (off in OTS's own
# build by default) or its tools and tests. It is built for plain TrueType and OpenType fonts: the stand-ins in
# stand-ins/ take the place of zlib and the WOFF2 decoder, so WOFF and WOFF2 fonts are refused.
set(KROL_OTS_DIR ${CMAKE_CURRENT_LIST_DIR})
set(KROL_OTS_TABLES avar cff cff_charstring cmap colr cpal cvar cvt fpgm fvar gasp gdef glyf gpos gsub gvar hdmx head
    hhea hvar kern layout loca ltsh math maxp metrics mvar name os2 ots post prep stat variations vdmx vhea vorg vvar)
set(KROL_OTS_SOURCES "")
foreach(table IN LISTS KROL_OTS_TABLES)
    list(APPEND KROL_OTS_SOURCES ${KROL_OTS_DIR}/src/${table}.cc)
endforeach()
add_library(krolots STATIC ${KROL_OTS_SOURCES})
target_include_directories(krolots BEFORE PRIVATE ${KROL_OTS_DIR}/stand-ins)
target_include_directories(krolots PUBLIC ${KROL_OTS_DIR}/include)
# Third-party code is not held to our warning level.
target_compile_options(krolots PRIVATE "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
