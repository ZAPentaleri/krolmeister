// Part of the Krolmeister Project (2019-2026).
// NEO's 3D models for items and close-ups looked at closely: read from OBJ (with its MTL and PNG textures) or glTF
// 2.0 (.gltf with its .bin, or .glb), drawn turned, zoomed, lit and textured, and picked by the point clicked (see
// models.cpp).
#pragma once

struct lua_State;

namespace krol::neo {

// Adds the model_* functions to the table on the top of the Lua stack (NEO's `host`).
void openModels(lua_State* L);

}  // namespace krol::neo
