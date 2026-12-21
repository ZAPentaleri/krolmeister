// Part of the Krolmeister Project (2019-2026).

// Bink 2 video (files that begin "KB2"), revisions f and g. This is the project's own decoder, written from the
// public descriptions of the format; it uses no other library. The two revisions share a container and the
// way a picture is cut up, and differ in almost everything else: f codes its pictures with a floating-point
// transform, g with a whole-number one.
//
// A picture is three planes (brightness and two of color at half size), with a fourth for transparency when
// the file says so. It is coded in squares of 32 by 32 pixels ("squares" below), row by row, in two bands
// that are coded apart from each other. Each square is one of four kinds: coded afresh, unchanged, moved from
// the picture before, or moved and then corrected.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "bink2_flat.h"
#include "bink2_tables.h"
#include "bink_common.h"
#include "media.h"

namespace krol {

namespace {

using namespace bink2;
using namespace binkcommon;

const char* const kDamaged = "Bink 2 video frame could not be decoded";

// A variable-length code of at most nine bits, as a table looked up by the next nine bits.
struct Lookup {
    uint8_t symbol[512];
    uint8_t length[512];

    template <size_t N>
    explicit Lookup(const Code (&codes)[N]) {
        std::memset(length, 0, sizeof(length));
        std::memset(symbol, 0, sizeof(symbol));
        for (size_t s = 0; s < N; ++s) {
            for (uint32_t at = codes[s].bits; at < 512; at += 1u << codes[s].length) {
                symbol[at] = uint8_t(s);
                length[at] = codes[s].length;
            }
        }
    }

