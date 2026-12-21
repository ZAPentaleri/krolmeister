// Part of the Krolmeister Project (2019-2026).
// The physics worlds of the later Lua games, on Box2D 2.0.1 (see physics.cpp).
#pragma once

struct lua_State;

namespace krol::lua {

// Adds the phys_* functions to the table on the top of the Lua stack (the engine's `krol`).
void openPhysics(lua_State* L);

}  // namespace krol::lua
