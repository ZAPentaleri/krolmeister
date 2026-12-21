// Part of the Krolmeister Project (2019-2026).
// NEO's panoramas: a view turned in a picture that goes all round (a cylinder's strip, a sphere's equirectangular
// picture, or a cube's six faces), drawn as a camera sees it, and pictures laid onto the sphere (see panoramas.cpp).
#pragma once

struct lua_State;

namespace krol::neo {

// Adds the pano_* functions to the table on the top of the Lua stack (NEO's `host`).
void openPanoramas(lua_State* L);

}  // namespace krol::neo
