// Part of the Krolmeister Project (2019-2026).
// SHA-256 (FIPS 180-4) of a run of bytes.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace krol {

using Sha256Digest = std::array<uint8_t, 32>;

Sha256Digest sha256(const uint8_t* data, size_t size);

// The first `bytes` bytes of a digest as lower-case hexadecimal.
std::string hexDigest(const Sha256Digest& digest, size_t bytes = 32);

}  // namespace krol
