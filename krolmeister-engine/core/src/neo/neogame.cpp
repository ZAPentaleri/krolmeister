// Part of the Krolmeister Project (2019-2026).
// NEO's engine (see neogame.h): the Lua state, and the functions the runtime draws, plays and keeps with (the table
// `host`, for the runtime only; a game's scripts use `neo`).
#include "neogame.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string_view>

#include "babble.h"
#include "fontcheck.h"
#include "mediaparts.h"
#include "models.h"
#include "panoramas.h"
#include "physics.h"
#include "../lua/lua_libraries.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace krol::neo {

// The runtime's Lua, joined from src/neo/runtime/ by the build (neoruntime.cpp).
extern const char kNeoRuntime[];
#ifdef KROL_TEST_TOOLS
extern const char kNeoRuntimeParts[];
#endif

namespace {

NeoGame* self(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "neo_game");
    auto* game = static_cast<NeoGame*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return game;
}

int32_t argInt(lua_State* L, int i, int32_t fallback = 0) {
    return lua_isnumber(L, i) ? int32_t(std::floor(lua_tonumber(L, i) + 0.5)) : fallback;
}
uint32_t argByte(lua_State* L, int i, uint32_t fallback = 255) {
    return lua_isnumber(L, i) ? uint32_t(std::clamp(argInt(L, i), 0, 255)) : fallback;
}

// ── drawing ──────────────────────────────────────────────────────────────────
// A point of color laid over the screen (or a layer) at its opacity. Over a point that is itself partly see-through
// (on a layer), the two are joined as one laid over the other, so that the layer keeps how much it covers.
inline void blend(game::Surface& s, int32_t x, int32_t y, uint32_t r, uint32_t g, uint32_t b, uint32_t a, const game::Rect& clip) {
    if (!clip.contains(x, y) || a == 0) return;
    uint32_t& p = s.pixels[size_t(y) * s.width + x];
    if (a >= 255) {
        p = game::rgb(r, g, b);
        return;
    }
    const uint32_t keep = 255 - a;
    const uint32_t pr = p & 0xFF, pg = (p >> 8) & 0xFF, pb = (p >> 16) & 0xFF, pa = p >> 24;
    if (pa == 255) {
        p = game::rgb((r * a + pr * keep) / 255, (g * a + pg * keep) / 255, (b * a + pb * keep) / 255);
        return;
    }
    const uint32_t under = pa * keep / 255, out = a + under;
    if (out == 0) return;
    p = (out << 24) | (((b * a + pb * under) / out) << 16) | (((g * a + pg * under) / out) << 8) | ((r * a + pr * under) / out);
}

// ── blend modes, warps and layers ────────────────────────────────────────────
// How a color is laid over what is under it: as it is (normal), or mixed with it, each channel on its own.
enum class Mode { Normal, Multiply, Screen, Add, Overlay, Darken, Lighten };

Mode modeNamed(const char* name) {
    if (!name) return Mode::Normal;
    const std::string n = name;
    if (n == "multiply") return Mode::Multiply;
    if (n == "screen") return Mode::Screen;
    if (n == "add") return Mode::Add;
    if (n == "overlay") return Mode::Overlay;
    if (n == "darken") return Mode::Darken;
    if (n == "lighten") return Mode::Lighten;
    return Mode::Normal;
}

inline double mixed(Mode m, double s, double d) {
    switch (m) {
        case Mode::Multiply: return s * d;
        case Mode::Screen: return s + d - s * d;
        case Mode::Add: return std::min(1.0, s + d);
        case Mode::Overlay: return d < 0.5 ? 2 * s * d : 1 - 2 * (1 - s) * (1 - d);
        case Mode::Darken: return std::min(s, d);
        case Mode::Lighten: return std::max(s, d);
        default: return s;
    }
}

// A point laid over another in a blend mode: where nothing is under it, it shows as it is; where something is, the
// mode's mix of the two shows, as much as the point covers.
inline void blendMode(game::Surface& s, int32_t x, int32_t y, uint32_t r, uint32_t g, uint32_t b, uint32_t a, Mode m, const game::Rect& clip) {
    if (m == Mode::Normal) {
        blend(s, x, y, r, g, b, a, clip);
        return;
    }
    if (!clip.contains(x, y) || a == 0) return;
    uint32_t& p = s.pixels[size_t(y) * s.width + x];
    const double sa = a / 255.0, da = (p >> 24) / 255.0;
    const double outA = sa + da * (1 - sa);
    if (outA <= 0) return;
    const uint32_t src[3] = {r, g, b};
    uint32_t out[3];
    for (int k = 0; k < 3; ++k) {
        const double cs = src[k] / 255.0, cb = ((p >> (8 * k)) & 0xFF) / 255.0;
        const double c = (sa * (1 - da) * cs + sa * da * mixed(m, cs, cb) + (1 - sa) * da * cb) / outA;
        out[k] = uint32_t(std::clamp(std::floor(c * 255 + 0.5), 0.0, 255.0));
    }
    p = (uint32_t(std::floor(outA * 255 + 0.5)) << 24) | (out[2] << 16) | (out[1] << 8) | out[0];
}

// A surface's part laid at a place, at an opacity (0 to 255) and in a blend mode.
void layDown(game::Surface& dst, int32_t dx, int32_t dy, const game::Surface& src, const game::Rect& part, uint32_t opacity, Mode m,
             const game::Rect& clip) {
    const game::Rect from = part.clipped(src.bounds());
    for (int32_t y = from.top; y < from.bottom; ++y)
        for (int32_t x = from.left; x < from.right; ++x) {
            const uint32_t p = src.pixels[size_t(y) * src.width + x];
            const uint32_t a = (p >> 24) * opacity / 255;
            if (a) blendMode(dst, x - part.left + dx, y - part.top + dy, p & 0xFF, (p >> 8) & 0xFF, (p >> 16) & 0xFF, a, m, clip);
        }
}

// The plane's map that takes the unit square's corners (0,0), (1,0), (1,1), (0,1) to a quadrilateral's four, its
// lines kept straight (as a flat thing seen in perspective), and its inverse, from the screen back to the square.
struct Projection {
    double m[9];  // x = (m0 u + m1 v + m2) / w, y = (m3 u + m4 v + m5) / w, w = m6 u + m7 v + m8
    double inv[9];
    bool ok = false;

    explicit Projection(const double q[8]) {
        const double x0 = q[0], y0 = q[1], x1 = q[2], y1 = q[3], x2 = q[4], y2 = q[5], x3 = q[6], y3 = q[7];
        const double sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
        double g = 0, h = 0;
        if (std::fabs(sx) > 1e-9 || std::fabs(sy) > 1e-9) {
            const double dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2;
            const double den = dx1 * dy2 - dx2 * dy1;
            if (std::fabs(den) < 1e-12) return;
            g = (sx * dy2 - dx2 * sy) / den;
            h = (dx1 * sy - sx * dy1) / den;
        }
        const double mm[9] = {x1 - x0 + g * x1, x3 - x0 + h * x3, x0, y1 - y0 + g * y1, y3 - y0 + h * y3, y0, g, h, 1};
        std::copy(mm, mm + 9, m);
        const double A = m[4] * m[8] - m[5] * m[7], B = m[5] * m[6] - m[3] * m[8], C = m[3] * m[7] - m[4] * m[6];
        const double det = m[0] * A + m[1] * B + m[2] * C;
        if (std::fabs(det) < 1e-12) return;
        const double ii[9] = {A, m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4],
                              B, m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
                              C, m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
        for (int k = 0; k < 9; ++k) inv[k] = ii[k] / det;
        ok = true;
    }
    // A point of the screen as a point of the unit square; false when it lies on the plane's horizon.
    bool back(double x, double y, double& u, double& v) const {
        const double w = inv[6] * x + inv[7] * y + inv[8];
        if (std::fabs(w) < 1e-12) return false;
        u = (inv[0] * x + inv[1] * y + inv[2]) / w;
        v = (inv[3] * x + inv[4] * y + inv[5]) / w;
        return true;
    }
};

