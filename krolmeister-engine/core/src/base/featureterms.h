// Part of the Krolmeister Project (2019-2026).
// The terms a feature table's row names its games by: terms separated by spaces, any of which may hold; a term is
// atoms joined by "+", all of which must hold; an atom led by "!" holds when the rest of it does not. What an atom
// means is the table's own (see src/chunk/features.def and src/lua/features.def).
#pragma once

#include <functional>
#include <string>

namespace krol {

// Whether a row's games hold, each atom (its "!" taken off) asked of `atom`.
bool termsHold(const char* games, const std::function<bool(const std::string&)>& atom);

// A layout row's number: its first entry ("term=number"; entries separated by spaces) whose term holds, else 0.
int layoutValue(const char* entries, const std::function<bool(const std::string&)>& atom);

}  // namespace krol
