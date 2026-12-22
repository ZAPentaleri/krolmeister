// Part of the Krolmeister Project (2019-2026).

#include "native_text.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace krol::game {

namespace {

size_t indexIn(const Rect& box, int32_t x, int32_t y) { return size_t(y - box.top) * size_t(box.width()) + size_t(x - box.left); }

uint32_t pointOf(const Surface& s, int32_t x, int32_t y) { return s.pixels[size_t(y) * size_t(s.width) + size_t(x)]; }

// Whether the letter still shows anywhere inside the area where it changed a point of the frame.
bool shows(const Letter& l, const Surface& frame, const Rect& area) {
    const Rect b = l.box.clipped(area);
    for (int32_t y = b.top; y < b.bottom; ++y) {
        for (int32_t x = b.left; x < b.right; ++x) {
            const size_t i = indexIn(l.box, x, y);
            if (l.before[i] != l.after[i] && l.showsAt(x, y, pointOf(frame, x, y))) return true;
        }
    }
    return false;
}

}  // namespace

NativeText nativeText(const Surface& frame, const Rect& asked, int32_t width, int32_t height) {
    NativeText out;
    const Rect part = asked.clipped(frame.bounds());
    out.width = std::max(width, 1);
    out.height = std::max(height, 1);
    out.base.resize(std::max(part.width(), 0), std::max(part.height(), 0));
    for (int32_t y = 0; y < out.base.height; ++y)
        std::memcpy(&out.base.pixels[size_t(y) * size_t(out.base.width)], &frame.pixels[size_t(part.top + y) * size_t(frame.width) + size_t(part.left)],
                    size_t(out.base.width) * 4);
    if (!frame.letters.any() || part.empty()) return out;
    const double sx = double(out.width) / part.width(), sy = double(out.height) / part.height();

    // The letters that still show, and the points under them given back.
    std::vector<const Letter*> showing;
    for (const Letter& l : *frame.letters.get()) {
        if (shows(l, frame, part)) showing.push_back(&l);
    }
    if (showing.empty()) return out;
    for (const Letter* l : showing) {
        const Rect b = l->box.clipped(part);
        for (int32_t y = b.top; y < b.bottom; ++y) {
            for (int32_t x = b.left; x < b.right; ++x) {
                if (!l->showsAt(x, y, pointOf(frame, x, y))) continue;
                out.base.pixels[size_t(y - part.top) * size_t(out.base.width) + size_t(x - part.left)] = l->before[indexIn(l->box, x, y)];
            }
        }
    }

    // The letters gathered into areas, letters close together in one (each letter wholly in one area).
    struct Area {
        Rect rect;
        std::vector<const Letter*> letters;
    };
    std::vector<Area> areas;
    for (const Letter* l : showing) areas.push_back({l->box.clipped(part), {l}});
    const auto near = [](const Rect& a, const Rect& b) {
        return a.left < b.right + 3 && b.left < a.right + 3 && a.top < b.bottom + 3 && b.top < a.bottom + 3;
    };
    for (bool merged = true; merged;) {
        merged = false;
        for (size_t i = 0; i < areas.size(); ++i) {
            for (size_t j = i + 1; j < areas.size(); ++j) {
                if (!near(areas[i].rect, areas[j].rect)) continue;
                Rect& r = areas[i].rect;
                const Rect& o = areas[j].rect;
                r = {std::min(r.left, o.left), std::min(r.top, o.top), std::max(r.right, o.right), std::max(r.bottom, o.bottom)};
                areas[i].letters.insert(areas[i].letters.end(), areas[j].letters.begin(), areas[j].letters.end());
                areas.erase(areas.begin() + std::ptrdiff_t(j));
                merged = true;
                --j;
            }
        }
    }
    // (Each area's letters in the order they were drawn, a later one over an earlier.)
    const auto order = [&](const Letter* l) { return l - frame.letters.get()->data(); };

    std::vector<uint8_t> cover;
    for (Area& area : areas) {
        std::sort(area.letters.begin(), area.letters.end(), [&](const Letter* a, const Letter* b) { return order(a) < order(b); });
        const int32_t left = std::clamp(int32_t(std::floor((area.rect.left - part.left) * sx)), 0, out.width);
        const int32_t top = std::clamp(int32_t(std::floor((area.rect.top - part.top) * sy)), 0, out.height);
        const int32_t right = std::clamp(int32_t(std::ceil((area.rect.right - part.left) * sx)), 0, out.width);
        const int32_t bottom = std::clamp(int32_t(std::ceil((area.rect.bottom - part.top) * sy)), 0, out.height);
        if (right <= left || bottom <= top) continue;
        const int32_t w = right - left, h = bottom - top;
        // (Mixed with the alpha multiplied in, then given without it.)
        std::vector<float> mix(size_t(w) * size_t(h) * 4, 0.0f);
        for (const Letter* l : area.letters) {
            int gl = 0, gt = 0, gw = 0, gh = 0;
            if (!l->shapes || !l->shapes->cover(l->glyph, l->scaleX * sx, l->scaleY * sy, cover, gl, gt, gw, gh)) continue;
            const int32_t ox = int32_t(std::lround((l->x - part.left) * sx)) + gl - left;
            const int32_t oy = int32_t(std::lround((l->y - part.top) * sy)) + gt - top;
            const float alpha = float(l->color[0]) / (255.0f * 255.0f);
            const float r = float(l->color[1]) / 255.0f, g = float(l->color[2]) / 255.0f, b = float(l->color[3]) / 255.0f;
            for (int v = 0; v < gh; ++v) {
                const int32_t py = oy + v;
                if (py < 0 || py >= h) continue;
                const int32_t gy = part.top + int32_t(std::floor((top + py + 0.5) / sy));
                for (int u = 0; u < gw; ++u) {
                    const uint8_t c = cover[size_t(v) * size_t(gw) + size_t(u)];
                    const int32_t px = ox + u;
                    if (c == 0 || px < 0 || px >= w) continue;
                    const int32_t gx = part.left + int32_t(std::floor((left + px + 0.5) / sx));
                    if (!l->box.contains(gx, gy) || !l->showsAt(gx, gy, pointOf(frame, gx, gy))) continue;
                    const float a = float(c) * alpha;
                    float* m = &mix[(size_t(py) * size_t(w) + size_t(px)) * 4];
                    m[0] = r * a + m[0] * (1 - a);
                    m[1] = g * a + m[1] * (1 - a);
                    m[2] = b * a + m[2] * (1 - a);
                    m[3] = a + m[3] * (1 - a);
                }
            }
        }
        TextPatch patch;
        patch.left = left;
        patch.top = top;
        patch.pixels.resize(w, h, 0);
        bool any = false;
        for (size_t i = 0; i < patch.pixels.pixels.size(); ++i) {
            const float* m = &mix[i * 4];
            if (m[3] <= 0.0f) continue;
            const auto byte = [&](float v) { return uint32_t(std::clamp(int(std::lround(v / m[3] * 255.0f)), 0, 255)); };
            const uint32_t a = uint32_t(std::clamp(int(std::lround(m[3] * 255.0f)), 0, 255));
            if (a == 0) continue;
            patch.pixels.pixels[i] = (a << 24) | (byte(m[2]) << 16) | (byte(m[1]) << 8) | byte(m[0]);
            any = true;
        }
        if (any) out.patches.push_back(std::move(patch));
    }
    return out;
}

