// Part of the Krolmeister Project (2019-2026).

// Bink video and its sound, first generation (files that begin "BIK"). This is the project's own decoder,
// written from the public descriptions of the format; it uses no other library. It covers what the games
// use: revision i of the video, with or without a plane of transparency, and sound coded with the cosine
// transform.
//
// A picture is three planes (brightness and two of color at half size), each coded whole, one after the
// other, in blocks of 8 by 8 pixels. What a row of blocks needs (kinds of block, colors, patterns, motion,
// levels, run lengths) is not mixed in with the blocks but read ahead into nine lists, each coded its own way.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <iterator>

#include "bink1_tables.h"
#include "bink_common.h"
#include "media.h"

namespace krol {

namespace {

using namespace bink1;
using namespace binkcommon;

const char* const kDamaged = "Bink video frame could not be decoded";

// ---- The file ----

struct Track {
    uint32_t rate = 0;
    uint32_t flags = 0;
};

struct Header {
    char revision = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t rateNum = 0;
    uint32_t rateDen = 0;
    uint32_t flags = 0;
    std::vector<Track> tracks;
    std::vector<uint32_t> offsets;  // one for each frame and one for the end; the lowest bit marks a key frame
};

// False when the file is not Bink of the first generation, or its header makes no sense.
bool readHeader(const Reader& file, Header& h) {
    uint8_t head[44];
    if (file.size() < sizeof(head)) return false;
    file.readAt(0, head, sizeof(head));
    if (std::memcmp(head, "BIK", 3) != 0) return false;
    h.revision = char(head[3]);
    const uint32_t count = le32(head + 8);
    h.width = le32(head + 20);
    h.height = le32(head + 24);
    h.rateNum = le32(head + 28);
    h.rateDen = le32(head + 32);
    h.flags = le32(head + 36);
    const uint32_t tracks = le32(head + 40);
    if (!h.width || !h.height || h.width > 8192 || h.height > 8192 || tracks > 256 || count > 1000000) return false;
    // Revision k has one more field here.
    uint64_t at = sizeof(head) + (h.revision == 'k' ? 4 : 0);
    if (file.size() < at + 12ull * tracks + 4ull * (count + 1)) return false;
    const Bytes sound = file.read(at + 4ull * tracks, size_t(tracks) * 4);
    for (uint32_t t = 0; t < tracks; ++t) h.tracks.push_back({le16(sound.data() + t * 4), le16(sound.data() + t * 4 + 2)});
    at += 12ull * tracks;
    const Bytes table = file.read(at, size_t(count + 1) * 4);
    h.offsets.resize(count + 1);
    for (uint32_t i = 0; i <= count; ++i) h.offsets[i] = le32(table.data() + i * 4);
    // The last entry is the end of the file; some files leave it short.
    if (count && (h.offsets[count] & ~1u) <= (h.offsets[count - 1] & ~1u)) h.offsets[count] = uint32_t(file.size());
    for (uint32_t i = 0; i < count; ++i) {
        if ((h.offsets[i + 1] & ~1u) < (h.offsets[i] & ~1u) || (h.offsets[i + 1] & ~1u) > file.size()) return false;
    }
    return true;
}

// ---- Codes ----

// The sixteen fixed codes, as tables looked up by the next seven bits.
struct Codes {
    uint8_t symbol[16][128];
    uint8_t length[16][128];

    constexpr Codes() : symbol(), length() {
        for (int t = 0; t < 16; ++t) {
            for (int s = 0; s < 16; ++s) {
                for (uint32_t at = kTreeCodes[t][s]; at < 128; at += 1u << kTreeLengths[t][s]) {
                    symbol[t][at] = uint8_t(s);
                    length[t][at] = kTreeLengths[t][s];
                }
            }
        }
    }
};

constexpr Codes kCodes;

// One of the sixteen codes, with the order of its values as the file gives it.
struct Tree {
    int kind = 0;
    uint8_t value[16] = {};