    int read(BitReader& br) const {
        const uint32_t at = br.peek(9);
        if (!length[at]) throw Error(kDamaged);
        br.skip(length[at]);
        return symbol[at];
    }
};

struct Tables {
    Lookup revFQuant{kRevFQuantCodes};
    Lookup revFValue[2] = {Lookup{kRevFValueCodes0}, Lookup{kRevFValueCodes1}};
    Lookup revFSkip[2] = {Lookup{kRevFSkipCodes0}, Lookup{kRevFSkipCodes1}};
    Lookup skip[2] = {Lookup{kSkipCodes0}, Lookup{kSkipCodes1}};
    Lookup motion{kMotionCodes};
    // The older revision's weights, laid out to be looked up by a coefficient's place in its block.
    float revFLumaIntra[64];
    float revFLumaInter[64];
    float revFChroma[64];
    Tables() {
        for (int at = 0; at < 64; ++at) {
            const int turned = (at >> 3) + (at & 7) * 8;
            revFLumaIntra[at] = std::bit_cast<float>(kRevFLumaIntraWeights[turned]);
            revFLumaInter[at] = std::bit_cast<float>(kRevFLumaInterWeights[turned]);
            revFChroma[at] = std::bit_cast<float>(kRevFChromaWeights[turned]);
        }
    }
};

const Tables& tables() {
    static const Tables t;
    return t;
}

int median(int a, int b, int c) { return std::max(std::min(a, b), std::min(std::max(a, b), c)); }

// ---- A square's remembered values, from which its neighbors' are predicted ----

struct Square {
    int32_t level[4][16];  // each plane's block levels, in rows (4 by 4 for the full-size planes, 2 by 2 for color)
    int16_t motion[4][2];  // one vector for each quarter: x, y in half pixels
    int8_t freshStep;      // revision g: quantizer steps last used for squares coded afresh, and for corrections
    int8_t fixStep;
    bool unmeasured;  // not coded afresh, and its levels not yet worked out from its pixels (done only when wanted)
};

// Where the k-th block in coding order lies in a 4 by 4 grid: the grid is coded a quarter at a time.
constexpr int lumaPlace(int k) { return ((k >> 3) & 1) * 8 + ((k >> 1) & 1) * 4 + ((k >> 2) & 1) * 2 + (k & 1); }

// Works out a plane's block levels for one square from the differences read from the file. Each level is
// predicted from the levels to its left and above, which may lie in a neighboring square (null when there is
// none, or when the square is coded on its own).
void buildLevels(int32_t* out, const int32_t* delta, int n, const int32_t* left, const int32_t* top,
                 const int32_t* topLeft, int lo, int hi) {
    auto at = [&](int x, int y) -> int {
        if (x >= 0 && y >= 0) return out[y * n + x];
        if (y >= 0) return left[y * n + n - 1];
        if (x >= 0) return top[(n - 1) * n + x];
        return topLeft[n * n - 1];
    };
    for (int k = 0; k < n * n; ++k) {
        const int place = n == 4 ? lumaPlace(k) : k;
        const int x = place % n, y = place / n;
        const bool haveLeft = x > 0 || left, haveTop = y > 0 || top;
        int guess = 0;
        if (haveLeft && haveTop) {
            const int a = at(x - 1, y - 1), b = at(x - 1, y), c = at(x, y - 1);
            guess = clampInt(b + c - a, std::min({a, b, c}), std::max({a, b, c}));
        } else if (haveTop) {
            const int a = at(x, y - 1), b = at(x + 1, y - 1);
            guess = clampInt(2 * a - b, std::min(a, b), std::max(a, b));
        } else if (haveLeft) {
            guess = at(x - 1, y);
            if (!(x & 1)) {  // the block below-left is already known
                const int b = at(x - 1, y + 1);
                guess = clampInt(2 * guess - b, std::min(guess, b), std::max(guess, b));
            }
        }
        out[place] = clampInt(guess + delta[k], lo, hi);
    }
}

// The level a finished 8 by 8 block would have had: eight times its mean, by rounded halving.
int blockLevel(const uint8_t* p, int stride) {
    auto half = [](int a, int b) { return (a + b + 1) >> 1; };
    int sum = 0;
    for (int x = 0; x < 8; ++x) {
        const uint8_t* c = p + x;
        const int a = half(half(c[0], c[stride]), half(c[2 * stride], c[3 * stride]));
        const int b = half(half(c[4 * stride], c[5 * stride]), half(c[6 * stride], c[7 * stride]));
        sum += half(a, b);
    }
    return sum;
}

// Motion vectors are predicted from the quarters already known around a square, then corrected by what was read.
// `count` is 4, or 1 when one vector serves the whole square (revision g only).
void buildMotion(Square& sq, const int16_t delta[4][2], int count, const Square* left, const Square* top,
                 const Square* topLeft, bool newer) {
    for (int c = 0; c < 2; ++c) {
        auto L = [&](int i) { return int(left->motion[i][c]); };
        auto T = [&](int i) { return int(top->motion[i][c]); };
        int m[4];
        if (count == 1) {
            int v = delta[0][c];
            if (top) {
                v += left ? median(topLeft->motion[3][c], T(2), L(1)) : median(T(0), T(2), T(3));
            } else if (left) {
                v += median(L(0), L(1), L(3));
            }
            m[0] = m[1] = m[2] = m[3] = v;
        } else if (top) {
            m[0] = delta[0][c] + (left ? median(topLeft->motion[3][c], T(2), L(1)) : median(T(0), T(2), T(3)));
            m[1] = delta[1][c] + median(T(2), T(3), m[0]);
            m[2] = delta[2][c] + (left && newer ? median(L(1), L(3), m[0]) : median(T(2), m[0], m[1]));
            m[3] = delta[3][c] + median(m[0], m[1], m[2]);
        } else if (left) {
            m[0] = delta[0][c] + median(L(0), L(1), L(3));
            m[2] = delta[2][c] + median(L(1), L(3), m[0]);
            m[1] = delta[1][c] + median(L(1), m[0], m[2]);
            m[3] = delta[3][c] + median(m[0], m[1], m[2]);
        } else if (newer) {
            m[0] = delta[0][c];
            m[1] = delta[1][c] + m[0];
            m[2] = delta[2][c] + m[0];
            m[3] = delta[3][c] + median(m[0], m[1], m[2]);
        } else {
            for (int i = 0; i < 4; ++i) m[i] = delta[i][c];
        }
        for (int i = 0; i < 4; ++i) sq.motion[i][c] = int16_t(m[i]);
    }
}

// ---- Moving parts of the picture before ----

// Gives a patch of `size` by `size` pixels whose top left is (x, y), and the distance between its rows. The
// patch is read where it lies when it is wholly inside the picture; when it hangs over the edge it is copied
// to `spare` with the edge pixels repeated. With a `pitch` (game 29's library), a point past
// the right or left edge is read as the plane's memory holds it, `pitch` pixels a row: in the next or previous row
// of the same plane, while that row is one of its `rows`; a point above or below the plane keeps the edge repeat (the
// library reads memory there that is not the picture). No film of game 29 moves a block past the edge at all, so
// neither way is met in play.
const uint8_t* patchAt(const Plane& from, int x, int y, int size, uint8_t* spare, int& step, int pitch = 0, int rows = 0) {
    if (x >= 0 && y >= 0 && x + size <= from.width && y + size <= from.height) {
        step = from.stride;
        return from.at(x, y);
    }
    for (int j = 0; j < size; ++j) {
        const uint8_t* row = from.at(0, clampInt(y + j, 0, from.height - 1));
        for (int i = 0; i < size; ++i) {
            const int64_t at = int64_t(y + j) * pitch + (x + i);
            if (pitch > 0 && y + j >= 0 && y + j < rows && at >= 0 && at < int64_t(rows) * pitch) {
                spare[j * size + i] = *from.at(int(at % pitch), int(at / pitch));
            } else {
                spare[j * size + i] = row[clampInt(x + i, 0, from.width - 1)];
            }
        }
    }
    step = size;
    return spare;
}

// A 16 by 16 block of a full-size plane, moved by (mx, my) half pixels. Half positions are made with a
// six-tap filter. (`pitch` and `rows`: see patchAt.)
void moveLuma(uint8_t* dst, int stride, const Plane& from, int x, int y, int mx, int my, int pitch = 0, int rows = 0) {
    uint8_t spare[21 * 21];
    int step;
    const uint8_t* src = patchAt(from, x + (mx >> 1) - 2, y + (my >> 1) - 2, 21, spare, step, pitch, rows) + 2 * step + 2;
    auto tap = [](const auto* p, int s) {
        return ((((p[0] + p[s]) * 19) >> 1) - (p[-s] + p[2 * s]) * 2 + ((p[-2 * s] + p[3 * s]) >> 1) + 8) >> 4;
    };
    const bool halfX = mx & 1, halfY = my & 1;
    if (halfX && halfY) {
        int16_t rows[21 * 16];
        for (int j = 0; j < 21; ++j)
            for (int i = 0; i < 16; ++i) rows[j * 16 + i] = int16_t(tap(src + (j - 2) * step + i, 1));
        for (int j = 0; j < 16; ++j)
            for (int i = 0; i < 16; ++i) dst[j * stride + i] = pixel(tap(rows + (j + 2) * 16 + i, 16));
    } else if (halfX) {
        for (int j = 0; j < 16; ++j)
            for (int i = 0; i < 16; ++i) dst[j * stride + i] = pixel(tap(src + j * step + i, 1));
    } else if (halfY) {
        for (int j = 0; j < 16; ++j)
            for (int i = 0; i < 16; ++i) dst[j * stride + i] = pixel(tap(src + j * step + i, step));
    } else {
        for (int j = 0; j < 16; ++j) std::memcpy(dst + j * stride, src + j * step, 16);
    }
}

// An 8 by 8 block of a color plane, moved by (mx, my) quarter pixels, blended from the two or four pixels around.
void moveChroma(uint8_t* dst, int stride, const Plane& from, int x, int y, int mx, int my, int pitch = 0, int rows = 0) {
    uint8_t spare[9 * 9];
    int step;
    const uint8_t* src = patchAt(from, x + (mx >> 2), y + (my >> 2), 9, spare, step, pitch, rows);
    const int fx = mx & 3, fy = my & 3;
    if (fx && fy) {
        int rows[9 * 8];
        for (int j = 0; j < 9; ++j)
            for (int i = 0; i < 8; ++i) rows[j * 8 + i] = src[j * step + i] * (4 - fx) + src[j * step + i + 1] * fx;
        for (int j = 0; j < 8; ++j)
            for (int i = 0; i < 8; ++i)
                dst[j * stride + i] = pixel((rows[j * 8 + i] * (4 - fy) + rows[(j + 1) * 8 + i] * fy + 8) >> 4);
    } else if (fx || fy) {
        const int next = fy ? step : 1, f = fx | fy;
        for (int j = 0; j < 8; ++j)
            for (int i = 0; i < 8; ++i)
                dst[j * stride + i] = pixel((src[j * step + i] * (4 - f) + src[j * step + i + next] * f + 2) >> 2);
    } else {
        for (int j = 0; j < 8; ++j) std::memcpy(dst + j * stride, src + j * step, 8);
    }
}

// ---- Revision g: the whole-number transform ----

// Turns one block of coefficients into pixel values, in place. The coefficients are kept turned on their side.
void transformRevG(int32_t* b) {
    auto line = [](int32_t* p, int step, int shift) {
        auto x54 = [](int v) { return v + (v >> 2); };
        auto x1116 = [](int v) { return v - (v >> 2) - (v >> 4); };
        auto x1916 = [](int v) { return v + (v >> 2) - (v >> 4); };
        const int a0 = p[0], a1 = p[step], a2 = p[2 * step], a3 = p[3 * step];
        const int a4 = p[4 * step], a5 = p[5 * step], a6 = p[6 * step], a7 = p[7 * step];
        const int e0 = x54(a2) + (a6 >> 1), e1 = (a2 >> 1) - x54(a6);
        const int s0 = a0 + a4 + e0, s1 = a0 + a4 - e0, s2 = a0 - a4 + e1, s3 = a0 - a4 - e1;
        const int o0 = a1 + a3 + a5, o1 = a1 - a3 - a5, o2 = a3 - a5 + a7, o3 = a3 - a5 - a7;
        const int t0 = x1916(o0) + (o2 >> 2), t1 = o1 + x1116(o3), t2 = x1116(o1) - o3, t3 = (o0 >> 2) - x1916(o2);
        p[0] = (s0 + t0) >> shift;
        p[step] = (s2 + t1) >> shift;
        p[2 * step] = (s3 + t2) >> shift;
        p[3 * step] = (s1 + t3) >> shift;
        p[4 * step] = (s1 - t3) >> shift;
        p[5 * step] = (s3 - t2) >> shift;
        p[6 * step] = (s2 - t1) >> shift;
        p[7 * step] = (s0 - t0) >> shift;
    };
    for (int i = 0; i < 8; ++i) line(b + i, 8, 0);
    for (int i = 0; i < 8; ++i) line(b + i * 8, 1, 6);
    for (int y = 0; y < 8; ++y)
        for (int x = y + 1; x < 8; ++x) std::swap(b[y * 8 + x], b[x * 8 + y]);
}

// A correction block's key: how few coefficients it had (0 for eight or more, up to 3 for none) above its level.
// Two neighboring blocks with few coefficients have the seam between them softened; two with none, only when
// their levels differ by more than 32 either way.
inline bool softens(uint32_t a, uint32_t b) {
    if ((a | b) < 0x2000) return false;
    if ((a & b) < 0x6000) return true;
    return std::abs(int(a ^ 0x1000) - int(b ^ 0x1000)) > 0x20;  // both of kind 3: the signed levels' difference
}

void softenSeam(int32_t* a, int32_t* b, uint32_t keyA, uint32_t keyB, bool sideBySide) {
    const int kindA = int(keyA >> 13), kindB = int(keyB >> 13);
    const int along = sideBySide ? 8 : 1, across = sideBySide ? 1 : 8;
    for (int i = 0; i < 8; ++i) {
        int32_t* pa = a + i * along + 7 * across;  // the last pixel of a before the seam
        int32_t* pb = b + i * along;               // the first of b after it
        const int diff = *pb - *pa;
        const int far = (diff + 4) >> 3, near = (diff + 2) >> 2;
        if (kindA >= 2) pa[-across] += far;
        if (kindA >= 1) pa[0] += near;
        if (kindB >= 1) pb[0] -= near;
        if (kindB >= 2) pb[across] -= far;
    }
}

int readStepChange(BitReader& br) {
    int v = br.unary(1, 4);
    if (v == 3) {
        v += int(br.bits(1));
    } else if (v == 4) {
        v += int(br.bits(5)) + 1;
    }
    return v && br.bit() ? -v : v;
}

// A count, in a code that grows by a bit at a time: used for levels and coefficients of revision g.
int readGrowing(BitReader& br, int v) {
    if (v > 3) v = (1 << (v - 3)) + int(br.bits(v - 3)) + 2;
    return v;
}

void readLevelsRevG(BitReader& br, int32_t* delta, int count, int step) {
    std::fill(delta, delta + count, 0);
    if (!br.bit()) return;
    const int scale = kDcSteps[std::max(step, 8)];
    for (int i = 0; i < count; ++i) {
        int v = readGrowing(br, br.unary(0, 12));
        if (v) {
            v = int((int64_t(v) * scale + 0x200) >> 10);
            if (br.bit()) v = -v;
        }
        delta[i] = v;
    }
}

// Reads the coefficients of four blocks. `kind` gets, for each, how few it had.
void readBlocksRevG(BitReader& br, int32_t blocks[4][64], uint32_t pattern, int step, const uint16_t weights[4][64],
                   int kind[4]) {
    std::memset(blocks, 0, sizeof(int32_t) * 4 * 64);
    const Lookup& skips = tables().skip[(pattern & 0xFFFF0000u) ? 1 : 0];
    const uint16_t* weight = weights[step & 3];
    const int64_t scale = int64_t(1) << (step >> 2);
    for (int i = 0; i < 4; ++i) {
        kind[i] = 3;
        if (!(pattern & 0xF) || !((pattern >> i) & 1)) continue;
        int at = 1, hold = 0, count = 0;
        while (at < 64) {
            if (--hold < 1) {
                const int s = skips.read(br);
                hold = s == 13 ? 7 : 0;
                at += s == 11 ? int(br.bits(6)) : s == 12 ? 64 : s == 13 ? 0 : s;
                if (at >= 64) break;
            }
            int v = readGrowing(br, br.unary(0, 12) + 1);
            if (br.bit()) v = -v;
            const int place = kScan[at++];
            blocks[i][place] = int32_t((v * int64_t(weight[place]) * scale + 64) >> 7);
            ++count;
        }
        kind[i] = (count < 8) + (count < 4) + (count < 1);
    }
}

// ---- Revision f: the floating-point transform ----

// The float32 three units in the last place below a half (0.49999991), which the libraries add before cutting a value
// toward zero.
constexpr float kJustUnderHalf = std::bit_cast<float>(0x3EFFFFFDu);

void transformRevF(float* b) {
    auto line = [](float* p, int step) {
        const float kRoot2 = 1.41421356f, kA = 1.847759065f, kB = 2.613125930f, kC = 1.082392200f;
        const float e0 = p[2 * step] + p[6 * step];
        const float e1 = (p[2 * step] - p[6 * step]) * kRoot2 - e0;
        const float e2 = p[0] + p[4 * step], e3 = p[0] - p[4 * step];
        const float o0 = p[3 * step] + p[5 * step], o1 = p[3 * step] - p[5 * step];
        const float o2 = p[step] + p[7 * step], o3 = p[step] - p[7 * step];
        const float s0 = e2 + e0, s3 = e2 - e0, s1 = e3 + e1, s2 = e3 - e1;
        const float t0 = o2 + o0;
        const float mix = (o3 - o1) * kA;
        const float t1 = o1 * kB + mix - t0;
        const float t2 = (o2 - o0) * kRoot2 - t1;
        const float t3 = o3 * kC - mix + t2;
        p[0] = s0 + t0;
        p[step] = s1 + t1;
        p[2 * step] = s2 + t2;
        p[3 * step] = s3 - t3;
        p[4 * step] = s3 + t3;
        p[5 * step] = s2 - t2;
        p[6 * step] = s1 - t1;
        p[7 * step] = s0 - t0;
    };
    b[0] += 512.5f;  // keeps every value positive, so that cutting off the fraction rounds one way
    for (int i = 0; i < 8; ++i) line(b + i, 8);
    for (int i = 0; i < 8; ++i) line(b + i * 8, 1);
}

int readStepRevF(BitReader& br, int step) {
    int change = tables().revFQuant.read(br);
    if (change && br.bit()) change = -change;
    step += change;
    if (step < 0 || step > 15) throw Error(kDamaged);
    return step;
}

// Which blocks of a full-size plane have coefficients (low 16 bits) and which of those use the second set of
// codes (high 16), starting from the pattern of the square before.
uint32_t readLumaPatternRevF(BitReader& br, uint32_t before) {
    uint32_t low = 0;
    if (br.bit()) {
        if (br.bit()) return before;
        low = before & 0xFFFF;
    } else {
        uint32_t four = (before >> 4) & 0xF;
        for (int i = 0; i < 4; ++i) {
            if (!br.bit()) four = br.bits(4);
            low |= four << (i * 4);
        }
    }
    uint32_t high = 0;
    uint32_t four = (before >> 20) & 0xF;
    for (int i = 0; i < 4; ++i) {
        const uint32_t coded = (low >> (i * 4)) & 0xF;
        const int ones = std::popcount(coded);
        if (ones == 0) {
            four = 0;
        } else if (ones == 1 || !br.bit()) {
            four = 0;
            for (uint32_t b = 1; b < 16; b <<= 1)
                if ((coded & b) && br.bit()) four |= b;
        }
        four &= coded;
        high |= four << (16 + i * 4);
    }
    return low | high;
}

uint32_t readChromaPatternRevF(BitReader& br, uint32_t before) {
    uint32_t low;
    if (br.bit()) {
        if (br.bit()) return before;
        low = before & 0xF;
    } else {
        low = br.bits(4);
    }
    const int ones = std::popcount(low);
    if (ones == 0) return low;
    if (ones != 1 && br.bit()) return low | (((before >> 16) & low) << 16);
    uint32_t high = 0;
    for (uint32_t b = 1; b < 16; b <<= 1)
        if ((low & b) && br.bit()) high |= b;
    return low | (high << 16);
}

// `first` is set for the very first square of a band coded afresh, whose first level is given whole.
void readLevelsRevF(BitReader& br, int32_t* delta, int count, int step, bool first) {
    std::fill(delta, delta + count, 0);
    int width = int(br.bits(3));
    if (width == 7) width += int(br.bits(2));
    if (width) {
        for (int g = 0; g < count; g += 4) {
            for (int i = 0; i < 4; ++i) delta[g + i] = int32_t(br.bits(width));
            for (int i = 0; i < 4; ++i)
                if (delta[g + i] && br.bit()) delta[g + i] = -delta[g + i];
        }
    }
    // The first level is counted from the middle of the range, with a coarse part of its own, unless the
    // differences are wide enough to reach across the range by themselves: then it is counted from nothing.
    bool fromMiddle = false;
    if (first) {
        const int used = kRevFDcStartBits[step] - 1 + width;
        if (used < 10) {
            int v = int(br.bits(10 - used));
            if (v) {
                v <<= width;
                if (br.bit()) v = -v;
            }
            delta[0] += v;
            fromMiddle = true;
        }
    }
    for (int i = 0; i < count; ++i) delta[i] *= kRevFDcScale[step];
    if (fromMiddle) delta[0] += 1024;
}

void readBlocksRevF(BitReader& br, float blocks[4][64], uint32_t pattern, int step, const float* weight,
                   const uint8_t* scan, int count[4]) {
    std::memset(blocks, 0, sizeof(float) * 4 * 64);
    const float scale = kRevFAcScale[step];
    for (int i = 0; i < 4; ++i) {
        count[i] = 0;
        if (!((pattern >> i) & 1)) continue;
        const int set = (pattern >> (16 + i)) & 1;
        const Lookup& values = tables().revFValue[set];
        const Lookup& skips = tables().revFSkip[set];
        int at = 1, hold = 0;
        while (at < 64) {
            int v = values.read(br);
            if (v) {
                if (v >= 4) v = int(br.bits(v - 3)) + (1 << (v - 3)) + 2;
                if (br.bit()) v = -v;
                // The weight times the step's scale first, as one float product, then times the value: so both
                // libraries' transforms give the same float results as transformRevF.
                blocks[i][scan[at]] = float(v) * (weight[scan[at]] * scale);
                ++count[i];
            }
            if (++at > 63) break;
            if (--hold < 1) {
                const int s = skips.read(br);
                hold = s == 13 ? 7 : 0;
                at += s == 11 ? int(br.bits(6)) : s == 12 ? 62 : s == 13 ? 0 : s;
            }
        }
    }
}

// ---- The video ----

class Bink2Video final : public Video {
public:
    Bink2Video(ReaderPtr file, Bink2Library library) : file_(std::move(file)), library_(library) {
#ifdef KROL_BINK2_TRACE
        // (For a scan of game 29's films by a tool that does not know the game: KROL_BINK2_REVISION_F_ONLY set.)
        if (std::getenv("KROL_BINK2_REVISION_F_ONLY")) library_ = Bink2Library::kRevisionFOnly;
#endif
        uint8_t head[44];
        if (file_->size() < sizeof(head)) throw Error("Bink 2 video file is too small");
        file_->readAt(0, head, sizeof(head));
        revision_ = char(head[3]);
        if (revision_ != 'f' && revision_ != 'g') {
            throw Error(std::string("This is a Bink 2 video of revision '") + revision_ + "', which the engine cannot play yet.");
        }
        const uint32_t count = le32(head + 8);
        width_ = le32(head + 20);
        height_ = le32(head + 24);
        const uint32_t rateNum = le32(head + 28), rateDen = le32(head + 32);
        frameTimeMs_ = rateNum ? uint32_t(1000ull * std::max<uint32_t>(rateDen, 1) / rateNum) : 66;
        hasAlpha_ = (le32(head + 36) & 0x100000) != 0;
        tracks_ = le32(head + 40);
        if (!width_ || !height_ || width_ > 8192 || height_ > 8192 || tracks_ > 256 || count > 1000000) {
            throw Error("Bink 2 video has an impossible header");
        }
        // The frame table follows the sound tracks' three fields each: one offset for each frame and one for the end.
        const uint64_t tableAt = sizeof(head) + 12ull * tracks_;
        const Bytes table = file_->read(tableAt, size_t(count + 1) * 4);
        offsets_.resize(count + 1);
        for (uint32_t i = 0; i <= count; ++i) offsets_[i] = le32(table.data() + i * 4);

        across_ = int(width_ + 31) / 32;
        down_ = int(height_ + 31) / 32;
        for (Picture* pic : {&now_, &before_}) {
            pic->plane[0].shape(int(width_), int(height_), across_ * 32, down_ * 32);
            pic->plane[1].shape(int(width_) / 2, int(height_) / 2, across_ * 16, down_ * 16);
            pic->plane[2].shape(int(width_) / 2, int(height_) / 2, across_ * 16, down_ * 16);
            if (hasAlpha_) pic->plane[3].shape(int(width_), int(height_), across_ * 32, down_ * 32);
        }
        for (int p = 0; p < 4; ++p) {
            few_[p].assign(now_.plane[p].px.size() / 64, 0);
            words_[p].assign(now_.plane[p].px.size() / 64, 0);
        }
        quarters_.assign(size_t(across_) * 2 * size_t(down_) * 2, Quarter{});
        for (auto& band : rows_)
            for (auto& row : band) row.resize(size_t(across_));
        tables();  // made here, before two threads can want them at once
        colorTable(ColorRange::kFull);
        big_ = uint64_t(width_) * height_ >= 256 * 256;
        picture_.width = width_;
        picture_.height = height_;
        picture_.rgba.assign(size_t(width_) * height_ * 4, 0);
    }

