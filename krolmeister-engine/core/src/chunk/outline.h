// Part of the Krolmeister Project (2019-2026).
// Finding the outline of a thing in a scene, for the modern presentation's shimmer.
//
// A thing that can be touched is known to the game only by a rectangle. Its shape is found in one of two
// ways. Where pictures were placed in the scene inside that rectangle (an overlay with see-through
// surroundings), the outline is traced exactly round their solid part. Otherwise it is estimated from the
// scene's picture, by telling what is in the rectangle from what surrounds it, and the estimate is given a
// confidence. All of this is this project's own design; nothing of it comes from the games.
#pragma once

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "../game/gfx.h"

namespace krol::game {

struct Outline {
    enum class How { None, Exact, Estimated };
    How how = How::None;
    float confidence = 0;                             // 0 to 1; an exact outline has 1
    // For an estimate, what its confidence was worked out from (for the album): the share of the place it
    // covers, the share of it outside the place, its size against the place's, the share of the searched area's
    // rim it lies along, how much sharper the picture is at its edge than elsewhere, how much of all that was
    // found within the place it is, and how much of it is not hollow.
    std::array<float, 9> measures{};  // (and: how much of its hull it fills; how much of it lies beyond
                                      // what a target may reach)
    float alongEdge = 0;                            // for an estimate: the share of the searched area's rim
                                                    // that the thing lies along
    std::vector<std::pair<int32_t, int32_t>> points;  // a closed shape, in the scene picture's coordinates
    // The shape to touch, where the outline is trusted for that: the outline kept from reaching far past the
    // thing's place. Empty where the place's own rectangle is to be used.
    std::vector<std::pair<int32_t, int32_t>> target;
};

// Defined in outline.cpp, each described there.
std::vector<std::pair<int32_t, int32_t>> withinRect(std::vector<std::pair<int32_t, int32_t>> shape, const Rect& r);
bool insideShape(const std::vector<std::pair<int32_t, int32_t>>& shape, int32_t x, int32_t y);
Outline spriteOutline(const Surface& covered, const Rect& place);
Outline estimateOutline(const Surface& picture, const Rect& placeAsked, bool close = false);

}  // namespace krol::game
