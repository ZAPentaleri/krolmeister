// Part of the Krolmeister Project (2019-2026).

// Each title's behavior switches: its features (the behaviors it has) and layouts (a number, or a form's name), as the
// engines' features tables name them (src/chunk/features.def, src/lua/features.def).
//
// They come from the game feature table built into the program (data/game-features.json) with the package's own
// table laid over it (its manifest's "game_features", in the same form; empty in a package as the packager makes it).
// A table lists titles in order; each step either starts from the switches of the title it names in "from", or,
// without one, from what its own title already has (nothing for a title not yet listed). It adds the features in
// "add", drops those in "drop" and sets the layouts in "layouts" (0, "" or null drops one). The package's steps follow
// the built-in table's. The game is found by its canonical number (the manifest's game "canonical").
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "json.h"

namespace krol {

struct GameSwitches {
    std::vector<std::string> features;                          // sorted by name
    std::vector<std::pair<std::string, std::string>> layouts;   // sorted by name; a number given as its digits
};

// The built-in table's text.
const char* builtInGameFeatures();

// The switches of `title` from `table` with `overlay` (null for none) laid over it; none for a title neither lists.
// Throws Error when a step builds on a title not listed before it.
GameSwitches resolveGameSwitches(const Json& table, const Json& overlay, const std::string& title);

// The switches of a package's game, by its manifest: the built-in table with the manifest's own laid over it. Worked
// out once for each game and package table, then kept; the built-in table itself is not kept.
GameSwitches gameSwitches(const Json& manifest);

}  // namespace krol
