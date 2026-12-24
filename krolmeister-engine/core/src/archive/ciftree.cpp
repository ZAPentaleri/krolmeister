// Part of the Krolmeister Project (2019-2026).

#include "ciftree.h"

#include <cstring>

#include "lzss.h"

namespace krol {

namespace {

constexpr size_t kHashedInfoOffset = 0x20 + 1024 * 2;
constexpr size_t kInfoSize = 94;
constexpr size_t kNameSize = 33;
constexpr uint8_t kFlatMagic[28] = {'C', 'I', 'F', ' ', 'F', 'I', 'L', 'E', ' ', 'H', 'e', 'r', 'I', 'n',
                                    't', 'e', 'r', 'a', 'c', 't', 'i', 'v', 'e', 0, 3, 0, 0, 0};
constexpr size_t kCifHeaderSize = 48;

// The part of an info record after the name and tree bookkeeping:
// two rectangles, then width, pitch, height, depth, compression flag.
void readImageInfo(const uint8_t* p, CifEntry& e) {
    for (int i = 0; i < 4; ++i) {
        e.sourceRect[i] = int32_t(le32(p + i * 4));
        e.destRect[i] = int32_t(le32(p + 16 + i * 4));
    }
    e.width = le16(p + 32);
    e.pitch = le16(p + 34);
    e.height = le16(p + 36);
    e.depth = p[38];
}

}  // namespace

CifTree::CifTree(ReaderPtr file) : file_(std::move(file)) {
    uint8_t magic[28];
    if (file_->size() < sizeof(magic)) throw Error("archive is too small");
    file_->readAt(0, magic, sizeof(magic));
    if (std::memcmp(magic, "CIF TREE", 8) == 0) {
        versionMinor_ = le16(magic + 0x1A);
        if (versionMinor_ >= 1 && file_->size() >= 0x20) {
            uint8_t word[2];
            file_->readAt(0x1E, word, 2);
            flags_ = le16(word);
        }
        parseHashed();
    } else if (std::memcmp(magic, kFlatMagic, sizeof(kFlatMagic)) == 0) {
        flat_ = true;
        versionMinor_ = 0;
        parseFlat();
    } else {
        throw Error("not a CIF tree");
    }
}

void CifTree::parseHashed() {
    uint8_t head[4];
    file_->readAt(0x1C, head, 4);
    const size_t count = le16(head);
    if (versionMinor_ == 0) {
        // Version 2.0 (game 1): no flags word after the count, 9-byte
        // names, and 38-byte records without the two rectangles.
        constexpr size_t kNoRectsInfoOffset = 0x1E + 1024 * 2;
        constexpr size_t kNoRectsInfoSize = 38;
        constexpr size_t kNoRectsNameSize = 9;
        const Bytes noRects = file_->read(kNoRectsInfoOffset, count * kNoRectsInfoSize);
        entries_.reserve(count);
        for (size_t n = 0; n < count; ++n) {
            const uint8_t* rec = &noRects[n * kNoRectsInfoSize];
            CifEntry e;
            e.name = fieldText(rec, kNoRectsNameSize);
            e.width = le16(rec + 11);
            e.pitch = le16(rec + 13);
            e.height = le16(rec + 15);
            e.depth = rec[17];
            e.offset = le32(rec + 19);
            e.size = le32(rec + 23);
            e.storedSize = le32(rec + 31);
            e.type = rec[35];
            e.compressed = e.storedSize != 0;
            if (e.offset + e.storedSize > file_->size()) throw Error("archive entry lies outside the file: " + e.name);
            entries_.push_back(std::move(e));
        }
        return;
    }
    if (versionMinor_ == 1 && count > 0 && file_->size() >= kHashedInfoOffset + kInfoSize) {
        // Version 2.1 of the second game: 70-byte entries, a 9-byte name and the 61-byte tail, every entry in the
        // rects-first field order (index, source rect, dest rect, width, pitch, height, depth, compression, offset, size,
        // size-2, stored, type, next). Told, as the packager tells it, by the first entry's rects-first offset being
        // where the payloads would begin after 70-byte entries while neither reading of a 94-byte entry fits.
        constexpr size_t kNarrowSize = 70;
        constexpr size_t kNarrowName = 9;
        uint8_t first[kInfoSize];
        file_->readAt(kHashedInfoOffset, first, kInfoSize);
        const bool wide = le32(first + kNameSize + 2) == kHashedInfoOffset + count * kInfoSize ||
                          le32(first + kNameSize + 42) == kHashedInfoOffset + count * kInfoSize;
        if (!wide && le32(first + kNarrowName + 42) == kHashedInfoOffset + count * kNarrowSize) {
            const Bytes narrow = file_->read(kHashedInfoOffset, count * kNarrowSize);
            entries_.reserve(count);
            for (size_t n = 0; n < count; ++n) {
                const uint8_t* rec = &narrow[n * kNarrowSize];
                CifEntry e;
                e.name = fieldText(rec, kNarrowName);
                readImageInfo(rec + kNarrowName + 2, e);
                e.offset = le32(rec + kNarrowName + 42);
                e.size = le32(rec + kNarrowName + 46);
                e.storedSize = le32(rec + kNarrowName + 54);
                e.type = rec[kNarrowName + 58];
                e.compressed = e.storedSize != 0;
                if (e.offset + e.storedSize > file_->size()) throw Error("archive entry lies outside the file: " + e.name);
                entries_.push_back(std::move(e));
            }
            return;
        }
    }
    const Bytes table = file_->read(kHashedInfoOffset, count * kInfoSize);
    entries_.reserve(count);
    // Some versionMinor=1 archives (nd03–nd05) use the rects-first field positions: the image section
    // begins straight after the index (rec[35]), so width, pitch, height and depth sit at
    // rec[67..73]; offset, size and stored follow at 75, 79 and 87, and the type byte follows
    // stored rather than sitting last. Other versionMinor=1
    // archives (nd06+) use the standard positions. An entry whose standard offset field at
    // rec[35..38] is zero (outside the data section that follows the table) uses the rects-first fields.
    const bool mayHaveRectsFirst = versionMinor_ == 1;
    for (size_t n = 0; n < count; ++n) {
        const uint8_t* rec = &table[n * kInfoSize];
        CifEntry e;
        e.name = fieldText(rec, kNameSize);
        const bool rectsFirst = mayHaveRectsFirst && (le32(rec + 35) == 0);
        if (rectsFirst) {
            // (The rects-first field order, as the 70-byte entries have it and as the packager reads it: the two rectangles
            // straight after the index, then width, pitch, height and depth, the compression byte, and the offset.)
            e.offset = le32(rec + 75);
            readImageInfo(rec + kNameSize + 2, e);
            e.size = le32(rec + 79);
            e.storedSize = le32(rec + 87);
            e.type = rec[91];
        } else {
            e.offset = le32(rec + kNameSize + 2);
            readImageInfo(rec + kNameSize + 8, e);
            e.size = le32(rec + 81);
            e.storedSize = le32(rec + 89);
            e.type = rec[93];
        }
        // Every non-empty payload in these trees is LZSS-compressed; the
        // stored compression flag is not reliable.
        e.compressed = e.storedSize != 0;
        if (e.offset + e.storedSize > file_->size()) throw Error("archive entry lies outside the file: " + e.name);
        entries_.push_back(std::move(e));
    }
}

void CifTree::parseFlat() {
    const uint64_t total = file_->size();
    uint8_t tail[4];
    file_->readAt(total - 4, tail, 4);
    const uint64_t tableSize = uint64_t(le32(tail)) - 4;
    if (tableSize + 8 + sizeof(kFlatMagic) > total) throw Error("archive index is larger than the file");
    const uint64_t countOffset = total - 4 - tableSize - 4;
    file_->readAt(countOffset, tail, 4);
    const uint64_t count = le32(tail);
    if (count == 0 || tableSize % count != 0) throw Error("archive index is damaged");
    const size_t rowSize = static_cast<size_t>(tableSize / count);
    if (rowSize < 5) throw Error("archive index is damaged");
    const size_t nameSize = rowSize - 4;
    const Bytes table = file_->read(countOffset + 4, static_cast<size_t>(tableSize));
    entries_.reserve(static_cast<size_t>(count));
    for (size_t n = 0; n < count; ++n) {
        const uint8_t* row = &table[n * rowSize];
        const uint64_t at = le32(row + nameSize);
        uint8_t head[kCifHeaderSize];
        if (at + kCifHeaderSize > countOffset) throw Error("archive entry lies outside the file");
        file_->readAt(at, head, sizeof(head));
        if (std::memcmp(head, kFlatMagic, sizeof(kFlatMagic)) != 0) throw Error("archive entry has no CIF header");
        CifEntry e;
        e.name = fieldText(row, nameSize);
        e.type = le32(head + 28);
        e.width = le32(head + 32);
        e.height = le32(head + 36);
        e.size = e.storedSize = le32(head + 44);
        e.offset = at + kCifHeaderSize;
        e.flat = true;
        if (e.offset + e.size > countOffset) throw Error("archive entry lies outside the file: " + e.name);
        entries_.push_back(std::move(e));
    }
}

const CifEntry* CifTree::find(const std::string& name) const {
    const std::string key = lowerAscii(name);
    for (const CifEntry& e : entries_) {
        if (lowerAscii(e.name) == key) return &e;
    }
    return nullptr;
}

Bytes CifTree::load(const CifEntry& entry) const {
    Bytes stored = file_->read(entry.offset, entry.storedSize);
    if (!entry.compressed) return stored;
    return lzssDecode(stored.data(), stored.size(), entry.size);
}

CifFile loadCifFile(const Reader& file, const std::string& name) {
    CifFile out;
    out.entry.name = name;
    const Bytes all = file.readAll();
    if (all.size() >= kCifHeaderSize && std::memcmp(all.data(), kFlatMagic, sizeof(kFlatMagic)) == 0) {
        out.entry.type = le32(&all[28]);
        out.entry.flat = true;
        out.entry.width = le32(&all[32]);
        out.entry.height = le32(&all[36]);
        out.entry.size = out.entry.storedSize = le32(&all[44]);
        if (uint64_t(out.entry.size) > all.size() - kCifHeaderSize) throw Error("CIF file is shorter than its header says");
        out.data.assign(all.begin() + kCifHeaderSize, all.begin() + kCifHeaderSize + out.entry.size);
        return out;
    }
    // Version 2: 0x1C bytes of magic and version, then the image info, sizes and type.
    const size_t dataOffset = 0x1C + 53;
    if (all.size() < dataOffset || std::memcmp(all.data(), "CIF FILE", 8) != 0) throw Error("not a CIF file");
    readImageInfo(&all[0x1C], out.entry);
    out.entry.size = le32(&all[0x1C + 40]);
    out.entry.storedSize = le32(&all[0x1C + 48]);
    out.entry.type = all[0x1C + 52];
    if (uint64_t(out.entry.storedSize) > all.size() - dataOffset) throw Error("CIF file is shorter than its header says");
    out.entry.compressed = out.entry.storedSize != 0;
    out.data = lzssDecode(&all[dataOffset], out.entry.storedSize, out.entry.size);
    return out;
}

}  // namespace krol