    int read(BitReader& br) const {
        const uint32_t at = br.peek(7);
        br.skip(kCodes.length[kind][at]);
        return value[kCodes.symbol[kind][at]];
    }
};

// Weaves two neighboring lists of `size` values into one, a bit choosing which gives the next value.
void weave(BitReader& br, uint8_t* out, const uint8_t* in, int size) {
    const uint8_t* a = in;
    const uint8_t* b = in + size;
    int leftA = size, leftB = size;
    while (leftA && leftB) {
        if (!br.bit()) {
            *out++ = *a++;
            --leftA;
        } else {
            *out++ = *b++;
            --leftB;
        }
    }
    while (leftA--) *out++ = *a++;
    while (leftB--) *out++ = *b++;
}

void readTree(BitReader& br, Tree& tree) {
    tree.kind = int(br.bits(4));
    if (!tree.kind) {
        for (int i = 0; i < 16; ++i) tree.value[i] = uint8_t(i);
        return;
    }
    if (br.bit()) {
        // The first few values are named; the rest follow in rising order.
        int last = int(br.bits(3));
        bool named[16] = {};
        for (int i = 0; i <= last; ++i) {
            tree.value[i] = uint8_t(br.bits(4));
            named[tree.value[i]] = true;
        }
        for (int i = 0; i < 16 && last < 15; ++i)
            if (!named[i]) tree.value[++last] = uint8_t(i);
    } else {
        // The order comes from weaving runs of 1, then 2, 4 and 8 values together.
        const int rounds = int(br.bits(2));
        uint8_t a[16], b[16];
        uint8_t* in = a;
        uint8_t* out = b;
        for (int i = 0; i < 16; ++i) in[i] = uint8_t(i);
        for (int r = 0; r <= rounds; ++r) {
            const int size = 1 << r;
            for (int t = 0; t < 16; t += size * 2) weave(br, out + t, in + t, size);
            std::swap(in, out);
        }
        std::memcpy(tree.value, in, 16);
    }
}

// ---- The nine lists a plane is coded from ----

enum List { kTypes, kSubTypes, kColors, kPatterns, kMoveX, kMoveY, kFreshLevels, kFixLevels, kRuns, kLists };

struct ValueList {
    int countBits = 0;  // how many bits say how many values come next
    Tree tree;
    std::vector<int16_t> data;
    size_t decoded = 0;
    size_t taken = 0;
    bool finished = false;

    void start() {
        decoded = taken = 0;
        finished = false;
    }
    // How many values to read now: none while some read earlier are still unused, or once the list has ended.
    size_t wanted(BitReader& br) {
        if (finished || decoded > taken) return 0;
        const size_t n = br.bits(countBits);
        if (!n) finished = true;
        if (n > data.size() - decoded) throw Error(std::string(kDamaged) + " (a list longer than its room)");
        return n;
    }
    void put(int v) { data[decoded++] = int16_t(v); }
    void fill(int v, size_t n) {
        std::fill_n(data.begin() + ptrdiff_t(decoded), n, int16_t(v));
        decoded += n;
    }
    int take() {
        if (taken >= data.size()) throw Error(std::string(kDamaged) + " (a list read past its end)");
        return data[taken++];
    }
};

int readSigned(BitReader& br, int v) { return v && br.bit() ? -v : v; }

// ---- Blocks ----

enum Kind { kSkip, kScaled, kMoved, kRunFill, kMovedResidue, kFresh, kFill, kMovedFixed, kPattern, kRaw };

// Coefficients are coded by their size, largest first, through a list of groups that split as they are found
// to hold something: a group of sixteen splits into four of four, a group of four into single ones.
struct Groups {
    int first[128];
    int mode[128];
    int start = 64;
    int end = 64;

