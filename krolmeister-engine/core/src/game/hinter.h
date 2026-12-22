// Part of the Krolmeister Project (2019-2026).
// Grid-fitting for the stand-in typefaces at small sizes. A TrueType face's own hinting programs (fpgm, prep, cvt and
// each glyph's instructions) run in a bytecode interpreter written from the TrueType specification, with full hinting
// in both directions as Windows' bilevel and grayscale font rasterizer applies it (rasterizer version 35). A face or
// glyph with no instructions, or one whose program fails, is fitted by an autohinter instead: horizontal and vertical
// edges are found in the outline, the face's alignment zones (baseline, x-height, cap height, ascender, descender)
// and stem widths are brought to whole pixels, and the rest of the outline follows by interpolation. The fitted
// outline is scan-converted as Windows does: hard-edged by pixel centers with dropout control, or gray-edged by 4x4
// samples per pixel (17 levels), or finely gray-edged (16 rows a pixel, each crossed exactly: native-resolution
// text, drawn larger than the game's picture). Hard-edged, at a size for which the face carries drawn 1-bit bitmaps (EBLC, EBDT), the
// bitmap is drawn instead, as Windows does. Included by typefaces.cpp only.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace krol::game::hinting {

// A point in 26.6 fixed point (64 to a pixel), or in font units for an unscaled outline.
struct Vec {
    int32_t x = 0, y = 0;
};

constexpr uint8_t kOn = 1;        // on the curve
constexpr uint8_t kCubic = 2;     // off the curve, a cubic control point (else quadratic)
constexpr uint8_t kTouchX = 8;    // moved by an instruction across
constexpr uint8_t kTouchY = 16;   // moved by an instruction down

// An outline: points, their tags, and the index of each contour's last point.
struct Outline {
    std::vector<Vec> points;
    std::vector<uint8_t> tags;
    std::vector<int> ends;
};

// A drawn glyph: coverage 0 to 255, rows top down; left and top place its first column and row against the pen
// position and the baseline (top is negative above the baseline).
struct Rendered {
    int left = 0, top = 0, width = 0, height = 0;
    std::vector<uint8_t> cover;
    bool own = false;  // fitted by the face's own instructions (else by the autohinter)
    int advance = -1;  // the fitted advance in whole pixels (a TrueType face's), else -1
};

namespace detail {

inline int32_t mulDiv(int64_t a, int64_t b, int64_t c) {
    if (c == 0) return 0;
    int64_t p = a * b;
    const bool negative = (p < 0) != (c < 0);
    p = p < 0 ? -p : p;
    c = c < 0 ? -c : c;
    const int64_t r = (p + c / 2) / c;
    return int32_t(negative ? -r : r);
}

inline int32_t dotUnit(int32_t ax, int32_t ay, int32_t bx, int32_t by) {
    const int64_t s = int64_t(ax) * bx + int64_t(ay) * by;
    return int32_t((s + 0x2000) >> 14);
}

inline Vec unit(double dx, double dy) {
    const double length = std::hypot(dx, dy);
    if (length == 0) return {0x4000, 0};
    return {int32_t(std::lround(dx / length * 16384.0)), int32_t(std::lround(dy / length * 16384.0))};
}

class Reader {
public:
    Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    bool has(size_t at, size_t n) const { return at <= size_ && n <= size_ - at; }
    uint8_t u8(size_t at) const { return has(at, 1) ? data_[at] : 0; }
    uint16_t u16(size_t at) const { return has(at, 2) ? uint16_t(data_[at] << 8 | data_[at + 1]) : 0; }
    int16_t s16(size_t at) const { return int16_t(u16(at)); }
    uint32_t u32(size_t at) const { return has(at, 4) ? uint32_t(u16(at)) << 16 | u16(at + 2) : 0; }
    const uint8_t* at(size_t at) const { return data_ + at; }

private:
    const uint8_t* data_;
    size_t size_;
};

}  // namespace detail

// A TrueType face's tables, as the hinter needs them.
struct FontTables {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t glyf = 0, glyfSize = 0, loca = 0, locaSize = 0, hmtx = 0, hmtxSize = 0;
    size_t eblc = 0, eblcSize = 0, ebdt = 0, ebdtSize = 0;  // embedded bitmaps (0 if none)
    const uint8_t* fpgm = nullptr;
    size_t fpgmSize = 0;
    const uint8_t* prep = nullptr;
    size_t prepSize = 0;
    std::vector<int16_t> cvt;
    int unitsPerEm = 2048, longLoca = 0, numGlyphs = 0, numHMetrics = 0, ascender = 0, descender = 0;
    int maxStorage = 0, maxFunctionDefs = 0, maxInstructionDefs = 0, maxStack = 0, maxTwilight = 0;

    bool load(const uint8_t* bytes, size_t length) {
        data = bytes;
        size = length;
        detail::Reader r(bytes, length);
        const int tables = r.u16(4);
        size_t head = 0, maxp = 0, hhea = 0, cvtAt = 0, cvtSize = 0;
        for (int i = 0; i < tables; ++i) {
            const size_t e = 12 + 16 * size_t(i);
            if (!r.has(e, 16)) return false;
            const uint32_t tag = r.u32(e), offset = r.u32(e + 8), n = r.u32(e + 12);
            if (!r.has(offset, n)) continue;
            switch (tag) {
                case 0x68656164: head = offset; break;  // head
                case 0x6D617870: maxp = offset; break;  // maxp
                case 0x68686561: hhea = offset; break;  // hhea
                case 0x676C7966: glyf = offset; glyfSize = n; break;  // glyf
                case 0x6C6F6361: loca = offset; locaSize = n; break;  // loca
                case 0x686D7478: hmtx = offset; hmtxSize = n; break;  // hmtx
                case 0x6670676D: fpgm = bytes + offset; fpgmSize = n; break;  // fpgm
                case 0x70726570: prep = bytes + offset; prepSize = n; break;  // prep
                case 0x63767420: cvtAt = offset; cvtSize = n; break;  // cvt
                case 0x45424C43: eblc = offset; eblcSize = n; break;  // EBLC
                case 0x45424454: ebdt = offset; ebdtSize = n; break;  // EBDT
                default: break;
            }
        }
        if (!head || !maxp || !hhea || !glyf || !loca || !hmtx) return false;
        unitsPerEm = std::max(16, int(r.u16(head + 18)));
        longLoca = r.s16(head + 50);
        numGlyphs = r.u16(maxp + 4);
        if (r.u32(maxp) >= 0x00010000) {
            maxTwilight = r.u16(maxp + 16);
            maxStorage = r.u16(maxp + 18);
            maxFunctionDefs = r.u16(maxp + 20);
            maxInstructionDefs = r.u16(maxp + 22);
            maxStack = r.u16(maxp + 24);
        }
        ascender = r.s16(hhea + 4);
        descender = r.s16(hhea + 6);
        numHMetrics = r.u16(hhea + 34);
        for (size_t i = 0; i + 1 < cvtSize; i += 2) cvt.push_back(r.s16(cvtAt + i));
        return numGlyphs > 0;
    }
    // The glyph's bytes in glyf (empty for a glyph with no outline).
    std::pair<size_t, size_t> where(int glyph) const {
        if (glyph < 0 || glyph >= numGlyphs) return {0, 0};
        detail::Reader r(data, size);
        size_t from, to;
        if (longLoca) {
            from = r.u32(loca + 4 * size_t(glyph));
            to = r.u32(loca + 4 * size_t(glyph) + 4);
        } else {
            from = size_t(r.u16(loca + 2 * size_t(glyph))) * 2;
            to = size_t(r.u16(loca + 2 * size_t(glyph) + 2)) * 2;
        }
        if (to <= from || to > glyfSize) return {0, 0};
        return {glyf + from, to - from};
    }
    void horizontal(int glyph, int* advance, int* bearing) const {
        detail::Reader r(data, size);
        const int n = std::max(1, numHMetrics);
        if (glyph < n) {
            *advance = r.u16(hmtx + 4 * size_t(glyph));
            *bearing = r.s16(hmtx + 4 * size_t(glyph) + 2);
        } else {
            *advance = r.u16(hmtx + 4 * size_t(n - 1));
            *bearing = r.s16(hmtx + 4 * size_t(n) + 2 * size_t(glyph - n));
        }
    }
};

// The points of a glyph as the interpreter works on them: original (scaled, unfitted), current, and in font units;
// the last four are the phantom points (left side, advance, top, bottom).
struct Zone {
    std::vector<Vec> org, cur, orus;
    std::vector<uint8_t> tags;
    std::vector<int> ends;
    size_t size() const { return cur.size(); }
    void resize(size_t n) {
        org.assign(n, Vec{});
        cur.assign(n, Vec{});
        orus.assign(n, Vec{});
        tags.assign(n, 0);
    }
};

struct GraphicsState {
    Vec pv{0x4000, 0}, fv{0x4000, 0}, dv{0x4000, 0};
    int rp0 = 0, rp1 = 0, rp2 = 0;
    int gep0 = 1, gep1 = 1, gep2 = 1;
    int32_t loop = 1;
    int32_t minDistance = 64;
    int roundState = 1;  // 0 half grid, 1 grid, 2 double grid, 3 down, 4 up, 5 off, 6 super, 7 super 45
    int32_t period = 64, phase = 0, threshold = 32;
    bool autoFlip = true;
    int32_t cvtCutIn = 68, singleWidthCutIn = 0, singleWidthValue = 0;
    int32_t deltaBase = 9, deltaShift = 3;
    int32_t instructControl = 0;
    bool dropout = false;
    int32_t scanType = 0;
};

// A face at one size: its control values, storage and graphics state as the font program and the control value
// program leave them, and the glyphs drawn at that size.
struct Instance {
    double sx = 0, sy = 0;     // pixels per font unit, across and down
    bool gray = false;
    bool ok = false;           // the font and control value programs ran
    GraphicsState gs;
    std::vector<int32_t> cvt, storage;
    struct Function {
        const uint8_t* code = nullptr;
        size_t size = 0, start = 0;
        bool defined = false;
    };
    std::vector<Function> functions;
    std::map<int, Function> idefs;
    Zone twilight;
    std::map<int, Rendered> glyphs;
    std::map<int, Rendered> fine;  // (finely gray-edged: see Raster::draw)
};

class Interpreter {
public:
    Interpreter(const FontTables& font, Instance& in) : font_(font), in_(in) {
        maxScale_ = std::max(in.sx, in.sy);
        xRatio_ = in.sx / maxScale_;
        yRatio_ = in.sy / maxScale_;
        maxPpem_ = maxScale_ * font.unitsPerEm;
        stretched_ = std::fabs(in.sx - in.sy) > 1e-9;
    }

    // Runs the font program and the control value program; their state becomes the instance's.
    bool prepare() {
        in_.gs = GraphicsState{};
        in_.cvt.resize(font_.cvt.size());
        for (size_t i = 0; i < font_.cvt.size(); ++i) in_.cvt[i] = int32_t(std::lround(font_.cvt[i] * maxScale_ * 64.0));
        in_.storage.assign(size_t(std::max(font_.maxStorage, 0)) + 1, 0);
        in_.functions.assign(size_t(std::max(font_.maxFunctionDefs, 0)) + 1, Instance::Function{});
        in_.twilight.resize(size_t(std::max(font_.maxTwilight, 0)) + 1);
        glyph_.resize(0);
        gs_ = in_.gs;
        if (font_.fpgm && !run(font_.fpgm, font_.fpgmSize)) return false;
        gs_ = in_.gs;
        resetForRun();
        if (font_.prep && !run(font_.prep, font_.prepSize)) return false;
        in_.gs = gs_;
        in_.gs.loop = 1;
        return true;
    }