    uint32_t width() const override { return width_; }
    uint32_t height() const override { return height_; }
    uint32_t frameCount() const override { return uint32_t(offsets_.size() - 1); }
    uint32_t frameTimeMs() const override { return frameTimeMs_; }

    Image frame(uint32_t n) override {
        if (n >= frameCount()) throw Error("video frame number is out of range");
        if (int64_t(n) == current_) return picture_;
        const int64_t from = startFrame(offsets_, current_, n);
        current_ = -1;
        for (int64_t k = from; k <= int64_t(n); ++k) decode(uint32_t(k));
        show();
        current_ = n;
        return picture_;
    }

private:
    struct Picture {
        Plane plane[4];  // brightness, the two color planes in the order they are coded, transparency
    };

    // What runs along a row of squares.
    struct Row {
        uint32_t freshPattern[4] = {0, 0, 0, 0};  // by plane: which blocks had coefficients in the last such square
        uint32_t fixPattern[4] = {0, 0, 0, 0};
        int freshStep[4] = {8, 8, 8, 8};  // revision f: the quantizer step, by plane
        int fixStep[4] = {8, 8, 8, 8};
        int kinds[4] = {2, 3, 1, 0};  // revision g: the kinds of square, most recently used first
    };

    struct Around {
        Square* left = nullptr;
        Square* top = nullptr;
        Square* topLeft = nullptr;
    };