    void add(int coefficient, int m) {
        first[end] = coefficient;
        mode[end++] = m;
    }
    void addFront(int coefficient, int m) {
        first[--start] = coefficient;
        mode[start] = m;
    }
};

// Reads a block's coefficients, as coded, into `block` and lists which were set. Gives the quantizer to use.
int readCoefficients(BitReader& br, int32_t block[64], int& count, int placed[64]) {
    Groups g;
    g.add(4, 0);
    g.add(24, 0);
    g.add(44, 0);
    g.add(1, 3);
    g.add(2, 3);
    g.add(3, 3);
    count = 0;
    auto value = [&](int bits) {
        if (!bits) return 1 - 2 * int(br.bits(1));
        const int v = int(br.bits(bits)) | (1 << bits);
        return br.bit() ? -v : v;
    };
    for (int bits = int(br.bits(4)) - 1; bits >= 0; --bits) {
        int at = g.start;
        while (at < g.end) {
            if (!(g.mode[at] | g.first[at]) || !br.bit()) {
                ++at;
                continue;
            }
            int c = g.first[at];
            const int mode = g.mode[at];
            if (mode == 1) {
                g.mode[at] = 2;
                for (int i = 0; i < 3; ++i) g.add(c += 4, 2);
            } else if (mode == 3) {
                block[kScan[c]] = value(bits);
                placed[count++] = c;
                g.first[at] = g.mode[at] = 0;
                ++at;
            } else {
                if (mode == 0) {
                    g.first[at] = c + 4;
                    g.mode[at] = 1;
                } else {
                    g.first[at] = g.mode[at] = 0;
                    ++at;
                }
                for (int i = 0; i < 4; ++i, ++c) {
                    if (br.bit()) {
                        g.addFront(c, 3);
                    } else {
                        block[kScan[c]] = value(bits);
                        placed[count++] = c;
                    }
                }
            }
        }
    }
    return int(br.bits(4));
}

void applyWeights(int32_t block[64], const uint32_t weight[64], int count, const int placed[64]) {
    block[0] = int32_t(uint32_t(block[0]) * weight[0]) >> 11;
    for (int i = 0; i < count; ++i) {
        const int at = kScan[placed[i]];
        block[at] = int32_t(uint32_t(block[at]) * weight[placed[i]]) >> 11;
    }
}

// Reads the small differences added to a moved block: found the same way as coefficients, a bit of their size
// at a time, and stopping once `budget` of those bits have been given.
void readResidue(BitReader& br, int16_t block[64], int budget) {
    Groups g;
    g.add(4, 0);
    g.add(24, 0);
    g.add(44, 0);
    g.add(0, 2);
    int known[64];
    int knownCount = 0;
    for (int mask = 1 << br.bits(3); mask; mask >>= 1) {
        for (int i = 0; i < knownCount; ++i) {
            if (!br.bit()) continue;
            block[known[i]] = int16_t(block[known[i]] < 0 ? block[known[i]] - mask : block[known[i]] + mask);
            if (--budget < 0) return;
        }
        int at = g.start;
        while (at < g.end) {
            if (!(g.first[at] | g.mode[at]) || !br.bit()) {
                ++at;
                continue;
            }
            int c = g.first[at];
            const int mode = g.mode[at];
            if (mode == 1) {
                g.mode[at] = 2;
                for (int i = 0; i < 3; ++i) g.add(c += 4, 2);
            } else if (mode == 3) {
                known[knownCount++] = kScan[c];
                block[kScan[c]] = int16_t(br.bit() ? -mask : mask);
                g.first[at] = g.mode[at] = 0;
                ++at;
                if (--budget < 0) return;
            } else {
                if (mode == 0) {
                    g.first[at] = c + 4;
                    g.mode[at] = 1;
                } else {
                    g.first[at] = g.mode[at] = 0;
                    ++at;
                }
                for (int i = 0; i < 4; ++i, ++c) {
                    if (br.bit()) {
                        g.addFront(c, 3);
                    } else {
                        known[knownCount++] = kScan[c];
                        block[kScan[c]] = int16_t(br.bit() ? -mask : mask);
                        if (--budget < 0) return;
                    }
                }
            }
        }
    }
}

// The transform from coefficients to pixels, in whole numbers. `out` gets eight values `outStep` apart.
template <class Out>
inline void transformLine(const int32_t* in, int inStep, Out* out, int outStep, bool last) {
    auto mul = [](int k, int v) { return int32_t(uint32_t(k) * uint32_t(v)) >> 11; };
    const int a0 = in[0] + in[4 * inStep], a1 = in[0] - in[4 * inStep];
    const int a2 = in[2 * inStep] + in[6 * inStep], a3 = mul(2896, in[2 * inStep] - in[6 * inStep]);
    const int a4 = in[5 * inStep] + in[3 * inStep], a5 = in[5 * inStep] - in[3 * inStep];
    const int a6 = in[inStep] + in[7 * inStep], a7 = in[inStep] - in[7 * inStep];
    const int b0 = a4 + a6;
    const int b1 = mul(3784, a5 + a7);
    const int b2 = mul(-5352, a5) - b0 + b1;
    const int b3 = mul(2896, a6 - a4) - b2;
    const int b4 = mul(2217, a7) + b3 - b1;
    const int v[8] = {a0 + a2 + b0, a1 + a3 - a2 + b2, a1 - a3 + a2 + b3, a0 - a2 - b4,
                      a0 - a2 + b4, a1 - a3 + a2 - b3, a1 + a3 - a2 - b2, a0 + a2 - b0};
    for (int i = 0; i < 8; ++i) out[i * outStep] = Out(last ? (v[i] + 0x7F) >> 8 : v[i]);
}

// Pixels are kept as the low eight bits of what the arithmetic gives, without limiting: the format relies on it.
void transformPut(uint8_t* dst, int stride, const int32_t block[64]) {
    int32_t mid[64];
    for (int i = 0; i < 8; ++i) transformLine(block + i, 8, mid + i, 8, false);
    for (int i = 0; i < 8; ++i) transformLine(mid + i * 8, 1, dst + i * stride, 1, true);
}

void transformAdd(uint8_t* dst, int stride, const int32_t block[64]) {
    int32_t mid[64], out[64];
    for (int i = 0; i < 8; ++i) transformLine(block + i, 8, mid + i, 8, false);
    for (int i = 0; i < 8; ++i) transformLine(mid + i * 8, 1, out + i * 8, 1, true);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) dst[y * stride + x] = uint8_t(dst[y * stride + x] + out[y * 8 + x]);
}

// ---- The video ----

class Bink1Video final : public Video {
public:
    Bink1Video(ReaderPtr file, Header header) : file_(std::move(file)), head_(std::move(header)) {
        if (head_.revision != 'i') {
            throw Error(std::string("This is a Bink video of revision '") + head_.revision + "', which the engine cannot play.");
        }
        if (head_.flags & 0x20000) throw Error("This is a Bink video without color, which the engine cannot play.");
        hasAlpha_ = (head_.flags & 0x100000) != 0;
        const int w = int(head_.width), h = int(head_.height);
        frameTimeMs_ = head_.rateNum ? uint32_t(1000ull * std::max<uint32_t>(head_.rateDen, 1) / head_.rateNum) : 66;
        // A block of twice the size may start in the last column or row, so one block more is kept each way.
        const int bw = (w + 7) / 8, bh = (h + 7) / 8, cw = (w + 15) / 16, ch = (h + 15) / 16;
        for (Picture* pic : {&now_, &before_}) {
            pic->plane[0].shape(w, h, (bw + 1) * 8, (bh + 1) * 8);
            pic->plane[1].shape((w + 1) / 2, (h + 1) / 2, (cw + 1) * 8, (ch + 1) * 8);
            pic->plane[2].shape((w + 1) / 2, (h + 1) / 2, (cw + 1) * 8, (ch + 1) * 8);
            if (hasAlpha_) pic->plane[3].shape(w, h, (bw + 1) * 8, (bh + 1) * 8);
        }
        for (ValueList& list : lists_) list.data.resize(size_t(bw) * size_t(bh) * 64 + 64);
        colorTable(ColorRange::kVideo);  // made here, before two threads can want it at once
        big_ = uint64_t(w) * uint64_t(h) >= 256 * 256;
        picture_.width = head_.width;
        picture_.height = head_.height;
        picture_.rgba.assign(size_t(w) * size_t(h) * 4, 255);
    }

