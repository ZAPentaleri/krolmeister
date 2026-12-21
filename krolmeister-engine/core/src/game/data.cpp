// Part of the Krolmeister Project (2019-2026).

#include "data.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace krol::game {

std::string fillValueForm(const std::string& form, const std::vector<int>& stars, double value,
                          const std::vector<std::string>& words) {
    std::string out;
    auto star = stars.begin();
    auto word = words.begin();
    bool valued = false;
    for (size_t i = 0; i < form.size(); ++i) {
        if (form[i] != '%' || i + 1 >= form.size()) {
            out += form[i];
            continue;
        }
        size_t j = i + 1;
        if (form[j] == '%') {
            out += '%';
            i = j;
            continue;
        }
        if (form[j] == 's') {
            if (word != words.end()) out += *word++;
            i = j;
            continue;
        }
        // The flags, the width and the places, each read and checked; then the conversion.
        std::string flags;
        while (j < form.size() && std::strchr("-+ #0", form[j]) && flags.size() < 5) flags += form[j++];
        long width = -1, places = -1;
        const auto count = [&](long& n) {
            if (j < form.size() && form[j] == '*') {
                n = star != stars.end() ? *star++ : 0;
                ++j;
                return;
            }
            bool any = false;
            long v = 0;
            while (j < form.size() && form[j] >= '0' && form[j] <= '9') {
                v = std::min<long>(v * 10 + (form[j++] - '0'), 999);
                any = true;
            }
            if (any) n = v;
        };
        const bool starredWidth = j < form.size() && form[j] == '*';
        count(width);
        if (starredWidth && width < 0) {
            flags += '-';
            width = -width;
        } else if (!starredWidth && width < 0) {
            width = 0;
        }
        bool hasPlaces = false;
        if (j < form.size() && form[j] == '.') {
            ++j;
            places = 0;
            count(places);
            hasPlaces = places >= 0;
        }
        const char kind = j < form.size() ? form[j] : '\0';
        if (!std::strchr("diuf", kind) || kind == '\0') {
            out += form[i];
            continue;
        }
        i = j;
        if (valued) continue;
        valued = true;
        std::string spec = "%" + flags + std::to_string(std::min<long>(width, 99));
        if (hasPlaces) spec += "." + std::to_string(std::min<long>(places, 99));
        char text[256];
        if (kind == 'f') {
            std::snprintf(text, sizeof text, (spec + "f").c_str(), value);
        } else {
            const double clamped = value == value ? std::max(-9.2e18, std::min(9.2e18, value)) : 0.0;
            const long long whole = (long long)clamped;
            if (kind == 'u') std::snprintf(text, sizeof text, (spec + "llu").c_str(), (unsigned long long)whole);
            else std::snprintf(text, sizeof text, (spec + "lld").c_str(), whole);
        }
        out += text;
    }
    return out;
}

Rect Rect::clipped(const Rect& o) const {
    Rect r{std::max(left, o.left), std::max(top, o.top), std::min(right, o.right), std::min(bottom, o.bottom)};
    if (r.empty()) return {};
    return r;
}

namespace {

void walk(const Bytes& file, size_t pos, size_t end, std::vector<Chunk>& out, std::shared_ptr<const Bytes>& whole) {
    while (pos + 8 <= end) {
        const uint8_t* head = &file[pos];
        const size_t size = be32(head + 4);
        const size_t body = pos + 8;
        if (body + size > end) throw Error("chunk file is cut short");
        if (std::memcmp(head, "DATA", 4) == 0 || std::memcmp(head, "FORM", 4) == 0) {
            if (size < 4) throw Error("chunk file has an empty form");
            walk(file, body + 4, body + size, out, whole);
        } else {
            Chunk chunk;
            chunk.tag.assign(reinterpret_cast<const char*>(head), 4);
            while (!chunk.tag.empty() && (chunk.tag.back() == ' ' || chunk.tag.back() == '\0')) chunk.tag.pop_back();
            chunk.data.assign(file.begin() + body, file.begin() + body + size);
            // (A record's chunk keeps the file it lies in: see Chunk::file.)
            if (chunk.tag == "ACT") {
                if (!whole) whole = std::make_shared<const Bytes>(file);
                chunk.file = whole;
                chunk.at = body;
            }
            out.push_back(std::move(chunk));
        }
        pos = body + size + (size & 1);
    }
}

}  // namespace

std::vector<Chunk> parseChunks(const Bytes& file) {
    std::vector<Chunk> out;
    std::shared_ptr<const Bytes> whole;
    walk(file, 0, file.size(), out, whole);
    return out;
}

void In::need(size_t n) {
    if (pos_ <= limit_ && n <= limit_ - pos_) return;
    // (Past the file's end: leftover memory, see readOn.)
    if (leftover_ && !padded_) {
        padded_ = std::make_shared<Bytes>(p_, p_ + limit_);
        padded_->resize(limit_ + kLeftoverSpan, kLeftoverByte);
        p_ = padded_->data();
        limit_ = padded_->size();
        if (pos_ <= limit_ && n <= limit_ - pos_) return;
    }
    throw Error("record is shorter than its layout");
}

void In::seek(size_t pos) {
    if (pos > limit_) throw Error("record is shorter than its layout");
    pos_ = pos;
}

#ifdef KROL_TEST_TOOLS
Rect In::rect(const At& at) {
    Rect r;
    r.left = s32(at);
    r.top = s32(at);
    r.right = s32(at);
    r.bottom = s32(at);
#else
Rect In::rect() {
    Rect r;
    r.left = s32();
    r.top = s32();
    r.right = s32();
    r.bottom = s32();
#endif
    if (!rectsAsWritten && r.right > r.left && r.bottom > r.top) {
        ++r.right;
        ++r.bottom;
    }
    return r;
}

#ifdef KROL_TEST_TOOLS
Rect In::rect16(const At& at) {
    Rect r;
    r.left = s16(at);
    r.top = s16(at);
    r.right = s16(at);
    r.bottom = s16(at);
#else
Rect In::rect16() {
    Rect r;
    r.left = s16();
    r.top = s16();
    r.right = s16();
    r.bottom = s16();
#endif
    if (r.right > r.left && r.bottom > r.top) {
        ++r.right;
        ++r.bottom;
    }
    return r;
}

#ifdef KROL_TEST_TOOLS
std::string In::name(size_t n, const std::source_location& at) {
#else
std::string In::name(size_t n) {
#endif
    if (n == 0) n = units.name;
    need(n);
    std::string s = fieldText(p_ + pos_, n);
    pos_ += n;
#ifdef KROL_TEST_TOOLS
    testhooks::nameAt(s, at);
#endif
    return s;
}

std::string In::pieces(size_t n) {
    need(n);
    std::string out;
    for (size_t i = 0; i < n; ++i) {
        const char c = char(p_[pos_ + i]);
        if (c != '\0') out.push_back(c);
    }
    pos_ += n;
    while (!out.empty() && out.back() == ' ') out.pop_back();
#ifdef KROL_TEST_TOOLS
    testhooks::field(out);
#endif
    return out;
}

}  // namespace krol::game