    enum Kind { kFresh = 0, kSame = 1, kMoved = 2, kMovedFixed = 3 };

    void decode(uint32_t n) {
        const uint32_t start = offsets_[n] & ~1u, end = offsets_[n + 1] & ~1u;
        if (end < start || end > file_->size()) throw Error(kDamaged);
        const Bytes whole = file_->read(start, end - start);
        // Each sound track's part comes first, with its length before it.
        size_t at = 0;
        for (uint32_t t = 0; t < tracks_; ++t) {
            if (at + 4 > whole.size()) throw Error(kDamaged);
            at += 4 + size_t(le32(whole.data() + at));
        }
        if (at + 8 > whole.size()) throw Error(kDamaged);
        const uint8_t* data = whole.data() + at;
        const size_t size = whole.size() - at;
        const bool alone = (offsets_[n] & 1) || n == 0;
#ifdef KROL_BINK2_TRACE
        traceFrame_ = n;
#endif

        std::swap(now_, before_);
        for (auto& words : words_) std::fill(words.begin(), words.end(), uint16_t(0));
        BitReader br(data, size);
        flags_ = br.bits(32);
        // Two bands, the upper ending on a whole square near the middle; a low picture of revision g has one.
        int bands = 2;
        if (revision_ == 'g' && down_ * 32 < 128) bands = 1;
        // (The two revisions round the middle differently: an odd number of rows gives f the taller upper band.)
        const int split = bands == 1 ? down_ : int(height_ + (revision_ == 'g' ? 31 : 32)) >> 6;
        // Where the lower band starts. The field is there, holding zero, when there is one band.
        const uint32_t secondAt = br.bits(32);
        // The squares' data follows at once, from byte 8: the libraries read nothing else from the header.
        alphaCoded_ = hasAlpha_ && !(revision_ == 'g' && (flags_ & 0x80000));
        if (hasAlpha_ && !alphaCoded_) std::fill(now_.plane[3].px.begin(), now_.plane[3].px.end(), uint8_t(flags_ >> 24));

        if (bands == 1) {
            decodeBand(br, 0, 0, down_, alone);
#ifdef KROL_BINK2_TRACE
            std::fprintf(stderr, "frame %u flags %08X: used %zu of %zu bytes\n", n, flags_, br.bytesUsed(), size);
#endif
            fillFlatBlocks();
            smoothEdges();
            return;
        }
        // The bands share nothing but the picture before, so they are decoded side by side.
        if (secondAt > size) throw Error(kDamaged);
        BitReader lower(data, size);
        lower.seekByte(secondAt);
        if (big_) {
            inParallel([&] { decodeBand(br, 0, 0, split, alone); }, [&] { decodeBand(lower, 1, split, down_, alone); });
        } else {
            decodeBand(br, 0, 0, split, alone);
            decodeBand(lower, 1, split, down_, alone);
        }
#ifdef KROL_BINK2_TRACE
        // For checking the decoder: the upper band should end where the file says the lower one starts.
        std::fprintf(stderr, "frame %u flags %08X: upper band ends at byte %zu, lower starts at %u\n", n, flags_,
                     br.bytesUsed(), secondAt);
        std::fprintf(stderr, "frame %u flags %08X: used %zu of %zu bytes\n", n, flags_, lower.bytesUsed(), size);
#endif
        fillFlatBlocks();
        smoothEdges();
    }

    void decodeBand(BitReader& br, int band, int firstRow, int endRow, bool alone) {
        std::vector<Square>* cur = &rows_[band][0];
        std::vector<Square>* above = &rows_[band][1];
        for (int by = firstRow; by < endRow; ++by) {
            Row row;
            for (int bx = 0; bx < across_; ++bx) {
                Square& sq = (*cur)[size_t(bx)];
                Around around;
                if (bx > 0) around.left = &(*cur)[size_t(bx - 1)];
                if (by > firstRow) around.top = &(*above)[size_t(bx)];
                if (around.left && around.top) around.topLeft = &(*above)[size_t(bx - 1)];
#ifdef KROL_BINK2_TRACE
                const size_t was = br.bytesUsed();
                try {
                    if (revision_ == 'g') squareRevG(br, row, sq, around, bx, by, alone);
                    else squareRevF(br, row, sq, around, bx, by, alone);
                } catch (...) {
                    std::fprintf(stderr, "flags %08X: bad data in square %d,%d, which began near byte %zu; now at %zu\n",
                                 flags_, bx, by, was, br.bytesUsed());
                    throw;
                }
#else
                if (revision_ == 'g') {
                    squareRevG(br, row, sq, around, bx, by, alone);
                } else {
                    squareRevF(br, row, sq, around, bx, by, alone);
                }
#endif
#ifdef KROL_BINK2_TRACE
                if (br.overrun()) std::fprintf(stderr, "flags %08X: ran out of data at square %d,%d\n", flags_, bx, by);
#endif
                if (br.overrun()) throw Error(kDamaged);
            }
            std::swap(cur, above);
        }
    }