// A part of a surface (sx, sy, sw, sh, in its own points) laid onto a quadrilateral of the screen (its corners for
// the part's top left, top right, bottom right, bottom left), each point taken from the part with its four
// neighbors weighed, at an opacity and in a blend mode.
void layWarped(game::Surface& dst, const game::Surface& src, double sx, double sy, double sw, double sh, const double q[8], uint32_t opacity,
               Mode m, const game::Rect& clip) {
    const Projection pr(q);
    if (!pr.ok || sw <= 0 || sh <= 0) return;
    double left = q[0], right = q[0], top = q[1], bottom = q[1];
    for (int k = 1; k < 4; ++k) {
        left = std::min(left, q[k * 2]), right = std::max(right, q[k * 2]);
        top = std::min(top, q[k * 2 + 1]), bottom = std::max(bottom, q[k * 2 + 1]);
    }
    const game::Rect box = game::Rect{int32_t(std::floor(left)), int32_t(std::floor(top)), int32_t(std::ceil(right)) + 1,
                                      int32_t(std::ceil(bottom)) + 1}
                               .clipped(clip)
                               .clipped(dst.bounds());
    const game::Rect within =
        game::Rect{int32_t(std::floor(sx)), int32_t(std::floor(sy)), int32_t(std::ceil(sx + sw)), int32_t(std::ceil(sy + sh))}.clipped(src.bounds());
    if (within.empty() || box.empty()) return;
    auto at = [&](int32_t x, int32_t y) {
        x = std::clamp(x, within.left, within.right - 1);
        y = std::clamp(y, within.top, within.bottom - 1);
        return src.pixels[size_t(y) * src.width + x];
    };
    for (int32_t y = box.top; y < box.bottom; ++y)
        for (int32_t x = box.left; x < box.right; ++x) {
            double u, v;
            if (!pr.back(x + 0.5, y + 0.5, u, v) || u < 0 || v < 0 || u >= 1 || v >= 1) continue;
            const double fx = sx + u * sw - 0.5, fy = sy + v * sh - 0.5;
            const int32_t ix = int32_t(std::floor(fx)), iy = int32_t(std::floor(fy));
            const double ax = fx - ix, ay = fy - iy;
            const uint32_t ps[4] = {at(ix, iy), at(ix + 1, iy), at(ix, iy + 1), at(ix + 1, iy + 1)};
            const double wt[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
            // (Weighed by how much each neighbor covers, so that a see-through neighbor lends no color.)
            double c[3] = {0, 0, 0}, alpha = 0;
            for (int k = 0; k < 4; ++k) {
                const double pa = (ps[k] >> 24) * wt[k];
                alpha += pa;
                for (int ch = 0; ch < 3; ++ch) c[ch] += ((ps[k] >> (8 * ch)) & 0xFF) * pa;
            }
            if (alpha <= 0) continue;
            const uint32_t a = std::min(255u, uint32_t(std::floor(alpha * opacity / 255 + 0.5)));
            blendMode(dst, x, y, uint32_t(c[0] / alpha + 0.5), uint32_t(c[1] / alpha + 0.5), uint32_t(c[2] / alpha + 0.5), a, m, clip);
        }
}

bool argQuad(lua_State* L, int i, double q[8]) {
    if (!lua_istable(L, i) || lua_objlen(L, i) < 8) return false;
    for (int k = 0; k < 8; ++k) {
        lua_rawgeti(L, i, k + 1);
        q[k] = lua_tonumber(L, -1);
        lua_pop(L, 1);
    }
    return true;
}

void fillBlend(game::Surface& s, const game::Rect& area, uint32_t r, uint32_t g, uint32_t b, uint32_t a, const game::Rect& clip) {
    const game::Rect d = area.clipped(clip);
    for (int32_t y = d.top; y < d.bottom; ++y)
        for (int32_t x = d.left; x < d.right; ++x) blend(s, x, y, r, g, b, a, clip);
}

struct Color {
    uint32_t r, g, b, a;
};

Color argColor(lua_State* L, int first) {
    return {argByte(L, first, 0), argByte(L, first + 1, 0), argByte(L, first + 2, 0), argByte(L, first + 3, 255)};
}

void lineBlend(game::Surface& s, double x1, double y1, double x2, double y2, int32_t thick, Color c, const game::Rect& clip) {
    const double dx = x2 - x1, dy = y2 - y1;
    const int steps = std::max(1, int(std::max(std::fabs(dx), std::fabs(dy))));
    const int32_t half = thick / 2;
    // (Each point of the line a square of the thickness. A see-through line lays each point once: the points already
    // laid are marked, over the line's own bounds.)
    const int32_t left = int32_t(std::floor(std::min(x1, x2))) - half - 1, top = int32_t(std::floor(std::min(y1, y2))) - half - 1;
    const int32_t wide = int32_t(std::fabs(dx)) + thick + 3, high = int32_t(std::fabs(dy)) + thick + 3;
    std::vector<uint8_t> laid;
    if (c.a < 255) laid.assign(size_t(wide) * high, 0);
    for (int i = 0; i <= steps; ++i) {
        const int32_t cx = int32_t(std::floor(x1 + dx * i / steps + 0.5)), cy = int32_t(std::floor(y1 + dy * i / steps + 0.5));
        for (int32_t y = cy - half; y < cy - half + thick; ++y)
            for (int32_t x = cx - half; x < cx - half + thick; ++x) {
                if (!clip.contains(x, y)) continue;
                if (!laid.empty()) {
                    const int32_t lx = x - left, ly = y - top;
                    if (lx < 0 || ly < 0 || lx >= wide || ly >= high) continue;
                    uint8_t& seen = laid[size_t(ly) * wide + lx];
                    if (seen) continue;
                    seen = 1;
                }
                blend(s, x, y, c.r, c.g, c.b, c.a, clip);
            }
    }
}

void polyFill(game::Surface& s, const std::vector<double>& pts, Color c, const game::Rect& clip) {
    const size_t n = pts.size() / 2;
    if (n < 3) return;
    double top = pts[1], bottom = pts[1];
    for (size_t i = 0; i < n; ++i) top = std::min(top, pts[i * 2 + 1]), bottom = std::max(bottom, pts[i * 2 + 1]);
    const int32_t y0 = std::max<int32_t>(clip.top, int32_t(std::floor(top))), y1 = std::min<int32_t>(clip.bottom, int32_t(std::ceil(bottom)));
    std::vector<double> xs;
    for (int32_t y = y0; y < y1; ++y) {
        const double cy = y + 0.5;
        xs.clear();
        for (size_t i = 0; i < n; ++i) {
            const double ax = pts[i * 2], ay = pts[i * 2 + 1];
            const double bx = pts[((i + 1) % n) * 2], by = pts[((i + 1) % n) * 2 + 1];
            if ((ay <= cy && by > cy) || (by <= cy && ay > cy)) xs.push_back(ax + (cy - ay) / (by - ay) * (bx - ax));
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            const int32_t from = int32_t(std::ceil(xs[k] - 0.5)), to = int32_t(std::ceil(xs[k + 1] - 0.5));
            for (int32_t x = from; x < to; ++x) blend(s, x, y, c.r, c.g, c.b, c.a, clip);
        }
    }
}

std::vector<double> argPoints(lua_State* L, int i) {
    std::vector<double> pts;
    if (!lua_istable(L, i)) return pts;
    const size_t n = lua_objlen(L, i);
    for (size_t k = 1; k <= n; ++k) {
        lua_rawgeti(L, i, int(k));
        pts.push_back(lua_tonumber(L, -1));
        lua_pop(L, 1);
    }
    return pts;
}

// host.screen() -> width, height
int hScreen(lua_State* L) {
    NeoGame* g = self(L);
    lua_pushinteger(L, g->canvas().width);
    lua_pushinteger(L, g->canvas().height);
    return 2;
}
// host.clip(x, y, w, h); with nothing, the whole screen
int hClip(lua_State* L) {
    NeoGame* g = self(L);
    if (lua_isnumber(L, 1)) {
        const int32_t x = argInt(L, 1), y = argInt(L, 2);
        g->setClip({x, y, x + argInt(L, 3), y + argInt(L, 4)});
    } else {
        g->setClip(g->canvas().bounds());
    }
    return 0;
}
// host.fill(x, y, w, h, r, g, b, a)
int hFill(lua_State* L) {
    NeoGame* g = self(L);
    const int32_t x = argInt(L, 1), y = argInt(L, 2);
    const Color c = argColor(L, 5);
    fillBlend(g->canvas(), {x, y, x + argInt(L, 3), y + argInt(L, 4)}, c.r, c.g, c.b, c.a, g->clip());
    return 0;
}
// host.frame(x, y, w, h, thickness, r, g, b, a): a rectangle's edge, inside it
int hFrame(lua_State* L) {
    NeoGame* g = self(L);
    const int32_t x = argInt(L, 1), y = argInt(L, 2), w = argInt(L, 3), h = argInt(L, 4), t = std::max(1, argInt(L, 5, 1));
    const Color c = argColor(L, 6);
    auto& s = g->canvas();
    fillBlend(s, {x, y, x + w, y + t}, c.r, c.g, c.b, c.a, g->clip());
    fillBlend(s, {x, y + h - t, x + w, y + h}, c.r, c.g, c.b, c.a, g->clip());
    fillBlend(s, {x, y + t, x + t, y + h - t}, c.r, c.g, c.b, c.a, g->clip());
    fillBlend(s, {x + w - t, y + t, x + w, y + h - t}, c.r, c.g, c.b, c.a, g->clip());
    return 0;
}
// host.line(x1, y1, x2, y2, thickness, r, g, b, a)
int hLine(lua_State* L) {
    NeoGame* g = self(L);
    lineBlend(g->canvas(), lua_tonumber(L, 1), lua_tonumber(L, 2), lua_tonumber(L, 3), lua_tonumber(L, 4), std::max(1, argInt(L, 5, 1)),
              argColor(L, 6), g->clip());
    return 0;
}
// host.poly({x1, y1, x2, y2, ...}, filled, thickness, r, g, b, a)
int hPoly(lua_State* L) {
    NeoGame* g = self(L);
    const std::vector<double> pts = argPoints(L, 1);
    const Color c = argColor(L, 4);
    if (lua_toboolean(L, 2)) {
        polyFill(g->canvas(), pts, c, g->clip());
    } else {
        const size_t n = pts.size() / 2;
        for (size_t i = 0; i < n; ++i)
            lineBlend(g->canvas(), pts[i * 2], pts[i * 2 + 1], pts[((i + 1) % n) * 2], pts[((i + 1) % n) * 2 + 1], std::max(1, argInt(L, 3, 1)), c,
                      g->clip());
    }
    return 0;
}
// host.ellipse(cx, cy, rx, ry, filled, thickness, r, g, b, a)
int hEllipse(lua_State* L) {
    NeoGame* g = self(L);
    const double cx = lua_tonumber(L, 1), cy = lua_tonumber(L, 2), rx = std::max(0.5, lua_tonumber(L, 3)), ry = std::max(0.5, lua_tonumber(L, 4));
    const bool filled = lua_toboolean(L, 5);
    const double t = std::max(1, argInt(L, 6, 1));
    const Color c = argColor(L, 7);
    auto& s = g->canvas();
    const int32_t y0 = int32_t(std::floor(cy - ry)), y1 = int32_t(std::ceil(cy + ry));
    const int32_t x0 = int32_t(std::floor(cx - rx)), x1 = int32_t(std::ceil(cx + rx));
    for (int32_t y = y0; y <= y1; ++y)
        for (int32_t x = x0; x <= x1; ++x) {
            const double nx = (x + 0.5 - cx) / rx, ny = (y + 0.5 - cy) / ry;
            const double d = nx * nx + ny * ny;
            if (d > 1) continue;
            if (!filled) {
                const double ix = (x + 0.5 - cx) / std::max(0.5, rx - t), iy = (y + 0.5 - cy) / std::max(0.5, ry - t);
                if (ix * ix + iy * iy < 1) continue;
            }
            blend(s, x, y, c.r, c.g, c.b, c.a, g->clip());
        }
    return 0;
}
// host.picture_size(name) -> width, height; nothing when there is no such picture
int hPictureSize(lua_State* L) {
    auto picture = self(L)->picture(luaL_checkstring(L, 1));
    if (!picture) return 0;
    lua_pushinteger(L, picture->width);
    lua_pushinteger(L, picture->height);
    return 2;
}
// host.picture(name, x, y[, w, h[, opacity]]) -> whether it was drawn; with a size, the picture is fitted to it
int hPicture(lua_State* L) {
    NeoGame* g = self(L);
    const std::string name = luaL_checkstring(L, 1);
    std::shared_ptr<const game::Surface> picture = g->picture(name);
    if (!picture) {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (lua_isnumber(L, 4) && lua_isnumber(L, 5)) {
        const int32_t w = argInt(L, 4), h = argInt(L, 5);
        if (w > 0 && h > 0 && (w != picture->width || h != picture->height)) picture = g->pictureSized(name, w, h);
    }
    const int32_t x = argInt(L, 2), y = argInt(L, 3);
    const uint32_t opacity = argByte(L, 6, 255);
    if (opacity >= 255 && !g->onLayer()) {
        game::blit(g->canvas(), x, y, *picture, picture->bounds(), g->clip());
    } else {
        layDown(g->canvas(), x, y, *picture, picture->bounds(), opacity, Mode::Normal, g->clip());
    }
    lua_pushboolean(L, 1);
    return 1;
}
// host.picture_quad(name, sx, sy, sw, sh, {x1, y1, x2, y2, x3, y3, x4, y4}, opacity, blend) -> whether it was drawn:
// the picture's part (sx, sy, sw, sh) laid onto the four corners given (top left, top right, bottom right, bottom
// left), at an opacity (0 to 255) and in a blend mode
int hPictureQuad(lua_State* L) {
    NeoGame* g = self(L);
    std::shared_ptr<const game::Surface> picture = g->picture(luaL_checkstring(L, 1));
    double q[8];
    if (!picture || !argQuad(L, 6, q)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const double sx = lua_isnumber(L, 2) ? lua_tonumber(L, 2) : 0, sy = lua_isnumber(L, 3) ? lua_tonumber(L, 3) : 0;
    const double sw = lua_isnumber(L, 4) ? lua_tonumber(L, 4) : picture->width, sh = lua_isnumber(L, 5) ? lua_tonumber(L, 5) : picture->height;
    layWarped(g->canvas(), *picture, sx, sy, sw, sh, q, argByte(L, 7, 255), modeNamed(lua_tostring(L, 8)), g->clip());
    lua_pushboolean(L, 1);
    return 1;
}
// host.layer_begin(): what is drawn from now goes to a clear layer of its own, until host.layer_end
int hLayerBegin(lua_State* L) {
    self(L)->beginLayer();
    return 0;
}
// host.layer_end(opacity, blend, dx, dy[, {x1, y1, ..., x4, y4}, ax, ay, aw, ah]): the layer laid onto what is
// under it, moved by dx, dy, at an opacity (0 to 255) and in a blend mode; with four corners, its part (ax, ay, aw,
// ah) is laid onto them instead
int hLayerEnd(lua_State* L) {
    NeoGame* g = self(L);
    if (!g->onLayer()) return 0;
    game::Rect area;
    const game::Surface& layer = g->endLayer(&area);
    const uint32_t opacity = argByte(L, 1, 255);
    const Mode m = modeNamed(lua_tostring(L, 2));
    double q[8];
    if (argQuad(L, 5, q)) {
        layWarped(g->canvas(), layer, lua_tonumber(L, 6), lua_tonumber(L, 7), lua_tonumber(L, 8), lua_tonumber(L, 9), q, opacity, m, g->clip());
    } else {
        const int32_t dx = argInt(L, 3), dy = argInt(L, 4);
        layDown(g->canvas(), area.left + dx, area.top + dy, layer, area, opacity, m, g->clip());
    }
    return 0;
}
// host.text(text, x, y, w, h, size, r, g, b, a, alignX, alignY, kind, wrap, measureOnly) -> height, widest line
int hText(lua_State* L) {
    NeoGame* g = self(L);
    const std::string text = luaL_checkstring(L, 1);
    const int32_t x = argInt(L, 2), y = argInt(L, 3), w = argInt(L, 4), h = argInt(L, 5);
    const double size = lua_isnumber(L, 6) ? lua_tonumber(L, 6) : 16;
    const Color c = argColor(L, 7);
    const uint32_t color[4] = {lua_toboolean(L, 15) ? 0u : c.a, c.r, c.g, c.b};
    const std::string kind = lua_isstring(L, 13) ? lua_tostring(L, 13) : "arial";
    double widest = 0;
    const bool wrap = lua_isnone(L, 14) ? true : lua_toboolean(L, 14);
    const game::Rect box{x, y, x + w, y + h};
    if (g->onLayer() && color[0] > 0) {
        // (On a layer, the text is drawn white on black on a surface of its own first; how light each point is, is
        // how much the text covers it, laid onto the layer in the text's color.)
        const double tall = g->typefaces().draw(nullptr, g->clip(), text, kind, size, box, argInt(L, 11, -1), argInt(L, 12, -1), wrap,
                                                color, &widest);
        const int32_t margin = int32_t(size) + 4;
        const game::Rect region =
            game::Rect{x - margin, std::min(y, y + h - int32_t(tall)) - margin, x + w + margin, y + std::max(h, int32_t(tall)) + margin}
                .clipped(g->clip())
                .clipped(g->canvas().bounds());
        if (!region.empty()) {
            static game::Surface ink;
            ink.resize(region.width(), region.height());
            game::fill(ink, ink.bounds(), game::rgb(0, 0, 0));
            const uint32_t white[4] = {color[0], 255, 255, 255};
            g->typefaces().draw(&ink, ink.bounds(), text, kind, size, {x - region.left, y - region.top, x - region.left + w, y - region.top + h},
                                argInt(L, 11, -1), argInt(L, 12, -1), wrap, white, &widest);
            for (int32_t py = 0; py < ink.height; ++py)
                for (int32_t px = 0; px < ink.width; ++px) {
                    const uint32_t cover = ink.pixels[size_t(py) * ink.width + px] & 0xFF;
                    if (cover) blend(g->canvas(), region.left + px, region.top + py, c.r, c.g, c.b, cover, g->clip());
                }
        }
        lua_pushnumber(L, tall);
        lua_pushnumber(L, widest);
        return 2;
    }
    const double height = g->typefaces().draw(&g->canvas(), g->clip(), text, kind, size, box, argInt(L, 11, -1), argInt(L, 12, -1), wrap, color,
                                              &widest);
    lua_pushnumber(L, height);
    lua_pushnumber(L, widest);
    return 2;
}

// ── sound ────────────────────────────────────────────────────────────────────
game::Mixer::Kind kindNamed(const char* name) {
    if (!name) return game::Mixer::kEffects;
    if (std::strcmp(name, "voice") == 0) return game::Mixer::kVoice;
    if (std::strcmp(name, "music") == 0) return game::Mixer::kMusic;
    return game::Mixer::kEffects;
}
// host.sound(channel, name, loops, volume, kind) -> whether it plays (loops 0: until stopped)
int hSound(lua_State* L) {
    NeoGame* g = self(L);
    const int channel = argInt(L, 1);
    auto sound = g->sound(luaL_checkstring(L, 2));
    if (!sound) {
        lua_pushboolean(L, 0);
        return 1;
    }
    g->mixer().setKind(channel, kindNamed(lua_tostring(L, 5)));
    g->mixer().play(channel, sound, uint32_t(std::max(0, argInt(L, 3, 1))), uint32_t(std::clamp(argInt(L, 4, 100), 0, 100)));
    lua_pushboolean(L, 1);
    return 1;
}
// A voice from the host's arguments, from `at` on: pitch, speed, timbre, variation, and (at `customAt`, a table) a
// custom timbre's settings over the named preset's: harmonics = {...}, tone, breath, attack_ms ... (see babble.h).
Voice voiceArgs(lua_State* L, int at, int customAt) {
    Voice voice;
    if (lua_isnumber(L, at)) voice.pitch = lua_tonumber(L, at);
    if (lua_isnumber(L, at + 1)) voice.speed = lua_tonumber(L, at + 1);
    if (lua_isstring(L, at + 2)) voice.timbre = lua_tostring(L, at + 2);
    if (lua_isnumber(L, at + 3)) voice.variation = lua_tonumber(L, at + 3);
    if (lua_istable(L, customAt)) {
        Timbre t;
        timbrePreset(voice.timbre, t);
        lua_pushnil(L);
        while (lua_next(L, customAt) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                const std::string key = lua_tostring(L, -2);
                if (key == "harmonics" && lua_istable(L, -1)) {
                    std::vector<double> mix;
                    for (int i = 1;; ++i) {
                        lua_rawgeti(L, -1, i);
                        const bool number = lua_isnumber(L, -1) != 0;
                        if (number) mix.push_back(lua_tonumber(L, -1));
                        lua_pop(L, 1);
                        if (!number) break;
                    }
                    setTimbreHarmonics(t, mix);
                } else if (lua_type(L, -1) == LUA_TNUMBER) {
                    setTimbreField(t, key, lua_tonumber(L, -1));
                }
            }
            lua_pop(L, 1);
        }
        voice.custom = t;
    }
    return voice;
}
// host.babble(channel, text, pitch, speed, timbre, variation, filter, volume, custom) -> its length in milliseconds
int hBabble(lua_State* L) {
    NeoGame* g = self(L);
    const int channel = argInt(L, 1);
    const Voice voice = voiceArgs(L, 3, 9);
    const std::string filter = lua_isstring(L, 7) ? lua_tostring(L, 7) : "";
    auto sound = std::make_shared<Sound>(babble(luaL_checkstring(L, 2), voice, filter));
    const double ms = sound->sampleRate ? double(sound->samples.size()) * 1000.0 / sound->sampleRate : 0;
    g->mixer().setKind(channel, game::Mixer::kVoice);
    if (!sound->samples.empty()) g->mixer().play(channel, sound, 1, uint32_t(std::clamp(argInt(L, 8, 100), 0, 100)));
    lua_pushnumber(L, ms);
    return 1;
}
// host.voice(channel, name, filter, volume) -> its length in milliseconds; nothing (and no message) when there is no
// such sound: a recorded line, heard as the voices are, through the speaker's filter ("" for none)
int hVoice(lua_State* L) {
    NeoGame* g = self(L);
    const int channel = argInt(L, 1);
    const std::string filter = lua_isstring(L, 3) ? lua_tostring(L, 3) : "";
    auto sound = g->filteredSound(luaL_checkstring(L, 2), filter);
    if (!sound || sound->sampleRate == 0 || sound->channels == 0) return 0;
    g->mixer().setKind(channel, game::Mixer::kVoice);
    g->mixer().play(channel, sound, 1, uint32_t(std::clamp(argInt(L, 4, 100), 0, 100)));
    lua_pushnumber(L, double(sound->samples.size() / sound->channels) * 1000.0 / sound->sampleRate);
    return 1;
}
// host.voice_length(name) -> a recording's length in milliseconds; nothing (and no message) when there is none
int hVoiceLength(lua_State* L) {
    auto sound = self(L)->sound(luaL_checkstring(L, 1), true);
    if (!sound || sound->sampleRate == 0 || sound->channels == 0) return 0;
    lua_pushnumber(L, double(sound->samples.size() / sound->channels) * 1000.0 / sound->sampleRate);
    return 1;
}
// host.stop(channel); with none, every channel
int hStop(lua_State* L) {
    NeoGame* g = self(L);
    if (lua_isnumber(L, 1)) g->mixer().stop(argInt(L, 1));
    else g->mixer().stopAll();
    return 0;
}
int hPlaying(lua_State* L) {
    lua_pushboolean(L, self(L)->mixer().playing(argInt(L, 1)));
    return 1;
}
// host.volume(kind, volume): a kind's loudness, 0 to 100
int hVolume(lua_State* L) {
    self(L)->mixer().setKindVolume(kindNamed(luaL_checkstring(L, 1)), uint32_t(std::clamp(argInt(L, 2, 100), 0, 100)));
    return 0;
}

// ── files, saves and the rest ────────────────────────────────────────────────
int hRead(lua_State* L) {
    const auto bytes = self(L)->readFile(luaL_checkstring(L, 1));
    if (!bytes) return 0;
    lua_pushlstring(L, reinterpret_cast<const char*>(bytes->data()), bytes->size());
    return 1;
}
int hSaveWrite(lua_State* L) {
    size_t n = 0;
    const char* text = luaL_checklstring(L, 2, &n);
    lua_pushboolean(L, self(L)->saveWrite(luaL_checkstring(L, 1), std::string(text, n)));
    return 1;
}
int hSaveRead(lua_State* L) {
    const auto text = self(L)->saveRead(luaL_checkstring(L, 1));
    if (!text) return 0;
    lua_pushlstring(L, text->data(), text->size());
    return 1;
}
int hLog(lua_State* L) {
    self(L)->log(luaL_checkstring(L, 1));
    return 0;
}
int hQuit(lua_State* L) {
    self(L)->quit();
    return 0;
}
// host.text_id(text) -> "x" and eight hexadecimal digits: the FNV-1a hash of the text's bytes (a line's id when it
// has none of its own)
int hTextId(lua_State* L) {
    size_t n = 0;
    const char* text = luaL_checklstring(L, 1, &n);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ uint8_t(text[i])) * 16777619u;
    char id[16];
    std::snprintf(id, sizeof id, "x%08x", unsigned(h));
    lua_pushstring(L, id);
    return 1;
}
// host.language() -> the system's language (a tag; nothing when unknown), and the one to play in whatever the player
// chose (nothing for the player's choice)
int hLanguage(lua_State* L) {
    NeoGame* g = self(L);
    if (g->systemLanguage().empty()) lua_pushnil(L);
    else lua_pushstring(L, g->systemLanguage().c_str());
    if (g->chosenLanguage().empty()) lua_pushnil(L);
    else lua_pushstring(L, g->chosenLanguage().c_str());
    return 2;
}
// host.font(kind, path) -> whether the game's file was read as a typeface for that kind (checked by OTS first, see
// fontcheck.h; a font OTS refuses is logged and not used)
int hFont(lua_State* L) {
    NeoGame* g = self(L);
    const char* kind = luaL_checkstring(L, 1);
    const char* path = luaL_checkstring(L, 2);
    auto bytes = g->readFile(path);
    std::string refused;
    const bool read = bytes && setPackageFont(g->typefaces(), kind, *bytes, &refused);
    if (!refused.empty()) g->log(std::string("typeface ") + path + " not used (OTS: " + refused + ")");
    lua_pushboolean(L, read);
    return 1;
}
// host.font_fallbacks({kind, ...}): the kinds a character is taken from when a text's own face has none for it
int hFontFallbacks(lua_State* L) {
    std::vector<std::string> kinds;
    if (lua_istable(L, 1)) {
        for (int i = 1;; ++i) {
            lua_rawgeti(L, 1, i);
            if (!lua_isstring(L, -1)) {
                lua_pop(L, 1);
                break;
            }
            kinds.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    }
    self(L)->typefaces().fallbacks(std::move(kinds));
    return 0;
}
// host.text_missing(text, kind) -> how many of its characters no typeface can draw
int hTextMissing(lua_State* L) {
    lua_pushnumber(L, double(self(L)->typefaces().missing(luaL_checkstring(L, 1), lua_isstring(L, 2) ? lua_tostring(L, 2) : "arial")));
    return 1;
}
// host.picture_swaps({name = other, ...}, prefix): pictures read from other files in their place (see swapPictures)
int hPictureSwaps(lua_State* L) {
    std::map<std::string, std::string> swaps;
    if (lua_istable(L, 1)) {
        lua_pushnil(L);
        while (lua_next(L, 1) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_isstring(L, -1)) swaps[lua_tostring(L, -2)] = lua_tostring(L, -1);
            lua_pop(L, 1);
        }
    }
    self(L)->swapPictures(std::move(swaps), lua_isstring(L, 2) ? lua_tostring(L, 2) : "");
    return 0;
}
#ifdef KROL_TEST_TOOLS
// host.voice_digest(name, filter) -> a recording's samples through the filter, summed as a whole number (a test aid:
// the same sound and filter give the same number); nothing when there is no such sound
int hVoiceDigest(lua_State* L) {
    auto sound = self(L)->filteredSound(luaL_checkstring(L, 1), lua_isstring(L, 2) ? lua_tostring(L, 2) : "");
    if (!sound) return 0;
    uint64_t sum = 0;
    for (size_t i = 0; i < sound->samples.size(); ++i) sum = sum * 31 + uint64_t(uint16_t(sound->samples[i]));
    lua_pushnumber(L, double(sum % 1000000007ull));
    return 1;
}
// host.babble_digest(text, pitch, speed, timbre, variation, filter, custom) -> the line's babble summed as a whole
// number as voice_digest sums a recording, and its length in milliseconds
int hBabbleDigest(lua_State* L) {
    const Voice voice = voiceArgs(L, 2, 7);
    const Sound sound = babble(luaL_checkstring(L, 1), voice, lua_isstring(L, 6) ? lua_tostring(L, 6) : "");
    uint64_t sum = 0;
    for (size_t i = 0; i < sound.samples.size(); ++i) sum = sum * 31 + uint64_t(uint16_t(sound.samples[i]));
    lua_pushnumber(L, double(sum % 1000000007ull));
    lua_pushnumber(L, sound.sampleRate ? double(sound.samples.size()) * 1000.0 / sound.sampleRate : 0);
    return 2;
}
#endif
// host.random() -> a whole number from 0 to 2^31 - 1, from the game's own seeded generator
int hRandom(lua_State* L) {
    lua_pushnumber(L, double(self(L)->nextRandom()));
    return 1;
}

void pushJson(lua_State* L, const Json& j) {
    switch (j.type) {
        case Json::Type::Null: lua_pushnil(L); break;
        case Json::Type::Bool: lua_pushboolean(L, j.boolean); break;
        case Json::Type::Number: lua_pushnumber(L, j.number); break;
        case Json::Type::String: lua_pushlstring(L, j.string.data(), j.string.size()); break;
        case Json::Type::Array:
            lua_createtable(L, int(j.array.size()), 0);
            for (size_t i = 0; i < j.array.size(); ++i) {
                pushJson(L, j.array[i]);
                lua_rawseti(L, -2, int(i + 1));
            }
            break;
        case Json::Type::Object:
            lua_createtable(L, 0, int(j.object.size()));
            for (const auto& [key, value] : j.object) {
                pushJson(L, value);
                lua_setfield(L, -2, key.c_str());
            }
            break;
    }
}

// host.json(text) -> the JSON text as a Lua value (objects and arrays as tables, null as nothing); nothing, and the
// reason, when it is not JSON
int hJson(lua_State* L) {
    try {
        pushJson(L, Json::parse(luaL_checkstring(L, 1)));
        return 1;
    } catch (const std::exception& ex) {
        lua_pushnil(L);
        lua_pushstring(L, ex.what());
        return 2;
    }
}

// A frame's scripts may not run without end: past a measure far beyond what any frame takes, the frame is given up.
uint32_t frameSteps = 0;
#ifdef KROL_AUTHORING
void authorLineHit(lua_State* L, lua_Debug* ar);
#endif
void frameHook(lua_State* L, lua_Debug* ar) {
#ifdef KROL_AUTHORING
    if (ar->event == LUA_HOOKLINE) {
        authorLineHit(L, ar);
        return;
    }
#endif
    if (++frameSteps > 200) {
        lua_pushstring(L, "a frame ran without end and was given up");
        lua_error(L);
    }
}

#ifdef KROL_AUTHORING
// A line with a breakpoint reached: the runtime's neo_author_hit(source, line, locals) is told, with the running
// function's own values (each as a number, a boolean or text, a table or function by its kind).
void authorLineHit(lua_State* L, lua_Debug* ar) {
    NeoGame* game = self(L);
    if (!game->breakAt(nullptr, ar->currentline)) return;
    if (!lua_getinfo(L, "S", ar) || !game->breakAt(ar->source, ar->currentline)) return;
    const std::string source = ar->source;
    const int line = ar->currentline;
    lua_getglobal(L, "neo_author_hit");
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    lua_pushlstring(L, source.data(), source.size());
    lua_pushinteger(L, line);
    lua_newtable(L);
    for (int i = 1;; ++i) {
        const char* name = lua_getlocal(L, ar, i);
        if (!name) break;
        if (name[0] == '(') {
            lua_pop(L, 1);
            continue;
        }
        const int t = lua_type(L, -1);
        if (t == LUA_TNUMBER || t == LUA_TBOOLEAN || t == LUA_TSTRING) {
            lua_setfield(L, -2, name);
        } else {
            lua_pop(L, 1);
            lua_pushstring(L, lua_typename(L, t));
            lua_setfield(L, -2, name);
        }
    }
    if (lua_pcall(L, 3, 0, 0) != 0) lua_pop(L, 1);
}

// The package's files, with those the editor gave in their place over them.
}  // namespace
class OverlayFiles : public Files {
public:
    explicit OverlayFiles(std::shared_ptr<Files> base) : base_(std::move(base)) {}
    std::optional<Bytes> read(const std::string& path) const override {
        const auto found = given_.find(path);
        if (found != given_.end()) return found->second;
        return base_->read(path);
    }
    std::string where() const override { return base_->where(); }
    void give(const std::string& path, Bytes bytes) { given_[path] = std::move(bytes); }

private:
    std::shared_ptr<Files> base_;
    std::map<std::string, Bytes> given_;
};
namespace {

// Bytes from base64 text (what is not of its alphabet is passed over).
Bytes fromBase64(const std::string& text) {
    Bytes out;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : text) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+') v = 62;
        else if (c == '/') v = 63;
        else continue;
        acc = (acc << 6) | uint32_t(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(uint8_t((acc >> bits) & 0xFF));
        }
    }
    return out;
}