    // Runs a glyph's instructions on a zone whose org, orus and cur are set (phantom points last).
    bool hint(Zone& zone, const uint8_t* code, size_t size) {
        glyph_ = std::move(zone);
        twilight_ = in_.twilight;
        cvt_ = in_.cvt;
        storage_ = in_.storage;
        usingCopies_ = true;
        gs_ = in_.gs;
        resetForRun();
        const bool ok = run(code, size);
        zone = std::move(glyph_);
        return ok;
    }

    int instructControl() const { return in_.gs.instructControl; }

private:
    const FontTables& font_;
    Instance& in_;
    GraphicsState gs_;
    Zone glyph_, twilight_;
    std::vector<int32_t> cvt_, storage_;
    bool usingCopies_ = false;
    std::vector<int32_t> stack_;
    double maxScale_ = 1, xRatio_ = 1, yRatio_ = 1, maxPpem_ = 1;
    bool stretched_ = false;
    int opcode_ = 0;

    std::vector<int32_t>& cvt() { return usingCopies_ ? cvt_ : in_.cvt; }
    std::vector<int32_t>& storage() { return usingCopies_ ? storage_ : in_.storage; }
    Zone& zone(int which) { return which == 0 ? (usingCopies_ ? twilight_ : in_.twilight) : glyph_; }

    void resetForRun() {
        gs_.gep0 = gs_.gep1 = gs_.gep2 = 1;
        gs_.pv = gs_.fv = gs_.dv = Vec{0x4000, 0};
        gs_.roundState = 1;
        gs_.loop = 1;
        stack_.clear();
    }

    double ratio() const {
        if (!stretched_) return 1.0;
        if (gs_.pv.y == 0) return xRatio_;
        if (gs_.pv.x == 0) return yRatio_;
        return std::hypot(gs_.pv.x * xRatio_, gs_.pv.y * yRatio_) / 16384.0;
    }
    int32_t ppem() const { return int32_t(std::lround(maxPpem_ * ratio())); }
    int32_t readCvt(int32_t i) {
        if (i < 0 || size_t(i) >= cvt().size()) return 0;
        const double r = ratio();
        return r == 1.0 ? cvt()[size_t(i)] : int32_t(std::lround(cvt()[size_t(i)] * r));
    }
    bool writeCvt(int32_t i, int32_t v, bool add) {
        if (i < 0 || size_t(i) >= cvt().size()) return false;
        const double r = ratio();
        const int32_t value = r == 1.0 ? v : int32_t(std::lround(v / r));
        cvt()[size_t(i)] = add ? cvt()[size_t(i)] + value : value;
        return true;
    }

    int32_t project(int32_t dx, int32_t dy) const { return detail::dotUnit(dx, dy, gs_.pv.x, gs_.pv.y); }
    int32_t dualProject(int32_t dx, int32_t dy) const { return detail::dotUnit(dx, dy, gs_.dv.x, gs_.dv.y); }
    int32_t fDotP() const {
        int32_t d = detail::dotUnit(gs_.fv.x, gs_.fv.y, gs_.pv.x, gs_.pv.y);
        if (std::abs(d) < 0x400) d = 0x4000;
        return d;
    }
    void move(Zone& z, size_t p, int32_t distance, bool touch = true) {
        const int32_t f = fDotP();
        if (gs_.fv.x != 0) {
            z.cur[p].x += detail::mulDiv(distance, gs_.fv.x, f);
            if (touch) z.tags[p] |= kTouchX;
        }
        if (gs_.fv.y != 0) {
            z.cur[p].y += detail::mulDiv(distance, gs_.fv.y, f);
            if (touch) z.tags[p] |= kTouchY;
        }
    }

    int32_t round(int32_t d) const {
        int32_t v;
        switch (gs_.roundState) {
            case 0:  // half grid
                if (d >= 0) {
                    v = (d & -64) + 32;
                } else {
                    v = -((-d & -64) + 32);
                }
                return v;
            case 1:  // grid
                if (d >= 0) {
                    v = (d + 32) & -64;
                    return v < 0 ? 0 : v;
                }
                v = -((-d + 32) & -64);
                return v > 0 ? 0 : v;
            case 2:  // double grid
                if (d >= 0) {
                    v = (d + 16) & -32;
                    return v < 0 ? 0 : v;
                }
                v = -((-d + 16) & -32);
                return v > 0 ? 0 : v;
            case 3:  // down
                if (d >= 0) return d & -64;
                return -(-d & -64);
            case 4:  // up
                if (d >= 0) return (d + 63) & -64;
                return -((-d + 63) & -64);
            case 5:  // off
                return d;
            default: {  // super, super 45
                const int64_t p = gs_.period;
                if (p <= 0) return d;
                const auto floorTo = [p](int64_t x) { return (x >= 0 ? x / p : -((-x + p - 1) / p)) * p; };
                if (d >= 0) {
                    v = int32_t(floorTo(int64_t(d) - gs_.phase + gs_.threshold) + gs_.phase);
                    return v < 0 ? gs_.phase : v;
                }
                v = -int32_t(floorTo(int64_t(-d) - gs_.phase + gs_.threshold) + gs_.phase);
                return v > 0 ? -gs_.phase : v;
            }
        }
    }
    void superRound(int32_t selector, bool deg45) {
        const int32_t grid = deg45 ? 45 : 64;
        switch (selector & 0xC0) {
            case 0x00: gs_.period = grid / 2; break;
            case 0x40: gs_.period = grid; break;
            case 0x80: gs_.period = grid * 2; break;
            default: gs_.period = grid; break;
        }
        switch (selector & 0x30) {
            case 0x00: gs_.phase = 0; break;
            case 0x10: gs_.phase = gs_.period / 4; break;
            case 0x20: gs_.phase = gs_.period / 2; break;
            default: gs_.phase = gs_.period * 3 / 4; break;
        }
        if ((selector & 0x0F) == 0) gs_.threshold = gs_.period - 1;
        else gs_.threshold = ((selector & 0x0F) - 4) * gs_.period / 8;
        gs_.roundState = deg45 ? 7 : 6;
    }

    static size_t length(const uint8_t* code, size_t size, size_t ip) {
        const uint8_t op = code[ip];
        size_t n = 1;
        if (op == 0x40) n = ip + 1 < size ? 2 + size_t(code[ip + 1]) : 0;
        else if (op == 0x41) n = ip + 1 < size ? 2 + 2 * size_t(code[ip + 1]) : 0;
        else if (op >= 0xB0 && op <= 0xB7) n = 2 + size_t(op - 0xB0);
        else if (op >= 0xB8 && op <= 0xBF) n = 1 + 2 * size_t(op - 0xB7);
        return n == 0 || ip + n > size ? 0 : n;
    }

    bool pop(int32_t* v) {
        if (stack_.empty()) return false;
        *v = stack_.back();
        stack_.pop_back();
        return true;
    }
    bool push(int32_t v) {
        if (stack_.size() > size_t(std::max(font_.maxStack, 0)) + 256) return false;
        stack_.push_back(v);
        return true;
    }
    bool valid(int z, int32_t p) { return p >= 0 && size_t(p) < zone(z).size(); }

    bool setVector(int32_t a, int32_t b, Zone& za, Zone& zb, bool perpendicular, bool original, Vec* out) {
        const Vec& p1 = original ? za.org[size_t(a)] : za.cur[size_t(a)];
        const Vec& p2 = original ? zb.org[size_t(b)] : zb.cur[size_t(b)];
        double dx = double(p1.x) - p2.x, dy = double(p1.y) - p2.y;
        if (dx == 0 && dy == 0) {
            dx = 0x4000;
            dy = 0;
            perpendicular = false;
        }
        if (perpendicular) {
            const double t = dy;
            dy = dx;
            dx = -t;
        }
        *out = detail::unit(dx, dy);
        return true;
    }

    bool shiftAmount(int32_t* dx, int32_t* dy, int* refZone, int32_t* ref) {
        if (opcode_ & 1) {
            *refZone = gs_.gep0;
            *ref = gs_.rp1;
        } else {
            *refZone = gs_.gep1;
            *ref = gs_.rp2;
        }
        if (!valid(*refZone, *ref)) return false;
        const Zone& z = zone(*refZone);
        const int32_t d = project(z.cur[size_t(*ref)].x - z.org[size_t(*ref)].x, z.cur[size_t(*ref)].y - z.org[size_t(*ref)].y);
        const int32_t f = fDotP();
        *dx = detail::mulDiv(d, gs_.fv.x, f);
        *dy = detail::mulDiv(d, gs_.fv.y, f);
        return true;
    }

    void interpolate(Zone& z, bool xAxis, size_t from, size_t to, size_t ref1, size_t ref2) {
        if (from > to) return;
        auto coord = [&](const Vec& v) { return xAxis ? v.x : v.y; };
        auto set = [&](Vec& v, int32_t c) { (xAxis ? v.x : v.y) = c; };
        int32_t o1 = coord(z.org[ref1]), o2 = coord(z.org[ref2]);
        int32_t u1 = coord(z.orus[ref1]), u2 = coord(z.orus[ref2]);
        int32_t c1 = coord(z.cur[ref1]), c2 = coord(z.cur[ref2]);
        if (u1 > u2) {
            std::swap(o1, o2);
            std::swap(u1, u2);
            std::swap(c1, c2);
        }
        const int32_t d1 = c1 - o1, d2 = c2 - o2;
        for (size_t i = from; i <= to; ++i) {
            const int32_t u = coord(z.orus[i]), o = coord(z.org[i]);
            int32_t c;
            if (u <= u1) c = o + d1;
            else if (u >= u2) c = o + d2;
            else c = c1 + detail::mulDiv(u - u1, c2 - c1, u2 - u1);
            set(z.cur[i], c);
        }
    }

    void iup(bool xAxis) {
        Zone& z = glyph_;
        const uint8_t mask = xAxis ? kTouchX : kTouchY;
        size_t start = 0;
        for (int end : z.ends) {
            const size_t last = size_t(end);
            if (last >= z.size()) break;
            size_t first = start;
            while (first <= last && !(z.tags[first] & mask)) ++first;
            if (first <= last) {
                size_t touched = first;
                size_t p = first + 1;
                while (p <= last) {
                    if (z.tags[p] & mask) {
                        if (p > touched + 1) interpolate(z, xAxis, touched + 1, p - 1, touched, p);
                        touched = p;
                    }
                    ++p;
                }
                if (touched == first) {
                    const int32_t delta = xAxis ? z.cur[touched].x - z.org[touched].x : z.cur[touched].y - z.org[touched].y;
                    for (size_t i = start; i <= last; ++i) {
                        if (i == touched) continue;
                        if (xAxis) z.cur[i].x = z.org[i].x + delta;
                        else z.cur[i].y = z.org[i].y + delta;
                    }
                } else {
                    if (touched < last) interpolate(z, xAxis, touched + 1, last, touched, first);
                    if (first > start) interpolate(z, xAxis, start, first - 1, touched, first);
                }
            }
            start = last + 1;
        }
    }

    // Dropout control by size: the low byte a size threshold (255 every size, 0 none), then the conditions that turn
    // it on (at or below the threshold, rotated, stretched) and off (above it, not rotated, not stretched). Text is
    // never rotated here.
    void scanControl(int32_t n) {
        const int32_t threshold = n & 0xFF;
        const int32_t size = int32_t(std::lround(maxPpem_));
        if (threshold == 0xFF) {
            gs_.dropout = true;
            return;
        }
        if (threshold == 0) {
            gs_.dropout = false;
            return;
        }
        if ((n & 0x100) && size <= threshold) gs_.dropout = true;
        if ((n & 0x400) && stretched_) gs_.dropout = true;
        if ((n & 0x800) && size > threshold) gs_.dropout = false;
        if (n & 0x1000) gs_.dropout = false;
        if ((n & 0x2000) && !stretched_) gs_.dropout = false;
    }

