// Part of the Krolmeister Project (2019-2026).

// The names OTS takes from Google's WOFF2 decoder. Krolmeister reads plain TrueType and OpenType fonts only, so it
// builds OTS without that decoder: a WOFF2 font is never expanded, and is refused.
#ifndef KROL_OTS_WOFF2_STAND_IN_H
#define KROL_OTS_WOFF2_STAND_IN_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace woff2 {

class WOFF2Out {
public:
    virtual ~WOFF2Out() = default;
};

class WOFF2StringOut : public WOFF2Out {
public:
    explicit WOFF2StringOut(std::string*) {}
    void SetMaxSize(size_t) {}
    size_t Size() const { return 0; }
};

inline size_t ComputeWOFF2FinalSize(const uint8_t*, size_t) { return 0; }
inline bool ConvertWOFF2ToTTF(const uint8_t*, size_t, WOFF2Out*) { return false; }

}  // namespace woff2

#endif