void layPatches(const NativeText& text, uint32_t* pixels, int32_t stride, bool bgr) {
    for (const TextPatch& patch : text.patches) {
        const Surface& p = patch.pixels;
        for (int32_t y = 0; y < p.height; ++y) {
            const int32_t oy = patch.top + y;
            if (oy < 0 || oy >= text.height) continue;
            uint32_t* row = pixels + size_t(oy) * size_t(stride);
            for (int32_t x = 0; x < p.width; ++x) {
                const int32_t ox = patch.left + x;
                if (ox < 0 || ox >= text.width) continue;
                uint32_t q = p.pixels[size_t(y) * size_t(p.width) + size_t(x)];
                if ((q >> 24) == 0) continue;
                if (bgr) q = (q & 0xFF00FF00u) | ((q & 0xFFu) << 16) | ((q >> 16) & 0xFFu);
                const uint32_t a = q >> 24, keep = 255 - a, d = row[ox];
                const uint32_t c0 = ((q & 0xFFu) * a + (d & 0xFFu) * keep) / 255;
                const uint32_t c1 = (((q >> 8) & 0xFFu) * a + ((d >> 8) & 0xFFu) * keep) / 255;
                const uint32_t c2 = (((q >> 16) & 0xFFu) * a + ((d >> 16) & 0xFFu) * keep) / 255;
                row[ox] = 0xFF000000u | (c2 << 16) | (c1 << 8) | c0;
            }
        }
    }
}

Surface composeNative(const NativeText& text, bool smooth) {
    Surface out(text.width, text.height);
    const Surface& s = text.base;
    if (s.width <= 0 || s.height <= 0) return out;
    // (Each point's place in the base, its middle lined up with the base's points' middles: the nearest point, or the
    // two either side and the share of the second in 256ths.)
    struct Step {
        int32_t a, b;
        uint32_t share;
    };
    const auto steps = [&](int32_t count, int32_t from) {
        std::vector<Step> list(static_cast<size_t>(count));
        const double k = double(from) / double(count);
        for (int32_t i = 0; i < count; ++i) {
            if (!smooth) {
                const int32_t n = std::min(int32_t((i + 0.5) * k), from - 1);
                list[size_t(i)] = {n, n, 0};
                continue;
            }
            const double f = std::max(0.0, (i + 0.5) * k - 0.5);
            const int32_t a = std::min(int32_t(f), from - 1);
            list[size_t(i)] = {a, std::min(a + 1, from - 1), uint32_t((f - a) * 256.0)};
        }
        return list;
    };
    const std::vector<Step> across = steps(out.width, s.width), down = steps(out.height, s.height);
    for (int32_t y = 0; y < out.height; ++y) {
        const Step& dy = down[size_t(y)];
        const uint32_t* r0 = &s.pixels[size_t(dy.a) * size_t(s.width)];
        const uint32_t* r1 = &s.pixels[size_t(dy.b) * size_t(s.width)];
        uint32_t* to = &out.pixels[size_t(y) * size_t(out.width)];
        for (int32_t x = 0; x < out.width; ++x) {
            const Step& dx = across[size_t(x)];
            if (dx.share == 0 && dy.share == 0) {
                to[x] = r0[dx.a] | 0xFF000000u;
                continue;
            }
            const uint32_t a = r0[dx.a], b = r0[dx.b], c = r1[dx.a], d = r1[dx.b];
            uint32_t p = 0xFF000000u;
            for (int shift = 0; shift < 24; shift += 8) {
                const uint32_t t = ((a >> shift) & 0xFF) * (256 - dx.share) + ((b >> shift) & 0xFF) * dx.share;
                const uint32_t f = ((c >> shift) & 0xFF) * (256 - dx.share) + ((d >> shift) & 0xFF) * dx.share;
                p |= (((t * (256 - dy.share) + f * dy.share) >> 16) & 0xFF) << shift;
            }
            to[x] = p;
        }
    }
    layPatches(text, out.pixels.data(), out.width, false);
    return out;
}

}  // namespace krol::game
