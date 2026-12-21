// Part of the Krolmeister Project (2019-2026).

// Random-access byte sources. The core reads everything through Reader so
// that the platform decides where bytes come from (see DD-006).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace krol {

class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

using Bytes = std::vector<uint8_t>;

class Reader {
public:
    virtual ~Reader() = default;
    virtual uint64_t size() const = 0;
    // Reads exactly n bytes at offset, or throws Error.
    virtual void readAt(uint64_t offset, void* dst, size_t n) const = 0;

    Bytes read(uint64_t offset, size_t n) const;
    Bytes readAll() const;
};

using ReaderPtr = std::shared_ptr<const Reader>;

// A window onto another reader.
ReaderPtr slice(ReaderPtr parent, uint64_t offset, uint64_t length);
ReaderPtr memoryReader(Bytes data);

// Fixed-width little-endian and big-endian field access. Sizes are explicit
// so nothing depends on the width of size_t or a pointer (DD-005).
inline uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t le32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint64_t le64(const uint8_t* p) { return uint64_t(le32(p)) | (uint64_t(le32(p + 4)) << 32); }
inline uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// Text of a fixed-size field up to its first NUL.
std::string fieldText(const uint8_t* p, size_t n);
std::string lowerAscii(std::string s);

}  // namespace krol