    uint32_t width() const override { return head_.width; }
    uint32_t height() const override { return head_.height; }
    uint32_t frameCount() const override { return uint32_t(head_.offsets.size() - 1); }
    uint32_t frameTimeMs() const override { return frameTimeMs_; }
    bool rate(uint32_t& num, uint32_t& den) const override {
        num = head_.rateNum;
        den = head_.rateDen;
        return true;
    }
    bool hasAlpha() const override { return hasAlpha_; }

    Image frame(uint32_t n) override {
        if (n >= frameCount()) throw Error("video frame number is out of range");
        if (int64_t(n) == current_) return picture_;
        const int64_t from = startFrame(head_.offsets, current_, n);
        current_ = -1;
        for (int64_t k = from; k <= int64_t(n); ++k) {
            try {
                decode(uint32_t(k));
            } catch (const Error& ex) {
                throw Error(std::string(ex.what()) + " (frame " + std::to_string(k) + ")");
            }
        }
        show();
        current_ = n;
        return picture_;
    }

#ifdef KROL_BINK_TEST
    // For checking the decoder: the planes of the frame held, as shown, one after another.
    Bytes planes() const {
        Bytes out;
        for (int p = 0; p < (hasAlpha_ ? 4 : 3); ++p) {
            const Plane& plane = now_.plane[p];
            for (int y = 0; y < plane.height; ++y) out.insert(out.end(), plane.at(0, y), plane.at(0, y) + plane.width);
        }
        return out;
    }
#endif

private:
    struct Picture {
        Plane plane[4];  // brightness, blue-difference, red-difference, transparency
    };

    void decode(uint32_t n) {
        const uint32_t start = head_.offsets[n] & ~1u, end = head_.offsets[n + 1] & ~1u;
        const Bytes whole = file_->read(start, end - start);
        // Each sound track's part comes first, with its length before it.
        size_t at = 0;
        for (size_t t = 0; t < head_.tracks.size(); ++t) {
            if (at + 4 > whole.size()) throw Error(kDamaged);
            at += 4 + size_t(le32(whole.data() + at));
        }
        if (at > whole.size()) throw Error(kDamaged);
        BitReader br(whole.data() + at, whole.size() - at);

        std::swap(now_, before_);
        // The first frame has no picture before it: what it copies, it copies from itself.
        const Picture& from = n == 0 ? now_ : before_;
        if (hasAlpha_) {
            br.skip(32);
            decodePlane(br, now_.plane[3], from.plane[3], int(head_.width), false);
        }
        br.skip(32);
        // The planes come brightness first, then red-difference, then blue-difference.
        static const int kOrder[3] = {0, 2, 1};
        int done = 0;
        for (; done < 3; ++done) {
            const int p = kOrder[done];
            // (A color plane's width is half the picture's, rounded up: a film 17 wide has color planes 9 wide, and its
            // lists' counts are read with as many bits as 9 needs. A film of game 14's scene 3820 is such a one.)
            decodePlane(br, now_.plane[p], from.plane[p], done ? (int(head_.width) + 1) >> 1 : int(head_.width), done > 0);
            if (br.atEnd()) {
                ++done;
                break;
            }
        }
        if (br.overrun()) throw Error(std::string(kDamaged) + " (read past the frame's end)");
        // A frame may stop early; the planes it leaves out stay as they were.
        for (; done < 3 && n != 0; ++done) now_.plane[kOrder[done]].px = before_.plane[kOrder[done]].px;
    }

