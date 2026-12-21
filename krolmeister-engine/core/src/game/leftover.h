// Part of the Krolmeister Project (2019-2026).

// Typed invalid defaults for leftover memory: the one table every engine uses.
//
// The rule of DD-031: where an original reads memory it
// never wrote (a stack local no code fills, a heap block taken without a fill, bytes past a record or a file), what
// it reads is whatever happened to lie there, emergent, not behavior to emulate. Krolmeister gives that value a
// semantically fitting INVALID default of its type, as magenta is for a color, so that the emulated behavior, with
// the original's range and validity checks, runs nominally on it: a check that would refuse a bad value refuses the
// sentinel, and a value no check guards shows plainly as out of place. Each use names its sentinel in its comment.
#pragma once

#include <cstdint>
#include <limits>

namespace krol::leftover {

// A color (alpha, red, green, blue): opaque magenta, out of place in every game's art.
constexpr uint32_t kColor = 0xFFFF00FFu;
// The same magenta as a 16-bit pixel: five bits each of red, green and blue (AVF films), and five, six and five
// (the raycast mazes' frames).
constexpr uint16_t kColor555 = 0x7C1F;
constexpr uint16_t kColor565 = 0xF81F;

// An index or a number naming a resource (a font, a picture, a slot, a channel): far past any table's end, so that
// the game's own range or validity checks reject it, and an unchecked use is refused (logged). Not -1: in these
// games -1 is often a valid "none", which a check would let through as a defined choice.
constexpr int32_t kIndex = 0x7FFFFFFF;

// A float: a quiet NaN. Arithmetic on it stays NaN; note per use how the game's comparison treats it.
constexpr double kFloat = std::numeric_limits<double>::quiet_NaN();

// A text.
constexpr const char* kText = "INVALID_BUFFER";

// Raw bytes read past a record or a buffer (In::readOn): the fill of a debug heap's fresh block.
constexpr uint8_t kByte = 0xCD;

// A handle or a pointer: a value no allocation hands out (neither 0 nor -1, which the games test for). Code that
// would use it checks for it and refuses, logged; it is never dereferenced.
constexpr uint32_t kHandle = 0xBAADF00Du;

// A boolean or a flag has no one sentinel: it takes whatever value makes the game's own check take its "not set"
// path, which depends on how that code tests it; each use says which value and why.

}  // namespace krol::leftover
