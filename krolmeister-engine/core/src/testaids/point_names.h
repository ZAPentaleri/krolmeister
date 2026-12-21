// Part of the Krolmeister Project (2019-2026).

// The names the test tools ask the test aids for points and texts by ("piece:3", "exit:2", "forflag:1203"): how they
// are read; and the point the aids give for an area. For the test aids only (see testaids/query.h).
#pragma once

#include <cstdlib>
#include <string>
#include <string_view>

#include "../game/data.h"

namespace krol::game::detail {

// Whether a name begins with a prefix ("key:" of "key:3"); if it does, `number` is what follows the prefix, as
// std::atoi reads it (0 where no number is written).
inline bool numberAfter(const std::string& name, std::string_view prefix, int& number) {
    if (name.compare(0, prefix.size(), prefix) != 0) return false;
    number = std::atoi(name.c_str() + prefix.size());
    return true;
}

// The middle of an area (its halves cut toward zero), as the point a test aid gives for it; whether the area is not
// empty.
inline bool middlePoint(const Rect& r, int32_t& x, int32_t& y) {
    x = (r.left + r.right) / 2;
    y = (r.top + r.bottom) / 2;
    return !r.empty();
}

}  // namespace krol::game::detail