    bool run(const uint8_t* code, size_t size) {
        struct Frame {
            const uint8_t* code;
            size_t size, ret, start;
            int32_t count;
        };
        std::vector<Frame> calls;
        size_t ip = 0;
        long steps = 0;
        int32_t a = 0, b = 0, c = 0;
        while (true) {
            if (ip >= size) return calls.empty();
            if (++steps > 2000000) return false;
            const uint8_t op = code[ip];
            opcode_ = op;
            const size_t len = length(code, size, ip);
            if (len == 0) return false;
            size_t next = ip + len;
            if (op >= 0xE0) {  // MIRP
                if (!pop(&a) || !pop(&b)) return false;
                if (!mirp(b, a)) return false;
            } else if (op >= 0xC0) {  // MDRP
                if (!pop(&a) || !mdrp(a)) return false;
            } else if (op >= 0xB0) {  // PUSHB, PUSHW
                if (op <= 0xB7) {
                    for (size_t k = 1; k < len; ++k)
                        if (!push(code[ip + k])) return false;
                } else {
                    for (size_t k = 1; k + 1 < len; k += 2)
                        if (!push(int16_t(code[ip + k] << 8 | code[ip + k + 1]))) return false;
                }
            } else {
                switch (op) {
                    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: {  // SVTCA, SPVTCA, SFVTCA
                        const Vec v = (op & 1) ? Vec{0x4000, 0} : Vec{0, 0x4000};
                        if (op < 0x04) gs_.pv = gs_.dv = v;
                        if (op < 0x02 || op >= 0x04) gs_.fv = v;
                        break;
                    }
                    case 0x06: case 0x07: case 0x08: case 0x09: {  // SPVTL, SFVTL
                        if (!pop(&a) || !pop(&b)) return false;
                        if (!valid(gs_.gep2, a) || !valid(gs_.gep1, b)) return false;
                        Vec v;
                        setVector(b, a, zone(gs_.gep1), zone(gs_.gep2), op & 1, false, &v);
                        if (op < 0x08) gs_.pv = gs_.dv = v;
                        else gs_.fv = v;
                        break;
                    }
                    case 0x0A: case 0x0B: {  // SPVFS, SFVFS
                        if (!pop(&b) || !pop(&a)) return false;
                        const Vec v = detail::unit(int16_t(a), int16_t(b));
                        if (op == 0x0A) gs_.pv = gs_.dv = v;
                        else gs_.fv = v;
                        break;
                    }
                    case 0x0C: if (!push(gs_.pv.x) || !push(gs_.pv.y)) return false; break;  // GPV
                    case 0x0D: if (!push(gs_.fv.x) || !push(gs_.fv.y)) return false; break;  // GFV
                    case 0x0E: gs_.fv = gs_.pv; break;  // SFVTPV
                    case 0x0F: if (!isect()) return false; break;  // ISECT
                    case 0x10: if (!pop(&a)) return false; gs_.rp0 = a; break;  // SRP0
                    case 0x11: if (!pop(&a)) return false; gs_.rp1 = a; break;  // SRP1
                    case 0x12: if (!pop(&a)) return false; gs_.rp2 = a; break;  // SRP2
                    case 0x13: case 0x14: case 0x15: case 0x16: {  // SZP0, SZP1, SZP2, SZPS
                        if (!pop(&a) || (a != 0 && a != 1)) return false;
                        if (op == 0x13 || op == 0x16) gs_.gep0 = a;
                        if (op == 0x14 || op == 0x16) gs_.gep1 = a;
                        if (op == 0x15 || op == 0x16) gs_.gep2 = a;
                        break;
                    }
                    case 0x17: if (!pop(&a) || a < 0) return false; gs_.loop = std::min(a, 0xFFFF); break;  // SLOOP
                    case 0x18: gs_.roundState = 1; break;  // RTG
                    case 0x19: gs_.roundState = 0; break;  // RTHG
                    case 0x1A: if (!pop(&a)) return false; gs_.minDistance = a; break;  // SMD
                    case 0x1B: {  // ELSE: skip to the matching EIF
                        int nest = 1;
                        size_t p = ip + 1;
                        while (p < size && nest > 0) {
                            const uint8_t o = code[p];
                            if (o == 0x58) ++nest;
                            else if (o == 0x59) --nest;
                            const size_t l = length(code, size, p);
                            if (l == 0) return false;
                            p += l;
                        }
                        if (nest) return false;
                        next = p;
                        break;
                    }
                    case 0x1C: {  // JMPR
                        if (!pop(&a)) return false;
                        const int64_t to = int64_t(ip) + a;
                        if (to < 0 || to > int64_t(size)) return false;
                        next = size_t(to);
                        break;
                    }
                    case 0x1D: if (!pop(&a)) return false; gs_.cvtCutIn = a; break;  // SCVTCI
                    case 0x1E: if (!pop(&a)) return false; gs_.singleWidthCutIn = a; break;  // SSWCI
                    case 0x1F: if (!pop(&a)) return false; gs_.singleWidthValue = int32_t(std::lround(a * maxScale_ * 64.0)); break;  // SSW
                    case 0x20: if (stack_.empty() || !push(stack_.back())) return false; break;  // DUP
                    case 0x21: if (!pop(&a)) return false; break;  // POP
                    case 0x22: stack_.clear(); break;  // CLEAR
                    case 0x23: if (!pop(&a) || !pop(&b) || !push(a) || !push(b)) return false; break;  // SWAP
                    case 0x24: if (!push(int32_t(stack_.size()))) return false; break;  // DEPTH
                    case 0x25: {  // CINDEX
                        if (!pop(&a) || a <= 0 || size_t(a) > stack_.size()) return false;
                        if (!push(stack_[stack_.size() - size_t(a)])) return false;
                        break;
                    }
                    case 0x26: {  // MINDEX
                        if (!pop(&a) || a <= 0 || size_t(a) > stack_.size()) return false;
                        const size_t at = stack_.size() - size_t(a);
                        const int32_t v = stack_[at];
                        stack_.erase(stack_.begin() + std::ptrdiff_t(at));
                        stack_.push_back(v);
                        break;
                    }
                    case 0x27: {  // ALIGNPTS
                        if (!pop(&b) || !pop(&a)) return false;
                        if (!valid(gs_.gep1, a) || !valid(gs_.gep0, b)) return false;
                        Zone& z1 = zone(gs_.gep1);
                        Zone& z0 = zone(gs_.gep0);
                        const int32_t d = project(z0.cur[size_t(b)].x - z1.cur[size_t(a)].x, z0.cur[size_t(b)].y - z1.cur[size_t(a)].y) / 2;
                        move(z1, size_t(a), d);
                        move(z0, size_t(b), -d);
                        break;
                    }
                    case 0x29: {  // UTP
                        if (!pop(&a) || !valid(gs_.gep0, a)) return false;
                        Zone& z = zone(gs_.gep0);
                        if (gs_.fv.x != 0) z.tags[size_t(a)] &= uint8_t(~kTouchX);
                        if (gs_.fv.y != 0) z.tags[size_t(a)] &= uint8_t(~kTouchY);
                        break;
                    }
                    case 0x2A: case 0x2B: {  // LOOPCALL, CALL
                        if (!pop(&a)) return false;
                        int32_t count = 1;
                        if (op == 0x2A && !pop(&count)) return false;
                        if (a < 0 || size_t(a) >= in_.functions.size() || !in_.functions[size_t(a)].defined) return false;
                        if (calls.size() > 64) return false;
                        if (count <= 0) break;
                        const Instance::Function& f = in_.functions[size_t(a)];
                        calls.push_back({code, size, next, f.start, count});
                        code = f.code;
                        size = f.size;
                        next = f.start;
                        break;
                    }
                    case 0x2C: {  // FDEF
                        if (!pop(&a) || a < 0 || a > 0xFFFF) return false;
                        if (size_t(a) >= in_.functions.size()) in_.functions.resize(size_t(a) + 1);
                        Instance::Function& f = in_.functions[size_t(a)];
                        f = {code, size, ip + 1, true};
                        size_t p = ip + 1;
                        while (p < size && code[p] != 0x2D) {
                            const size_t l = length(code, size, p);
                            if (l == 0) return false;
                            p += l;
                        }
                        if (p >= size) return false;
                        next = p + 1;
                        break;
                    }
                    case 0x2D: {  // ENDF
                        if (calls.empty()) return false;
                        Frame& f = calls.back();
                        if (--f.count > 0) {
                            next = f.start;
                        } else {
                            code = f.code;
                            size = f.size;
                            next = f.ret;
                            calls.pop_back();
                        }
                        break;
                    }
                    case 0x2E: case 0x2F: {  // MDAP
                        if (!pop(&a) || !valid(gs_.gep0, a)) return false;
                        Zone& z = zone(gs_.gep0);
                        int32_t d = 0;
                        if (op & 1) {
                            const int32_t cur = project(z.cur[size_t(a)].x, z.cur[size_t(a)].y);
                            d = round(cur) - cur;
                        }
                        move(z, size_t(a), d);
                        gs_.rp0 = gs_.rp1 = a;
                        break;
                    }
                    case 0x30: case 0x31: iup(op & 1); break;  // IUP
                    case 0x32: case 0x33: {  // SHP
                        int refZone;
                        int32_t ref, dx, dy;
                        if (!shiftAmount(&dx, &dy, &refZone, &ref)) return false;
                        while (gs_.loop-- > 0) {
                            if (!pop(&a) || !valid(gs_.gep2, a)) return false;
                            Zone& z = zone(gs_.gep2);
                            z.cur[size_t(a)].x += dx;
                            z.cur[size_t(a)].y += dy;
                            if (gs_.fv.x) z.tags[size_t(a)] |= kTouchX;
                            if (gs_.fv.y) z.tags[size_t(a)] |= kTouchY;
                        }
                        gs_.loop = 1;
                        break;
                    }
                    case 0x34: case 0x35: {  // SHC
                        int refZone;
                        int32_t ref, dx, dy;
                        if (!pop(&a)) return false;
                        if (!shiftAmount(&dx, &dy, &refZone, &ref)) return false;
                        Zone& z = zone(gs_.gep2);
                        if (a < 0 || size_t(a) >= z.ends.size()) break;
                        const size_t from = a == 0 ? 0 : size_t(z.ends[size_t(a) - 1]) + 1, to = size_t(z.ends[size_t(a)]);
                        for (size_t i = from; i <= to && i < z.size(); ++i) {
                            if (refZone == gs_.gep2 && int32_t(i) == ref) continue;
                            z.cur[i].x += dx;
                            z.cur[i].y += dy;
                            if (gs_.fv.x) z.tags[i] |= kTouchX;
                            if (gs_.fv.y) z.tags[i] |= kTouchY;
                        }
                        break;
                    }
                    case 0x36: case 0x37: {  // SHZ
                        int refZone;
                        int32_t ref, dx, dy;
                        if (!pop(&a) || (a != 0 && a != 1)) return false;
                        if (!shiftAmount(&dx, &dy, &refZone, &ref)) return false;
                        Zone& z = zone(a);
                        const size_t limit = a == 1 && z.size() >= 4 ? z.size() - 4 : z.size();
                        for (size_t i = 0; i < limit; ++i) {
                            if (refZone == a && int32_t(i) == ref) continue;
                            z.cur[i].x += dx;
                            z.cur[i].y += dy;
                        }
                        break;
                    }
                    case 0x38: {  // SHPIX
                        if (!pop(&b)) return false;
                        const int32_t dx = detail::dotUnit(b, 0, gs_.fv.x, 0), dy = detail::dotUnit(b, 0, gs_.fv.y, 0);
                        while (gs_.loop-- > 0) {
                            if (!pop(&a) || !valid(gs_.gep2, a)) return false;
                            Zone& z = zone(gs_.gep2);
                            z.cur[size_t(a)].x += dx;
                            z.cur[size_t(a)].y += dy;
                            if (gs_.fv.x) z.tags[size_t(a)] |= kTouchX;
                            if (gs_.fv.y) z.tags[size_t(a)] |= kTouchY;
                        }
                        gs_.loop = 1;
                        break;
                    }
                    case 0x39: if (!ip_()) return false; break;  // IP
                    case 0x3A: case 0x3B: {  // MSIRP
                        if (!pop(&b) || !pop(&a)) return false;
                        if (!valid(gs_.gep1, a) || !valid(gs_.gep0, gs_.rp0)) return false;
                        Zone& z1 = zone(gs_.gep1);
                        Zone& z0 = zone(gs_.gep0);
                        if (gs_.gep1 == 0) {
                            z1.org[size_t(a)] = z0.org[size_t(gs_.rp0)];
                            z1.cur[size_t(a)] = z1.org[size_t(a)];
                        }
                        const int32_t d = project(z1.cur[size_t(a)].x - z0.cur[size_t(gs_.rp0)].x, z1.cur[size_t(a)].y - z0.cur[size_t(gs_.rp0)].y);
                        move(z1, size_t(a), b - d);
                        gs_.rp1 = gs_.rp0;
                        gs_.rp2 = a;
                        if (op & 1) gs_.rp0 = a;
                        break;
                    }
                    case 0x3C: {  // ALIGNRP
                        if (!valid(gs_.gep0, gs_.rp0)) return false;
                        while (gs_.loop-- > 0) {
                            if (!pop(&a) || !valid(gs_.gep1, a)) return false;
                            Zone& z1 = zone(gs_.gep1);
                            const Vec r = zone(gs_.gep0).cur[size_t(gs_.rp0)];
                            const int32_t d = project(z1.cur[size_t(a)].x - r.x, z1.cur[size_t(a)].y - r.y);
                            move(z1, size_t(a), -d);
                        }
                        gs_.loop = 1;
                        break;
                    }
                    case 0x3D: gs_.roundState = 2; break;  // RTDG
                    case 0x3E: case 0x3F: {  // MIAP
                        if (!pop(&b) || !pop(&a) || !valid(gs_.gep0, a)) return false;
                        Zone& z = zone(gs_.gep0);
                        int32_t d = readCvt(b);
                        if (gs_.gep0 == 0) {
                            z.org[size_t(a)].x = detail::dotUnit(d, 0, gs_.fv.x, 0);
                            z.org[size_t(a)].y = detail::dotUnit(d, 0, gs_.fv.y, 0);
                            z.cur[size_t(a)] = z.org[size_t(a)];
                        }
                        const int32_t orgDist = project(z.cur[size_t(a)].x, z.cur[size_t(a)].y);
                        if (op & 1) {
                            if (std::abs(d - orgDist) > gs_.cvtCutIn) d = orgDist;
                            d = round(d);
                        }
                        move(z, size_t(a), d - orgDist);
                        gs_.rp0 = gs_.rp1 = a;
                        break;
                    }
                    case 0x40: {  // NPUSHB
                        for (size_t k = 2; k < len; ++k)
                            if (!push(code[ip + k])) return false;
                        break;
                    }
                    case 0x41: {  // NPUSHW
                        for (size_t k = 2; k + 1 < len; k += 2)
                            if (!push(int16_t(code[ip + k] << 8 | code[ip + k + 1]))) return false;
                        break;
                    }
                    case 0x42: {  // WS
                        if (!pop(&b) || !pop(&a)) return false;
                        if (a < 0 || size_t(a) >= storage().size()) return false;
                        storage()[size_t(a)] = b;
                        break;
                    }
                    case 0x43: {  // RS
                        if (!pop(&a)) return false;
                        if (a < 0 || size_t(a) >= storage().size()) return false;
                        if (!push(storage()[size_t(a)])) return false;
                        break;
                    }
                    case 0x44: if (!pop(&b) || !pop(&a) || !writeCvt(a, b, false)) return false; break;  // WCVTP
                    case 0x45: if (!pop(&a) || !push(readCvt(a))) return false; break;  // RCVT
                    case 0x46: case 0x47: {  // GC
                        if (!pop(&a) || !valid(gs_.gep2, a)) return false;
                        const Zone& z = zone(gs_.gep2);
                        const int32_t v = (op & 1) ? dualProject(z.org[size_t(a)].x, z.org[size_t(a)].y) : project(z.cur[size_t(a)].x, z.cur[size_t(a)].y);
                        if (!push(v)) return false;
                        break;
                    }
                    case 0x48: {  // SCFS
                        if (!pop(&b) || !pop(&a) || !valid(gs_.gep2, a)) return false;
                        Zone& z = zone(gs_.gep2);
                        const int32_t k = project(z.cur[size_t(a)].x, z.cur[size_t(a)].y);
                        move(z, size_t(a), b - k);
                        if (gs_.gep2 == 0) z.org[size_t(a)] = z.cur[size_t(a)];
                        break;
                    }
                    case 0x49: case 0x4A: {  // MD
                        if (!pop(&b) || !pop(&a)) return false;
                        if (!valid(gs_.gep0, a) || !valid(gs_.gep1, b)) return false;
                        const Zone& z0 = zone(gs_.gep0);
                        const Zone& z1 = zone(gs_.gep1);
                        int32_t d;
                        if (op & 1) d = project(z0.cur[size_t(a)].x - z1.cur[size_t(b)].x, z0.cur[size_t(a)].y - z1.cur[size_t(b)].y);
                        else d = dualProject(z0.org[size_t(a)].x - z1.org[size_t(b)].x, z0.org[size_t(a)].y - z1.org[size_t(b)].y);
                        if (!push(d)) return false;
                        break;
                    }
                    case 0x4B: case 0x4C: if (!push(ppem())) return false; break;  // MPPEM, MPS
                    case 0x4D: gs_.autoFlip = true; break;  // FLIPON
                    case 0x4E: gs_.autoFlip = false; break;  // FLIPOFF
                    case 0x4F: if (!pop(&a)) return false; break;  // DEBUG
                    case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: {  // LT LTEQ GT GTEQ EQ NEQ
                        if (!pop(&b) || !pop(&a)) return false;
                        const bool r = op == 0x50 ? a < b : op == 0x51 ? a <= b : op == 0x52 ? a > b : op == 0x53 ? a >= b : op == 0x54 ? a == b : a != b;
                        if (!push(r ? 1 : 0)) return false;
                        break;
                    }
                    case 0x56: case 0x57: {  // ODD, EVEN
                        if (!pop(&a)) return false;
                        const int32_t r = round(a) & 127;
                        if (!push(op == 0x56 ? (r == 64 ? 1 : 0) : (r == 0 ? 1 : 0))) return false;
                        break;
                    }
                    case 0x58: {  // IF
                        if (!pop(&a)) return false;
                        if (a == 0) {
                            int nest = 1;
                            size_t p = ip + 1;
                            while (p < size) {
                                const uint8_t o = code[p];
                                const size_t l = length(code, size, p);
                                if (l == 0) return false;
                                p += l;
                                if (o == 0x58) ++nest;
                                else if (o == 0x59 && --nest == 0) break;
                                else if (o == 0x1B && nest == 1) break;
                            }
                            if (p > size) return false;
                            next = p;
                        }
                        break;
                    }
                    case 0x59: break;  // EIF
                    case 0x5A: if (!pop(&b) || !pop(&a) || !push(a && b ? 1 : 0)) return false; break;  // AND
                    case 0x5B: if (!pop(&b) || !pop(&a) || !push(a || b ? 1 : 0)) return false; break;  // OR
                    case 0x5C: if (!pop(&a) || !push(a ? 0 : 1)) return false; break;  // NOT
                    case 0x5D: case 0x71: case 0x72: if (!deltaP(op == 0x5D ? 0 : op == 0x71 ? 16 : 32)) return false; break;
                    case 0x73: case 0x74: case 0x75: if (!deltaC(op == 0x73 ? 0 : op == 0x74 ? 16 : 32)) return false; break;
                    case 0x5E: if (!pop(&a)) return false; gs_.deltaBase = a; break;  // SDB
                    case 0x5F: if (!pop(&a) || a < 0 || a > 6) return false; gs_.deltaShift = a; break;  // SDS
                    case 0x60: if (!pop(&b) || !pop(&a) || !push(a + b)) return false; break;  // ADD
                    case 0x61: if (!pop(&b) || !pop(&a) || !push(a - b)) return false; break;  // SUB
                    case 0x62: {  // DIV
                        if (!pop(&b) || !pop(&a) || b == 0) return false;
                        if (!push(int32_t(int64_t(a) * 64 / b))) return false;
                        break;
                    }
                    case 0x63: if (!pop(&b) || !pop(&a) || !push(detail::mulDiv(a, b, 64))) return false; break;  // MUL
                    case 0x64: if (!pop(&a) || !push(a < 0 ? -a : a)) return false; break;  // ABS
                    case 0x65: if (!pop(&a) || !push(-a)) return false; break;  // NEG
                    case 0x66: if (!pop(&a) || !push(a & -64)) return false; break;  // FLOOR
                    case 0x67: if (!pop(&a) || !push((a + 63) & -64)) return false; break;  // CEILING
                    case 0x68: case 0x69: case 0x6A: case 0x6B: if (!pop(&a) || !push(round(a))) return false; break;  // ROUND
                    case 0x6C: case 0x6D: case 0x6E: case 0x6F: break;  // NROUND
                    case 0x70: {  // WCVTF
                        if (!pop(&b) || !pop(&a)) return false;
                        if (a < 0 || size_t(a) >= cvt().size()) return false;
                        cvt()[size_t(a)] = int32_t(std::lround(b * maxScale_ * 64.0));
                        break;
                    }
                    case 0x76: if (!pop(&a)) return false; superRound(a, false); break;  // SROUND
                    case 0x77: if (!pop(&a)) return false; superRound(a, true); break;  // S45ROUND
                    case 0x78: case 0x79: {  // JROT, JROF
                        if (!pop(&b) || !pop(&a)) return false;
                        if ((op == 0x78) == (b != 0)) {
                            const int64_t to = int64_t(ip) + a;
                            if (to < 0 || to > int64_t(size)) return false;
                            next = size_t(to);
                        }
                        break;
                    }
                    case 0x7A: gs_.roundState = 5; break;  // ROFF
                    case 0x7C: gs_.roundState = 4; break;  // RUTG
                    case 0x7D: gs_.roundState = 3; break;  // RDTG
                    case 0x7E: case 0x7F: if (!pop(&a)) return false; break;  // SANGW, AA
                    case 0x80: {  // FLIPPT
                        while (gs_.loop-- > 0) {
                            if (!pop(&a) || !valid(1, a)) return false;
                            glyph_.tags[size_t(a)] ^= kOn;
                        }
                        gs_.loop = 1;
                        break;
                    }
                    case 0x81: case 0x82: {  // FLIPRGON, FLIPRGOFF
                        if (!pop(&b) || !pop(&a)) return false;
                        if (!valid(1, a) || !valid(1, b) || a > b) return false;
                        for (int32_t i = a; i <= b; ++i) {
                            if (op == 0x81) glyph_.tags[size_t(i)] |= kOn;
                            else glyph_.tags[size_t(i)] &= uint8_t(~kOn);
                        }
                        break;
                    }
                    case 0x85: if (!pop(&a)) return false; scanControl(a); break;  // SCANCTRL
                    case 0x86: case 0x87: {  // SDPVTL
                        if (!pop(&a) || !pop(&b)) return false;
                        if (!valid(gs_.gep2, a) || !valid(gs_.gep1, b)) return false;
                        setVector(b, a, zone(gs_.gep1), zone(gs_.gep2), op & 1, true, &gs_.dv);
                        setVector(b, a, zone(gs_.gep1), zone(gs_.gep2), op & 1, false, &gs_.pv);
                        break;
                    }
                    case 0x88: {  // GETINFO
                        if (!pop(&a)) return false;
                        int32_t r = 0;
                        if (a & 1) r |= 35;
                        if ((a & 4) && stretched_) r |= 0x200;
                        if ((a & 32) && in_.gray) r |= 0x1000;
                        if (!push(r)) return false;
                        break;
                    }
                    case 0x89: {  // IDEF
                        if (!pop(&a)) return false;
                        in_.idefs[a] = {code, size, ip + 1, true};
                        size_t p = ip + 1;
                        while (p < size && code[p] != 0x2D) {
                            const size_t l = length(code, size, p);
                            if (l == 0) return false;
                            p += l;
                        }
                        if (p >= size) return false;
                        next = p + 1;
                        break;
                    }
                    case 0x8A: {  // ROLL
                        if (!pop(&a) || !pop(&b) || !pop(&c)) return false;
                        if (!push(b) || !push(a) || !push(c)) return false;
                        break;
                    }
                    case 0x8B: if (!pop(&b) || !pop(&a) || !push(std::max(a, b))) return false; break;  // MAX
                    case 0x8C: if (!pop(&b) || !pop(&a) || !push(std::min(a, b))) return false; break;  // MIN
                    case 0x8D: if (!pop(&a)) return false; gs_.scanType = a; break;  // SCANTYPE
                    case 0x8E: {  // INSTCTRL
                        if (!pop(&b) || !pop(&a)) return false;
                        if (b < 1 || b > 3) return false;
                        if (a != 0) a = b;
                        gs_.instructControl = (gs_.instructControl & ~b) | a;
                        break;
                    }
                    default: {
                        auto found = in_.idefs.find(op);
                        if (found == in_.idefs.end() || calls.size() > 64) return false;
                        calls.push_back({code, size, next, found->second.start, 1});
                        code = found->second.code;
                        size = found->second.size;
                        next = found->second.start;
                        break;
                    }
                }
            }
            ip = next;
        }
    }

