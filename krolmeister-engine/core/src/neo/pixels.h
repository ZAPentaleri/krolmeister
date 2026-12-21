// Part of the Krolmeister Project (2019-2026).
// What NEO's drawing parts outside neogame.cpp share: the game a Lua call is for, a point of color laid over the
// screen or a layer, and a picture's point read with its four neighbors weighed.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../game/gfx.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
}

namespace krol::neo {

class NeoGame;

inline NeoGame* gameOf(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "neo_game");
    auto* g = static_cast<NeoGame*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return g;
}

// A number field of the table at index i, or the fallback.
inline double fieldNumber(lua_State* L, int i, const char* name, double fallback) {
    lua_getfield(L, i, name);
    const double v = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : fallback;
    lua_pop(L, 1);
    return v;
}

// A point of color laid over a surface at its opacity; over a point that is partly see-through (on a layer), the two
// are joined as one laid over the other, so that the layer keeps how much it covers.
inline void layPoint(game::Surface& s, int32_t x, int32_t y, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    if (a == 0) return;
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

// A surface's point at (fx, fy) in its own points (pixel centers at .5), its four neighbors weighed by how much each
// covers; wrapX: the picture goes round (its right edge meets its left). Gives the color with its cover in the top byte.
inline uint32_t samplePoint(const game::Surface& s, double fx, double fy, bool wrapX) {
    fx -= 0.5, fy -= 0.5;
    const double flx = std::floor(fx), fly = std::floor(fy);
    int32_t x0 = int32_t(flx), y0 = int32_t(fly);
    const uint32_t ax = uint32_t((fx - flx) * 256), ay = uint32_t((fy - fly) * 256);
    int32_t x1 = x0 + 1, y1 = y0 + 1;
    const int32_t w = s.width, h = s.height;
    if (wrapX) {
        x0 = ((x0 % w) + w) % w;
        x1 = ((x1 % w) + w) % w;
    } else {
        x0 = x0 < 0 ? 0 : (x0 >= w ? w - 1 : x0);
        x1 = x1 < 0 ? 0 : (x1 >= w ? w - 1 : x1);
    }
    y0 = y0 < 0 ? 0 : (y0 >= h ? h - 1 : y0);
    y1 = y1 < 0 ? 0 : (y1 >= h ? h - 1 : y1);
    const uint32_t* row0 = &s.pixels[size_t(y0) * w];
    const uint32_t* row1 = &s.pixels[size_t(y1) * w];
    const uint32_t p[4] = {row0[x0], row0[x1], row1[x0], row1[x1]};
    const uint32_t wt[4] = {(256 - ax) * (256 - ay), ax * (256 - ay), (256 - ax) * ay, ax * ay};  // they add up to 65536
    if ((p[0] & p[1] & p[2] & p[3]) >> 24 == 255) {
        uint32_t c0 = 0, c1 = 0, c2 = 0;
        for (int k = 0; k < 4; ++k) {
            c0 += (p[k] & 0xFF) * wt[k];
            c1 += ((p[k] >> 8) & 0xFF) * wt[k];
            c2 += ((p[k] >> 16) & 0xFF) * wt[k];
        }
        return 0xFF000000u | (((c2 + 32768) >> 16) << 16) | (((c1 + 32768) >> 16) << 8) | ((c0 + 32768) >> 16);
    }
    // (Weighed by how much each neighbor covers too, so that a see-through neighbor lends no color.)
    double alpha = 0, c0 = 0, c1 = 0, c2 = 0;
    for (int k = 0; k < 4; ++k) {
        const double pa = double(p[k] >> 24) * wt[k];
        alpha += pa;
        c0 += (p[k] & 0xFF) * pa;
        c1 += ((p[k] >> 8) & 0xFF) * pa;
        c2 += ((p[k] >> 16) & 0xFF) * pa;
    }
    if (alpha <= 0) return 0;
    const uint32_t r = std::min<uint32_t>(255, uint32_t(c0 / alpha + 0.5)), g = std::min<uint32_t>(255, uint32_t(c1 / alpha + 0.5)),
                   b = std::min<uint32_t>(255, uint32_t(c2 / alpha + 0.5));
    const uint32_t a = std::min<uint32_t>(255, uint32_t(alpha / 65536.0 + 0.5));
    return (a << 24) | (b << 16) | (g << 8) | r;
}

}  // namespace krol::neo
