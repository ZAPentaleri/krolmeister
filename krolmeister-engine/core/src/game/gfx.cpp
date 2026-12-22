// Part of the Krolmeister Project (2019-2026).

#include "gfx.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace krol::game {

void Surface::resize(int32_t w, int32_t h, uint32_t fillColor) {
    width = std::max(w, 0);
    height = std::max(h, 0);
    pixels.assign(size_t(width) * size_t(height), fillColor);
    letters.clear();
}

namespace {

// Two letters drawn by the same face, glyph, size and color at the same point.
bool sameLetter(const Letter& a, const Letter& b) {
    return a.shapes == b.shapes && a.glyph == b.glyph && a.scaleX == b.scaleX && a.scaleY == b.scaleY && a.x == b.x && a.y == b.y &&
           std::equal(a.color, a.color + 4, b.color);
}

// Whether the letter still shows anywhere it changed a point of the picture.
bool letterShows(const Letter& l, const Surface& s) {
    for (int32_t y = l.box.top; y < l.box.bottom; ++y) {
        for (int32_t x = l.box.left; x < l.box.right; ++x) {
            const size_t i = size_t(y - l.box.top) * size_t(l.box.width()) + size_t(x - l.box.left);
            if (l.before[i] != l.after[i] && l.showsAt(x, y, s.pixels[size_t(y) * size_t(s.width) + size_t(x)])) return true;
        }
    }
    return false;
}

// The letters src holds carried into dst by a blit of the source area s to the area d of dst (dstBefore: d's points
// before the blit, row by row): each letter where it shows in src, what lies under it laid over dst's points as they
// were.
void carryLetters(Surface& dst, const Rect& d, const std::vector<uint32_t>& dstBefore, const Surface& src, int32_t sx, int32_t sy) {
    const int32_t ox = d.left - sx, oy = d.top - sy;
    std::vector<Letter> carried;
    for (const Letter& l : *src.letters.get()) {
        const Rect to = l.box.moved(ox, oy).clipped(d);
        if (to.empty()) continue;
        Letter n;
        n.shapes = l.shapes;
        n.glyph = l.glyph;
        n.scaleX = l.scaleX;
        n.scaleY = l.scaleY;
        n.x = l.x + ox;
        n.y = l.y + oy;
        std::copy(l.color, l.color + 4, n.color);
        n.box = to;
        const size_t count = size_t(to.width()) * size_t(to.height());
        n.before.resize(count);
        n.after.resize(count);
        n.shown.resize(count);
        bool any = false;
        for (int32_t y = to.top; y < to.bottom; ++y) {
            for (int32_t x = to.left; x < to.right; ++x) {
                const size_t i = size_t(y - to.top) * size_t(to.width()) + size_t(x - to.left);
                const int32_t px = x - ox, py = y - oy;
                const size_t li = size_t(py - l.box.top) * size_t(l.box.width()) + size_t(px - l.box.left);
                const uint32_t was = dstBefore[size_t(y - d.top) * size_t(d.width()) + size_t(x - d.left)];
                const uint32_t now = dst.pixels[size_t(y) * size_t(dst.width) + size_t(x)];
                const bool shows = l.showsAt(px, py, src.pixels[size_t(py) * size_t(src.width) + size_t(px)]);
                n.after[i] = now;
                n.before[i] = shows ? overPoint(l.before[li], was) : now;
                n.shown[i] = shows ? 1 : 0;
                any = any || (shows && n.before[i] != now);
            }
        }
        if (any) carried.push_back(std::move(n));
    }
    if (carried.empty()) return;
    std::vector<Letter>& list = dst.letters.list();
    for (Letter& n : carried) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const Letter& o) { return sameLetter(o, n); }), list.end());
        list.push_back(std::move(n));
    }
}

}  // namespace

void keepLetter(Surface& s, Letter letter) {
    std::vector<Letter>& list = s.letters.list();
    // (A letter drawn over another that still shows: what lies under both is the first one's, and the first is left
    // as the new one leaves it, still showing.)
    for (Letter& o : list) {
        const Rect both = o.box.clipped(letter.box);
        if (both.empty()) continue;
        for (int32_t y = both.top; y < both.bottom; ++y) {
            for (int32_t x = both.left; x < both.right; ++x) {
                const size_t i = size_t(y - letter.box.top) * size_t(letter.box.width()) + size_t(x - letter.box.left);
                const size_t oi = size_t(y - o.box.top) * size_t(o.box.width()) + size_t(x - o.box.left);
                if (!o.showsAt(x, y, letter.before[i])) continue;
                o.after[oi] = letter.after[i];
                letter.before[i] = o.before[oi];
            }
        }
    }
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Letter& o) { return sameLetter(o, letter); }), list.end());
    // (Letters long covered are let go now and then.)
    if (list.size() >= 4096) list.erase(std::remove_if(list.begin(), list.end(), [&](const Letter& o) { return !letterShows(o, s); }), list.end());
    list.push_back(std::move(letter));
}