    // -- what the two revisions share --

    void copySquare(int bx, int by) {
        for (int p = 0; p < 4; ++p) {
            if (p == 3 && !alphaCoded_) break;
            const int size = (p == 1 || p == 2) ? 16 : 32;
            for (int j = 0; j < size; ++j) {
                std::memcpy(now_.plane[p].at(bx * size, by * size + j), before_.plane[p].at(bx * size, by * size + j), size_t(size));
            }
        }
    }

    // Games 30 to 32's library keeps each quarter's source inside the picture: its position in half pixels is held
    // to [0, span - 32] when whole and to [5, span - 39] when a half, a half outside that going to the whole place 4
    // or span - 42 (span: twice the picture's width or height). The color planes take the same held position.
    static int heldInside(int p, int span) {
        const int lo = (p & 1) ? 4 : 0, top = span - ((p & 1) ? 42 : 32);
        if (unsigned(p - lo) <= unsigned(top)) return p;
        return p < lo ? lo : top;
    }

    void moveSquare(const Square& sq, int bx, int by) {
        // (Game 29's library moves by the vectors as they are and reads past the plane where one points out: its
        // planes as it sizes them, brightness and transparency (w + 7) & ~7 by (h + 7) & ~7,
        // the color planes ((w + 1) / 2 + 7) & ~7 by ((h + 1) / 2 + 7) & ~7 with rows of that width rounded up to 16.)
        int lumaPitch = 0, lumaRows = 0, colorPitch = 0, colorRows = 0;
        if (library_ == Bink2Library::kRevisionFOnly) {
            lumaPitch = (int(width_) + 7) & ~7;
            lumaRows = (int(height_) + 7) & ~7;
            colorPitch = ((((int(width_) + 1) / 2 + 7) & ~7) + 15) & ~15;
            colorRows = ((int(height_) + 1) / 2 + 7) & ~7;
        }
        for (int q = 0; q < 4; ++q) {
            int mx = sq.motion[q][0], my = sq.motion[q][1];
            const int x = bx * 32 + (q & 1) * 16, y = by * 32 + (q >> 1) * 16;
            if (library_ == Bink2Library::kRevisionsFAndG) {
                mx = heldInside(mx + 2 * x, 2 * int(width_)) - 2 * x;
                my = heldInside(my + 2 * y, 2 * int(height_)) - 2 * y;
            }
#ifdef KROL_BINK2_TRACE
            if (std::getenv("KROL_BINK2_EDGE")) traceEdge(q, x, y, mx, my);
#endif
            moveLuma(now_.plane[0].at(x, y), now_.plane[0].stride, before_.plane[0], x, y, mx, my, lumaPitch, lumaRows);
            for (int p = 1; p <= 2; ++p) {
                moveChroma(now_.plane[p].at(x / 2, y / 2), now_.plane[p].stride, before_.plane[p], x / 2, y / 2, mx, my,
                           colorPitch, colorRows);
            }
            if (alphaCoded_) {
                moveLuma(now_.plane[3].at(x, y), now_.plane[3].stride, before_.plane[3], x, y, mx, my, lumaPitch, lumaRows);
            }
        }
    }

#ifdef KROL_BINK2_TRACE
    // (For checking where moved blocks read, KROL_BINK2_EDGE set: each quarter whose pixels in use lie past the
    // picture's edge in any plane, as "edge FRAME QUARTER X Y MX MY PLANE CLASS", CLASS "side" (read past the right or
    // left edge within the plane's rows, as game 29's library lays them), "pad" (that read landing in a plane's pad)
    // or "outside" (above the plane's first row or below its last, where the edge repeat stands in).)
    void traceEdge(int q, int x, int y, int mx, int my) const {
        const int lumaPitch = (int(width_) + 7) & ~7, lumaRows = (int(height_) + 7) & ~7;
        const int colorPitch = ((((int(width_) + 1) / 2 + 7) & ~7) + 15) & ~15;
        const int colorRows = ((int(height_) + 1) / 2 + 7) & ~7;
        for (int p = 0; p < (alphaCoded_ ? 4 : 3); ++p) {
            const bool full = p == 0 || p == 3;
            const Plane& from = before_.plane[p];
            int x0, y0, x1, y1;
            if (full) {
                x0 = x + (mx >> 1) - ((mx & 1) ? 2 : 0), x1 = x + (mx >> 1) + 16 + ((mx & 1) ? 3 : 0);
                y0 = y + (my >> 1) - ((my & 1) ? 2 : 0), y1 = y + (my >> 1) + 16 + ((my & 1) ? 3 : 0);
            } else {
                x0 = x / 2 + (mx >> 2), x1 = x0 + 8 + ((mx & 3) ? 1 : 0);
                y0 = y / 2 + (my >> 2), y1 = y0 + 8 + ((my & 3) ? 1 : 0);
            }
            if (x0 >= 0 && y0 >= 0 && x1 <= from.width && y1 <= from.height) continue;
            const int pitch = full ? lumaPitch : colorPitch, rows = full ? lumaRows : colorRows;
            const char* worst = "side";
            for (int j = y0; j < y1; ++j) {
                for (int i = x0; i < x1; ++i) {
                    if (i >= 0 && j >= 0 && i < from.width && j < from.height) continue;
                    const int64_t at = int64_t(j) * pitch + i;
                    if (j < 0 || j >= rows || at < 0 || at >= int64_t(rows) * pitch) {
                        worst = "outside";
                    } else if ((at % pitch >= from.width || at / pitch >= from.height) && worst[0] == 's') {
                        worst = "pad";
                    }
                }
            }
            std::fprintf(stderr, "edge %u %d %d %d %d %d %d %s\n", traceFrame_, q, x, y, mx, my, p, worst);
        }
    }
    uint32_t traceFrame_ = 0;
#endif

    // A square coded afresh needs its neighbors' levels; those that were not coded afresh get theirs now.
    void measureAround(const Around& a, int bx, int by) {
        if (a.left && a.left->unmeasured) measureSquare(*a.left, bx - 1, by);
        if (a.top && a.top->unmeasured) measureSquare(*a.top, bx, by - 1);
        if (a.topLeft && a.topLeft->unmeasured) measureSquare(*a.topLeft, bx - 1, by - 1);
    }

    // Sets a square's levels from its finished pixels, for squares that were not coded afresh.
    void measureSquare(Square& sq, int bx, int by) {
        sq.unmeasured = false;
        for (int p = 0; p < 4; ++p) {
            if (p == 3 && !alphaCoded_) break;
            const bool full = p == 0 || p == 3;
            const int n = full ? 4 : 2, size = full ? 32 : 16;
            const Plane& plane = now_.plane[p];
            for (int k = 0; k < n * n; ++k) {
                sq.level[p][k] = blockLevel(plane.at(bx * size + (k % n) * 8, by * size + (k / n) * 8), plane.stride);
            }
        }
    }

    static const int32_t* levelsOf(const Square* sq, int p) { return sq ? sq->level[p] : nullptr; }

    // -- revision g --

    uint32_t readLumaPatternRevG(BitReader& br, uint32_t before) const {
        // Coded against whichever is rarer in the pattern before, set blocks or clear ones.
        int ones = std::popcount(before & 0xFFFF);
        uint32_t flip = 0;
        if (ones > 7) {
            ones = 16 - ones;
            flip = 0xFFFF;
        }
        uint32_t pattern = 0;
        if (!br.bit()) {
            if (ones < 4) {
                for (int j = 0; j < 16; j += 4)
                    if (!br.bit()) pattern |= br.bits(4) << j;
            } else {
                pattern = br.bits(16);
            }
        }
        pattern ^= flip;
        if ((!(flags_ & 0x40000) || pattern) && br.bit()) pattern |= pattern << 16;
        return pattern;
    }

    static uint32_t readChromaPatternRevG(BitReader& br, uint32_t before) {
        if (br.bit()) return (before & 0xF0000) | (std::popcount(before & 0xF) >= 2 ? 0xFu : 0u);
        uint32_t pattern = br.bits(4);
        if (br.bit()) pattern |= pattern << 16;
        return pattern;
    }

