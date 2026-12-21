// Part of the Krolmeister Project (2019-2026).
// Writing a picture out as an uncompressed PNG, for the test tools: enough to look at, with no extra library.
#pragma once

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <string>

#include "game/gfx.h"

namespace krol::tools {

using krol::game::Surface;

inline void put32(std::string& s, uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) s.push_back(char(v >> shift));
}

inline uint32_t crc32(const std::string& s, size_t from) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = from; i < s.size(); ++i) {
        crc ^= uint8_t(s[i]);
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

inline void chunk(std::string& png, const char* tag, const std::string& body) {
    put32(png, uint32_t(body.size()));
    const size_t from = png.size();
    png.append(tag, 4);
    png += body;
    put32(png, crc32(png, from));
}

// An uncompressed PNG: enough to look at, with no extra library.
inline void savePng(const std::string& path, const Surface& s) {
    std::string raw;
    raw.reserve(size_t(s.height) * (size_t(s.width) * 3 + 1));
    for (int32_t y = 0; y < s.height; ++y) {
        raw.push_back(0);
        for (int32_t x = 0; x < s.width; ++x) {
            const uint32_t p = s.pixels[size_t(y) * s.width + x];
            raw.push_back(char(p));
            raw.push_back(char(p >> 8));
            raw.push_back(char(p >> 16));
        }
    }
    std::string z("\x78\x01", 2);
    uint32_t a = 1, b = 0;
    for (unsigned char c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    for (size_t pos = 0; pos < raw.size();) {
        const size_t n = std::min<size_t>(65535, raw.size() - pos);
        z.push_back(pos + n == raw.size() ? 1 : 0);
        z.push_back(char(n));
        z.push_back(char(n >> 8));
        z.push_back(char(~n));
        z.push_back(char(~n >> 8));
        z.append(raw, pos, n);
        pos += n;
    }
    put32(z, (b << 16) | a);
    std::string png("\x89PNG\r\n\x1a\n", 8);
    std::string head;
    put32(head, uint32_t(s.width));
    put32(head, uint32_t(s.height));
    head += std::string("\x08\x02\x00\x00\x00", 5);
    chunk(png, "IHDR", head);
    chunk(png, "IDAT", z);
    chunk(png, "IEND", "");
    std::ofstream(path, std::ios::binary).write(png.data(), std::streamsize(png.size()));
}

}  // namespace krol::tools
