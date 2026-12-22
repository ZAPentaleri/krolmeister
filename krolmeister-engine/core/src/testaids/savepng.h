// Part of the Krolmeister Project (2019-2026).
// Writing a picture out as an uncompressed PNG, for the test tools: enough to look at, with no extra library.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <string>

#include "game/gfx.h"
#include "game/native_text.h"
#include "game/typefaces.h"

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

// The text look asked for (KROL_TEXT_LOOK: original, smoothed or native; KROL_SMOOTH_TEXT=1 smoothed); none unless
// asked, so that the tools keep the original look.
inline std::optional<krol::game::TextLook> askedTextLook() {
    if (const char* look = std::getenv("KROL_TEXT_LOOK")) {
        if (std::strcmp(look, "native") == 0) return krol::game::TextLook::native;
        if (std::strcmp(look, "smoothed") == 0) return krol::game::TextLook::smoothed;
        return krol::game::TextLook::original;
    }
    if (const char* smooth = std::getenv("KROL_SMOOTH_TEXT")) {
        return std::strcmp(smooth, "0") != 0 ? krol::game::TextLook::smoothed : krol::game::TextLook::original;
    }
    return std::nullopt;
}

// An uncompressed PNG: enough to look at, with no extra library. With KROL_SHOT_SCALE=N (2 and up), the picture is
// saved N times larger as a client shows it enlarged and smoothed, its letters drawn again at that size with native-
// resolution text (native_text.h).
inline void savePng(const std::string& path, const Surface& shown) {
    Surface larger;
    const char* scaleAsked = std::getenv("KROL_SHOT_SCALE");
    const int scale = scaleAsked ? std::atoi(scaleAsked) : 1;
    if (scale >= 2 && shown.width > 0 && shown.height > 0) {
        larger = krol::game::composeNative(krol::game::nativeText(shown, shown.bounds(), shown.width * scale, shown.height * scale), true);
    }
    const Surface& s = scale >= 2 && shown.width > 0 && shown.height > 0 ? larger : shown;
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