    // One plane of one square: afresh (`fresh`), or as a correction added to what is already there.
    void planeRevG(BitReader& br, int p, bool fresh, uint32_t& before, int step, Square& sq, const Around& around,
                  int bx, int by) {
        const bool full = p == 0 || p == 3;
        const int n = full ? 4 : 2, size = full ? 32 : 16;
        Plane& plane = now_.plane[p];
        const uint32_t pattern = full ? readLumaPatternRevG(br, before) : readChromaPatternRevG(br, before);
        before = pattern;

        int32_t delta[16], apart[16];
        readLevelsRevG(br, delta, n * n, step);
        const int32_t* level = apart;
        if (fresh) {
            if (!around.left && !around.top) delta[0] += 1024;
            buildLevels(sq.level[p], delta, n, levelsOf(around.left, p), levelsOf(around.top, p),
                        levelsOf(around.topLeft, p), 0, 2047);
            level = sq.level[p];
        } else {
            const int limit = (flags_ & 0x40000) ? 2047 : 1023;
            buildLevels(apart, delta, n, nullptr, nullptr, nullptr, -limit, limit);
        }
        const auto& weights = !fresh ? kInterWeights : full ? kLumaIntraWeights : kChromaIntraWeights;

        for (int g = 0; g < (full ? 4 : 1); ++g) {
            int32_t blocks[4][64];
            int kind[4];
            readBlocksRevG(br, blocks, pattern >> (4 * g), step, weights, kind);
            uint32_t key[4];
            for (int j = 0; j < 4; ++j) {
                const int l = level[full ? lumaPlace(g * 4 + j) : j];
                if (kind[j] == 3) {
                    // No coefficients: the transform would give this one value everywhere.
                    std::fill(blocks[j], blocks[j] + 64, (l * 8 + 32) >> 6);
                } else {
                    blocks[j][0] = l * 8 + 32;
                    transformRevG(blocks[j]);
                }
                key[j] = (uint32_t(kind[j]) << 13) | (uint32_t(l) & 0x1FFF);
                if (fresh) {
                    const int x0 = bx * size + (g & 1) * 16 + (j & 1) * 8, y0 = by * size + (g >> 1) * 16 + (j >> 1) * 8;
                    fewAt(p, x0, y0) = uint8_t(kind[j]);
                    wordAt(p, x0, y0) = uint16_t(0x8000 | key[j]);
                }
            }
            if (!fresh) {
                // two side by side, two above each other
                static const int kPairs[4][2] = {{0, 1}, {2, 3}, {0, 2}, {1, 3}};
                for (int s = 0; s < 4; ++s) {
                    const int a = kPairs[s][0], b = kPairs[s][1];
                    if ((flags_ & (s < 2 ? 0x4000 : 0x8000)) || !softens(key[a], key[b])) continue;
                    softenSeam(blocks[a], blocks[b], key[a], key[b], s < 2);
                }
            }
            for (int j = 0; j < 4; ++j) {
                uint8_t* dst = plane.at(bx * size + (g & 1) * 16 + (j & 1) * 8, by * size + (g >> 1) * 16 + (j >> 1) * 8);
                const int32_t* b = blocks[j];
                if (fresh) {
                    for (int y = 0; y < 8; ++y, dst += plane.stride, b += 8)
                        for (int x = 0; x < 8; ++x) dst[x] = pixel(b[x]);
                } else {
                    for (int y = 0; y < 8; ++y, dst += plane.stride, b += 8)
                        for (int x = 0; x < 8; ++x) dst[x] = pixel(dst[x] + b[x]);
                }
            }
        }
    }

    static int readMotionRevG(BitReader& br, int16_t delta[4][2]) {
        const int count = br.bit() ? 1 : 4;
        for (int c = 0; c < 2; ++c) {
            for (int j = 0; j < count; ++j) {
                int v = tables().motion.read(br);
                if (v == 15) {
                    // A long vector: its size first, then the value with the sign in its lowest bit.
                    const int width = br.unary(1, 12) + 4;
                    v = int(br.bits(width)) + (1 << width) - 1;
                    v = (v & 1) ? -(v >> 1) - 1 : v >> 1;
                } else if (v >= 8) {
                    v -= 15;
                }
                delta[j][c] = int16_t(v);
            }
        }
        return count;
    }

    int guessStep(const Around& a, bool fresh) const {
        auto of = [fresh](const Square* s) { return int(fresh ? s->freshStep : s->fixStep); };
        if (a.left && a.top) return median(of(a.top), of(a.left), of(a.topLeft));
        if (a.left) return of(a.left);
        if (a.top) return of(a.top);
        return 16;
    }

    static int checkedStep(int step) {
        if (step < 0 || step > 36) throw Error(kDamaged);
        return step;
    }

    void squareRevG(BitReader& br, Row& row, Square& sq, const Around& around, int bx, int by, bool alone) {
        int kind = kFresh;
        if (!alone) {
            // The kind is named by its place in a list kept with the kinds used lately near the front.
            int* k = row.kinds;
            switch (br.unary(1, 3)) {
                case 0: kind = k[0]; break;
                case 1: std::swap(k[0], k[1]), kind = k[0]; break;
                case 2: std::swap(k[2], k[3]), kind = k[2]; break;
                default: std::swap(k[1], k[2]), kind = k[1]; break;
            }
        }
        int16_t delta[4][2] = {};
        sq.freshStep = int8_t(checkedStep(guessStep(around, true)));
        sq.fixStep = int8_t(checkedStep(guessStep(around, false)));
        switch (kind) {
            case kFresh:
                sq.unmeasured = false;
                measureAround(around, bx, by);
                buildMotion(sq, delta, 4, around.left, around.top, around.topLeft, true);
                noteQuarters(sq, bx, by, true);
                sq.freshStep = int8_t(checkedStep(sq.freshStep + readStepChange(br)));
                for (int p = 0; p < (alphaCoded_ ? 4 : 3); ++p) {
                    planeRevG(br, p, true, row.freshPattern[p], sq.freshStep, sq, around, bx, by);
                }
                return;
            case kSame:
                std::memset(sq.motion, 0, sizeof(sq.motion));
                copySquare(bx, by);
                break;
            case kMoved: {
                const int count = readMotionRevG(br, delta);
                buildMotion(sq, delta, count, around.left, around.top, around.topLeft, true);
                moveSquare(sq, bx, by);
                break;
            }
            default: {
                const int count = readMotionRevG(br, delta);
                buildMotion(sq, delta, count, around.left, around.top, around.topLeft, true);
                sq.fixStep = int8_t(checkedStep(sq.fixStep + readStepChange(br)));
                moveSquare(sq, bx, by);
                planeRevG(br, 0, false, row.fixPattern[0], sq.fixStep, sq, around, bx, by);
                if (br.bit()) {
                    planeRevG(br, 1, false, row.fixPattern[1], sq.fixStep, sq, around, bx, by);
                    planeRevG(br, 2, false, row.fixPattern[2], sq.fixStep, sq, around, bx, by);
                } else {
                    row.fixPattern[1] = row.fixPattern[2] = 0;
                }
                if (alphaCoded_) planeRevG(br, 3, false, row.fixPattern[3], sq.fixStep, sq, around, bx, by);
                break;
            }
        }
        noteQuarters(sq, bx, by, false);
        sq.unmeasured = true;
    }

    // -- revision f --

