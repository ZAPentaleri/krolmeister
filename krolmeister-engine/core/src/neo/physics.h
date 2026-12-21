// Part of the Krolmeister Project (2019-2026).
// NEO's physics worlds for puzzle parts, on Box2D 2.0.1 (see physics.cpp).
#pragma once

struct lua_State;

namespace krol::neo {

// Adds the phys_* functions to the table on the top of the Lua stack (NEO's `host`).
void openPhysics(lua_State* L);

}  // namespace krol::neo