// host.author_breaks({"@game.lua:12", ...}): the lines a Lua breakpoint is on.
int hAuthorBreaks(lua_State* L) {
    std::vector<std::string> at;
    if (lua_istable(L, 1)) {
        for (int i = 1;; ++i) {
            lua_rawgeti(L, 1, i);
            if (!lua_isstring(L, -1)) {
                lua_pop(L, 1);
                break;
            }
            at.push_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    }
    self(L)->setBreakLines(std::move(at));
    return 0;
}
// host.author_file(path, bytes): a file given in place of the package's own.
int hAuthorFile(lua_State* L) {
    size_t n = 0;
    const char* bytes = luaL_checklstring(L, 2, &n);
    self(L)->overlayFile(luaL_checkstring(L, 1), Bytes(bytes, bytes + n));
    return 0;
}
// host.author_base64(text) -> the bytes it holds.
int hAuthorBase64(lua_State* L) {
    const Bytes b = fromBase64(luaL_checkstring(L, 1));
    lua_pushlstring(L, reinterpret_cast<const char*>(b.data()), b.size());
    return 1;
}
// host.author_babble(text, pitch, speed, timbre, variation, filter, custom) -> the line's babble as a WAVE file in
// base64, and its length in milliseconds (the editor plays the engine's own voice)
int hAuthorBabble(lua_State* L) {
    const Voice voice = voiceArgs(L, 2, 7);
    const Sound sound = babble(luaL_checkstring(L, 1), voice, lua_isstring(L, 6) ? lua_tostring(L, 6) : "");
    const std::string b64 = waveBase64(sound);
    lua_pushlstring(L, b64.data(), b64.size());
    lua_pushnumber(L, sound.sampleRate ? double(sound.samples.size()) * 1000.0 / sound.sampleRate : 0);
    return 2;
}
// host.random_state([state]) -> the state of the game's generator, as text; with one given, the generator is set to it
// (the solver keeps it with each snapshot, so that a route found plays back the same).
int hRandomState(lua_State* L) {
    NeoGame* g = self(L);
    if (lua_isstring(L, 1)) g->setRandomState(std::strtoull(lua_tostring(L, 1), nullptr, 10));
    const std::string now = std::to_string(g->randomState());
    lua_pushlstring(L, now.data(), now.size());
    return 1;
}
#endif

}  // namespace

