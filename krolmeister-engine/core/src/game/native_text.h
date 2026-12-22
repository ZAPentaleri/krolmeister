// Part of the Krolmeister Project (2019-2026).
// Native-resolution text, the same in every client: the letters a frame holds (Surface::letters, kept by Typefaces
// with that look on) drawn again at the resolution the frame is shown at, in the same places, sizes and colors, so
// that they stay crisp when the frame is enlarged. The frame itself is drawn as the game draws it; where one of its
// letters still shows, the point is given back as it lay under the letter, and the letter is drawn over the enlarged
// frame from its outline at the larger size. A point the game has covered since (a picture, another frame part) keeps
// what covers it, and the letter is left out there; so the order the game draws in is kept. The games' own bitmap
// fonts are not letters of this kind: they stay in the frame as the game draws them.
#pragma once

#include <vector>

#include "gfx.h"

namespace krol::game {

// A part of the larger letters: its pixels (R, G, B, A bytes, alpha not multiplied in) and where its top left pixel
// lies on the enlarged picture.
struct TextPatch {
    int32_t left = 0, top = 0;
    Surface pixels;
};

struct NativeText {
    Surface base;                    // the part of the frame asked for, without the letters drawn again
    int32_t width = 0, height = 0;   // the size it is shown at
    std::vector<TextPatch> patches;  // the letters at that size, over the enlarged base
};

// The part of the frame, shown at width by height pixels, with its letters drawn again at that size.
NativeText nativeText(const Surface& frame, const Rect& part, int32_t width, int32_t height);

// Lays the patches over a picture already showing the base at the size given: rows of stride pixels, each R, G, B, A
// bytes, or B, G, R, A with bgr.
void layPatches(const NativeText& text, uint32_t* pixels, int32_t stride, bool bgr);

// The base enlarged to the size given (each point mixed from its four nearest with smooth, else the nearest), with the
// patches laid over it.
Surface composeNative(const NativeText& text, bool smooth);

}  // namespace krol::game