    void planeRevF(BitReader& br, int p, bool fresh, uint32_t& before, int& stepBefore, Square& sq,
                  const Around& around, int bx, int by) {
        const bool full = p == 0 || p == 3;
        const int n = full ? 4 : 2, size = full ? 32 : 16;
        Plane& plane = now_.plane[p];
        const uint32_t pattern = full ? readLumaPatternRevF(br, before) : readChromaPatternRevF(br, before);
        before = pattern;
        const int step = stepBefore = readStepRevF(br, stepBefore);

        int32_t delta[16], apart[16];
        // Every plane's levels, color corrections too, are scaled by the plane's own step.
        readLevelsRevF(br, delta, n * n, step, fresh && !around.left && !around.top);
        const int32_t* level = apart;
        if (fresh) {
            buildLevels(sq.level[p], delta, n, levelsOf(around.left, p), levelsOf(around.top, p),
                        levelsOf(around.topLeft, p), 0, 2047);
            level = sq.level[p];
        } else {
            buildLevels(apart, delta, n, nullptr, nullptr, nullptr, -1023, 1023);
        }
        const Tables& t = tables();
        const float* weight = !full ? t.revFChroma : fresh ? t.revFLumaIntra : t.revFLumaInter;
        const uint8_t* scan = full ? kRevFLumaScan : kRevFChromaScan;

        for (int g = 0; g < (full ? 4 : 1); ++g) {
            float blocks[4][64];
            int count[4];
            readBlocksRevF(br, blocks, pattern >> (4 * g), step, weight, scan, count);
            // A quarter with no coefficients at all adds its correction levels by a rule of its own (see below).
            const bool bare = !((pattern >> (4 * g)) & 0xF);
            for (int j = 0; j < 4; ++j) {
                const int whole = level[full ? lumaPlace(g * 4 + j) : j];
                const float l = float(whole) * 0.125f;
                const int x0 = bx * size + (g & 1) * 16 + (j & 1) * 8, y0 = by * size + (g >> 1) * 16 + (j >> 1) * 8;
#ifdef KROL_BINK2_TRACE
                if (std::getenv("KROL_BINK2_SQUARES")) {
                    std::fprintf(stderr, "%s %d %d %d %d %d %d %d %d\n", fresh ? "new" : "fix", p, x0, y0, whole,
                                 int((pattern >> (4 * g + j)) & 1), step, delta[g * 4 + j], count[j]);
                }
#endif
                if (fresh) {
                    const int few = (count[j] < 8) + (count[j] < 4) + (count[j] < 1);
                    fewAt(p, x0, y0) = uint8_t(few);
                    wordAt(p, x0, y0) = uint16_t(0x8000 | few << 13 | (whole & 0x1FFF));
                }
                uint8_t* dst = plane.at(x0, y0);
                if (!((pattern >> (4 * g + j)) & 1)) {
                    // No coefficients: the transform would give one value everywhere.
                    if (fresh) {
                        const int v = int(l + 512.5f) - 512;
                        for (int y = 0; y < 8; ++y, dst += plane.stride) std::memset(dst, pixel(v), 8);
                        continue;
                    }
                    // In a bare quarter the eighth of the level has just under a half added in float32 and is cut
                    // toward zero (as (level + 4) / 8, except 4 gives 0 and 12 gives 1); elsewhere it is rounded
                    // to the nearest.
                    const int v = bare ? int(l + kJustUnderHalf) : int(l + 512.5f) - 512;
                    if (v) {
                        for (int y = 0; y < 8; ++y, dst += plane.stride)
                            for (int x = 0; x < 8; ++x) dst[x] = pixel(dst[x] + v);
                    }
                    continue;
                }
                blocks[j][0] = l;
                transformRevF(blocks[j]);
                const float* b = blocks[j];
                if (fresh) {
                    for (int y = 0; y < 8; ++y, dst += plane.stride, b += 8)
                        for (int x = 0; x < 8; ++x) dst[x] = pixel(int(b[x]) - 512);
                } else {
                    for (int y = 0; y < 8; ++y, dst += plane.stride, b += 8)
                        for (int x = 0; x < 8; ++x) dst[x] = pixel(dst[x] + int(b[x]) - 512);
                }
            }
        }
    }

    // -- smoothing of block edges (both revisions; in g after the softening within corrections) --

    // What the smoothing needs to know of a quarter of a square (16 by 16 pixels of brightness).
    struct Quarter {
        int16_t x = 0;  // its motion vector, in half pixels
        int16_t y = 0;
        bool fresh = false;
    };

    void noteQuarters(const Square& sq, int bx, int by, bool fresh) {
        for (int q = 0; q < 4; ++q) {
            quarters_[size_t(by * 2 + (q >> 1)) * size_t(across_ * 2) + size_t(bx * 2 + (q & 1))] = {sq.motion[q][0], sq.motion[q][1], fresh};
        }
    }

    // How few coefficients a freshly coded block had: 0 for eight or more, up to 3 for none.
    uint8_t& fewAt(int p, int x, int y) { return few_[p][size_t(y / 8) * size_t(now_.plane[p].stride / 8) + size_t(x / 8)]; }

    // A block's word, as the libraries keep it for their smoothing: for a block coded afresh 0x8000, how few
    // coefficients it had above that (bits 13 and 14) and its level below; 0 for any other block.
    uint16_t& wordAt(int p, int x, int y) { return words_[p][size_t(y / 8) * size_t(now_.plane[p].stride / 8) + size_t(x / 8)]; }

    // The smoothing of flat blocks (both revisions; the transparency plane too). A block coded afresh with no
    // coefficients is filled with a surface made from its own level and its eight neighbors'. A neighbor counts
    // only when its word differs from the block's by less than the threshold, the frame flag's low byte times
    // eight, which means it too is a fresh block without coefficients whose level is that close; otherwise a
    // neighbor beside, above or below takes the block's own level, and a corner neighbor that of the neighbor
    // beside it on its side. A block outside the picture counts as one too far. Done for the whole frame before
    // the edges are smoothed: the libraries do it square by square, ahead of each square's edges, which gives
    // the same pixels, since a fill reads only block words; the edge between the two bands is an edge like any
    // other.
    void fillFlatBlocks() {
        const int threshold = int(flags_ & 0xFF) * 8;
        const uint32_t* bits = library_ == Bink2Library::kRevisionFOnly ? kFlatWeightsRevFOnly : kFlatWeightsRevFAndG;
        for (int p = 0; p < (alphaCoded_ ? 4 : 3); ++p) {
            Plane& plane = now_.plane[p];
            const int across = plane.stride / 8, down = int(words_[p].size()) / across;
            const std::vector<uint16_t>& words = words_[p];
            for (int by = 0; by < down; ++by) {
                for (int bx = 0; bx < across; ++bx) {
                    const uint16_t center = words[size_t(by) * size_t(across) + size_t(bx)];
                    if ((center & 0xE000) != 0xE000) continue;
                    // The libraries' test: the 16-bit difference of the two words, larger less smaller.
                    auto counts = [&](int x, int y) {
                        if (x < 0 || y < 0 || x >= across || y >= down) return false;
                        const int16_t a = int16_t(words[size_t(y) * size_t(across) + size_t(x)]), c = int16_t(center);
                        return int16_t(std::max(a, c) - std::min(a, c)) < threshold;
                    };
                    auto levelOf = [&](int x, int y) { return int(words[size_t(y) * size_t(across) + size_t(x)] & 0x1FFF); };
                    int n[9];
                    n[kCenter] = center & 0x1FFF;
                    n[kLeft] = counts(bx - 1, by) ? levelOf(bx - 1, by) : n[kCenter];
                    n[kRight] = counts(bx + 1, by) ? levelOf(bx + 1, by) : n[kCenter];
                    n[kAbove] = counts(bx, by - 1) ? levelOf(bx, by - 1) : n[kCenter];
                    n[kBelow] = counts(bx, by + 1) ? levelOf(bx, by + 1) : n[kCenter];
                    n[kAboveLeft] = counts(bx - 1, by - 1) ? levelOf(bx - 1, by - 1) : n[kLeft];
                    n[kBelowLeft] = counts(bx - 1, by + 1) ? levelOf(bx - 1, by + 1) : n[kLeft];
                    n[kAboveRight] = counts(bx + 1, by - 1) ? levelOf(bx + 1, by - 1) : n[kRight];
                    n[kBelowRight] = counts(bx + 1, by + 1) ? levelOf(bx + 1, by + 1) : n[kRight];
                    uint8_t* dst = plane.at(bx * 8, by * 8);
                    if (revision_ == 'g') {
                        fillFlatRevG(dst, plane.stride, n);
                    } else {
                        fillFlatRevF(dst, plane.stride, n, bits);
                    }
                }
            }
        }
    }

    // Revision f: each pixel a float32 sum of the levels by their weights, in the libraries' order.
    static void fillFlatRevF(uint8_t* dst, int stride, const int n[9], const uint32_t* bits) {
        for (int y = 0; y < 8; ++y, dst += stride) {
            for (int x = 0; x < 8; ++x) {
                const FlatTerm* terms = kFlatTerms[y][x >> 2];
                float sum = 0.0f;
                for (int t = 0; t < kFlatTermCount[y]; ++t) {
                    const float product = float(n[terms[t].neighbor]) * std::bit_cast<float>(bits[terms[t].weight + (x & 3)]);
                    sum = t ? sum + product : product;
                }
                sum = sum + kJustUnderHalf;
                dst[x] = pixel(int(sum));
            }
        }
    }