    bool mdrp(int32_t p) {
        if (!valid(gs_.gep1, p) || !valid(gs_.gep0, gs_.rp0)) return false;
        Zone& z1 = zone(gs_.gep1);
        Zone& z0 = zone(gs_.gep0);
        const size_t r = size_t(gs_.rp0), q = size_t(p);
        int32_t orgDist = dualProject(z1.org[q].x - z0.org[r].x, z1.org[q].y - z0.org[r].y);
        if (gs_.singleWidthCutIn > 0 && std::abs(orgDist - gs_.singleWidthValue) < gs_.singleWidthCutIn)
            orgDist = orgDist >= 0 ? gs_.singleWidthValue : -gs_.singleWidthValue;
        int32_t d = (opcode_ & 4) ? round(orgDist) : orgDist;
        if (opcode_ & 8) {
            if (orgDist >= 0) {
                if (d < gs_.minDistance) d = gs_.minDistance;
            } else if (d > -gs_.minDistance) {
                d = -gs_.minDistance;
            }
        }
        const int32_t curDist = project(z1.cur[q].x - z0.cur[r].x, z1.cur[q].y - z0.cur[r].y);
        move(z1, q, d - curDist);
        gs_.rp1 = gs_.rp0;
        gs_.rp2 = p;
        if (opcode_ & 16) gs_.rp0 = p;
        return true;
    }