Surface toSurface(const Image& image, bool keyed) {
    Surface s;
    s.width = int32_t(image.width);
    s.height = int32_t(image.height);
    s.pixels.resize(size_t(s.width) * size_t(s.height));
    if (!s.pixels.empty()) std::memcpy(s.pixels.data(), image.rgba.data(), s.pixels.size() * 4);
    if (keyed) {
        for (uint32_t& p : s.pixels) {
            // Compared as the originals compared it, on a screen of 16-bit color (five bits of red, six of
            // green, five of blue): a video frame's green comes out of its decoder a shade or two off pure,
            // by an amount that differs from one platform's decoder to another's, and is the same color there.
            if ((p & 0x00F8FCF8u) == (kKeyColor & 0x00F8FCF8u)) p = 0;
        }
    }
    return s;
}

Surface doubledSurface(const Surface& s, bool interlaced) {
    Surface out(s.width * 2, s.height * 2);
    for (int32_t y = 0; y < out.height; ++y) {
        if (interlaced && (y & 1)) continue;  // (left black)
        const uint32_t* in = &s.pixels[size_t(y / 2) * size_t(s.width)];
        uint32_t* to = &out.pixels[size_t(y) * size_t(out.width)];
        for (int32_t x = 0; x < out.width; ++x) to[x] = in[x / 2];
    }
    return out;
}

Surface scaledSurface(const Surface& s, int32_t w, int32_t h) {
    Surface out(std::max(w, 1), std::max(h, 1));
    if (s.width <= 0 || s.height <= 0) return out;
    const double sx = double(s.width) / double(out.width), sy = double(s.height) / double(out.height);
    for (int32_t y = 0; y < out.height; ++y) {
        const double fy = std::max(0.0, (y + 0.5) * sy - 0.5);
        const int32_t y0 = std::min(int32_t(fy), s.height - 1), y1 = std::min(y0 + 1, s.height - 1);
        const uint32_t wy = uint32_t((fy - y0) * 256.0);
        uint32_t* to = &out.pixels[size_t(y) * size_t(out.width)];
        for (int32_t x = 0; x < out.width; ++x) {
            const double fx = std::max(0.0, (x + 0.5) * sx - 0.5);
            const int32_t x0 = std::min(int32_t(fx), s.width - 1), x1 = std::min(x0 + 1, s.width - 1);
            const uint32_t wx = uint32_t((fx - x0) * 256.0);
            const uint32_t a = s.pixels[size_t(y0) * size_t(s.width) + size_t(x0)], b = s.pixels[size_t(y0) * size_t(s.width) + size_t(x1)];
            const uint32_t c = s.pixels[size_t(y1) * size_t(s.width) + size_t(x0)], d = s.pixels[size_t(y1) * size_t(s.width) + size_t(x1)];
            uint32_t p = 0;
            for (int shift = 0; shift < 32; shift += 8) {
                const uint32_t top = ((a >> shift) & 0xFF) * (256 - wx) + ((b >> shift) & 0xFF) * wx;
                const uint32_t foot = ((c >> shift) & 0xFF) * (256 - wx) + ((d >> shift) & 0xFF) * wx;
                p |= (((top * (256 - wy) + foot * wy) >> 16) & 0xFF) << shift;
            }
            to[x] = p;
        }
    }
    return out;
}

void clearKeyRim(Surface& s) {
    const auto green = [](uint32_t p) {
        const int32_t r = int32_t(p & 0xFF), g = int32_t((p >> 8) & 0xFF), b = int32_t((p >> 16) & 0xFF);
        return g >= 96 && g >= r + 48 && g >= b + 48;
    };
    std::vector<size_t> rim;
    for (int pass = 0; pass < 2; ++pass) {
        rim.clear();
        for (int32_t y = 0; y < s.height; ++y) {
            for (int32_t x = 0; x < s.width; ++x) {
                const size_t at = size_t(y) * size_t(s.width) + size_t(x);
                if (s.pixels[at] == 0 || !green(s.pixels[at])) continue;
                const bool touches = (x > 0 && s.pixels[at - 1] == 0) || (x + 1 < s.width && s.pixels[at + 1] == 0) ||
                                     (y > 0 && s.pixels[at - size_t(s.width)] == 0) ||
                                     (y + 1 < s.height && s.pixels[at + size_t(s.width)] == 0);
                if (touches) rim.push_back(at);
            }
        }
        if (rim.empty()) break;
        for (size_t at : rim) s.pixels[at] = 0;
    }
}