NeoGame::NeoGame(std::shared_ptr<Files> files) : files_(std::move(files)), fonts_(std::make_unique<game::Typefaces>()) {
    const auto raw = files_->read("manifest.json");
    if (!raw) throw Error("This NEO game has no manifest.");
    manifest_ = Json::parse(std::string(raw->begin(), raw->end()));
    if (manifest_["format"].str() != "krolmeister-neo") throw Error("This is not a NEO game's manifest.");
    const int64_t api = manifest_["api"].integer(1);
    if (api < 1 || api > kApi) {
        throw Error("This game was made for NEO API " + std::to_string(api) + ", and this app plays up to API " + std::to_string(kApi) +
                    ". A newer Krolmeister plays it.");
    }
    int32_t w = 1280, h = 800;
    const Json& size = manifest_["screen"];
    if (size.array.size() == 2) {
        w = std::clamp(int32_t(size.array[0].integer(1280)), 160, 3840);
        h = std::clamp(int32_t(size.array[1].integer(800)), 120, 2160);
    }
    // (NEO's text is always drawn smooth: no original's look to keep.)
    fonts_->look(game::TextLook::smoothed);
    screen_.resize(w, h);
    clip_ = screen_.bounds();
    random_ = uint64_t(manifest_["seed"].integer(1));
    if (random_ == 0) random_ = 1;

#ifdef KROL_AUTHORING
    {
        auto overlay = std::make_shared<OverlayFiles>(files_);
        overlay_ = overlay.get();
        files_ = std::move(overlay);
    }
#endif
    L_ = luaL_newstate();
    krol::lua::openGameLibraries(L_);
#ifdef KROL_AUTHORING
    // (The authoring link reads where a change was made and what a breakpoint's line holds: Lua's debug library,
    // kept for the runtime as host.debug.)
    lua_getglobal(L_, "debug");
    lua_setfield(L_, LUA_REGISTRYINDEX, "neo_debug");
#endif
    // (No file, system or module access: a game reads its own files through the engine only.)
    for (const char* name : {"io", "os", "package", "debug", "dofile", "loadfile", "require", "module"}) {
        lua_pushnil(L_);
        lua_setglobal(L_, name);
    }
    lua_pushlightuserdata(L_, this);
    lua_setfield(L_, LUA_REGISTRYINDEX, "neo_game");
    static const luaL_Reg kHost[] = {
        {"screen", hScreen},       {"clip", hClip},           {"fill", hFill},        {"frame", hFrame},       {"line", hLine},
        {"poly", hPoly},           {"ellipse", hEllipse},     {"picture_size", hPictureSize}, {"picture", hPicture},
        {"picture_quad", hPictureQuad}, {"layer_begin", hLayerBegin}, {"layer_end", hLayerEnd},
        {"text", hText},           {"sound", hSound},         {"babble", hBabble},    {"stop", hStop},         {"playing", hPlaying},
        {"volume", hVolume},       {"read", hRead},           {"save_write", hSaveWrite}, {"save_read", hSaveRead},
        {"log", hLog},             {"quit", hQuit},           {"random", hRandom},    {"voice", hVoice},       {"voice_length", hVoiceLength},
        {"text_id", hTextId},      {"language", hLanguage},   {"font", hFont},        {"font_fallbacks", hFontFallbacks},
        {"text_missing", hTextMissing}, {"picture_swaps", hPictureSwaps}, {"json", hJson}, {nullptr, nullptr}};
    lua_newtable(L_);
    luaL_register(L_, nullptr, kHost);
    openPhysics(L_);
    openMedia(L_);
    openPanoramas(L_);
    openModels(L_);
    pushJson(L_, manifest_);
    lua_setfield(L_, -2, "manifest");
    lua_pushinteger(L_, kApi);
    lua_setfield(L_, -2, "api");
#ifdef KROL_AUTHORING
    lua_getfield(L_, LUA_REGISTRYINDEX, "neo_debug");
    lua_setfield(L_, -2, "debug");
    lua_pushcfunction(L_, hAuthorBreaks);
    lua_setfield(L_, -2, "author_breaks");
    lua_pushcfunction(L_, hAuthorFile);
    lua_setfield(L_, -2, "author_file");
    lua_pushcfunction(L_, hAuthorBase64);
    lua_setfield(L_, -2, "author_base64");
    lua_pushcfunction(L_, hAuthorBabble);
    lua_setfield(L_, -2, "author_babble");
    lua_pushcfunction(L_, hRandomState);
    lua_setfield(L_, -2, "random_state");
#endif
#ifdef KROL_TEST_TOOLS
    lua_pushcfunction(L_, hVoiceDigest);
    lua_setfield(L_, -2, "voice_digest");
    lua_pushcfunction(L_, hBabbleDigest);
    lua_setfield(L_, -2, "babble_digest");
#endif
    lua_setglobal(L_, "host");
    std::string_view runtime(kNeoRuntime);
#ifdef KROL_TEST_TOOLS
    std::string fromFolders;
    if (!runtimeFolders_.empty()) {
        try {
            fromFolders = runtimeFromFolders();
        } catch (...) {
            lua_close(L_);
            L_ = nullptr;
            throw;
        }
        runtime = fromFolders;
    }
#endif
    if (luaL_loadbuffer(L_, runtime.data(), runtime.size(), "=neo") != 0 || lua_pcall(L_, 0, 0, 0) != 0) {
        std::string why = lua_tostring(L_, -1);
        lua_close(L_);
        L_ = nullptr;
#ifdef KROL_TEST_TOOLS
        why = placed(why);
#endif
        throw Error("NEO's runtime could not be started: " + why);
    }
}

