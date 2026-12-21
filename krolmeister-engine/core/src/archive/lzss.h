// Part of the Krolmeister Project (2019-2026).

// Decoder for the LZSS variant used by CIF trees, CIF files and AVF video.
#pragma once

#include "../base/bytes.h"

namespace krol {

// Decodes to exactly outSize bytes. With outSize 0, decodes until the source
// runs out (used where the unpacked size is not stored).
Bytes lzssDecode(const uint8_t* src, size_t srcSize, size_t outSize);

}  // namespace krol