void blit(Surface& dst, int32_t dx, int32_t dy, const Surface& src, Rect srcRect, const Rect& clip) {
    // Clip the source rect to the source, then the destination to dst and clip.
    const Rect s = srcRect.clipped(src.bounds());
    if (s.empty()) return;
    dx += s.left - srcRect.left;
    dy += s.top - srcRect.top;
    const Rect d = Rect{dx, dy, dx + s.width(), dy + s.height()}.clipped(clip).clipped(dst.bounds());
    if (d.empty()) return;
    const int32_t sx = s.left + (d.left - dx);
    const int32_t sy = s.top + (d.top - dy);
    std::vector<uint32_t> before;
    const bool carry = src.letters.any() && &src != &dst;
    if (carry) {
        before.resize(size_t(d.width()) * size_t(d.height()));
        for (int32_t y = 0; y < d.height(); ++y)
            std::memcpy(&before[size_t(y) * size_t(d.width())], &dst.pixels[size_t(d.top + y) * dst.width + d.left], size_t(d.width()) * 4);
    }
    for (int32_t y = 0; y < d.height(); ++y) {
        const uint32_t* in = &src.pixels[size_t(sy + y) * src.width + sx];
        uint32_t* out = &dst.pixels[size_t(d.top + y) * dst.width + d.left];
        for (int32_t x = 0; x < d.width(); ++x) {
            const uint32_t p = in[x];
            const uint32_t a = p >> 24;
            if (a == 255) {
                out[x] = p;
            } else if (a != 0) {
                // (Each color on its own: divided together, what is left over from one spills into the next.)
                out[x] = overPoint(p, out[x]);
            }
        }
    }
    if (carry) carryLetters(dst, d, before, src, sx, sy);
}

void blitAdded(Surface& dst, int32_t dx, int32_t dy, const Surface& src, Rect srcRect, const Rect& clip, uint32_t amount) {
    if (amount == 0) return;
    const Rect s = srcRect.clipped(src.bounds());
    if (s.empty()) return;
    dx += s.left - srcRect.left;
    dy += s.top - srcRect.top;
    const Rect d = Rect{dx, dy, dx + s.width(), dy + s.height()}.clipped(clip).clipped(dst.bounds());
    if (d.empty()) return;
    const int32_t sx = s.left + (d.left - dx);
    const int32_t sy = s.top + (d.top - dy);
    for (int32_t y = 0; y < d.height(); ++y) {
        const uint32_t* in = &src.pixels[size_t(sy + y) * src.width + sx];
        uint32_t* out = &dst.pixels[size_t(d.top + y) * dst.width + d.left];
        for (int32_t x = 0; x < d.width(); ++x) {
            const uint32_t p = in[x];
            const uint32_t a = (p >> 24) * std::min<uint32_t>(amount, 255) / 255;
            if (a == 0) continue;
            const uint32_t q = out[x];
            const uint32_t r = std::min<uint32_t>((q & 0xFFu) + (p & 0xFFu) * a / 255, 255);
            const uint32_t g = std::min<uint32_t>(((q >> 8) & 0xFFu) + ((p >> 8) & 0xFFu) * a / 255, 255);
            const uint32_t b = std::min<uint32_t>(((q >> 16) & 0xFFu) + ((p >> 16) & 0xFFu) * a / 255, 255);
            out[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
    }
}

void fill(Surface& dst, Rect area, uint32_t color) {
    const Rect d = area.clipped(dst.bounds());
    if (dst.letters.any()) {
        if (d.left <= 0 && d.top <= 0 && d.right >= dst.width && d.bottom >= dst.height) {
            dst.letters.clear();
        } else {
            std::vector<Letter>& list = dst.letters.list();
            list.erase(std::remove_if(list.begin(), list.end(), [&](const Letter& l) { return l.box.clipped(d).width() == l.box.width() &&
                                                                                                 l.box.clipped(d).height() == l.box.height(); }),
                       list.end());
        }
    }
    for (int32_t y = d.top; y < d.bottom; ++y) {
        std::fill_n(&dst.pixels[size_t(y) * dst.width + d.left], d.width(), color);
    }
}

void darken(Surface& dst, Rect area, uint32_t amount) {
    const Rect d = area.clipped(dst.bounds());
    const uint32_t keep = 255 - std::min<uint32_t>(amount, 255);
    for (int32_t y = d.top; y < d.bottom; ++y) {
        uint32_t* row = &dst.pixels[size_t(y) * dst.width + d.left];
        for (int32_t x = 0; x < d.width(); ++x) {
            const uint32_t q = row[x];
            const uint32_t rb = (((q & 0xFF00FFu) * keep) >> 8) & 0xFF00FFu;
            const uint32_t g = (((q & 0x00FF00u) * keep) >> 8) & 0x00FF00u;
            row[x] = 0xFF000000u | rb | g;
        }
    }
}

Surface scaledWhole(const Surface& s, int factor) {
    factor = std::max(factor, 1);
    Surface out(s.width * factor, s.height * factor);
    if (s.pixels.empty()) return out;
    for (int32_t y = 0; y < out.height; ++y) {
        const uint32_t* in = &s.pixels[size_t(y / factor) * size_t(s.width)];
        uint32_t* to = &out.pixels[size_t(y) * size_t(out.width)];
        for (int32_t x = 0; x < out.width; ++x) to[x] = in[x / factor];
    }
    return out;
}

}  // namespace krol::game