    void decodePlane(BitReader& br, Plane& cur, const Plane& prev, int width, bool chroma) {
        const int w = int(head_.width), h = int(head_.height);
        const int bw = chroma ? (w + 15) >> 4 : (w + 7) >> 3;
        const int bh = chroma ? (h + 15) >> 4 : (h + 7) >> 3;
        const int stride = cur.stride;

        // How many bits count a list's next values depends on how many a row can hold.
        const uint32_t across = uint32_t((std::max(width, 8) + 7) & ~7);
        auto bitsFor = [](uint32_t most) { return binkcommon::bitWidth(most + 511); };
        lists_[kTypes].countBits = lists_[kMoveX].countBits = lists_[kMoveY].countBits = bitsFor(across >> 3);
        lists_[kFreshLevels].countBits = lists_[kFixLevels].countBits = bitsFor(across >> 3);
        lists_[kSubTypes].countBits = bitsFor(across >> 4);
        lists_[kColors].countBits = bitsFor(uint32_t(bw) * 64);
        lists_[kPatterns].countBits = bitsFor(uint32_t(bw) * 8);
        lists_[kRuns].countBits = bitsFor(uint32_t(bw) * 48);
        for (int i = 0; i < kLists; ++i) {
            if (i == kColors) {
                for (Tree& t : colorHigh_) readTree(br, t);
                lastHigh_ = 0;
            }
            if (i != kFreshLevels && i != kFixLevels) readTree(br, lists_[i].tree);
            lists_[i].start();
        }

        const uint8_t* const refStart = prev.at(0, 0);
        const uint8_t* const refEnd = refStart + (ptrdiff_t(bw - 1) + ptrdiff_t(stride) * (bh - 1)) * 8;
        auto take = [&](List l) { return lists_[l].take(); };
        // Copies a block from the picture before, moved by the next pair of motion values.
        auto moved = [&](uint8_t* dst, const uint8_t* from) {
            const int dx = take(kMoveX), dy = take(kMoveY);
            const uint8_t* ref = from + dx + ptrdiff_t(dy) * stride;
            if (ref < refStart || ref > refEnd) throw Error(std::string(kDamaged) + " (a block moved from outside the picture)");
            for (int y = 0; y < 8; ++y) std::memmove(dst + y * stride, ref + y * stride, 8);
        };
        // A block filled by runs of color, along one of sixteen paths.
        auto runFill = [&](uint8_t out[64]) {
            const uint8_t* path = kRunOrders[br.bits(4)];
            int at = 0;
            do {
                const int run = take(kRuns) + 1;
                if (at + run > 64) throw Error(std::string(kDamaged) + " (a run past its block)");
                if (br.bit()) {
                    const uint8_t v = uint8_t(take(kColors));
                    for (int j = 0; j < run; ++j) out[path[at++]] = v;
                } else {
                    for (int j = 0; j < run; ++j) out[path[at++]] = uint8_t(take(kColors));
                }
            } while (at < 63);
            if (at == 63) out[path[at]] = uint8_t(take(kColors));
        };
        auto pattern = [&](uint8_t* out, int outStride) {
            const uint8_t two[2] = {uint8_t(take(kColors)), uint8_t(take(kColors))};
            for (int y = 0; y < 8; ++y) {
                int v = take(kPatterns);
                for (int x = 0; x < 8; ++x, v >>= 1) out[y * outStride + x] = two[v & 1];
            }
        };
        auto fresh = [&](uint8_t* out, int outStride) {
            int32_t block[64] = {};
            int count, placed[64];
            block[0] = take(kFreshLevels);
            const int q = readCoefficients(br, block, count, placed);
            applyWeights(block, kIntraWeights[q], count, placed);
            transformPut(out, outStride, block);
        };

        for (int by = 0; by < bh; ++by) {
            readTypes(br, lists_[kTypes]);
            readTypes(br, lists_[kSubTypes]);
            readColors(br, lists_[kColors]);
            readPatterns(br, lists_[kPatterns]);
            readMotion(br, lists_[kMoveX]);
            readMotion(br, lists_[kMoveY]);
            readLevels(br, lists_[kFreshLevels], false);
            readLevels(br, lists_[kFixLevels], true);
            readRuns(br, lists_[kRuns]);
            if (br.overrun()) throw Error(std::string(kDamaged) + " (a row's lists read past the frame's end)");

            uint8_t* dst = cur.at(0, by * 8);
            const uint8_t* old = prev.at(0, by * 8);
            for (int bx = 0; bx < bw; ++bx, dst += 8, old += 8) {
                const int kind = take(kTypes);
                // A block of twice the size is named again by the three other places it covers.
                if (kind == kScaled && ((by & 1) || (bx & 1))) {
                    ++bx;
                    dst += 8;
                    old += 8;
                    continue;
                }
                switch (kind) {
                    case kSkip:
                        for (int y = 0; y < 8; ++y) std::memmove(dst + y * stride, old + y * stride, 8);
                        break;
                    case kScaled: {
                        // 16 by 16: an 8 by 8 block of one of five kinds, each pixel doubled.
                        const int sub = take(kSubTypes);
                        uint8_t small[64];
                        switch (sub) {
                            case kRunFill: runFill(small); break;
                            case kFresh: fresh(small, 8); break;
                            case kFill: std::memset(small, take(kColors), 64); break;
                            case kPattern: pattern(small, 8); break;
                            case kRaw:
                                for (uint8_t& v : small) v = uint8_t(take(kColors));
                                break;
                            default: throw Error(std::string(kDamaged) + " (an unknown kind of doubled block)");
                        }
                        for (int y = 0; y < 16; ++y)
                            for (int x = 0; x < 16; ++x) dst[y * stride + x] = small[(y / 2) * 8 + x / 2];
                        ++bx;
                        dst += 8;
                        old += 8;
                        break;
                    }
                    case kMoved:
                        moved(dst, old);
                        break;
                    case kRunFill: {
                        uint8_t block[64];
                        runFill(block);
                        for (int y = 0; y < 8; ++y) std::memcpy(dst + y * stride, block + y * 8, 8);
                        break;
                    }
                    case kMovedResidue: {
                        moved(dst, old);
                        int16_t block[64] = {};
                        const int budget = int(br.bits(7));
                        readResidue(br, block, budget);
                        for (int y = 0; y < 8; ++y)
                            for (int x = 0; x < 8; ++x) dst[y * stride + x] = uint8_t(dst[y * stride + x] + block[y * 8 + x]);
                        break;
                    }
                    case kFresh:
                        fresh(dst, stride);
                        break;
                    case kFill: {
                        const int v = take(kColors);
                        for (int y = 0; y < 8; ++y) std::memset(dst + y * stride, v, 8);
                        break;
                    }
                    case kMovedFixed: {
                        moved(dst, old);
                        int32_t block[64] = {};
                        int count, placed[64];
                        block[0] = take(kFixLevels);
                        const int q = readCoefficients(br, block, count, placed);
                        applyWeights(block, kInterWeights[q], count, placed);
                        transformAdd(dst, stride, block);
                        break;
                    }
                    case kPattern:
                        pattern(dst, stride);
                        break;
                    case kRaw:
                        for (int y = 0; y < 8; ++y)
                            for (int x = 0; x < 8; ++x) dst[y * stride + x] = uint8_t(take(kColors));
                        break;
                    default:
                        throw Error(std::string(kDamaged) + " (an unknown kind of block)");
                }
            }
        }
        br.alignWord();  // the next plane starts on a multiple of 32 bits
    }

