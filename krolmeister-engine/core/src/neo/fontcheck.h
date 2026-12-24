// Part of the Krolmeister Project (2019-2026).
// The typefaces in a NEO game's package are checked by OTS (the OpenType Sanitizer, third_party/ots) before use. OTS
// reads every table it knows, drops the ones it does not use or cannot read through, and writes the font out again;
// that copy is the one drawn with. Plain TrueType and OpenType fonts only (a collection gives its first font); WOFF
// and WOFF2 files are refused. The fonts the clients bring with them (third_party/fonts) are used as they are.
#pragma once

#include <optional>
#include <string>

#include "../base/bytes.h"
#include "../game/typefaces.h"

namespace krol::neo {

// The font as OTS writes it out, or nothing when OTS refuses it (`why` then says what OTS found, when given).
std::optional<Bytes> checkedFont(const Bytes& file, std::string* why);

// A package's font, checked, as the typeface for that kind. A font OTS refuses is not used: the kind keeps no face of
// its own and its text takes the default typeface; `refused` then holds OTS's reason. Whether the kind has the face.
bool setPackageFont(game::Typefaces& faces, const std::string& kind, const Bytes& file, std::string* refused);

}  // namespace krol::neo