    bool mirp(int32_t p, int32_t entry) {
        if (!valid(gs_.gep1, p) || !valid(gs_.gep0, gs_.rp0)) return false;
        if (entry < -1 || entry >= int32_t(cvt().size())) return false;
        Zone& z1 = zone(gs_.gep1);
        Zone& z0 = zone(gs_.gep0);
        const size_t r = size_t(gs_.rp0), q = size_t(p);
        int32_t cvtDist = entry < 0 ? 0 : readCvt(entry);
        if (std::abs(cvtDist - gs_.singleWidthValue) < gs_.singleWidthCutIn)
            cvtDist = cvtDist >= 0 ? gs_.singleWidthValue : -gs_.singleWidthValue;
        if (gs_.gep1 == 0) {
            z1.org[q].x = z0.org[r].x + detail::dotUnit(cvtDist, 0, gs_.fv.x, 0);
            z1.org[q].y = z0.org[r].y + detail::dotUnit(cvtDist, 0, gs_.fv.y, 0);
            z1.cur[q] = z1.org[q];
        }
        const int32_t orgDist = dualProject(z1.org[q].x - z0.org[r].x, z1.org[q].y - z0.org[r].y);
        const int32_t curDist = project(z1.cur[q].x - z0.cur[r].x, z1.cur[q].y - z0.cur[r].y);
        if (gs_.autoFlip && (orgDist ^ cvtDist) < 0) cvtDist = -cvtDist;
        int32_t d;
        if (opcode_ & 4) {
            if (gs_.gep0 == gs_.gep1 && std::abs(cvtDist - orgDist) > gs_.cvtCutIn) cvtDist = orgDist;
            d = round(cvtDist);
        } else {
            d = cvtDist;
        }
        if (opcode_ & 8) {
            if (orgDist >= 0) {
                if (d < gs_.minDistance) d = gs_.minDistance;
            } else if (d > -gs_.minDistance) {
                d = -gs_.minDistance;
            }
        }
        move(z1, q, d - curDist);
        gs_.rp1 = gs_.rp0;
        if (opcode_ & 16) gs_.rp0 = p;
        gs_.rp2 = p;
        return true;
    }

    bool ip_() {
        if (!valid(gs_.gep0, gs_.rp1) || !valid(gs_.gep1, gs_.rp2)) return false;
        const Zone& z0 = zone(gs_.gep0);
        const Zone& z1 = zone(gs_.gep1);
        const Vec o1 = z0.org[size_t(gs_.rp1)], c1 = z0.cur[size_t(gs_.rp1)];
        const Vec o2 = z1.org[size_t(gs_.rp2)], c2 = z1.cur[size_t(gs_.rp2)];
        const int32_t orgRange = dualProject(o2.x - o1.x, o2.y - o1.y);
        const int32_t curRange = project(c2.x - c1.x, c2.y - c1.y);
        while (gs_.loop-- > 0) {
            int32_t p;
            if (!pop(&p) || !valid(gs_.gep2, p)) return false;
            Zone& z = zone(gs_.gep2);
            const int32_t orgDist = dualProject(z.org[size_t(p)].x - o1.x, z.org[size_t(p)].y - o1.y);
            const int32_t curDist = project(z.cur[size_t(p)].x - c1.x, z.cur[size_t(p)].y - c1.y);
            const int32_t newDist = orgRange != 0 ? detail::mulDiv(orgDist, curRange, orgRange) : orgDist;
            move(z, size_t(p), newDist - curDist);
        }
        gs_.loop = 1;
        return true;
    }

    bool isect() {
        int32_t b1, b0, a1, a0, p;
        if (!pop(&b1) || !pop(&b0) || !pop(&a1) || !pop(&a0) || !pop(&p)) return false;
        if (!valid(gs_.gep0, b0) || !valid(gs_.gep0, b1) || !valid(gs_.gep1, a0) || !valid(gs_.gep1, a1) || !valid(gs_.gep2, p)) return false;
        const Zone& z0 = zone(gs_.gep0);
        const Zone& z1 = zone(gs_.gep1);
        Zone& z2 = zone(gs_.gep2);
        const Vec A0 = z1.cur[size_t(a0)], A1 = z1.cur[size_t(a1)], B0 = z0.cur[size_t(b0)], B1 = z0.cur[size_t(b1)];
        const int64_t dbx = B1.x - B0.x, dby = B1.y - B0.y, dax = A1.x - A0.x, day = A1.y - A0.y;
        const int64_t dx = B0.x - A0.x, dy = B0.y - A0.y;
        const int64_t disc = dax * -dby + day * dbx;
        const int64_t dotp = dax * dbx + day * dby;
        Vec& r = z2.cur[size_t(p)];
        if (19 * std::llabs(disc) > std::llabs(dotp) && disc != 0) {
            const int64_t v = dx * -dby + dy * dbx;
            r.x = A0.x + int32_t(std::llround(double(v) * double(dax) / double(disc)));
            r.y = A0.y + int32_t(std::llround(double(v) * double(day) / double(disc)));
        } else {
            r.x = (A0.x + A1.x + B0.x + B1.x) / 4;
            r.y = (A0.y + A1.y + B0.y + B1.y) / 4;
        }
        z2.tags[size_t(p)] |= kTouchX | kTouchY;
        return true;
    }

    bool deltaP(int32_t base) {
        int32_t n;
        if (!pop(&n)) return false;
        const int32_t size = ppem();
        for (int32_t k = 0; k < n; ++k) {
            int32_t p, arg;
            if (!pop(&p) || !pop(&arg)) return false;
            if (!valid(gs_.gep0, p)) continue;
            if (gs_.deltaBase + base + ((arg & 0xF0) >> 4) != size) continue;
            int32_t step = (arg & 0xF) - 8;
            if (step >= 0) ++step;
            move(zone(gs_.gep0), size_t(p), step * (1 << (6 - gs_.deltaShift)));
        }
        return true;
    }

    bool deltaC(int32_t base) {
        int32_t n;
        if (!pop(&n)) return false;
        const int32_t size = ppem();
        for (int32_t k = 0; k < n; ++k) {
            int32_t i, arg;
            if (!pop(&i) || !pop(&arg)) return false;
            if (gs_.deltaBase + base + ((arg & 0xF0) >> 4) != size) continue;
            int32_t step = (arg & 0xF) - 8;
            if (step >= 0) ++step;
            writeCvt(i, step * (1 << (6 - gs_.deltaShift)), true);
        }
        return true;
    }
};

