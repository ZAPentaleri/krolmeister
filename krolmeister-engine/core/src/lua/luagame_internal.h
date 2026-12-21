// Part of the Krolmeister Project (2019-2026).

// What luagame.cpp and luagame_api.cpp share and no other file needs.
#pragma once

namespace krol::lua {

namespace {

// A film's own sound track plays on a mixer channel of its own, far above the scripts' channels (one per film).
constexpr int kFilmSoundChannel = 1 << 20;

}  // namespace

}  // namespace krol::lua
