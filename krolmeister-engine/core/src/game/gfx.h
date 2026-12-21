// Part of the Krolmeister Project (2019-2026).

// Software drawing: the engine composes each picture into a Surface.
#pragma once
#include <string>

#include "../media/media.h"
#include "data.h"

namespace krol::game {

// Pixels are 32-bit with bytes in memory order R, G, B, A.
struct Surface {
    int32_t width = 0;
    int32_t height = 0;
    std::vector<uint32_t> pixels;

    Surface() = default;
    Surface(int32_t w, int32_t h, uint32_t fill = 0xFF000000u) { resize(w, h, fill); }
    void resize(int32_t w, int32_t h, uint32_t fill = 0xFF000000u);
    Rect bounds() const { return {0, 0, width, height}; }
};

constexpr uint32_t rgb(uint32_t r, uint32_t g, uint32_t b) { return 0xFF000000u | (b << 16) | (g << 8) | r; }

// The games mark see-through pixels with pure green.
constexpr uint32_t kKeyColor = rgb(0, 255, 0);

// Copies an image; with keyed set, key-colored pixels become transparent (any color that is the key color
// in 16-bit color, which is how the originals compared).
Surface toSurface(const Image& image, bool keyed);

// For a keyed frame of video: also makes transparent the rim of pixels, at the edge of what is left, that
// the video's compression mixed with the key color (it keeps color at half the picture's sharpness, so
// the green bleeds a pixel or two into the subject's outline). Only pixels that touch a transparent one
// and are plainly green are taken, twice over. Not for still pictures, whose edges are exact.
void clearKeyRim(Surface& surface);

// A picture at twice its size, each pixel twice across and each row twice down (game V01's and game 1's way of
// drawing a half-size film); interlaced, every second row is left black (game V01's InterlacedVideo setting).
Surface doubledSurface(const Surface& surface, bool interlaced = false);
// A picture made w by h, each pixel blended from its four nearest in the source (bilinear, pixel centers lined up).
Surface scaledSurface(const Surface& surface, int32_t w, int32_t h);
// The picture made whole times larger, each point a square of that many points a side (nearest neighbor).
Surface scaledWhole(const Surface& s, int factor);

// Copies src from srcRect to (dx, dy) in dst, staying inside clip. Pixels with
// zero alpha are skipped; other alpha values blend.
void blit(Surface& dst, int32_t dx, int32_t dy, const Surface& src, Rect srcRect, const Rect& clip);
// As blit, but adds the light of src to dst, each pixel scaled by its alpha and by amount (0 to 255).
void blitAdded(Surface& dst, int32_t dx, int32_t dy, const Surface& src, Rect srcRect, const Rect& clip, uint32_t amount);
void fill(Surface& dst, Rect area, uint32_t color);
// Darkens an area: amount 0 leaves it alone, 255 makes it black.
void darken(Surface& dst, Rect area, uint32_t amount);

}  // namespace krol::game
