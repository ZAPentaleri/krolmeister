FDLIBM 5.3, the freely distributable math library developed at Sun Microsystems.

Source: https://www.netlib.org/fdlibm/ (downloaded 2026-10-15). Only the files needed for the functions the
engine uses are kept, unchanged. Each file carries Sun's notice, which is its license:

    Permission to use, copy, modify, and distribute this software is freely granted, provided that this notice
    is preserved.

Why it is here: the games whose logic is in Lua scripts compute with sine, cosine, powers and the like, in their
scripts and in their physics. Each platform's own C library gives answers that can differ in the last digit, and
a pachinko ball or a script's timing magnifies that until two platforms play a game differently. Built from this
one source on every platform (Windows, Android, the browser), these functions give the same answers everywhere.
See core/src/lua/krolmath.h and DESIGN_DECISIONS.md (DD-024).

Built by core/CMakeLists.txt with __LITTLE_ENDIAN defined, its public names renamed (sin to fdlibm_sin and so on,
so they cannot be mistaken for the C library's), strict aliasing and fused multiply-adds turned off.
