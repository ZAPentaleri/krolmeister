// Part of the Krolmeister Project (2019-2026).

// CIF tree archives and standalone CIF files.
//
// Hashed trees ("CIF TREE ..." versions 2.1 to 2.3): header, a 1024-bucket
// hash table, 94-byte info records, then LZSS-compressed payloads.
// Flat trees ("CIF FILE HerInteractive" version 3): whole CIF files one after
// another, then a name/offset table and its size.
#pragma once

#include "../base/bytes.h"

namespace krol {

enum class CifType : uint32_t {
    Empty = 0,
    Image = 2,
    Script = 3,
    Overlay = 4,  // flat trees: an image, its place on the screen after it; hashed trees: a zero-length marker
    XSheet = 6,
};

struct CifEntry {
    std::string name;
    uint32_t type = 0;
    // Image description. Hashed trees record it here; for flat trees width
    // and height come from the CIF header and depth is 0 (the payload is PNG).
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t pitch = 0;
    uint32_t depth = 0;
    // Hashed trees: where the picture sits in its source image and on screen,
    // as left, top, right, bottom with inclusive right and bottom.
    int32_t sourceRect[4] = {0, 0, 0, 0};
    int32_t destRect[4] = {0, 0, 0, 0};
    uint64_t offset = 0;      // of the stored payload within the tree
    uint32_t storedSize = 0;
    uint32_t size = 0;        // unpacked
    bool compressed = false;
    bool flat = false;        // from a flat tree or a version 3 standalone file
};

class CifTree {
public:
    explicit CifTree(ReaderPtr file);

    bool flat() const { return flat_; }
    uint16_t versionMinor() const { return versionMinor_; }
    // Hashed trees from version 2.1: the header's word after the count (0 otherwise). The conversation cel trees of
    // games 3 to 9 keep their drawing in it: low byte the kind (2 drawn at the cel's own rects), high byte the copy
    // (1 keyed, 2 opaque), as game 3 uses them.
    uint16_t flags() const { return flags_; }
    const std::vector<CifEntry>& entries() const { return entries_; }
    const CifEntry* find(const std::string& name) const;  // ignores ASCII case
    Bytes load(const CifEntry& entry) const;              // unpacked payload

private:
    void parseHashed();
    void parseFlat();

    ReaderPtr file_;
    bool flat_ = false;
    uint16_t versionMinor_ = 0;
    uint16_t flags_ = 0;
    std::vector<CifEntry> entries_;
};

// A standalone .cif file, which holds one entry.
struct CifFile {
    CifEntry entry;
    Bytes data;
};
CifFile loadCifFile(const Reader& file, const std::string& name);

}  // namespace krol