    // Revision g, in whole numbers: across each of the three rows of levels (above, the block's own, below), then
    // down the block between them; each level has 4 added first, and the result is shifted down by 3.
    static void fillFlatRevG(uint8_t* dst, int stride, const int n[9]) {
        // The place i of 8 between the side `lo` (place 0) and the side `hi` (place 7), from the middle c.
        auto between = [](int c, int lo, int hi, int i) {
            const int nearSide = i < 4 ? lo - c : hi - c, farSide = i < 4 ? hi - c : lo - c, k = i < 4 ? i : 7 - i;
            int v = c + ((nearSide * kFlatFactors[k]) >> 16);
            if (k) v += farSide >> kFlatShifts[k];
            return int(int16_t(v));
        };
        int above[8], middle[8], below[8];
        for (int x = 0; x < 8; ++x) {
            above[x] = between(n[kAbove] + 4, n[kAboveLeft] + 4, n[kAboveRight] + 4, x);
            middle[x] = between(n[kCenter] + 4, n[kLeft] + 4, n[kRight] + 4, x);
            below[x] = between(n[kBelow] + 4, n[kBelowLeft] + 4, n[kBelowRight] + 4, x);
        }
        for (int y = 0; y < 8; ++y, dst += stride)
            for (int x = 0; x < 8; ++x) dst[x] = pixel(between(middle[x], above[x], below[x], y) >> 3);
    }

    // Softens the seams between blocks over the whole finished picture: first the upright seams, then the
    // level ones (that order, and doing it after the whole frame rather than square by square as the libraries
    // do). Up to two pixels on each side of a seam move toward each other. Between two
    // blocks that were moved or corrected, a seam is softened where what lies on its two sides was brought from
    // places a pixel or more apart. By a freshly coded block it goes by how few coefficients the blocks had: a
    // block with eight or more is left as it is, and so is a seam between two with none.
    void smoothEdges() {
        // (Not the plane of transparency: the libraries never smooth its seams.)
        for (int p = 0; p < 3; ++p) {
            Plane& plane = now_.plane[p];
            // A quarter is two blocks across in the full-size planes and one in the color planes.
            const int perQuarter = (p == 1 || p == 2) ? 1 : 2;
            const int across = across_ * 2 * perQuarter, down = down_ * 2 * perQuarter;
            const int blocksAcross = plane.stride / 8;
            auto quarter = [&](int bx, int by) -> const Quarter& {
                return quarters_[size_t(by / perQuarter) * size_t(across_ * 2) + size_t(bx / perQuarter)];
            };
            for (int pass = 0; pass < 2; ++pass) {  // 0: upright seams, 1: level seams
                if (flags_ & (pass == 0 ? 0x4000 : 0x8000)) continue;
                const int step = pass == 0 ? 1 : plane.stride;   // from a pixel to the next across the seam
                const int along = pass == 0 ? plane.stride : 1;  // from a pixel to the next along it
                for (int by = pass; by < down; ++by) {
                    for (int bx = 1 - pass; bx < across; ++bx) {
                        const int ax = bx - (1 - pass), ay = by - pass;
                        const Quarter& a = quarter(ax, ay);
                        const Quarter& b = quarter(bx, by);
                        // How far each side moves: 0 not at all, 1 the pixel by the seam, 2 the next one too.
                        int reachA = 2, reachB = 2;
                        if (!a.fresh && !b.fresh) {
                            if (std::abs(a.x - b.x) < 2 && std::abs(a.y - b.y) < 2) continue;
                        } else {
                            const int fewA = a.fresh ? few_[p][size_t(ay) * size_t(blocksAcross) + size_t(ax)] : 0;
                            const int fewB = b.fresh ? few_[p][size_t(by) * size_t(blocksAcross) + size_t(bx)] : 0;
                            // (Two fresh blocks with no coefficients at all: nothing moves.)
                            if ((!fewA && !fewB) || (fewA == 3 && fewB == 3)) continue;
                            reachA = std::min(fewA, 2);
                            reachB = std::min(fewB, 2);
                        }
                        uint8_t* pb = plane.at(bx * 8, by * 8);  // the first pixel after the seam
                        for (int i = 0; i < 8; ++i, pb += along) {
                            uint8_t* pa = pb - step;             // the last pixel before it
                            const int diff = *pb - *pa;
                            const int far = (diff + 4) >> 3, near = (diff + 2) >> 2;
                            if (reachA >= 2) pa[-step] = pixel(pa[-step] + far);
                            if (reachA >= 1) pa[0] = pixel(pa[0] + near);
                            if (reachB >= 1) pb[0] = pixel(pb[0] - near);
                            if (reachB >= 2) pb[step] = pixel(pb[step] - far);
                        }
                    }
                }
            }
        }
    }

    static void readMotionRevF(BitReader& br, int16_t delta[4][2], bool first) {
        for (int c = 0; c < 2; ++c) {
            int width = int(br.bits(3));
            if (width == 7) width += int(br.bits(2));
            if (width) {
                for (int j = 0; j < 4; ++j) delta[j][c] = int16_t(br.bits(width));
                for (int j = 0; j < 4; ++j)
                    if (delta[j][c] && br.bit()) delta[j][c] = int16_t(-delta[j][c]);
            }
            if (first) {
                // The first square of a band gives a starting vector for all four, in steps of eight pixels.
                int base = int(br.bits(5)) * 16;
                if (base && br.bit()) base = -base;
                for (int j = 0; j < 4; ++j) delta[j][c] = int16_t(delta[j][c] + base);
            }
        }
    }

    void squareRevF(BitReader& br, Row& row, Square& sq, const Around& around, int bx, int by, bool alone) {
        const int kind = alone ? int(kFresh) : int(br.bits(2));
        const int planes = alphaCoded_ ? 4 : 3;
#ifdef KROL_BINK2_TRACE
        if (std::getenv("KROL_BINK2_SQUARES")) std::fprintf(stderr, "square %d %d kind %d\n", bx, by, kind);
#endif
        int16_t delta[4][2] = {};
        if (kind == kMoved || kind == kMovedFixed) readMotionRevF(br, delta, !around.left && !around.top);
        if (kind == kSame) {
            std::memset(sq.motion, 0, sizeof(sq.motion));
        } else {
            buildMotion(sq, delta, 4, around.left, around.top, around.topLeft, false);
        }
#ifdef KROL_BINK2_TRACE
        if (std::getenv("KROL_BINK2_SQUARES") && kind >= kMoved) {
            std::fprintf(stderr, "vectors %d %d: %d,%d %d,%d %d,%d %d,%d\n", bx, by, sq.motion[0][0], sq.motion[0][1], sq.motion[1][0],
                         sq.motion[1][1], sq.motion[2][0], sq.motion[2][1], sq.motion[3][0], sq.motion[3][1]);
        }
#endif
        noteQuarters(sq, bx, by, kind == kFresh);
        switch (kind) {
            case kFresh:
                sq.unmeasured = false;
                measureAround(around, bx, by);
                for (int p = 0; p < planes; ++p) {
                    planeRevF(br, p, true, row.freshPattern[p], row.freshStep[p], sq, around, bx, by);
                }
                return;
            case kSame:
                copySquare(bx, by);
                break;
            case kMoved:
                moveSquare(sq, bx, by);
                break;
            default:
                moveSquare(sq, bx, by);
                for (int p = 0; p < planes; ++p) {
                    planeRevF(br, p, false, row.fixPattern[p], row.fixStep[p], sq, around, bx, by);
                }
                break;
        }
        sq.unmeasured = true;
    }

    // Makes the picture to hand out from the planes, which use the full range. The first color plane coded is
    // the red-difference one.
    void show() {
        planesToRgba(now_.plane[0], now_.plane[2], now_.plane[1], hasAlpha_ ? &now_.plane[3] : nullptr, ColorRange::kFull,
                     picture_, big_);
    }

    ReaderPtr file_;
    Bink2Library library_;  // the game's own Bink 2 library, where the two differ
    char revision_ = 'g';
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint32_t frameTimeMs_ = 0;
    uint32_t tracks_ = 0;
    bool hasAlpha_ = false;
    bool alphaCoded_ = false;
    bool big_ = false;  // worth a second thread: starting one costs more than a small picture takes
    std::vector<uint32_t> offsets_;  // as in the file: the lowest bit marks a frame that stands alone
    int across_ = 0;                 // squares in a row, and rows of them
    int down_ = 0;
    uint32_t flags_ = 0;  // of the frame being decoded
    Picture now_;
    std::vector<uint8_t> few_[4];    // for each plane, how few coefficients each freshly coded block had
    std::vector<uint16_t> words_[4];  // for each plane, each block's word in the frame being decoded (wordAt)
    std::vector<Quarter> quarters_;  // what the smoothing needs, for each quarter of the frame being decoded
    Picture before_;
    std::vector<Square> rows_[2][2];  // for each band, the row of squares being decoded and the one above
    int64_t current_ = -1;
    Image picture_;
};

}  // namespace

std::unique_ptr<Video> openBink2Video(ReaderPtr file, Bink2Library library) {
    return std::make_unique<Bink2Video>(std::move(file), library);
}

}  // namespace krol
