/* Part of the Krolmeister Project (2019-2026).
 *
 * The Lua interpreter's tables: third_party/lua/ltable.c, used unchanged, built here with the hash of a number key
 * chosen by krol_lua_number_hash_shifted (ltable_numbers.h). With it set, a number key is placed by the bits of the
 * number one more, and 0 so too (not in the first place of the hash part), so next and pairs go over the number keys
 * of a table's hash part in the order that hash gives. Only the number hash reads the choice: its test for 0 is the
 * one comparison in ltable.c whose second value is an int, and its copy of the number's bits the one memcpy. */
#include <math.h>
#include <string.h>

#define ltable_c
#define LUA_CORE
#include "lua.h"
#include "ltable_numbers.h"

int krol_lua_number_hash_shifted = 0;

static void *krol_number_bits(void *bits, const void *number, size_t size) {
    lua_Number n = *(const lua_Number *)number;
    if (krol_lua_number_hash_shifted) n += 1;
    return memcpy(bits, &n, size);
}

static int krol_number_hash_zero(lua_Number n) {
    return !krol_lua_number_hash_shifted && n == 0;
}

#undef luai_numeq
#define luai_numeq(a, b) (sizeof(b) == sizeof(int) ? krol_number_hash_zero(a) : ((a) == (b)))
#define memcpy(bits, number, size) krol_number_bits((bits), (number), (size))

#include "ltable.c"