// Scan conversion of a fitted outline (26.6 pixels, y up): hard-edged by pixel centers, with dropout control, or
// gray-edged by 4x4 samples a pixel, or with fine finely gray-edged: 16 rows a pixel, each row's spans covering the
// pixels they cross by the share they cross.
class Raster {
public:
    static Rendered draw(const Outline& o, bool hard, bool dropout, bool fine = false) {
        Rendered out;
        std::vector<Edge> edges;
        flatten(o, &edges);
        if (edges.empty()) return out;
        double minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9;
        for (const Edge& e : edges) {
            minX = std::min({minX, e.x0, e.x1});
            maxX = std::max({maxX, e.x0, e.x1});
            minY = std::min({minY, e.y0, e.y1});
            maxY = std::max({maxY, e.y0, e.y1});
        }
        const int left = int(std::floor(minX)), right = int(std::ceil(maxX)) + 1;
        const int bottom = int(std::floor(minY)), top = int(std::ceil(maxY)) + 1;
        const int w = std::max(1, right - left), h = std::max(1, top - bottom);
        if (w > 4096 || h > 4096) return out;
        out.left = left;
        out.top = -top;
        out.width = w;
        out.height = h;
        out.cover.assign(size_t(w) * size_t(h), 0);
        std::vector<std::pair<double, int>> cross;
        if (hard) {
            for (int r = 0; r < h; ++r) {
                const double yc = top - (r + 0.5);
                spans(edges, yc, false, &cross);
                walk(cross, [&](double a, double b) {
                    const int i0 = int(std::ceil(a - left - 0.5)), i1 = int(std::ceil(b - left - 0.5)) - 1;
                    if (i0 <= i1) {
                        for (int i = std::max(i0, 0); i <= std::min(i1, w - 1); ++i) out.cover[size_t(r) * size_t(w) + size_t(i)] = 255;
                    } else if (dropout) {
                        const int i = std::clamp(int(std::floor((a + b) / 2 - left)), 0, w - 1);
                        out.cover[size_t(r) * size_t(w) + size_t(i)] = 255;
                    }
                });
            }
            if (dropout) {
                for (int col = 0; col < w; ++col) {
                    const double xc = left + col + 0.5;
                    spans(edges, xc, true, &cross);
                    walk(cross, [&](double a, double b) {
                        // Rows whose centers lie in [a, b).
                        const int r0 = int(std::floor(top - b - 0.5)) + 1, r1 = int(std::floor(top - a - 0.5));
                        if (r0 > r1) {
                            const int r = std::clamp(int(std::floor(top - (a + b) / 2)), 0, h - 1);
                            out.cover[size_t(r) * size_t(w) + size_t(col)] = 255;
                        }
                    });
                }
            }
        } else if (fine) {
            constexpr int kRows = 16;
            std::vector<double> share(size_t(w) * size_t(h), 0.0);
            for (int r = 0; r < h; ++r) {
                double* row = &share[size_t(r) * size_t(w)];
                for (int s = 0; s < kRows; ++s) {
                    const double yc = top - (r + (s + 0.5) / kRows);
                    spans(edges, yc, false, &cross);
                    walk(cross, [&](double a, double b) {
                        const double x0 = std::clamp(a - left, 0.0, double(w)), x1 = std::clamp(b - left, 0.0, double(w));
                        if (x1 <= x0) return;
                        const int i0 = int(std::floor(x0)), i1 = std::min(w - 1, int(std::floor(x1)));
                        if (i0 == i1) {
                            row[i0] += x1 - x0;
                            return;
                        }
                        row[i0] += (i0 + 1) - x0;
                        for (int i = i0 + 1; i < i1; ++i) row[i] += 1.0;
                        if (i1 < w) row[i1] += x1 - i1;
                    });
                }
            }
            for (size_t i = 0; i < share.size(); ++i) out.cover[i] = uint8_t(std::clamp(int(std::lround(share[i] * 255.0 / kRows)), 0, 255));
        } else {
            std::vector<int> count(size_t(w) * size_t(h), 0);
            for (int r = 0; r < h; ++r) {
                for (int s = 0; s < 4; ++s) {
                    const double yc = top - (r + (s + 0.5) / 4.0);
                    spans(edges, yc, false, &cross);
                    walk(cross, [&](double a, double b) {
                        const int k0 = std::max(0, int(std::ceil((a - left) * 4 - 0.5)));
                        const int k1 = std::min(w * 4 - 1, int(std::ceil((b - left) * 4 - 0.5)) - 1);
                        for (int k = k0; k <= k1; ++k) ++count[size_t(r) * size_t(w) + size_t(k / 4)];
                    });
                }
            }
            for (size_t i = 0; i < count.size(); ++i) out.cover[i] = uint8_t(std::min(255, count[i] * 255 / 16));
        }
        return out;
    }

private:
    struct Edge {
        double x0, y0, x1, y1;
    };

    static void flatten(const Outline& o, std::vector<Edge>* edges) {
        size_t start = 0;
        for (int end : o.ends) {
            const size_t last = size_t(end);
            if (last >= o.points.size() || last < start) break;
            const size_t n = last - start + 1;
            // The contour from an on-curve point (the midpoint of the first two points when none is on the curve).
            using P = std::pair<double, double>;
            std::vector<P> pts;
            std::vector<uint8_t> tg;
            size_t first = 0;
            while (first < n && !(o.tags[start + first] & kOn)) ++first;
            const auto at = [&](size_t i) { return P(o.points[start + i].x / 64.0, o.points[start + i].y / 64.0); };
            if (first == n) {
                const P a = at(0), b = at(n > 1 ? 1 : 0);
                pts.push_back({(a.first + b.first) / 2, (a.second + b.second) / 2});
                tg.push_back(kOn);
                for (size_t i = 1; i < n; ++i) {
                    pts.push_back(at(i));
                    tg.push_back(o.tags[start + i]);
                }
                pts.push_back(at(0));
                tg.push_back(o.tags[start]);
            } else {
                for (size_t i = 0; i < n; ++i) {
                    pts.push_back(at((first + i) % n));
                    tg.push_back(o.tags[start + (first + i) % n]);
                }
            }
            const size_t m = pts.size();
            P cur = pts[0];
            size_t i = 1;
            while (i <= m) {
                const P p = pts[i % m];
                const uint8_t t = tg[i % m];
                if (t & kOn) {
                    line(edges, cur, p);
                    cur = p;
                    ++i;
                } else if (t & kCubic) {
                    const P e = pts[(i + 2) % m];
                    cubic(edges, cur, p, pts[(i + 1) % m], e);
                    cur = e;
                    i += 3;
                } else {
                    const P nx = pts[(i + 1) % m];
                    if (tg[(i + 1) % m] & kOn) {
                        quad(edges, cur, p, nx);
                        cur = nx;
                        i += 2;
                    } else {
                        const P e{(p.first + nx.first) / 2, (p.second + nx.second) / 2};
                        quad(edges, cur, p, e);
                        cur = e;
                        ++i;
                    }
                }
            }
            if (cur != pts[0]) line(edges, cur, pts[0]);
            start = last + 1;
        }
    }
    static void line(std::vector<Edge>* edges, std::pair<double, double> a, std::pair<double, double> b) {
        if (a == b) return;
        edges->push_back({a.first, a.second, b.first, b.second});
    }
    static void quad(std::vector<Edge>* edges, std::pair<double, double> a, std::pair<double, double> c, std::pair<double, double> b) {
        const double dev = std::hypot(a.first - 2 * c.first + b.first, a.second - 2 * c.second + b.second) / 4;
        const int n = std::clamp(int(std::ceil(std::sqrt(dev / 0.02))), 1, 32);
        auto prev = a;
        for (int s = 1; s <= n; ++s) {
            const double t = double(s) / n, u = 1 - t;
            const std::pair<double, double> q{u * u * a.first + 2 * u * t * c.first + t * t * b.first, u * u * a.second + 2 * u * t * c.second + t * t * b.second};
            line(edges, prev, q);
            prev = q;
        }
    }
    static void cubic(std::vector<Edge>* edges, std::pair<double, double> a, std::pair<double, double> c1, std::pair<double, double> c2,
                      std::pair<double, double> b) {
        const double dev = 0.75 * std::max(std::hypot(a.first - 2 * c1.first + c2.first, a.second - 2 * c1.second + c2.second),
                                           std::hypot(c1.first - 2 * c2.first + b.first, c1.second - 2 * c2.second + b.second));
        const int n = std::clamp(int(std::ceil(std::sqrt(dev / 0.02))), 1, 48);
        auto prev = a;
        for (int s = 1; s <= n; ++s) {
            const double t = double(s) / n, u = 1 - t;
            const double w0 = u * u * u, w1 = 3 * u * u * t, w2 = 3 * u * t * t, w3 = t * t * t;
            const std::pair<double, double> q{w0 * a.first + w1 * c1.first + w2 * c2.first + w3 * b.first,
                                              w0 * a.second + w1 * c1.second + w2 * c2.second + w3 * b.second};
            line(edges, prev, q);
            prev = q;
        }
    }
    // The crossings of a scan line (y = at across, or x = at down) with the outline: position and winding direction.
    static void spans(const std::vector<Edge>& edges, double at, bool down, std::vector<std::pair<double, int>>* cross) {
        cross->clear();
        for (const Edge& e : edges) {
            const double a0 = down ? e.x0 : e.y0, a1 = down ? e.x1 : e.y1;
            const double b0 = down ? e.y0 : e.x0, b1 = down ? e.y1 : e.x1;
            if (a0 == a1) continue;
            const double lo = std::min(a0, a1), hi = std::max(a0, a1);
            if (at < lo || at >= hi) continue;
            cross->push_back({b0 + (at - a0) * (b1 - b0) / (a1 - a0), a1 > a0 ? 1 : -1});
        }
        std::sort(cross->begin(), cross->end());
    }
    template <typename F>
    static void walk(const std::vector<std::pair<double, int>>& cross, F span) {
        int wind = 0;
        double from = 0;
        for (const auto& c : cross) {
            const int was = wind;
            wind += c.second;
            if (was == 0 && wind != 0) from = c.first;
            else if (was != 0 && wind == 0) span(from, c.first);
        }
    }
};

// Fitting of an outline with no instructions of its own: edges across and down are found, the face's alignment zones
// and stem widths brought to whole pixels, and the other points follow by interpolation between the edges.
class AutoHinter {
public:
    // Heights of the face, in font units: x-height, cap height, ascender, descender (0 for one not found).
    struct Blues {
        int xHeight = 0, capHeight = 0, ascender = 0, descender = 0;
        int unitsPerEm = 1000;
    };

    static Outline fit(const Outline& units, double sx, double sy, const Blues& blues) {
        Outline out = units;
        std::vector<double> xs(units.points.size()), ys(units.points.size());
        for (size_t i = 0; i < units.points.size(); ++i) {
            xs[i] = units.points[i].x;
            ys[i] = units.points[i].y;
        }
        const std::vector<double> fx = axis(units, xs, ys, sx, blues, false);
        const std::vector<double> fy = axis(units, ys, xs, sy, blues, true);
        for (size_t i = 0; i < units.points.size(); ++i) {
            out.points[i].x = int32_t(std::lround(fx[i] * 64));
            out.points[i].y = int32_t(std::lround(fy[i] * 64));
        }
        return out;
    }

private:
    struct Edge {
        double pos = 0;   // font units
        double length = 0;
        int dir = 0;
        double fitted = 0;  // pixels
        bool fixed = false;
        std::vector<size_t> points;
    };

