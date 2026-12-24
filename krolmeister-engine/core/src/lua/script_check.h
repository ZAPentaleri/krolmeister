// Part of the Krolmeister Project (2019-2026).
// The compiled scripts of a package checked against the fingerprints of the released games' scripts
// (data/script-fingerprints.txt, made by tools/script_fingerprints.py: the first 16 bytes of each script's SHA-256).
// A compiled script not on the list is run only once the player has said to go ahead (client::OpeningSettings::
// openAnyway); source text is never checked.
#pragma once

#include <string>
#include <vector>

#include "../archive/package.h"
#include "../base/bytes.h"

namespace krol::lua {

// Whether a script may run without the player's go-ahead: source text, or a compiled script on the list.
bool recognizedScript(const Bytes& code);

struct ScriptCheck {
    size_t compiled = 0;                    // compiled scripts looked at
    std::vector<std::string> unrecognized;  // the fingerprints of those not on the list, in order, each once
    // A name for the scripts not on the list taken together (hexadecimal), by which a client remembers that the
    // player chose to open the package anyway; empty when every script is on the list.
    std::string key() const;
};

// The package's compiled scripts checked: the script entries of its archives and its standalone script files, or,
// with `everyEntry`, every entry and loose file a script can be read from.
ScriptCheck checkScripts(GamePackage& package, bool everyEntry = false);

}  // namespace krol::lua
