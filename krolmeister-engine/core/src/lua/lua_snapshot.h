// Part of the Krolmeister Project (2019-2026).

// (Test tools only: built when KROL_TEST_TOOLS is defined, never into a client.) Everything a Lua interpreter holds,
// kept as bytes and put back into another interpreter of the same program, for the checkpoints of replays
// (testaids/checkpoints.h): every value reached from the registry, the globals and the metatables of the plain kinds
// (tables with their parts as they lie, so that going through a table's keys keeps its order; functions with their
// code, their upvalues shared as they are; the record objects (krol.object) with their fields), the light userdata
// that stands for the game itself, and the collector's settings. What cannot be kept so is refused, with why: a
// coroutine under way, a value open on the stack, any other light userdata or a userdata of another kind (a physics
// world). A table keyed by tables, functions or other objects goes through its keys in an order of their addresses in
// the original too, which differs from run to run; it is filled anew.
#pragma once

#ifdef KROL_TEST_TOOLS

#include <string>

#include "../base/bytes.h"

struct lua_State;

namespace krol::lua {

bool snapshotLua(lua_State* L, const void* self, Bytes& out, std::string& why);
// (Into an interpreter that has run the same program's start; what it held is let go.)
bool restoreLua(lua_State* L, void* self, const Bytes& in, std::string& why);

}  // namespace krol::lua

#endif