    // -- reading a row's worth of each list --

    static void readTypes(BitReader& br, ValueList& l) {
        const size_t n = l.wanted(br);
        if (!n) return;
        if (br.bit()) {
            l.fill(int(br.bits(4)), n);
            return;
        }
        // Values of 12 and over repeat the kind before, 4, 8, 12 or 32 times.
        const size_t end = l.decoded + n;
        int last = 0;
        while (l.decoded < end) {
            const int v = l.tree.read(br);
            if (v < 12) {
                l.put(last = v);
            } else {
                const size_t run = kRunRepeats[v - 12];
                if (end - l.decoded < run) throw Error(std::string(kDamaged) + " (a repeat past its row)");
                l.fill(last, run);
            }
        }
    }

    void readColors(BitReader& br, ValueList& l) {
        const size_t n = l.wanted(br);
        if (!n) return;
        // A color's high half is coded by one of sixteen codes, chosen by the high half before it.
        auto one = [&] {
            lastHigh_ = colorHigh_[lastHigh_].read(br);
            return (lastHigh_ << 4) | l.tree.read(br);
        };
        if (br.bit()) {
            l.fill(one(), n);
        } else {
            for (size_t i = 0; i < n; ++i) l.put(one());
        }
    }

    static void readPatterns(BitReader& br, ValueList& l) {
        const size_t n = l.wanted(br);
        for (size_t i = 0; i < n; ++i) {
            const int low = l.tree.read(br);
            l.put(low | (l.tree.read(br) << 4));
        }
    }

    static void readMotion(BitReader& br, ValueList& l) {
        const size_t n = l.wanted(br);
        if (!n) return;
        if (br.bit()) {
            l.fill(readSigned(br, int(br.bits(4))), n);
        } else {
            for (size_t i = 0; i < n; ++i) l.put(readSigned(br, l.tree.read(br)));
        }
    }

