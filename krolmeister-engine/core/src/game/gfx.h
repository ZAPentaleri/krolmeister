// Part of the Krolmeister Project (2019-2026).

// Software drawing: the engine composes each picture into a Surface.
#pragma once
#include <memory>
#include <string>

#include "../media/media.h"
#include "data.h"

namespace krol::game {

// A typeface's letter shapes, drawn again at any size for native-resolution text (see Letter).
class LetterShapes {
public:
    virtual ~LetterShapes() = default;
    // The glyph's coverage (0 to 255, rows top down) at the scales given (pixels per font unit across and down),
    // fitted to that size's grid and gray-edged; left and top place its first column and row against the pen point on
    // the baseline. False if it cannot be drawn.
    virtual bool cover(int glyph, double scaleX, double scaleY, std::vector<uint8_t>& out, int& left, int& top, int& width,
                       int& height) const = 0;
};

// Native-resolution text (Typefaces::look): a letter drawn into a picture with that look on, kept with the picture
// (Surface::letters) so that it can be drawn again at a screen's resolution in the same place. Beside what draws it,
// it keeps each point of its box as it was before the letter and as the letter left it: a point that later shows
// anything else is covered there, and the point before is what lies under the letter.
struct Letter {
    std::shared_ptr<const LetterShapes> shapes;
    int glyph = 0;
    double scaleX = 0, scaleY = 0;  // as drawn in the picture (pixels per font unit)
    int32_t x = 0, y = 0;           // the pen point on the baseline, in the picture's points
    uint32_t color[4] = {};         // alpha, red, green, blue
    Rect box;                       // the points it may touch, inside the clip it was drawn with
    std::vector<uint32_t> before, after;  // each point of the box, row by row
    std::vector<uint8_t> shown;     // each point of the box: 0 where it was covered before it came into this picture
    // Whether the point at (x, y) of the picture, which holds the value given, still shows the letter as drawn.
    bool showsAt(int32_t px, int32_t py, uint32_t value) const {
        const size_t i = size_t(py - box.top) * size_t(box.width()) + size_t(px - box.left);
        return shown[i] != 0 && after[i] == value;
    }
};

// The letters a picture holds (see Letter); copied with the picture.
class Letters {
public:
    Letters() = default;
    Letters(const Letters& o) : list_(o.list_ ? std::make_unique<std::vector<Letter>>(*o.list_) : nullptr) {}
    Letters(Letters&&) noexcept = default;
    Letters& operator=(const Letters& o) {
        if (this != &o) list_ = o.list_ ? std::make_unique<std::vector<Letter>>(*o.list_) : nullptr;
        return *this;
    }
    Letters& operator=(Letters&&) noexcept = default;
    bool any() const { return list_ && !list_->empty(); }
    std::vector<Letter>& list() {
        if (!list_) list_ = std::make_unique<std::vector<Letter>>();
        return *list_;
    }
    const std::vector<Letter>* get() const { return list_.get(); }
    void clear() { list_.reset(); }

private:
    std::unique_ptr<std::vector<Letter>> list_;
};

// Pixels are 32-bit with bytes in memory order R, G, B, A.
struct Surface {
    int32_t width = 0;
    int32_t height = 0;
    std::vector<uint32_t> pixels;
    Letters letters;  // (native-resolution text only: see Letter)

    Surface() = default;
    Surface(int32_t w, int32_t h, uint32_t fill = 0xFF000000u) { resize(w, h, fill); }
    void resize(int32_t w, int32_t h, uint32_t fill = 0xFF000000u);
    Rect bounds() const { return {0, 0, width, height}; }
};

// A point of src laid over a point of dst as blit lays it.
inline uint32_t overPoint(uint32_t p, uint32_t q) {
    const uint32_t a = p >> 24;
    if (a == 255) return p;
    if (a == 0) return q;
    const uint32_t r = ((p & 0xFFu) * a + (q & 0xFFu) * (255 - a)) / 255;
    const uint32_t g = (((p >> 8) & 0xFFu) * a + ((q >> 8) & 0xFFu) * (255 - a)) / 255;
    const uint32_t b = (((p >> 16) & 0xFFu) * a + ((q >> 16) & 0xFFu) * (255 - a)) / 255;
    return 0xFF000000u | (b << 16) | (g << 8) | r;
}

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
// zero alpha are skipped; other alpha values blend. The letters src holds (see Letter) come along, where they show.
void blit(Surface& dst, int32_t dx, int32_t dy, const Surface& src, Rect srcRect, const Rect& clip);
// As blit, but adds the light of src to dst, each pixel scaled by its alpha and by amount (0 to 255).
void blitAdded(Surface& dst, int32_t dx, int32_t dy, const Surface& src, Rect srcRect, const Rect& clip, uint32_t amount);
// Keeps a letter just drawn into the picture (native-resolution text: see Letter): letter's before and after are its
// box's points before and after it was drawn.
void keepLetter(Surface& s, Letter letter);
// (The letters dst holds wholly inside the area are forgotten.)
void fill(Surface& dst, Rect area, uint32_t color);
// Darkens an area: amount 0 leaves it alone, 255 makes it black.
void darken(Surface& dst, Rect area, uint32_t amount);

}  // namespace krol::game
