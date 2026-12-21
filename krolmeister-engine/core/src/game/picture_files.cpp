// Part of the Krolmeister Project (2019-2026).

#include "picture_files.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <vector>

namespace krol::game {

namespace {

// ── JPEG (ITU-T T.81) ───────────────────────────────────────────────────────

// The order the coefficients of a block are written in (the standard's zig-zag): the block's own index of each.
constexpr std::array<uint8_t, 64> kZigzag = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,
                                             12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
                                             35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
                                             58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// The standard's example quantization tables (Annex K, tables K.1 and K.2), in the block's own order.
constexpr std::array<uint8_t, 64> kLumaQuant = {16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,
                                                14, 13, 16, 24, 40,  57,  69,  56,  14, 17, 22, 29, 51,  87,  80,  62,
                                                18, 22, 37, 56, 68,  109, 103, 77,  24, 35, 55, 64, 81,  104, 113, 92,
                                                49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
constexpr std::array<uint8_t, 64> kChromaQuant = {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99,
                                                  24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
                                                  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
                                                  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};

// The standard's example Huffman tables (Annex K.3): the number of codes of each length 1 to 16, then the values.
struct HuffmanSpec {
    std::array<uint8_t, 16> counts;
    std::vector<uint8_t> values;
};
const HuffmanSpec kLumaDc{{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
const HuffmanSpec kChromaDc{{0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
const HuffmanSpec kLumaAc{
    {0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d},
    {0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14,
     0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09,
     0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a,
     0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65,
     0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
     0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9,
     0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca,
     0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea,
     0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa}};
const HuffmanSpec kChromaAc{
    {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77},
    {0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32,
     0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16,
     0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39,
     0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64,
     0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86,
     0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7,
     0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8,
     0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9,
     0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa}};

// A table's codes by value (Annex C: the codes of each length in order, each length's first one more than the
// last of the length before, doubled).
struct HuffmanCodes {
    std::array<uint16_t, 256> code{};
    std::array<uint8_t, 256> size{};
};
HuffmanCodes codesOf(const HuffmanSpec& spec) {
    HuffmanCodes out;
    uint16_t code = 0;
    size_t k = 0;
    for (int length = 1; length <= 16; ++length) {
        for (int i = 0; i < spec.counts[size_t(length - 1)]; ++i, ++k) {
            out.code[spec.values[k]] = code++;
            out.size[spec.values[k]] = uint8_t(length);
        }
        code = uint16_t(code << 1);
    }
    return out;
}

// The entropy-coded bits, a byte of all ones followed by a zero byte (F.1.2.3), the last byte filled with ones.
class BitWriter {
public:
    explicit BitWriter(std::string& out) : out_(out) {}
    void put(uint32_t bits, int count) {
        for (int i = count - 1; i >= 0; --i) {
            byte_ = uint8_t((byte_ << 1) | ((bits >> i) & 1));
            if (++filled_ == 8) flush();
        }
    }
    void finish() {
        while (filled_ != 0) put(1, 1);
    }

private:
    void flush() {
        out_.push_back(char(byte_));
        if (byte_ == 0xFF) out_.push_back(0);
        byte_ = 0;
        filled_ = 0;
    }
    std::string& out_;
    uint8_t byte_ = 0;
    int filled_ = 0;
};

// The magnitude category of a value (the number of bits it takes) and its bits as written (F.1.2.1).
int category(int v) {
    int a = v < 0 ? -v : v, n = 0;
    while (a) {
        ++n;
        a >>= 1;
    }
    return n;
}
uint32_t valueBits(int v, int n) { return uint32_t(v < 0 ? v + (1 << n) - 1 : v) & ((1u << n) - 1); }

// The two-dimensional forward DCT of a block (A.3.3), each point less 128 already.
void forwardDct(const std::array<float, 64>& in, std::array<float, 64>& out) {
    static const auto cosines = [] {
        std::array<float, 64> c{};
        for (int x = 0; x < 8; ++x)
            for (int u = 0; u < 8; ++u) c[size_t(x * 8 + u)] = float(std::cos((2 * x + 1) * u * 3.14159265358979323846 / 16.0));
        return c;
    }();
    std::array<float, 64> rows{};
    for (int y = 0; y < 8; ++y) {
        for (int u = 0; u < 8; ++u) {
            float sum = 0;
            for (int x = 0; x < 8; ++x) sum += in[size_t(y * 8 + x)] * cosines[size_t(x * 8 + u)];
            rows[size_t(y * 8 + u)] = sum * (u == 0 ? float(std::sqrt(0.5)) : 1.0f);
        }
    }
    for (int u = 0; u < 8; ++u) {
        for (int v = 0; v < 8; ++v) {
            float sum = 0;
            for (int y = 0; y < 8; ++y) sum += rows[size_t(y * 8 + u)] * cosines[size_t(y * 8 + v)];
            out[size_t(v * 8 + u)] = sum * (v == 0 ? float(std::sqrt(0.5)) : 1.0f) / 4.0f;
        }
    }
}

void putWord(std::string& out, uint32_t v) {
    out.push_back(char((v >> 8) & 0xFF));
    out.push_back(char(v & 0xFF));
}

void putHuffmanTable(std::string& out, uint8_t classAndId, const HuffmanSpec& spec) {
    out += "\xFF\xC4";
    putWord(out, uint32_t(2 + 1 + 16 + spec.values.size()));
    out.push_back(char(classAndId));
    for (uint8_t c : spec.counts) out.push_back(char(c));
    for (uint8_t v : spec.values) out.push_back(char(v));
}

// One block coded: its DC as the difference from the last block's of its component, then its AC run lengths.
void codeBlock(BitWriter& bits, const std::array<float, 64>& samples, const std::array<uint16_t, 64>& quant, int& lastDc,
               const HuffmanCodes& dc, const HuffmanCodes& ac) {
    std::array<float, 64> coeffs{};
    forwardDct(samples, coeffs);
    std::array<int, 64> q{};
    for (size_t k = 0; k < 64; ++k) {
        const size_t at = kZigzag[k];
        q[k] = int(std::lround(coeffs[at] / float(quant[at])));
    }
    const int diff = q[0] - lastDc;
    lastDc = q[0];
    const int n = category(diff);
    bits.put(dc.code[size_t(n)], dc.size[size_t(n)]);
    if (n) bits.put(valueBits(diff, n), n);
    int run = 0;
    for (size_t k = 1; k < 64; ++k) {
        if (q[k] == 0) {
            ++run;
            continue;
        }
        while (run > 15) {
            bits.put(ac.code[0xF0], ac.size[0xF0]);
            run -= 16;
        }
        const int m = category(q[k]);
        const size_t symbol = size_t((run << 4) | m);
        bits.put(ac.code[symbol], ac.size[symbol]);
        bits.put(valueBits(q[k], m), m);
        run = 0;
    }
    if (run > 0) bits.put(ac.code[0x00], ac.size[0x00]);
}

// ── deflate (RFC 1951), fixed codes ─────────────────────────────────────────

class DeflateBits {
public:
    explicit DeflateBits(std::string& out) : out_(out) {}
    // Bits written from the least significant (3.1.1).
    void put(uint32_t bits, int count) {
        acc_ |= uint64_t(bits) << filled_;
        filled_ += count;
        while (filled_ >= 8) {
            out_.push_back(char(acc_ & 0xFF));
            acc_ >>= 8;
            filled_ -= 8;
        }
    }
    // A Huffman code, written from its most significant bit (3.1.1).
    void code(uint32_t c, int length) {
        uint32_t reversed = 0;
        for (int i = 0; i < length; ++i) reversed |= ((c >> i) & 1) << (length - 1 - i);
        put(reversed, length);
    }
    void finish() {
        if (filled_ > 0) put(0, 8 - filled_);
    }

private:
    std::string& out_;
    uint64_t acc_ = 0;
    int filled_ = 0;
};

// The fixed literal/length code (3.2.6).
void literalCode(DeflateBits& bits, int value) {
    if (value < 144) bits.code(uint32_t(0x30 + value), 8);
    else if (value < 256) bits.code(uint32_t(0x190 + value - 144), 9);
    else if (value < 280) bits.code(uint32_t(value - 256), 7);
    else bits.code(uint32_t(0xC0 + value - 280), 8);
}

constexpr std::array<uint16_t, 29> kLengthBase = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                                  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<uint8_t, 29> kLengthExtra = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<uint16_t, 30> kDistanceBase = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                                    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<uint8_t, 30> kDistanceExtra = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

void matchCode(DeflateBits& bits, int length, int distance) {
    size_t l = kLengthBase.size() - 1;
    while (kLengthBase[l] > length) --l;
    literalCode(bits, int(257 + l));
    if (kLengthExtra[l]) bits.put(uint32_t(length - kLengthBase[l]), kLengthExtra[l]);
    size_t d = kDistanceBase.size() - 1;
    while (kDistanceBase[d] > distance) --d;
    bits.code(uint32_t(d), 5);
    if (kDistanceExtra[d]) bits.put(uint32_t(distance - kDistanceBase[d]), kDistanceExtra[d]);
}

}  // namespace

std::string encodeJpeg(const Surface& s, int quality) {
    quality = std::clamp(quality, 1, 100);
    const int scale = quality < 50 ? 5000 / quality : 200 - quality * 2;
    std::array<uint16_t, 64> lumaQ{}, chromaQ{};
    for (size_t i = 0; i < 64; ++i) {
        lumaQ[i] = uint16_t(std::clamp((kLumaQuant[i] * scale + 50) / 100, 1, 255));
        chromaQ[i] = uint16_t(std::clamp((kChromaQuant[i] * scale + 50) / 100, 1, 255));
    }
    std::string out("\xFF\xD8", 2);
    // JFIF (version 1.01, no units, a square aspect, no thumbnail).
    out += std::string("\xFF\xE0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00", 18);
    for (int table = 0; table < 2; ++table) {
        out += "\xFF\xDB";
        putWord(out, 67);
        out.push_back(char(table));
        for (size_t k = 0; k < 64; ++k) out.push_back(char((table ? chromaQ : lumaQ)[kZigzag[k]]));
    }
    // A baseline frame: 8 bits, three components, Y sampled twice both ways against Cb and Cr.
    out += "\xFF\xC0";
    putWord(out, 17);
    out.push_back(8);
    putWord(out, uint32_t(s.height));
    putWord(out, uint32_t(s.width));
    out.push_back(3);
    out += std::string("\x01\x22\x00\x02\x11\x01\x03\x11\x01", 9);
    putHuffmanTable(out, 0x00, kLumaDc);
    putHuffmanTable(out, 0x10, kLumaAc);
    putHuffmanTable(out, 0x01, kChromaDc);
    putHuffmanTable(out, 0x11, kChromaAc);
    out += "\xFF\xDA";
    putWord(out, 12);
    out += std::string("\x03\x01\x00\x02\x11\x03\x11\x00\x3F\x00", 10);

    const HuffmanCodes lumaDc = codesOf(kLumaDc), lumaAc = codesOf(kLumaAc), chromaDc = codesOf(kChromaDc), chromaAc = codesOf(kChromaAc);
    BitWriter bits(out);
    int lastY = 0, lastCb = 0, lastCr = 0;
    // (A point past the picture's edge repeats the edge's, so the last blocks are filled.)
    const auto ycc = [&](int x, int y, float& Y, float& Cb, float& Cr) {
        x = std::clamp(x, 0, std::max(s.width - 1, 0));
        y = std::clamp(y, 0, std::max(s.height - 1, 0));
        const uint32_t p = s.pixels.empty() ? 0 : s.pixels[size_t(y) * size_t(s.width) + size_t(x)];
        const float r = float(p & 0xFF), g = float((p >> 8) & 0xFF), b = float((p >> 16) & 0xFF);
        Y = 0.299f * r + 0.587f * g + 0.114f * b;
        Cb = -0.168736f * r - 0.331264f * g + 0.5f * b + 128.0f;
        Cr = 0.5f * r - 0.418688f * g - 0.081312f * b + 128.0f;
    };
    std::array<float, 64> block{}, cb{}, cr{};
    for (int my = 0; my < s.height; my += 16) {
        for (int mx = 0; mx < s.width; mx += 16) {
            std::array<float, 256> Y{}, CB{}, CR{};
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) ycc(mx + x, my + y, Y[size_t(y * 16 + x)], CB[size_t(y * 16 + x)], CR[size_t(y * 16 + x)]);
            for (int by = 0; by < 2; ++by) {
                for (int bx = 0; bx < 2; ++bx) {
                    for (int y = 0; y < 8; ++y)
                        for (int x = 0; x < 8; ++x) block[size_t(y * 8 + x)] = Y[size_t((by * 8 + y) * 16 + bx * 8 + x)] - 128.0f;
                    codeBlock(bits, block, lumaQ, lastY, lumaDc, lumaAc);
                }
            }
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    const auto mean = [&](const std::array<float, 256>& c) {
                        const size_t at = size_t((y * 2) * 16 + x * 2);
                        return (c[at] + c[at + 1] + c[at + 16] + c[at + 17]) / 4.0f;
                    };
                    cb[size_t(y * 8 + x)] = mean(CB) - 128.0f;
                    cr[size_t(y * 8 + x)] = mean(CR) - 128.0f;
                }
            }
            codeBlock(bits, cb, chromaQ, lastCb, chromaDc, chromaAc);
            codeBlock(bits, cr, chromaQ, lastCr, chromaDc, chromaAc);
        }
    }
    bits.finish();
    out += "\xFF\xD9";
    return out;
}

std::string zlibCompress(const std::string& raw) {
    std::string out("\x78\x01", 2);
    DeflateBits bits(out);
    bits.put(1, 1);  // (the one block is the last)
    bits.put(1, 2);  // (fixed codes)
    constexpr size_t kWindow = 32768, kHashSize = 1u << 15;
    constexpr int kMostChain = 48, kLongest = 258;
    // (The chains kept for the window's length only, each place's earlier place of the same hash.)
    std::vector<int32_t> head(kHashSize, -1), prev(kWindow, -1);
    const auto hashAt = [&](size_t i) {
        return size_t(((uint32_t(uint8_t(raw[i])) << 10) ^ (uint32_t(uint8_t(raw[i + 1])) << 5) ^ uint32_t(uint8_t(raw[i + 2]))) & uint32_t(kHashSize - 1));
    };
    const auto insert = [&](size_t i) {
        if (i + 2 >= raw.size()) return;
        const size_t h = hashAt(i);
        prev[i & (kWindow - 1)] = head[h];
        head[h] = int32_t(i);
    };
    const auto earlier = [&](int32_t at) {
        const int32_t before = prev[size_t(at) & (kWindow - 1)];
        return before < at ? before : -1;
    };
    size_t i = 0;
    while (i < raw.size()) {
        int bestLength = 0, bestDistance = 0;
        if (i + 2 < raw.size()) {
            int32_t at = head[hashAt(i)];
            const int most = int(std::min<size_t>(kLongest, raw.size() - i));
            for (int chain = 0; at >= 0 && chain < kMostChain && i - size_t(at) < kWindow; ++chain, at = earlier(at)) {
                int length = 0;
                while (length < most && raw[size_t(at) + size_t(length)] == raw[i + size_t(length)]) ++length;
                if (length > bestLength) {
                    bestLength = length;
                    bestDistance = int(i - size_t(at));
                    if (length == most) break;
                }
            }
        }
        if (bestLength >= 3) {
            matchCode(bits, bestLength, bestDistance);
            for (int k = 0; k < bestLength; ++k) insert(i + size_t(k));
            i += size_t(bestLength);
        } else {
            literalCode(bits, uint8_t(raw[i]));
            insert(i);
            ++i;
        }
    }
    literalCode(bits, 256);
    bits.finish();
    uint32_t a = 1, b = 0;
    for (unsigned char c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    const uint32_t sum = (b << 16) | a;
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back(char(sum >> shift));
    return out;
}

std::string encodeBmp(const Surface& s, uint8_t channelMask) {
    const uint32_t width = uint32_t(std::max(s.width, 0)), height = uint32_t(std::max(s.height, 0));
    const uint32_t row = (width * 3 + 3) & ~3u, size = row * height;
    std::string out(54 + size_t(size), '\0');
    const auto put32 = [&](size_t at, uint32_t v) {
        for (int k = 0; k < 4; ++k) out[at + size_t(k)] = char(uint8_t(v >> (8 * k)));
    };
    out[0] = 'B';
    out[1] = 'M';
    put32(2, uint32_t(out.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, width);
    put32(22, height);
    out[26] = 1;
    out[28] = 24;
    put32(34, size);
    if (s.pixels.empty()) return out;
    for (uint32_t y = 0; y < height; ++y) {
        char* to = &out[54 + size_t(height - 1 - y) * row];
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t p = s.pixels[size_t(y) * width + x];
            to[x * 3] = char(uint8_t(p >> 16) & channelMask);
            to[x * 3 + 1] = char(uint8_t(p >> 8) & channelMask);
            to[x * 3 + 2] = char(uint8_t(p) & channelMask);
        }
    }
    return out;
}

namespace {
void bigEndian(std::string& s, uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) s.push_back(char(v >> shift));
}
void pngChunk(std::string& png, const char* tag, const std::string& body) {
    bigEndian(png, uint32_t(body.size()));
    const size_t from = png.size();
    png.append(tag, 4);
    png += body;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = from; i < png.size(); ++i) {
        crc ^= uint8_t(png[i]);
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    bigEndian(png, ~crc);
}
}  // namespace

std::string encodePng(const Surface& s) {
    // (Rows of red, green and blue, each led by its filter: of the five the specification gives, the one whose
    // bytes, taken as signed, add up to the least, its own suggestion. Then deflated: zlibCompress.)
    const size_t rowBytes = size_t(s.width) * 3;
    std::string raw, line(rowBytes, '\0'), above(rowBytes, '\0'), best, tried(rowBytes, '\0');
    raw.reserve(size_t(s.height) * (rowBytes + 1));
    for (int32_t y = 0; y < s.height; ++y) {
        for (int32_t x = 0; x < s.width; ++x) {
            const uint32_t p = s.pixels[size_t(y) * size_t(s.width) + size_t(x)];
            line[size_t(x) * 3] = char(p & 0xFF);
            line[size_t(x) * 3 + 1] = char((p >> 8) & 0xFF);
            line[size_t(x) * 3 + 2] = char((p >> 16) & 0xFF);
        }
        uint64_t least = UINT64_MAX;
        int chosen = 0;
        for (int filter = 0; filter < 5; ++filter) {
            uint64_t sum = 0;
            for (size_t i = 0; i < rowBytes; ++i) {
                const int a = i >= 3 ? uint8_t(line[i - 3]) : 0, b = uint8_t(above[i]), c = i >= 3 ? uint8_t(above[i - 3]) : 0;
                int predicted = 0;
                if (filter == 1) predicted = a;
                else if (filter == 2) predicted = b;
                else if (filter == 3) predicted = (a + b) / 2;
                else if (filter == 4) {
                    const int pa = std::abs(b - c), pb = std::abs(a - c), pc = std::abs(a + b - 2 * c);
                    predicted = (pa <= pb && pa <= pc) ? a : pb <= pc ? b : c;
                }
                const uint8_t v = uint8_t(uint8_t(line[i]) - predicted);
                tried[i] = char(v);
                sum += uint64_t(v < 128 ? v : 256 - v);
            }
            if (sum < least) {
                least = sum;
                chosen = filter;
                best = tried;
            }
        }
        raw.push_back(char(chosen));
        raw += best;
        above.swap(line);
    }
    std::string z = zlibCompress(raw);
    std::string png("\x89PNG\r\n\x1a\n", 8);
    std::string head;
    bigEndian(head, uint32_t(s.width));
    bigEndian(head, uint32_t(s.height));
    head += std::string("\x08\x02\x00\x00\x00", 5);
    pngChunk(png, "IHDR", head);
    pngChunk(png, "IDAT", z);
    pngChunk(png, "IEND", "");
    return png;
}


}  // namespace krol::game