    // Levels are coded as a first value and then differences, eight at a time with a size for each eight.
    static void readLevels(BitReader& br, ValueList& l, bool withSign) {
        size_t n = l.wanted(br);
        if (!n) return;
        int v = int(br.bits(withSign ? 10 : 11));
        if (withSign) v = readSigned(br, v);
        l.put(v);
        for (--n; n; ) {
            const size_t group = std::min<size_t>(n, 8);
            const int size = int(br.bits(4));
            for (size_t j = 0; j < group; ++j) {
                if (size) v += readSigned(br, int(br.bits(size)));
                if (v < -32768 || v > 32767) throw Error(std::string(kDamaged) + " (a level out of range)");
                l.put(v);
            }
            n -= group;
        }
    }

    static void readRuns(BitReader& br, ValueList& l) {
        const size_t n = l.wanted(br);
        if (!n) return;
        if (br.bit()) {
            l.fill(int(br.bits(4)), n);
        } else {
            for (size_t i = 0; i < n; ++i) l.put(l.tree.read(br));
        }
    }

    // Makes the picture to hand out from the planes, which hold black at 16 and white at 235.
    void show() {
        planesToRgba(now_.plane[0], now_.plane[1], now_.plane[2], hasAlpha_ ? &now_.plane[3] : nullptr, ColorRange::kVideo,
                     picture_, big_);
    }

    ReaderPtr file_;
    Header head_;
    uint32_t frameTimeMs_ = 0;
    bool hasAlpha_ = false;
    bool big_ = false;  // worth a second thread for the colors
    ValueList lists_[kLists];
    Tree colorHigh_[16];
    int lastHigh_ = 0;
    Picture now_;
    Picture before_;
    int64_t current_ = -1;
    Image picture_;
};

// ---- Sound ----

// The cosine transform that turns a block's coefficients into samples, for a power-of-two count, by halving:
// out[k] = in[0] / 2 + the sum over n of in[n] * cos(pi * n * (k + 1/2) / count).
class CosineTransform {
public:
    explicit CosineTransform(int count) : count_(count), factor_(size_t(count)), spare_(size_t(count)) {
        const double pi = 3.14159265358979323846;
        for (int len = 2; len <= count; len *= 2)
            for (int i = 0; i < len / 2; ++i) factor_[size_t(len / 2 + i)] = 0.5 / std::cos((i + 0.5) * pi / len);
    }
    void run(double* v) {
        v[0] /= 2;
        halve(v, spare_.data(), count_);
    }

private:
    void halve(double* v, double* spare, int n) {
        if (n == 1) return;
        const int half = n / 2;
        spare[0] = v[0];
        spare[half] = v[1];
        for (int i = 1; i < half; ++i) {
            spare[i] = v[2 * i];
            spare[i + half] = v[2 * i - 1] + v[2 * i + 1];
        }
        halve(spare, v, half);
        halve(spare + half, v + half, half);
        for (int i = 0; i < half; ++i) {
            const double x = spare[i], y = spare[i + half] * factor_[size_t(half + i)];
            v[i] = x + y;
            v[n - 1 - i] = x - y;
        }
    }

    int count_;
    std::vector<double> factor_;
    std::vector<double> spare_;
};

class SoundDecoder {
public:
    SoundDecoder(uint32_t rate, int channels)
        : channels_(channels),
          count_(rate < 22050 ? 512 : rate < 44100 ? 1024 : 2048),
          overlap_(count_ / 16),
          transform_(count_) {
        const float root = float(count_ / (std::sqrt(double(count_)) * 32768.0));
        for (int i = 0; i < 96; ++i) step_[i] = std::exp(float(i) * 0.15289164787221953823f) * root;
        root_ = root;
        scale_ = 2.0 / count_;
        // The coefficients fall into bands of hearing, each with its own step.
        const int64_t half = (int64_t(rate) + 1) / 2;
        for (bands_ = 1; bands_ <= int(std::size(kBandEdges)); ++bands_)
            if (half <= kBandEdges[bands_ - 1]) break;
        edge_[0] = 2;
        for (int i = 1; i < bands_; ++i) edge_[i] = int((int64_t(kBandEdges[i - 1]) * count_ / half) & ~int64_t(1));
        edge_[bands_] = count_;
        for (auto& p : previous_) p.assign(size_t(overlap_), 0.0f);
        for (auto& b : block_) b.assign(size_t(count_), 0.0f);
        work_.assign(size_t(count_), 0.0);
    }

