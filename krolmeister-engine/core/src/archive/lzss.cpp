// Part of the Krolmeister Project (2019-2026).

#include "lzss.h"

namespace krol {

Bytes lzssDecode(const uint8_t* src, size_t srcSize, size_t outSize) {
    // Okumura LZSS: 4096-byte window primed with spaces, writing from 4078,
    // matches of 3 to 18 bytes. Every source byte has its position in the
    // stream (mod 256) added to it and must have that removed first.
    uint8_t window[4096];
    for (uint8_t& b : window) b = ' ';
    unsigned w = 4078;
    Bytes out;
    out.reserve(outSize ? outSize : srcSize * 2);
    size_t i = 0;
    unsigned flags = 0;
    auto next = [&]() -> uint8_t {
        const uint8_t b = uint8_t(src[i] - uint8_t(i));
        ++i;
        return b;
    };
    const bool bounded = outSize != 0;
    while (!bounded || out.size() < outSize) {
        flags >>= 1;
        if (!(flags & 0x100)) {
            if (i >= srcSize) break;
            flags = next() | 0xFF00;
        }
        if (flags & 1) {
            if (i >= srcSize) break;
            const uint8_t c = next();
            out.push_back(c);
            window[w] = c;
            w = (w + 1) & 4095;
        } else {
            if (i + 1 >= srcSize) break;
            const unsigned lo = next();
            const unsigned hi = next();
            const unsigned pos = lo | ((hi & 0xF0) << 4);
            const unsigned len = (hi & 0x0F) + 3;
            for (unsigned k = 0; k < len; ++k) {
                const uint8_t c = window[(pos + k) & 4095];
                out.push_back(c);
                window[w] = c;
                w = (w + 1) & 4095;
            }
        }
    }
    if (bounded) {
        if (out.size() < outSize) throw Error("compressed data ended early");
        out.resize(outSize);
    }
    return out;
}

}  // namespace krol
