/* Part of the Krolmeister Project (2019-2026). */

/* The names OTS takes from zlib, for the compressed tables of WOFF fonts. Krolmeister reads plain TrueType and
   OpenType fonts only, so it builds OTS without zlib: a compressed table is never expanded, and the font that holds
   it is refused. */
#ifndef KROL_OTS_ZLIB_STAND_IN_H
#define KROL_OTS_ZLIB_STAND_IN_H

typedef unsigned char Bytef;
typedef unsigned long uLong;
typedef uLong uLongf;

#define Z_OK 0
#define Z_DATA_ERROR (-3)

static inline int uncompress(Bytef* dest, uLongf* destLen, const Bytef* source, uLong sourceLen) {
    (void)dest;
    (void)destLen;
    (void)source;
    (void)sourceLen;
    return Z_DATA_ERROR;
}

#endif