    // Decodes one frame's part of the track, adding its samples (channels side by side) to `out`.
    void packet(const uint8_t* data, size_t size, std::vector<int16_t>& out) {
        BitReader br(data, size);
        br.skip(32);  // how many bytes of samples the part is said to hold
        while (!br.atEnd()) {
            block(br);
            if (br.overrun()) return;
            br.alignWord();
            const int fresh = count_ - overlap_;
            for (int i = 0; i < fresh; ++i)
                for (int c = 0; c < channels_; ++c) out.push_back(toSample(block_[c][size_t(i)]));
        }
    }

private:
    static int16_t toSample(float v) {
        const float scaled = v * 32767.0f;
        return int16_t(scaled > 32767.0f ? 32767 : scaled < -32768.0f ? -32768 : int(scaled));
    }

    // A number in the file's own floating-point form: five bits of power, 23 of value, one of sign.
    static float readFloat(BitReader& br) {
        const int power = int(br.bits(5));
        const float f = std::ldexp(float(br.bits(23)), power - 23);
        return br.bit() ? -f : f;
    }

    void block(BitReader& br) {
        br.skip(2);
        float step[25];
        for (int c = 0; c < channels_; ++c) {
            std::vector<float>& co = block_[c];
            co[0] = readFloat(br) * root_;
            co[1] = readFloat(br) * root_;
            for (int i = 0; i < bands_; ++i) step[i] = step_[std::min<uint32_t>(br.bits(8), 95)];
            int band = 0;
            float q = step[0];
            // Coefficients come in stretches of 8 or longer, each with one width in bits for all its values.
            int i = 2;
            while (i < count_) {
                if (br.overrun()) return;
                int end = i + (br.bit() ? kStretches[br.bits(4)] * 8 : 8);
                end = std::min(end, count_);
                const int width = int(br.bits(4));
                if (!width) {
                    std::fill(co.begin() + i, co.begin() + end, 0.0f);
                    i = end;
                    while (edge_[band] < i) q = step[band++];
                } else {
                    for (; i < end; ++i) {
                        if (edge_[band] == i) q = step[band++];
                        const int v = int(br.bits(width));
                        co[size_t(i)] = v ? (br.bit() ? -q * float(v) : q * float(v)) : 0.0f;
                    }
                }
            }
            for (int k = 0; k < count_; ++k) work_[size_t(k)] = co[size_t(k)];
            work_[0] *= 2;
            transform_.run(work_.data());
            for (int k = 0; k < count_; ++k) co[size_t(k)] = float(work_[size_t(k)] * scale_);
        }
        // Each block's start is blended with the end of the one before.
        for (int c = 0; c < channels_; ++c) {
            std::vector<float>& co = block_[c];
            const int span = overlap_ * channels_;
            if (!first_) {
                int j = c;
                for (int i = 0; i < overlap_; ++i, j += channels_)
                    co[size_t(i)] = (previous_[c][size_t(i)] * float(span - j) + co[size_t(i)] * float(j)) / float(span);
            }
            std::copy(co.end() - overlap_, co.end(), previous_[c].begin());
        }
        first_ = false;
    }

    int channels_;
    int count_;    // samples in a block
    int overlap_;  // of which this many are blended with the next block
    CosineTransform transform_;
    float root_ = 0;
    double scale_ = 0;  // what the transform's sums are multiplied by
    float step_[96];
    int bands_ = 0;
    int edge_[26];
    bool first_ = true;
    std::vector<float> previous_[2];
    std::vector<float> block_[2];
    std::vector<double> work_;
};

}  // namespace

std::unique_ptr<Video> openBink1Video(ReaderPtr file) {
    Header header;
    if (!readHeader(*file, header)) throw Error("Bink video could not be opened");
    return std::make_unique<Bink1Video>(std::move(file), std::move(header));
}

Sound decodeBink1Audio(ReaderPtr file) {
    Sound out;
    Header header;
    try {
        if (!readHeader(*file, header) || header.tracks.empty()) return {};
        // The first track is the one the games use. Only the coding the games use is built.
        const Track& track = header.tracks[0];
        if (!(track.flags & 0x1000) || !track.rate) return {};
        out.sampleRate = track.rate;
        out.channels = (track.flags & 0x2000) ? 2 : 1;
        SoundDecoder decoder(track.rate, int(out.channels));
        for (size_t n = 0; n + 1 < header.offsets.size(); ++n) {
            const uint32_t start = header.offsets[n] & ~1u, end = header.offsets[n + 1] & ~1u;
            if (end - start < 4) continue;
            uint8_t lengthField[4];
            file->readAt(start, lengthField, 4);
            const uint32_t length = le32(lengthField);
            if (length < 4 || length > end - start - 4) continue;
            const Bytes part = file->read(start + 4, length);
            decoder.packet(part.data(), part.size(), out.samples);
        }
    } catch (const std::exception&) {
        return {};
    }
    if (out.samples.empty()) return {};
    return out;
}

#ifdef KROL_BINK_TEST
Bytes bink1TestPlanes(Video& video) {
    return dynamic_cast<Bink1Video&>(video).planes();
}
#endif

}  // namespace krol