#ifdef KROL_TEST_TOOLS
// The parts named in kNeoRuntimeParts, each read from the first of the folders that holds it, joined as the build
// joins them (every part but the first without its first line, the project's header).
std::string NeoGame::runtimeFromFolders() {
    std::vector<std::string> folders;
    for (size_t at = 0; at <= runtimeFolders_.size();) {
        const size_t end = std::min(runtimeFolders_.find(';', at), runtimeFolders_.size());
        if (end > at) folders.push_back(runtimeFolders_.substr(at, end - at));
        at = end + 1;
    }
    std::vector<std::string> names;
    for (std::string_view list(kNeoRuntimeParts); !list.empty();) {
        const size_t bar = std::min(list.find('|'), list.size());
        names.emplace_back(list.substr(0, bar));
        list.remove_prefix(std::min(bar + 1, list.size()));
    }
    std::string joined;
    int line = 1;
    runtimeParts_.clear();
    for (const std::string& name : names) {
        std::string text;
        bool found = false;
        for (const std::string& folder : folders) {
            std::ifstream in(std::filesystem::path(folder) / name, std::ios::binary);
            if (!in) continue;
            text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            found = true;
            break;
        }
        if (!found) throw Error("the runtime part " + name + " is in none of the folders " + runtimeFolders_);
        const bool first = runtimeParts_.empty();
        if (!first) {
            const size_t end = text.find('\n');
            text = end == std::string::npos ? std::string() : text.substr(end + 1);
        }
        runtimeParts_.emplace_back(line, name);
        line += int(std::count(text.begin(), text.end(), '\n'));
        joined += text;
    }
    // (A Lua file in a folder that is not a part is not read: said, so that a new file is not missed.)
    for (const std::string& folder : folders) {
        std::error_code err;
        for (const auto& entry : std::filesystem::directory_iterator(folder, err)) {
            const std::string name = entry.path().filename().string();
            if (entry.path().extension() == ".lua" && std::find(names.begin(), names.end(), name) == names.end()) {
                log("not a runtime part, not read: " + (std::filesystem::path(folder) / name).string());
            }
        }
    }
    return joined;
}

