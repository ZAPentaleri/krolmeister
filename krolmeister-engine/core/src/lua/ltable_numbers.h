/* Part of the Krolmeister Project (2019-2026).
 *
 * The hash the Lua interpreter's tables place a number key by (ltable_numbers.c): the number's own bits, or, while
 * krol_lua_number_hash_shifted is set, the bits of the number one more (0 among them). It is one choice for every
 * interpreter, so it is made before an interpreter is made and is the same while that interpreter's tables are in
 * use and while it is closed. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

extern int krol_lua_number_hash_shifted;

#ifdef __cplusplus
}
#endif
