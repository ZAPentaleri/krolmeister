// Part of the Krolmeister Project (2019-2026).
// NEO's panoramas (runtime/56_panoramas_and_models.lua). A view is a camera at the middle of a sphere: it looks
// along a yaw (degrees, 0 ahead, more to the right) and a pitch (degrees, more upward) with a field of view (its
// width, in degrees), onto a rectangle of the screen. Every point of the screen is a direction, and each direction a
// point of the picture:
//   sphere    an equirectangular picture: across, the yaw (its middle at the heading, all round); down, the pitch
//             from straight up to straight down (or the range given)
//   cylinder  a strip whose width goes all round (or the range of yaws given); its height the pitch's tangent, at
//             the scale its width sets, its middle row the horizon
//   cube      six square faces, front (yaw 0), right, back, left, up and down: six pictures, or one strip of them
//             side by side in that order
// It is drawn in software: for a cube each point's direction is exact; for a sphere and a cylinder, directions are
// found exactly on a grid of 8 points a side and the picture's points between them read along straight lines (each
// cell found exactly, point by point, where the picture's points spread too far, near a pole). The last view drawn
// at each place on the screen is kept and laid again while nothing about it changes.
//   host.pano_draw(spec) -> drawn         spec: picture | faces, kind, yaw, pitch, fov, x, y, w, h, heading, range
//                                         { yaw_min, yaw_max, pitch_min, pitch_max }, opacity (0 to 255)
//   host.pano_patch(name, view, corners[, opacity[, src]]) -> drawn
//                                         a picture (its part src = { sx, sy, sw, sh }) laid onto the sphere over
//                                         four directions (yaw, pitch of its top left, top right, bottom right,
//                                         bottom left): view = { yaw, pitch, fov, x, y, w, h }
//   host.pano_project(view, yaw, pitch) -> x, y   where a direction is on the screen; nothing when behind the view
//   host.pano_dir(view, x, y) -> yaw, pitch       the direction of a point of the screen
#include "panoramas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "neogame.h"
#include "pixels.h"

namespace krol::neo {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180;

// A camera at the sphere's middle: the direction of each point of its rectangle on the screen.
struct Camera {
    double cx = 0, cy = 0, f = 1;
    double m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // a direction = m * (right, up, f)

    void set(double yaw, double pitch, double fov, double x, double y, double w, double h) {
        cx = x + w / 2, cy = y + h / 2;
        f = (w / 2) / std::tan(std::clamp(fov, 1.0, 170.0) * kDeg / 2);
        const double cp = std::cos(pitch * kDeg), sp = std::sin(pitch * kDeg), ct = std::cos(yaw * kDeg), st = std::sin(yaw * kDeg);
        const double mm[9] = {ct, -st * sp, st * cp, 0, cp, sp, -st, -ct * sp, ct * cp};
        std::copy(mm, mm + 9, m);
    }
    void ray(double px, double py, double d[3]) const {
        const double sx = px - cx, sy = cy - py;
        d[0] = m[0] * sx + m[1] * sy + m[2] * f;
        d[1] = m[3] * sx + m[4] * sy + m[5] * f;
        d[2] = m[6] * sx + m[7] * sy + m[8] * f;
    }
    // Where a direction falls on the screen; false when it is behind the camera.
    bool project(const double d[3], double& px, double& py) const {
        // (m is a rotation: its inverse is its transpose.)
        const double sx = m[0] * d[0] + m[3] * d[1] + m[6] * d[2];
        const double sy = m[1] * d[0] + m[4] * d[1] + m[7] * d[2];
        const double sz = m[2] * d[0] + m[5] * d[1] + m[8] * d[2];
        if (sz <= 1e-6) return false;
        px = cx + f * sx / sz;
        py = cy - f * sy / sz;
        return true;
    }
};

void direction(double yaw, double pitch, double d[3]) {
    const double cp = std::cos(pitch * kDeg);
    d[0] = std::sin(yaw * kDeg) * cp;
    d[1] = std::sin(pitch * kDeg);
    d[2] = std::cos(yaw * kDeg) * cp;
}

void angles(const double d[3], double& yaw, double& pitch) {
    yaw = std::atan2(d[0], d[2]) / kDeg;
    pitch = std::atan2(d[1], std::sqrt(d[0] * d[0] + d[2] * d[2])) / kDeg;
}

enum class Kind { Sphere, Cylinder, Cube };

// Where each direction is in the panorama's picture.
struct Source {
    Kind kind = Kind::Sphere;
    std::shared_ptr<const game::Surface> pic;       // a sphere's, a cylinder's, or a cube's strip
    std::shared_ptr<const game::Surface> faces[6];  // a cube's faces, one picture each
    double heading = 0;
    double yawMin = -180, yawMax = 180, pitchMin = -90, pitchMax = 90;
    bool round = true;  // the picture goes all the way round
    double radius = 1;  // a cylinder's, in the picture's points