std::string NeoGame::placed(const std::string& text) const {
    if (runtimeParts_.empty()) return text;
    std::string out;
    size_t at = 0;
    for (size_t hit; (hit = text.find("neo:", at)) != std::string::npos;) {
        size_t end = hit + 4;
        while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end]))) ++end;
        out += text.substr(at, hit - at);
        if (end == hit + 4 || end >= text.size() || text[end] != ':') {
            out += text.substr(hit, end - hit);
            at = end;
            continue;
        }
        const int line = std::atoi(text.c_str() + hit + 4);
        // (The last part beginning at or before the line; a part after the first begins with its second line.)
        size_t k = 0;
        for (size_t i = 0; i < runtimeParts_.size(); ++i) {
            if (runtimeParts_[i].first <= line) k = i;
        }
        const int local = line - runtimeParts_[k].first + (k == 0 ? 1 : 2);
        out += runtimeParts_[k].second + ":" + std::to_string(local);
        at = end;
    }
    return out + text.substr(at);
}
#endif

NeoGame::~NeoGame() {
    mixer_.stopAll();
    if (L_) lua_close(L_);
}

void NeoGame::setFont(const std::string& kind, Bytes file) { fonts_->set(kind, std::move(file)); }
void NeoGame::setTextLook(game::TextLook look) {
    fonts_->look(look == game::TextLook::original ? game::TextLook::original : game::TextLook::smoothed);
}

