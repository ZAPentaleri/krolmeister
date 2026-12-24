// Part of the Krolmeister Project (2019-2026).

// (Test tools only: built when KROL_TEST_TOOLS is defined, never into a client.) Values written one after another into
// bytes and read back in the same order, for the checkpoints of replays (checkpoints.h).
#pragma once

#ifdef KROL_TEST_TOOLS

#include <cstdint>
#include <cstring>
#include <string>

#include "../base/bytes.h"

namespace krol::testaids {

// Bytes put one after another, and read back in the same order.
struct ByteWriter {
    Bytes out;
    void u8(uint8_t v) { out.push_back(v); }
    void u32(uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
    }
    void u64(uint64_t v) {
        for (int i = 0; i < 8; ++i) out.push_back(uint8_t(v >> (8 * i)));
    }
    void i64(int64_t v) { u64(uint64_t(v)); }
    void f64(double v) {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        u64(bits);
    }
    void f32(float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        u32(bits);
    }
    void text(const std::string& s) {
        u64(s.size());
        out.insert(out.end(), s.begin(), s.end());
    }
    void bytes(const void* p, size_t n) {
        u64(n);
        out.insert(out.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
    }
};

struct ByteReader {
    const Bytes& in;
    size_t at = 0;
    explicit ByteReader(const Bytes& b) : in(b) {}
    void need(size_t n) const {
        if (at + n > in.size()) throw Error("a checkpoint ends too soon");
    }
    uint8_t u8() {
        need(1);
        return in[at++];
    }
    uint32_t u32() {
        need(4);
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= uint32_t(in[at++]) << (8 * i);
        return v;
    }
    uint64_t u64() {
        need(8);
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= uint64_t(in[at++]) << (8 * i);
        return v;
    }
    int64_t i64() { return int64_t(u64()); }
    double f64() {
        const uint64_t bits = u64();
        double v = 0;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }
    float f32() {
        const uint32_t bits = u32();
        float v = 0;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }
    std::string text() {
        const size_t n = size_t(u64());
        need(n);
        std::string s(reinterpret_cast<const char*>(in.data()) + at, n);
        at += n;
        return s;
    }
    Bytes bytes() {
        const size_t n = size_t(u64());
        need(n);
        Bytes b(in.begin() + ptrdiff_t(at), in.begin() + ptrdiff_t(at + n));
        at += n;
        return b;
    }
};

}  // namespace krol::testaids

#endif