    bool ready() const {
        if (kind != Kind::Cube) return pic && pic->width > 0 && pic->height > 0;
        if (pic) return pic->width > 0 && pic->height > 0;
        for (const auto& f : faces)
            if (!f || f->width <= 0) return false;
        return true;
    }
    // The point of a sphere's or a cylinder's picture a direction falls on; false when it is off the picture.
    bool point(const double d[3], double& u, double& v) const {
        const double flat = std::sqrt(d[0] * d[0] + d[2] * d[2]);
        double yaw = std::atan2(d[0], d[2]) / kDeg - heading;
        const double span = yawMax - yawMin;
        if (round) {
            yaw = yawMin + std::fmod(std::fmod(yaw - yawMin, 360.0) + 360.0, 360.0);
        } else {
            yaw = std::remainder(yaw - (yawMin + yawMax) / 2, 360.0) + (yawMin + yawMax) / 2;
        }
        u = (yaw - yawMin) / span * pic->width;
        if (kind == Kind::Sphere) {
            const double pitch = std::atan2(d[1], flat) / kDeg;
            v = (pitchMax - pitch) / (pitchMax - pitchMin) * pic->height;
        } else {
            if (flat < 1e-9) return false;
            v = pic->height / 2.0 - radius * d[1] / flat;
        }
        if (!round && (u < 0 || u >= pic->width)) return false;
        return v >= 0 && v < pic->height;
    }
    // A cube's face a direction falls on and the point there.
    uint32_t cubeColor(const double din[3]) const {
        const double ch = std::cos(-heading * kDeg), sh = std::sin(-heading * kDeg);
        const double d[3] = {din[0] * ch + din[2] * sh, din[1], -din[0] * sh + din[2] * ch};
        const double ax = std::fabs(d[0]), ay = std::fabs(d[1]), az = std::fabs(d[2]);
        int face;
        double s, t;  // -1 to 1 across and down the face
        if (az >= ax && az >= ay) {
            face = d[2] > 0 ? 0 : 2;
            s = (d[2] > 0 ? d[0] : -d[0]) / az;
            t = -d[1] / az;
        } else if (ax >= ay) {
            face = d[0] > 0 ? 1 : 3;
            s = (d[0] > 0 ? -d[2] : d[2]) / ax;
            t = -d[1] / ax;
        } else {
            face = d[1] > 0 ? 4 : 5;
            s = d[0] / ay;
            t = (d[1] > 0 ? d[2] : -d[2]) / ay;
        }
        const game::Surface* f;
        double ox = 0, size;
        if (pic) {
            f = pic.get();
            size = pic->height;
            ox = face * size;
        } else {
            f = faces[face].get();
            size = f->width;
        }
        double fx = (s + 1) / 2 * size, fy = (t + 1) / 2 * f->height;
        // (Each face read within itself, so that a strip's faces do not bleed into each other.)
        fx = std::clamp(fx, 0.5, size - 0.5) + ox;
        fy = std::clamp(fy, 0.5, f->height - 0.5);
        return samplePoint(*f, fx, fy, false);
    }
};

// A view kept: the panorama drawn at a place on the screen, and what it was drawn from.
struct Kept {
    std::string key;
    game::Surface out;
};
std::map<std::string, Kept> kept;

std::string str(lua_State* L, int i, const char* name) {
    lua_getfield(L, i, name);
    std::string s = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    return s;
}

bool readSource(lua_State* L, int i, NeoGame* g, Source& src, std::string& key) {
    const std::string kind = str(L, i, "kind");
    const std::string picture = str(L, i, "picture");
    src.kind = kind == "cube" ? Kind::Cube : (kind == "cylinder" ? Kind::Cylinder : Kind::Sphere);
    src.heading = fieldNumber(L, i, "heading", 0);
    key = kind + "|" + picture;
    if (!picture.empty()) src.pic = g->picture(picture);
    if (src.kind == Kind::Cube && picture.empty()) {
        static const char* kFaces[6] = {"front", "right", "back", "left", "up", "down"};
        lua_getfield(L, i, "faces");
        if (lua_istable(L, -1)) {
            for (int k = 0; k < 6; ++k) {
                lua_getfield(L, -1, kFaces[k]);
                if (!lua_isstring(L, -1)) {
                    lua_pop(L, 1);
                    lua_rawgeti(L, -1, k + 1);
                }
                const std::string name = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
                lua_pop(L, 1);
                if (!name.empty()) src.faces[k] = g->picture(name);
                key += "|" + name;
            }
        }
        lua_pop(L, 1);
    }
    if (!src.ready()) return false;
    lua_getfield(L, i, "range");
    const bool ranged = lua_istable(L, -1);
    if (ranged) {
        src.yawMin = fieldNumber(L, -1, "yaw_min", -180);
        src.yawMax = fieldNumber(L, -1, "yaw_max", 180);
        src.pitchMin = fieldNumber(L, -1, "pitch_min", -90);
        src.pitchMax = fieldNumber(L, -1, "pitch_max", 90);
    }
    lua_pop(L, 1);
    if (src.yawMax - src.yawMin <= 0.01) src.yawMin = -180, src.yawMax = 180;
    src.round = src.yawMax - src.yawMin >= 359.99;
    if (src.kind == Kind::Cylinder) src.radius = src.pic->width / ((src.yawMax - src.yawMin) * kDeg);
    if (src.pitchMax - src.pitchMin <= 0.01) src.pitchMin = -90, src.pitchMax = 90;
    char extra[200];
    std::snprintf(extra, sizeof extra, "|%.4f|%.4f|%.4f|%.4f|%.4f|%p|%p", src.heading, src.yawMin, src.yawMax, src.pitchMin, src.pitchMax,
                  static_cast<const void*>(src.pic.get()), static_cast<const void*>(src.faces[0].get()));
    key += extra;
    return true;
}

// The panorama as the camera sees it, into out (w by h; nothing drawn where no picture is).
void render(const Source& src, const Camera& cam, double x0, double y0, game::Surface& out) {
    const int32_t w = out.width, h = out.height;
    std::fill(out.pixels.begin(), out.pixels.end(), 0u);
    if (src.kind == Kind::Cube) {
        double d[3];
        for (int32_t y = 0; y < h; ++y) {
            uint32_t* row = &out.pixels[size_t(y) * w];
            for (int32_t x = 0; x < w; ++x) {
                cam.ray(x0 + x + 0.5, y0 + y + 0.5, d);
                row[x] = src.cubeColor(d);
            }
        }
        return;
    }
    constexpr int32_t B = 8;
    const int32_t gw = (w + B - 1) / B + 1, gh = (h + B - 1) / B + 1;
    std::vector<double> gu(size_t(gw) * gh), gv(size_t(gw) * gh);
    std::vector<uint8_t> gok(size_t(gw) * gh);
    double d[3];
    for (int32_t j = 0; j < gh; ++j)
        for (int32_t i = 0; i < gw; ++i) {
            cam.ray(x0 + std::min(i * B, w), y0 + std::min(j * B, h), d);
            double u = 0, v = 0;
            const bool ok = src.point(d, u, v);
            const size_t at = size_t(j) * gw + i;
            gu[at] = u, gv[at] = v, gok[at] = ok;
        }
    const double pw = src.pic->width;
    const game::Surface& pic = *src.pic;
    for (int32_t j = 0; j + 1 < gh; ++j) {
        const int32_t yA = j * B, yB = std::min(h, yA + B);
        if (yA >= h) break;
        for (int32_t i = 0; i + 1 < gw; ++i) {
            const int32_t xA = i * B, xB = std::min(w, xA + B);
            if (xA >= w) break;
            const size_t a00 = size_t(j) * gw + i, a10 = a00 + 1, a01 = a00 + gw, a11 = a01 + 1;
            double u[4] = {gu[a00], gu[a10], gu[a01], gu[a11]};
            const double v[4] = {gv[a00], gv[a10], gv[a01], gv[a11]};
            bool exact = !(gok[a00] && gok[a10] && gok[a01] && gok[a11]);
            if (src.round)
                for (int k = 1; k < 4; ++k) {
                    if (u[k] - u[0] > pw / 2) u[k] -= pw;
                    else if (u[0] - u[k] > pw / 2) u[k] += pw;
                }
            const double spread = std::max({u[0], u[1], u[2], u[3]}) - std::min({u[0], u[1], u[2], u[3]});
            if (spread > pw / 16) exact = true;
            for (int32_t y = yA; y < yB; ++y) {
                uint32_t* row = &out.pixels[size_t(y) * w];
                const double ty = (y + 0.5 - yA) / (yB - yA);
                const double uL = u[0] + (u[2] - u[0]) * ty, uR = u[1] + (u[3] - u[1]) * ty;
                const double vL = v[0] + (v[2] - v[0]) * ty, vR = v[1] + (v[3] - v[1]) * ty;
                for (int32_t x = xA; x < xB; ++x) {
                    double su, sv;
                    if (exact) {
                        cam.ray(x0 + x + 0.5, y0 + y + 0.5, d);
                        if (!src.point(d, su, sv)) continue;
                    } else {
                        const double tx = (x + 0.5 - xA) / (xB - xA);
                        su = uL + (uR - uL) * tx;
                        sv = vL + (vR - vL) * tx;
                        if (sv < 0 || sv >= pic.height) continue;
                        if (!src.round && (su < 0 || su >= pic.width)) continue;
                    }
                    row[x] = samplePoint(pic, su, sv, src.round);
                }
            }
        }
    }
}

bool viewOf(lua_State* L, int i, Camera& cam, double& x, double& y, double& w, double& h) {
    if (!lua_istable(L, i)) return false;
    x = fieldNumber(L, i, "x", 0), y = fieldNumber(L, i, "y", 0);
    w = fieldNumber(L, i, "w", 0), h = fieldNumber(L, i, "h", 0);
    if (w < 1 || h < 1) return false;
    cam.set(fieldNumber(L, i, "yaw", 0), fieldNumber(L, i, "pitch", 0), fieldNumber(L, i, "fov", 75), x, y, w, h);
    return true;
}

// host.pano_draw(spec) -> drawn
int hDraw(lua_State* L) {
    NeoGame* g = gameOf(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    Source src;
    std::string key;
    if (!readSource(L, 1, g, src, key)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Camera cam;
    double x, y, w, h;
    if (!viewOf(L, 1, cam, x, y, w, h)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const int32_t ix = int32_t(std::floor(x)), iy = int32_t(std::floor(y)), iw = int32_t(std::ceil(w)), ih = int32_t(std::ceil(h));
    char view[200];
    std::snprintf(view, sizeof view, "|%.5f|%.5f|%.5f|%d|%d|%d|%d", fieldNumber(L, 1, "yaw", 0), fieldNumber(L, 1, "pitch", 0),
                  fieldNumber(L, 1, "fov", 75), ix, iy, iw, ih);
    const std::string slot = std::to_string(ix) + "," + std::to_string(iy) + "," + std::to_string(iw) + "," + std::to_string(ih) + "," + str(L, 1, "slot");
    if (kept.size() > 8 && kept.find(slot) == kept.end()) kept.clear();
    Kept& k = kept[slot];
    const std::string full = key + view;
    if (k.key != full || k.out.width != iw || k.out.height != ih) {
        k.out.resize(iw, ih, 0);
        render(src, cam, ix, iy, k.out);
        k.key = full;
    }
    const uint32_t opacity = uint32_t(std::clamp(fieldNumber(L, 1, "opacity", 255), 0.0, 255.0));
    game::Surface& s = g->canvas();
    const game::Rect area = game::Rect{ix, iy, ix + iw, iy + ih}.clipped(g->clip()).clipped(s.bounds());
    for (int32_t py = area.top; py < area.bottom; ++py) {
        const uint32_t* from = &k.out.pixels[size_t(py - iy) * iw];
        for (int32_t px = area.left; px < area.right; ++px) {
            const uint32_t c = from[px - ix];
            const uint32_t a = (c >> 24) * opacity / 255;
            if (a == 0) continue;
            layPoint(s, px, py, c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, a);
        }
    }
    lua_pushboolean(L, 1);
    return 1;
}

// The plane's map from the unit square to four points (top left, top right, bottom right, bottom left), and back.
struct Square {
    double inv[9] = {0};
    bool ok = false;
    explicit Square(const double q[8]) {
        const double x0 = q[0], y0 = q[1], x1 = q[2], y1 = q[3], x2 = q[4], y2 = q[5], x3 = q[6], y3 = q[7];
        const double sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
        double gg = 0, hh = 0;
        if (std::fabs(sx) > 1e-9 || std::fabs(sy) > 1e-9) {
            const double dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2;
            const double den = dx1 * dy2 - dx2 * dy1;
            if (std::fabs(den) < 1e-12) return;
            gg = (sx * dy2 - dx2 * sy) / den;
            hh = (dx1 * sy - sx * dy1) / den;
        }
        const double m[9] = {x1 - x0 + gg * x1, x3 - x0 + hh * x3, x0, y1 - y0 + gg * y1, y3 - y0 + hh * y3, y0, gg, hh, 1};
        const double A = m[4] * m[8] - m[5] * m[7], B = m[5] * m[6] - m[3] * m[8], C = m[3] * m[7] - m[4] * m[6];
        const double det = m[0] * A + m[1] * B + m[2] * C;
        if (std::fabs(det) < 1e-12) return;
        const double ii[9] = {A, m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4], B, m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
                              C, m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
        for (int k = 0; k < 9; ++k) inv[k] = ii[k] / det;
        ok = true;
    }
    bool back(double x, double y, double& u, double& v) const {
        const double w = inv[6] * x + inv[7] * y + inv[8];
        if (std::fabs(w) < 1e-12) return false;
        u = (inv[0] * x + inv[1] * y + inv[2]) / w;
        v = (inv[3] * x + inv[4] * y + inv[5]) / w;
        return true;
    }
};

// host.pano_patch(name, view, corners[, opacity[, src]]) -> drawn
int hPatch(lua_State* L) {
    NeoGame* g = gameOf(L);
    auto pic = g->picture(luaL_checkstring(L, 1));
    Camera cam;
    double vx, vy, vw, vh;
    if (!pic || !viewOf(L, 2, cam, vx, vy, vw, vh) || !lua_istable(L, 3) || lua_objlen(L, 3) < 8) {
        lua_pushboolean(L, 0);
        return 1;
    }
    double q[8];
    for (int k = 0; k < 8; ++k) {
        lua_rawgeti(L, 3, k + 1);
        q[k] = lua_tonumber(L, -1);
        lua_pop(L, 1);
    }
    // (The corners' yaws taken near the first, and the middle yaw the patch is read about.)
    for (int k = 1; k < 4; ++k) q[k * 2] = q[0] + std::remainder(q[k * 2] - q[0], 360.0);
    const double mid = (q[0] + q[2] + q[4] + q[6]) / 4;
    const Square sq(q);
    if (!sq.ok) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const uint32_t opacity = uint32_t(std::clamp(lua_isnumber(L, 4) ? lua_tonumber(L, 4) : 255.0, 0.0, 255.0));
    double sx = 0, sy = 0, sw = pic->width, sh = pic->height;
    if (lua_istable(L, 5)) {
        lua_rawgeti(L, 5, 1), lua_rawgeti(L, 5, 2), lua_rawgeti(L, 5, 3), lua_rawgeti(L, 5, 4);
        sx = lua_tonumber(L, -4), sy = lua_tonumber(L, -3), sw = lua_tonumber(L, -2), sh = lua_tonumber(L, -1);
        lua_pop(L, 4);
    }
    // (Its box on the screen: the outline's points seen; the whole view when part of it is behind.)
    double left = 1e18, top = 1e18, right = -1e18, bottom = -1e18;
    bool behind = false;
    for (int e = 0; e < 4 && !behind; ++e) {
        const double ay = q[e * 2], ap = q[e * 2 + 1], by = q[((e + 1) % 4) * 2], bp = q[((e + 1) % 4) * 2 + 1];
        for (int s = 0; s < 16; ++s) {
            double d[3], px, py;
            direction(ay + (by - ay) * s / 16, ap + (bp - ap) * s / 16, d);
            if (!cam.project(d, px, py)) {
                behind = true;
                break;
            }
            left = std::min(left, px), right = std::max(right, px), top = std::min(top, py), bottom = std::max(bottom, py);
        }
    }
    if (behind) left = vx, top = vy, right = vx + vw, bottom = vy + vh;
    game::Surface& s = g->canvas();
    const game::Rect box = game::Rect{int32_t(std::floor(left)) - 2, int32_t(std::floor(top)) - 2, int32_t(std::ceil(right)) + 2, int32_t(std::ceil(bottom)) + 2}
                               .clipped(game::Rect{int32_t(vx), int32_t(vy), int32_t(vx + vw), int32_t(vy + vh)})
                               .clipped(g->clip())
                               .clipped(s.bounds());
    double d[3];
    for (int32_t py = box.top; py < box.bottom; ++py)
        for (int32_t px = box.left; px < box.right; ++px) {
            cam.ray(px + 0.5, py + 0.5, d);
            double yaw, pitch, u, v;
            angles(d, yaw, pitch);
            yaw = mid + std::remainder(yaw - mid, 360.0);
            if (!sq.back(yaw, pitch, u, v) || u < 0 || v < 0 || u >= 1 || v >= 1) continue;
            const uint32_t c = samplePoint(*pic, sx + u * sw, sy + v * sh, false);
            const uint32_t a = (c >> 24) * opacity / 255;
            if (a) layPoint(s, px, py, c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, a);
        }
    lua_pushboolean(L, 1);
    return 1;
}

// host.pano_project(view, yaw, pitch) -> x, y
int hProject(lua_State* L) {
    Camera cam;
    double x, y, w, h;
    if (!viewOf(L, 1, cam, x, y, w, h)) return 0;
    double d[3], px, py;
    direction(luaL_checknumber(L, 2), luaL_checknumber(L, 3), d);
    if (!cam.project(d, px, py)) return 0;
    lua_pushnumber(L, px);
    lua_pushnumber(L, py);
    return 2;
}

// host.pano_dir(view, x, y) -> yaw, pitch
int hDir(lua_State* L) {
    Camera cam;
    double x, y, w, h;
    if (!viewOf(L, 1, cam, x, y, w, h)) return 0;
    double d[3], yaw, pitch;
    cam.ray(luaL_checknumber(L, 2), luaL_checknumber(L, 3), d);
    angles(d, yaw, pitch);
    lua_pushnumber(L, yaw);
    lua_pushnumber(L, pitch);
    return 2;
}

}  // namespace

void openPanoramas(lua_State* L) {
    static const luaL_Reg kPano[] = {{"pano_draw", hDraw}, {"pano_patch", hPatch}, {"pano_project", hProject}, {"pano_dir", hDir}, {nullptr, nullptr}};
    luaL_register(L, nullptr, kPano);
}

}  // namespace krol::neo