void NeoGame::setSketchOnly(bool on) {
    lua_getglobal(L_, "host");
    lua_pushboolean(L_, on);
    lua_setfield(L_, -2, "sketch_only");
    lua_pop(L_, 1);
}

void NeoGame::beginLayer() {
    if (depth_ == layers_.size()) layers_.push_back(std::make_unique<game::Surface>());
    game::Surface& layer = *layers_[depth_];
    if (layer.width != screen_.width || layer.height != screen_.height) layer.resize(screen_.width, screen_.height);
    // (Cleared only where anything can be drawn: the clip as the layer begins.)
    const game::Rect area = clip_.clipped(layer.bounds());
    for (int32_t y = area.top; y < area.bottom; ++y) std::fill_n(&layer.pixels[size_t(y) * layer.width + area.left], area.width(), 0u);
    if (layerAreas_.size() <= depth_) layerAreas_.resize(depth_ + 1);
    layerAreas_[depth_] = area;
    ++depth_;
}

const game::Surface& NeoGame::endLayer(game::Rect* area) {
    --depth_;
    if (area) *area = layerAreas_[depth_];
    return *layers_[depth_];
}

void NeoGame::start() {
    if (started_) return;
    started_ = true;
    // (A game's own typefaces, named in its manifest by kind, each checked by OTS first: see fontcheck.h.)
    for (const auto& [kind, path] : manifest_["fonts"].object) {
        std::string refused;
        if (auto bytes = files_->read(path.str())) {
            if (!setPackageFont(*fonts_, kind, *bytes, &refused) && !refused.empty()) {
                log("typeface " + kind + " not used (OTS: " + refused + "): " + path.str());
            }
        } else {
            log("typeface " + kind + " is missing: " + path.str());
        }
    }
    lua_getglobal(L_, "neo_start");
    if (lua_pcall(L_, 0, 0, 0) != 0) {
        log(std::string("the game could not start: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
    }
}

void NeoGame::pointer(int32_t x, int32_t y, bool down, bool rightDown) {
    pointerX_ = x, pointerY_ = y;
    // (A press and its release are both kept, however quick, until the next frame has seen them.)
    if (down && !down_) pressQueued_ = true;
    if (!down && down_) releaseQueued_ = true;
    if (rightDown && !rightDown_) rightPressQueued_ = true;
    if (!rightDown && rightDown_) rightReleaseQueued_ = true;
    down_ = down, rightDown_ = rightDown;
}

void NeoGame::keyboard(const std::vector<input::KeyAction>& actions) {
    for (const input::KeyAction& a : actions) {
        if (a.kind == input::KeyAction::Key && a.code > 0 && a.code < 256) {
            const auto at = std::find(held_.begin(), held_.end(), a.code);
            if (a.down) {
                keys_.push_back(a.code);
                if (at == held_.end()) held_.push_back(a.code);
                else repeats_.push_back(a.code);
            } else if (at != held_.end()) {
                held_.erase(at);
                keysUp_.push_back(a.code);
            }
        }
        if (a.kind == input::KeyAction::Text) typed_ += a.text;
    }
}

void NeoGame::tick(uint32_t deltaMs) {
    mixer_.pass(deltaMs);
    if (!L_) return;
    frameSteps = 0;
#ifdef KROL_AUTHORING
    lua_sethook(L_, frameHook, hookMask(), 1000000);
#else
    lua_sethook(L_, frameHook, LUA_MASKCOUNT, 1000000);
#endif
    depth_ = 0;
    clip_ = screen_.bounds();
    game::fill(screen_, screen_.bounds(), game::rgb(0, 0, 0));
    lua_getglobal(L_, "neo_frame");
    lua_newtable(L_);
    auto field = [&](const char* name, double value) {
        lua_pushnumber(L_, value);
        lua_setfield(L_, -2, name);
    };
    auto flag = [&](const char* name, bool value) {
        lua_pushboolean(L_, value);
        lua_setfield(L_, -2, name);
    };
    field("ms", deltaMs);
    field("x", pointerX_);
    field("y", pointerY_);
    flag("down", down_);
    flag("pressed", pressQueued_);
    flag("released", releaseQueued_);
    flag("right_pressed", rightPressQueued_);
    flag("right_released", rightReleaseQueued_);
    flag("pointer", pointerShown_);
    field("wheel", wheelUnits_ / 120);
    lua_newtable(L_);
    for (size_t i = 0; i < keys_.size(); ++i) {
        lua_pushinteger(L_, keys_[i]);
        lua_rawseti(L_, -2, int(i + 1));
    }
    lua_setfield(L_, -2, "keys");
    auto codes = [&](const char* name, const std::vector<int>& list) {
        lua_newtable(L_);
        for (size_t i = 0; i < list.size(); ++i) {
            lua_pushinteger(L_, list[i]);
            lua_rawseti(L_, -2, int(i + 1));
        }
        lua_setfield(L_, -2, name);
    };
    codes("keys_up", keysUp_);
    codes("held", held_);
    codes("repeats", repeats_);
    lua_pushlstring(L_, typed_.data(), typed_.size());
    lua_setfield(L_, -2, "typed");
    pressQueued_ = releaseQueued_ = rightPressQueued_ = rightReleaseQueued_ = false;
    wheelUnits_ -= (wheelUnits_ / 120) * 120;
    keys_.clear();
    keysUp_.clear();
    repeats_.clear();
    typed_.clear();
    if (lua_pcall(L_, 1, 0, 0) != 0) {
        const std::string why = lua_tostring(L_, -1);
        lua_pop(L_, 1);
        log("a frame stopped: " + why);
        // (What stopped is shown on the screen, for the game's maker.)
        const uint32_t red[4] = {255, 255, 90, 90};
        fillBlend(screen_, {0, 0, screen_.width, 60}, 0, 0, 0, 200, screen_.bounds());
        fonts_->draw(&screen_, screen_.bounds(), why, "arial", 14, {6, 4, screen_.width - 6, 58}, -1, -1, true, red);
    }
    lua_sethook(L_, nullptr, 0, 0);
}

std::vector<std::string> NeoGame::takeLog() {
    std::vector<std::string> out;
    out.swap(log_);
    return out;
}

void NeoGame::log(const std::string& line) {
#ifdef KROL_TEST_TOOLS
    log_.push_back(placed(line));
#else
    log_.push_back(line);
#endif
}

std::shared_ptr<const game::Surface> NeoGame::picture(const std::string& name) {
    const auto found = pictures_.find(name);
    if (found != pictures_.end()) return found->second;
    std::shared_ptr<const game::Surface> made;
    std::optional<Bytes> swapped;
    if (const auto swap = pictureSwaps_.find(name); swap != pictureSwaps_.end()) swapped = files_->read(swap->second);
    if (!swapped && !swapPrefix_.empty()) swapped = files_->read(swapPrefix_ + name);
    if (auto bytes = swapped ? std::move(swapped) : files_->read(name)) {
        try {
            made = std::make_shared<game::Surface>(game::toSurface(decodePngFile(*bytes), false));
        } catch (const std::exception& ex) {
            log("picture " + name + " could not be read: " + ex.what());
        }
    } else if (std::find(said_.begin(), said_.end(), name) == said_.end()) {
        said_.push_back(name);
        log("picture " + name + " is missing");
    }
    pictures_[name] = made;
    return made;
}

std::shared_ptr<const game::Surface> NeoGame::pictureSized(const std::string& name, int32_t w, int32_t h) {
    const std::string key = name + "@" + std::to_string(w) + "x" + std::to_string(h);
    const auto found = pictures_.find(key);
    if (found != pictures_.end()) return found->second;
    auto whole = picture(name);
    std::shared_ptr<const game::Surface> made;
    if (whole) made = std::make_shared<game::Surface>(game::scaledSurface(*whole, w, h));
    pictures_[key] = made;
    return made;
}

std::shared_ptr<const Sound> NeoGame::sound(const std::string& name, bool quiet) {
    const auto found = sounds_.find(name);
    if (found != sounds_.end()) return found->second;
    std::shared_ptr<const Sound> made;
    if (auto bytes = files_->read(name)) {
        try {
            made = std::make_shared<Sound>(decodeSoundFile(*bytes));
        } catch (const std::exception& ex) {
            log("sound " + name + " could not be read: " + ex.what());
        }
    } else if (quiet) {
    } else if (std::find(said_.begin(), said_.end(), name) == said_.end()) {
        said_.push_back(name);
        log("sound " + name + " is missing");
    }
    sounds_[name] = made;
    return made;
}

std::shared_ptr<const Sound> NeoGame::filteredSound(const std::string& name, const std::string& filter) {
    auto sound = this->sound(name, true);
    if (!sound || filter.empty()) return sound;
    const std::string key = name + "|" + filter;
    const auto found = filtered_.find(key);
    if (found != filtered_.end()) return found->second;
    auto made = std::make_shared<const Sound>(neo::filteredSound(*sound, filter));
    filtered_[key] = made;
    return made;
}

void NeoGame::swapPictures(std::map<std::string, std::string> swaps, const std::string& prefix) {
    if (swaps == pictureSwaps_ && prefix == swapPrefix_) return;
    pictureSwaps_ = std::move(swaps);
    swapPrefix_ = prefix;
    pictures_.clear();
}

namespace {
// A save's name as a file: letters, digits, "-" and "_" only, beginning "neo-".
std::string saveFileName(const std::string& name) {
    std::string out = "neo-";
    for (char c : name) out += (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') ? c : '_';
    return out + ".sav";
}
}  // namespace

bool NeoGame::saveWrite(const std::string& name, const std::string& text) {
    if (saveFolder_.empty()) {
        memorySaves_[name] = text;
        return true;
    }
    const std::filesystem::path folder = std::filesystem::path(std::u8string(saveFolder_.begin(), saveFolder_.end()));
    std::error_code failed;
    std::filesystem::create_directories(folder, failed);
    std::ofstream out(folder / saveFileName(name), std::ios::binary | std::ios::trunc);
    out.write(text.data(), std::streamsize(text.size()));
    return bool(out);
}

std::optional<std::string> NeoGame::saveRead(const std::string& name) {
    if (saveFolder_.empty()) {
        const auto found = memorySaves_.find(name);
        if (found == memorySaves_.end()) return std::nullopt;
        return found->second;
    }
    const std::filesystem::path folder = std::filesystem::path(std::u8string(saveFolder_.begin(), saveFolder_.end()));
    std::ifstream in(folder / saveFileName(name), std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

uint32_t NeoGame::nextRandom() {
    // (xorshift64*: the same numbers on every platform from the same seed.)
    random_ ^= random_ >> 12;
    random_ ^= random_ << 25;
    random_ ^= random_ >> 27;
    return uint32_t((random_ * 2685821657736338717ull) >> 33);
}

#ifdef KROL_TEST_TOOLS
std::string NeoGame::testCall(const std::vector<std::string>& words) {
    lua_getglobal(L_, "neo_test");
    if (!lua_isfunction(L_, -1)) {
        lua_pop(L_, 1);
        return "";
    }
    for (const std::string& w : words) lua_pushlstring(L_, w.data(), w.size());
    if (lua_pcall(L_, int(words.size()), 1, 0) != 0) {
        const std::string why = lua_tostring(L_, -1);
        lua_pop(L_, 1);
        return "error: " + placed(why);
    }
    const char* answer = lua_tostring(L_, -1);
    const std::string out = answer ? answer : "";
    lua_pop(L_, 1);
    return out;
}
#endif

#ifdef KROL_AUTHORING
namespace {
std::string jsonQuoted(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') out += '\\', out += char(c);
        else if (c == '\n') out += "\\n";
        else if (c < 0x20) {
            char hex[8];
            std::snprintf(hex, sizeof hex, "\\u%04x", c);
            out += hex;
        } else out += char(c);
    }
    return out + "\"";
}
}  // namespace

std::string NeoGame::authorCall(const std::string& json) {
    if (!L_) return "{\"ok\":false,\"error\":\"no game is running\"}";
    Json command;
    try {
        command = Json::parse(json);
    } catch (const std::exception& ex) {
        return "{\"ok\":false,\"error\":" + jsonQuoted(std::string("the command is not JSON: ") + ex.what()) + "}";
    }
    lua_getglobal(L_, "neo_author");
    if (!lua_isfunction(L_, -1)) {
        lua_pop(L_, 1);
        return "{\"ok\":false,\"error\":\"this build has no authoring link\"}";
    }
    pushJson(L_, command);
    frameSteps = 0;
    lua_sethook(L_, frameHook, hookMask(), 1000000);
    const int failed = lua_pcall(L_, 1, 1, 0);
    lua_sethook(L_, nullptr, 0, 0);
    if (failed) {
        const std::string why = lua_tostring(L_, -1) ? lua_tostring(L_, -1) : "?";
        lua_pop(L_, 1);
        return "{\"ok\":false,\"error\":" + jsonQuoted(why) + "}";
    }
    const char* answer = lua_tostring(L_, -1);
    const std::string out = answer ? answer : "{\"ok\":false}";
    lua_pop(L_, 1);
    return out;
}

void NeoGame::overlayFile(const std::string& path, Bytes bytes) {
    overlay_->give(path, std::move(bytes));
    pictures_.erase(path);
    for (auto it = pictures_.begin(); it != pictures_.end();) {
        if (it->first.rfind(path + "@", 0) == 0) it = pictures_.erase(it);
        else ++it;
    }
    sounds_.erase(path);
    said_.erase(std::remove(said_.begin(), said_.end(), path), said_.end());
}

void NeoGame::setBreakLines(std::vector<std::string> at) {
    std::sort(at.begin(), at.end());
    breakAt_ = std::move(at);
    breakLines_.clear();
    for (const std::string& s : breakAt_) {
        const size_t colon = s.rfind(':');
        if (colon != std::string::npos) breakLines_.push_back(std::atoi(s.c_str() + colon + 1));
    }
    std::sort(breakLines_.begin(), breakLines_.end());
}

bool NeoGame::breakAt(const char* source, int line) const {
    if (!std::binary_search(breakLines_.begin(), breakLines_.end(), line)) return false;
    if (!source) return true;
    return std::binary_search(breakAt_.begin(), breakAt_.end(), std::string(source) + ":" + std::to_string(line));
}

int NeoGame::hookMask() const { return LUA_MASKCOUNT | (breakAt_.empty() ? 0 : LUA_MASKLINE); }
#endif

}  // namespace krol::neo
