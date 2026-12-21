// Part of the Krolmeister Project (2019-2026).
// NEO's media parts: a sound on a channel moved to a time, made louder or softer, played faster or slower (see
// mediaparts.cpp).
#pragma once

struct lua_State;

namespace krol::neo {

// Adds the media_* functions to the table on the top of the Lua stack (NEO's `host`).
void openMedia(lua_State* L);

}  // namespace krol::neo
