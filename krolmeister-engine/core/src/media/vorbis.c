/* Part of the Krolmeister Project (2019-2026). */

/* Builds the vendored Ogg Vorbis decoder. It lives in its own C file because
   stb_vorbis is C and defines many short, unprefixed names. */
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../../third_party/stb/stb_vorbis.c"