    // Fitted positions in pixels along one axis (c), the other axis (o) being the run of a segment.
    static std::vector<double> axis(const Outline& g, const std::vector<double>& c, const std::vector<double>& o, double scale,
                                    const Blues& blues, bool vertical) {
        const size_t n = c.size();
        std::vector<double> result(n);
        for (size_t i = 0; i < n; ++i) result[i] = c[i] * scale;
        const double em = blues.unitsPerEm;
        // Segments: runs between consecutive points that are nearly level along the axis.
        struct Segment {
            double pos, length;
            int dir;
            size_t a, b;
        };
        std::vector<Segment> segments;
        size_t start = 0;
        for (int end : g.ends) {
            const size_t last = size_t(end);
            if (last >= n || last < start) break;
            for (size_t i = start; i <= last; ++i) {
                const size_t j = i == last ? start : i + 1;
                const double run = o[j] - o[i], rise = c[j] - c[i];
                if (std::fabs(run) < em * 0.02) continue;
                if (std::fabs(rise) > std::fabs(run) * 0.08) continue;
                segments.push_back({(c[i] + c[j]) / 2, std::fabs(run), run > 0 ? 1 : -1, i, j});
            }
            start = last + 1;
        }
        if (segments.empty()) return result;
        std::sort(segments.begin(), segments.end(), [](const Segment& a, const Segment& b) { return a.pos < b.pos; });
        // Edges: segments at nearly the same position.
        std::vector<Edge> edges;
        const double tolerance = std::max(em * 0.012, 0.25 / scale);
        for (const Segment& s : segments) {
            if (!edges.empty() && s.pos - edges.back().pos <= tolerance) {
                Edge& e = edges.back();
                e.pos = (e.pos * e.length + s.pos * s.length) / (e.length + s.length);
                e.length += s.length;
                e.dir += s.dir * int(s.length);
                e.points.push_back(s.a);
                e.points.push_back(s.b);
            } else {
                Edge e;
                e.pos = s.pos;
                e.length = s.length;
                e.dir = s.dir * int(s.length);
                e.points = {s.a, s.b};
                edges.push_back(e);
            }
        }
        // Alignment zones (down only): an edge near one is fixed to its whole pixel.
        if (vertical) {
            const int zones[] = {0, blues.xHeight, blues.capHeight, blues.ascender, blues.descender};
            for (Edge& e : edges) {
                for (size_t k = 0; k < 5; ++k) {
                    const int z = zones[k];
                    if (z == 0 && k > 0) continue;
                    if (std::fabs(e.pos - z) <= em * 0.025) {
                        e.fitted = std::round(z * scale);
                        e.fixed = true;
                        break;
                    }
                }
            }
        }
        // Stems: an edge and the next of the opposite direction within a stem's width; the width rounded to whole
        // pixels, at least one.
        const double maxStem = em * 0.16;
        for (size_t i = 0; i + 1 < edges.size(); ++i) {
            Edge& a = edges[i];
            Edge& b = edges[i + 1];
            if ((a.dir > 0) == (b.dir > 0) || b.pos - a.pos > maxStem) continue;
            const double width = (b.pos - a.pos) * scale;
            const double fitted = std::max(1.0, std::round(width));
            if (a.fixed && !b.fixed) {
                b.fitted = a.fitted + fitted;
                b.fixed = true;
            } else if (b.fixed && !a.fixed) {
                a.fitted = b.fitted - fitted;
                a.fixed = true;
            } else if (!a.fixed && !b.fixed) {
                const double center = (a.pos + b.pos) / 2 * scale;
                a.fitted = std::round(center - fitted / 2 + (vertical ? 0.0 : 1e-6));
                b.fitted = a.fitted + fitted;
                a.fixed = b.fixed = true;
            }
            ++i;
        }
        // Down, a lone edge goes to its nearest whole pixel; across, only stems are fitted and the rest follow.
        if (vertical) {
            for (Edge& e : edges) {
                if (!e.fixed) e.fitted = std::round(e.pos * scale);
            }
        } else {
            edges.erase(std::remove_if(edges.begin(), edges.end(), [](const Edge& e) { return !e.fixed; }), edges.end());
            if (edges.empty()) return result;
        }
        // Keep the order of the edges.
        for (size_t i = 1; i < edges.size(); ++i) edges[i].fitted = std::max(edges[i].fitted, edges[i - 1].fitted);
        // Every point: an edge's own its edge's place, the rest by interpolation between the edges around it.
        for (size_t i = 0; i < n; ++i) {
            const double v = c[i];
            if (v <= edges.front().pos) result[i] = v * scale + (edges.front().fitted - edges.front().pos * scale);
            else if (v >= edges.back().pos) result[i] = v * scale + (edges.back().fitted - edges.back().pos * scale);
            else {
                size_t k = 1;
                while (k < edges.size() && edges[k].pos < v) ++k;
                const Edge& lo = edges[k - 1];
                const Edge& hi = edges[k];
                const double t = (v - lo.pos) / (hi.pos - lo.pos);
                result[i] = lo.fitted + t * (hi.fitted - lo.fitted);
            }
        }
        for (const Edge& e : edges)
            for (size_t p : e.points) result[p] = e.fitted;
        return result;
    }
};

// A face's hinter: runs its own instructions where it has them, else the autohinter; caches each size's glyphs.
class Hinter {
public:
    // The face's file, a source of unscaled outlines for a face that is not TrueType (font units, y up), and the
    // glyph for a character.
    bool load(const uint8_t* data, size_t size, std::function<bool(int, Outline*)> outlines, std::function<int(int)> glyphOf) {
        truetype_ = font_.load(data, size);
        outlines_ = std::move(outlines);
        glyphOf_ = std::move(glyphOf);
        return true;
    }

    // Whether the glyph carries hinting instructions of its own.
    bool instructed(int glyph) const {
        if (!truetype_) return false;
        const auto [at, length] = font_.where(glyph);
        detail::Reader r(font_.data, font_.size);
        if (length < 12) return false;
        const int contours = r.s16(at);
        if (contours < 0) return false;
        return r.u16(at + 10 + 2 * size_t(contours)) > 0;
    }

    // The glyph drawn at a size (pixels per font unit, across and down), hard- or gray-edged; null if it cannot be.
    // With fine (gray-edged only), finely gray-edged: see Raster::draw.
    const Rendered* glyph(int glyph, double sx, double sy, bool hard, bool fine = false) {
        if (glyph <= 0 || sx <= 0 || sy <= 0) return nullptr;
        if (hard) fine = false;
        // (Hinting works at a whole number of pixels to the em down; across keeps the width asked for, so the fitted
        // advances keep the face's set width.)
        if (truetype_) sy = std::max(1.0, std::round(sy * font_.unitsPerEm)) / font_.unitsPerEm;
        Instance& in = instance(sx, sy, !hard);
        // (Hard-edged, at a size the face carries drawn bitmaps for, the bitmap is the letter, as Windows draws it.)
        if (hard && truetype_ && font_.eblc) {
            const double ppem = sy * font_.unitsPerEm;
            if (std::fabs(sx * font_.unitsPerEm - ppem) < 0.5) {
                auto found = in.glyphs.find(glyph);
                if (found != in.glyphs.end()) return &found->second;
                Rendered drawn;
                if (bitmap(glyph, int(std::lround(ppem)), &drawn)) {
                    Rendered& r = in.glyphs[glyph];
                    r = std::move(drawn);
                    return &r;
                }
            }
        }
        std::map<int, Rendered>& kept = fine ? in.fine : in.glyphs;
        auto found = kept.find(glyph);
        if (found != kept.end()) return &found->second;
        if (kept.size() > 4096) kept.clear();
        Outline fitted;
        bool dropout = in.gs.dropout;
        ownFit_ = true;
        advance_ = -1;
        if (!fitTrueType(in, glyph, &fitted)) {
            ownFit_ = false;
            Outline units;
            if (truetype_) {
                Zone z;
                if (!loadGlyph(nullptr, glyph, 1.0 / 64, 1.0 / 64, 0, &z)) return nullptr;
                units = outlineOf(z, false);
            } else if (!outlines_ || !outlines_(glyph, &units)) {
                return nullptr;
            }
            fitted = AutoHinter::fit(units, sx, sy, blues());
            dropout = true;
        }
        const bool own = ownFit_;
        Rendered& r = kept[glyph];
        r = Raster::draw(fitted, hard, dropout, fine);
        r.own = own;
        r.advance = advance_;
        return &r;
    }

private:
    FontTables font_;
    bool truetype_ = false;
    std::function<bool(int, Outline*)> outlines_;
    std::function<int(int)> glyphOf_;
    std::map<std::tuple<double, double, bool>, std::unique_ptr<Instance>> instances_;
    bool bluesMade_ = false;
    bool ownFit_ = false;
    int advance_ = -1;
    AutoHinter::Blues blues_;

    Instance& instance(double sx, double sy, bool gray) {
        const auto key = std::make_tuple(sx, sy, gray);
        auto found = instances_.find(key);
        if (found != instances_.end()) return *found->second;
        if (instances_.size() > 32) instances_.clear();
        auto made = std::make_unique<Instance>();
        made->sx = sx;
        made->sy = sy;
        made->gray = gray;
        if (truetype_) {
            Interpreter run(font_, *made);
            made->ok = run.prepare();
        }
        Instance& in = *made;
        instances_[key] = std::move(made);
        return in;
    }

    const AutoHinter::Blues& blues() {
        if (bluesMade_) return blues_;
        bluesMade_ = true;
        blues_.unitsPerEm = truetype_ ? font_.unitsPerEm : 1000;
        auto extent = [&](int ch, bool top) {
            Outline o;
            const int g = glyphOf_ ? glyphOf_(ch) : 0;
            if (g <= 0) return 0;
            if (truetype_) {
                Zone z;
                if (!loadGlyph(nullptr, g, 1.0 / 64, 1.0 / 64, 0, &z)) return 0;
                o = outlineOf(z, false);
            } else if (!outlines_ || !outlines_(g, &o)) {
                return 0;
            }
            int v = top ? INT32_MIN : INT32_MAX;
            for (size_t i = 0; i < o.points.size(); ++i) {
                if (!(o.tags[i] & kOn)) continue;
                v = top ? std::max(v, o.points[i].y) : std::min(v, o.points[i].y);
            }
            return o.points.empty() ? 0 : v;
        };
        blues_.xHeight = extent('x', true);
        blues_.capHeight = extent('H', true);
        blues_.ascender = extent('d', true);
        blues_.descender = extent('p', false);
        if (!truetype_) {
            const int em = extent('M', true);
            if (em > 0) blues_.unitsPerEm = std::max(1000, em);
        }
        return blues_;
    }

    // The face's 1-bit drawn bitmap of a glyph at a size (pixels to the em, across and down alike), from its embedded
    // bitmap tables (EBLC, EBDT); false where it has none.
    bool bitmap(int glyph, int ppem, Rendered* out) const {
        detail::Reader r(font_.data, font_.size);
        const size_t lc = font_.eblc, dt = font_.ebdt;
        if (!lc || !dt || glyph < 0) return false;
        const uint32_t sizes = r.u32(lc + 4);
        for (uint32_t i = 0; i < sizes && i < 64; ++i) {
            const size_t b = lc + 8 + 48 * size_t(i);
            if (!r.has(b, 48) || r.u8(b + 44) != ppem || r.u8(b + 45) != ppem || r.u8(b + 46) != 1) continue;
            const size_t array = lc + r.u32(b);
            const uint32_t subtables = r.u32(b + 8);
            for (uint32_t k = 0; k < subtables && k < 4096; ++k) {
                const size_t e = array + 8 * size_t(k);
                const int first = r.u16(e), last = r.u16(e + 2);
                if (glyph < first || glyph > last) continue;
                const size_t h = array + r.u32(e + 4);
                const int indexFormat = r.u16(h), imageFormat = r.u16(h + 2);
                const size_t image = dt + r.u32(h + 4);
                const size_t n = size_t(glyph - first);
                size_t from = 0, to = 0;
                int metrics[5] = {0, 0, 0, 0, 0};  // height, width, left bearing, top bearing, advance
                bool indexMetrics = false;
                switch (indexFormat) {
                    case 1: from = r.u32(h + 8 + 4 * n); to = r.u32(h + 12 + 4 * n); break;
                    case 3: from = r.u16(h + 8 + 2 * n); to = r.u16(h + 10 + 2 * n); break;
                    case 2: {
                        const uint32_t each = r.u32(h + 8);
                        from = each * n;
                        to = from + each;
                        metrics[0] = r.u8(h + 12), metrics[1] = r.u8(h + 13), metrics[2] = int8_t(r.u8(h + 14));
                        metrics[3] = int8_t(r.u8(h + 15)), metrics[4] = r.u8(h + 16);
                        indexMetrics = true;
                        break;
                    }
                    case 4: {
                        const uint32_t count = r.u32(h + 8);
                        bool found = false;
                        for (uint32_t g = 0; g < count && !found; ++g) {
                            if (r.u16(h + 12 + 4 * size_t(g)) == glyph) {
                                from = r.u16(h + 14 + 4 * size_t(g));
                                to = r.u16(h + 18 + 4 * size_t(g));
                                found = true;
                            }
                        }
                        if (!found) return false;
                        break;
                    }
                    case 5: {
                        const uint32_t each = r.u32(h + 8);
                        metrics[0] = r.u8(h + 12), metrics[1] = r.u8(h + 13), metrics[2] = int8_t(r.u8(h + 14));
                        metrics[3] = int8_t(r.u8(h + 15)), metrics[4] = r.u8(h + 16);
                        indexMetrics = true;
                        const uint32_t count = r.u32(h + 20);
                        bool found = false;
                        for (uint32_t g = 0; g < count && !found; ++g) {
                            if (r.u16(h + 24 + 2 * size_t(g)) == glyph) {
                                from = each * g;
                                to = from + each;
                                found = true;
                            }
                        }
                        if (!found) return false;
                        break;
                    }
                    default: return false;
                }
                if (to <= from) return false;
                size_t p = image + from;
                if (imageFormat == 1 || imageFormat == 2 || imageFormat == 6 || imageFormat == 7) {
                    metrics[0] = r.u8(p), metrics[1] = r.u8(p + 1), metrics[2] = int8_t(r.u8(p + 2));
                    metrics[3] = int8_t(r.u8(p + 3)), metrics[4] = r.u8(p + 4);
                    p += imageFormat <= 2 ? 5 : 8;
                } else if (imageFormat != 5 || !indexMetrics) {
                    return false;
                }
                const int height = metrics[0], width = metrics[1];
                const bool aligned = imageFormat == 1 || imageFormat == 6;
                const size_t stride = (size_t(width) + 7) / 8;
                if (!r.has(p, aligned ? stride * size_t(height) : (size_t(width) * size_t(height) + 7) / 8)) return false;
                out->left = metrics[2];
                out->top = -metrics[3];
                out->width = width;
                out->height = height;
                out->advance = metrics[4];
                out->own = true;
                out->cover.assign(size_t(width) * size_t(height), 0);
                for (int y = 0; y < height; ++y) {
                    for (int x = 0; x < width; ++x) {
                        const size_t bit = aligned ? size_t(y) * stride * 8 + size_t(x) : size_t(y) * size_t(width) + size_t(x);
                        if ((r.u8(p + bit / 8) >> (7 - bit % 8)) & 1) out->cover[size_t(y) * size_t(width) + size_t(x)] = 255;
                    }
                }
                return true;
            }
            return false;
        }
        return false;
    }

