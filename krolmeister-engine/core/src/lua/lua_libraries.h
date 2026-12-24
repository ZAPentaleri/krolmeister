// Part of the Krolmeister Project (2019-2026).
// The Lua libraries a game's scripts are given, the same for the Lua engine and NEO (see lua_libraries.cpp).
#pragma once

struct lua_State;

namespace krol::lua {

// Opens the libraries a game's scripts use: the base library, table, string, math, debug and the clock and calendar
// part of os. `loadstring` and `load` take source text only; `dofile` and `loadfile` are not given, nor io and
// package.
void openGameLibraries(lua_State* L);

}  // namespace krol::lua