    static Outline outlineOf(const Zone& z, bool shiftToOrigin) {
        Outline o;
        const size_t n = z.size() >= 4 ? z.size() - 4 : 0;
        const int32_t dx = shiftToOrigin && z.size() >= 4 ? -z.cur[n].x : 0;
        o.points.resize(n);
        o.tags.resize(n);
        for (size_t i = 0; i < n; ++i) {
            o.points[i] = {z.cur[i].x + dx, z.cur[i].y};
            o.tags[i] = z.tags[i] & kOn;
        }
        o.ends = z.ends;
        return o;
    }

    bool fitTrueType(Instance& in, int glyph, Outline* out) {
        if (!truetype_ || !in.ok) return false;
        Zone z;
        bool instructed = false;
        Interpreter run(font_, in);
        if (run.instructControl() & 1) {
            if (!loadGlyph(nullptr, glyph, in.sx, in.sy, 0, &z)) return false;
            *out = outlineOf(z, false);
            return true;
        }
        if (!loadGlyph(&in, glyph, in.sx, in.sy, 0, &z, &instructed)) return false;
        const size_t n = z.size();
        advance_ = (z.cur[n - 3].x - z.cur[n - 4].x + 32) >> 6;
        if (!instructed) return false;
        *out = outlineOf(z, true);
        return true;
    }

    // Loads a glyph at a scale (26.6 units per font unit is scale times 64) into a zone, its phantom points last; with
    // an instance, its instructions run.
    bool loadGlyph(Instance* in, int glyph, double sx, double sy, int depth, Zone* z, bool* instructed = nullptr) {
        if (depth > 8) return false;
        detail::Reader r(font_.data, font_.size);
        const auto [at, length] = font_.where(glyph);
        int advance = 0, bearing = 0;
        font_.horizontal(glyph, &advance, &bearing);
        const auto scaleX = [&](double v) { return int32_t(std::lround(v * sx * 64)); };
        const auto scaleY = [&](double v) { return int32_t(std::lround(v * sy * 64)); };
        z->resize(0);
        z->ends.clear();
        int xMin = 0, yMax = 0;
        const uint8_t* code = nullptr;
        size_t codeSize = 0;
        if (length >= 10) {
            const int contours = r.s16(at);
            xMin = r.s16(at + 2);
            yMax = r.s16(at + 8);
            if (contours >= 0) {
                size_t p = at + 10;
                std::vector<int> ends(static_cast<size_t>(contours));
                for (int i = 0; i < contours; ++i, p += 2) ends[size_t(i)] = r.u16(p);
                const size_t points = contours ? size_t(ends.back()) + 1 : 0;
                for (int i = 1; i < contours; ++i)
                    if (ends[size_t(i)] < ends[size_t(i) - 1]) return false;
                codeSize = r.u16(p);
                p += 2;
                if (!r.has(p, codeSize)) return false;
                code = r.at(p);
                p += codeSize;
                std::vector<uint8_t> flags(points);
                for (size_t i = 0; i < points;) {
                    if (!r.has(p, 1)) return false;
                    const uint8_t f = r.u8(p++);
                    flags[i++] = f;
                    if (f & 8) {
                        int repeat = r.u8(p++);
                        while (repeat-- > 0 && i < points) flags[i++] = f;
                    }
                }
                z->resize(points + 4);
                int32_t v = 0;
                for (size_t i = 0; i < points; ++i) {
                    const uint8_t f = flags[i];
                    if (f & 2) {
                        const int d = r.u8(p++);
                        v += (f & 16) ? d : -d;
                    } else if (!(f & 16)) {
                        v += r.s16(p);
                        p += 2;
                    }
                    z->orus[i].x = v;
                }
                v = 0;
                for (size_t i = 0; i < points; ++i) {
                    const uint8_t f = flags[i];
                    if (f & 4) {
                        const int d = r.u8(p++);
                        v += (f & 32) ? d : -d;
                    } else if (!(f & 32)) {
                        v += r.s16(p);
                        p += 2;
                    }
                    z->orus[i].y = v;
                    z->tags[i] = (flags[i] & 1) ? kOn : 0;
                }
                if (p > at + length + 3) return false;
                z->ends = ends;
                setPhantoms(z, points, xMin, bearing, advance, yMax);
                for (size_t i = 0; i < points + 4; ++i) z->org[i] = {scaleX(z->orus[i].x), scaleY(z->orus[i].y)};
                z->cur = z->org;
                if (in) {
                    roundPhantoms(z);
                    if (codeSize > 0) {
                        Interpreter run(font_, *in);
                        if (!run.hint(*z, code, codeSize)) return false;
                        if (instructed) *instructed = true;
                    }
                }
                return true;
            }
            // A composite: its parts, each loaded (and fitted) on its own, then placed.
            size_t p = at + 10;
            uint16_t flags;
            do {
                flags = r.u16(p);
                const int part = r.u16(p + 2);
                p += 4;
                int32_t arg1, arg2;
                if (flags & 1) {
                    arg1 = (flags & 2) ? r.s16(p) : r.u16(p);
                    arg2 = (flags & 2) ? r.s16(p + 2) : r.u16(p + 2);
                    p += 4;
                } else {
                    arg1 = (flags & 2) ? int8_t(r.u8(p)) : r.u8(p);
                    arg2 = (flags & 2) ? int8_t(r.u8(p + 1)) : r.u8(p + 1);
                    p += 2;
                }
                double m[4] = {1, 0, 0, 1};
                bool transformed = false;
                if (flags & 8) {
                    m[0] = m[3] = r.s16(p) / 16384.0;
                    p += 2;
                    transformed = true;
                } else if (flags & 0x40) {
                    m[0] = r.s16(p) / 16384.0;
                    m[3] = r.s16(p + 2) / 16384.0;
                    p += 4;
                    transformed = true;
                } else if (flags & 0x80) {
                    m[0] = r.s16(p) / 16384.0;
                    m[1] = r.s16(p + 2) / 16384.0;
                    m[2] = r.s16(p + 4) / 16384.0;
                    m[3] = r.s16(p + 6) / 16384.0;
                    p += 8;
                    transformed = true;
                }
                if (!r.has(p, 0) || p > at + length) return false;
                Zone child;
                bool childInstructed = false;
                if (!loadGlyph(in, part, sx, sy, depth + 1, &child, &childInstructed)) return false;
                if (instructed && childInstructed) *instructed = true;
                const size_t base = z->cur.size() >= 4 ? z->cur.size() - 4 : 0;
                const size_t childPoints = child.size() >= 4 ? child.size() - 4 : 0;
                if (transformed) {
                    for (size_t i = 0; i < childPoints; ++i) {
                        Vec& c = child.cur[i];
                        const double x = c.x, y = c.y;
                        c.x = int32_t(std::lround(m[0] * x + m[2] * y));
                        c.y = int32_t(std::lround(m[1] * x + m[3] * y));
                    }
                }
                int32_t dx, dy;
                if (flags & 2) {
                    dx = scaleX(arg1);
                    dy = scaleY(arg2);
                    if ((flags & 4) && in) {
                        dx = (dx + 32) & -64;
                        dy = (dy + 32) & -64;
                    }
                } else {
                    if (arg1 < 0 || size_t(arg1) >= base || arg2 < 0 || size_t(arg2) >= childPoints) return false;
                    dx = z->cur[size_t(arg1)].x - child.cur[size_t(arg2)].x;
                    dy = z->cur[size_t(arg1)].y - child.cur[size_t(arg2)].y;
                }
                // Append the part's points before the phantom points.
                Zone joined;
                joined.resize(base + childPoints + 4);
                for (size_t i = 0; i < base; ++i) {
                    joined.cur[i] = z->cur[i];
                    joined.tags[i] = z->tags[i];
                }
                for (size_t i = 0; i < childPoints; ++i) {
                    joined.cur[base + i] = {child.cur[i].x + dx, child.cur[i].y + dy};
                    joined.tags[base + i] = child.tags[i] & kOn;
                }
                joined.ends = z->ends;
                for (int e : child.ends) joined.ends.push_back(int(base) + e);
                *z = std::move(joined);
            } while (flags & 0x20);
            if (flags & 0x100) {
                codeSize = r.u16(p);
                if (r.has(p + 2, codeSize)) code = r.at(p + 2);
                else codeSize = 0;
            }
        } else {
            z->resize(4);
        }
        const size_t points = z->size() - 4;
        setPhantoms(z, points, xMin, bearing, advance, yMax);
        for (size_t i = points; i < points + 4; ++i) z->cur[i] = {scaleX(z->orus[i].x), scaleY(z->orus[i].y)};
        z->orus = z->cur;
        z->org = z->cur;
        if (in) {
            roundPhantoms(z);
            if (codeSize > 0 && code) {
                for (auto& t : z->tags) t &= kOn;
                Interpreter run(font_, *in);
                if (!run.hint(*z, code, codeSize)) return false;
                if (instructed) *instructed = true;
            }
        }
        return true;
    }

    void setPhantoms(Zone* z, size_t points, int xMin, int bearing, int advance, int yMax) const {
        const int left = xMin - bearing;
        z->orus[points] = {left, 0};
        z->orus[points + 1] = {left + advance, 0};
        z->orus[points + 2] = {0, font_.ascender};
        z->orus[points + 3] = {0, font_.descender};
        (void)yMax;
    }
    static void roundPhantoms(Zone* z) {
        const size_t n = z->size();
        z->cur[n - 4].x = (z->cur[n - 4].x + 32) & -64;
        z->cur[n - 3].x = (z->cur[n - 3].x + 32) & -64;
        z->cur[n - 2].y = (z->cur[n - 2].y + 32) & -64;
        z->cur[n - 1].y = (z->cur[n - 1].y + 32) & -64;
    }
};

}  // namespace krol::game::hinting
