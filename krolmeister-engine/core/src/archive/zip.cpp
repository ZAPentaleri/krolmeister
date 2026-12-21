// Part of the Krolmeister Project (2019-2026).

#include "zip.h"

#include <algorithm>

namespace krol {

namespace {

constexpr uint32_t kEndSig = 0x06054b50;
constexpr uint32_t kEnd64LocatorSig = 0x07064b50;
constexpr uint32_t kEnd64Sig = 0x06064b50;
constexpr uint32_t kCentralSig = 0x02014b50;
constexpr uint32_t kLocalSig = 0x04034b50;

}  // namespace

ZipArchive::ZipArchive(ReaderPtr file) : file_(std::move(file)) {
    const uint64_t total = file_->size();
    if (total < 22) throw Error("package is too small to be a ZIP file");

    // The end record sits in the last 22 bytes plus an optional comment.
    const size_t tailSize = static_cast<size_t>(std::min<uint64_t>(total, 22 + 65535));
    const Bytes tail = file_->read(total - tailSize, tailSize);
    size_t end = tailSize;
    for (size_t i = tailSize - 22 + 1; i-- > 0;) {
        if (le32(&tail[i]) == kEndSig) {
            end = i;
            break;
        }
    }
    if (end == tailSize) throw Error("package has no ZIP end record");

    uint64_t count = le16(&tail[end + 10]);
    uint64_t dirSize = le32(&tail[end + 12]);
    uint64_t dirOffset = le32(&tail[end + 16]);
    if (count == 0xFFFF || dirSize == 0xFFFFFFFFu || dirOffset == 0xFFFFFFFFu) {
        if (end < 20 || le32(&tail[end - 20]) != kEnd64LocatorSig) throw Error("package is missing its ZIP64 locator");
        const uint64_t end64 = le64(&tail[end - 20 + 8]);
        const Bytes rec = file_->read(end64, 56);
        if (le32(rec.data()) != kEnd64Sig) throw Error("package has a bad ZIP64 end record");
        count = le64(&rec[32]);
        dirSize = le64(&rec[40]);
        dirOffset = le64(&rec[48]);
    }
    if (dirOffset > total || dirSize > total - dirOffset) throw Error("package directory lies outside the file");

    const Bytes dir = file_->read(dirOffset, static_cast<size_t>(dirSize));
    size_t pos = 0;
    members_.reserve(static_cast<size_t>(count));
    for (uint64_t n = 0; n < count; ++n) {
        if (pos + 46 > dir.size() || le32(&dir[pos]) != kCentralSig) throw Error("package directory is damaged");
        const uint16_t method = le16(&dir[pos + 10]);
        const size_t nameLen = le16(&dir[pos + 28]);
        const size_t extraLen = le16(&dir[pos + 30]);
        const size_t commentLen = le16(&dir[pos + 32]);
        if (pos + 46 + nameLen + extraLen + commentLen > dir.size()) throw Error("package directory is damaged");

        Member m;
        m.path.assign(reinterpret_cast<const char*>(&dir[pos + 46]), nameLen);
        m.crc32 = le32(&dir[pos + 16]);
        uint64_t stored = le32(&dir[pos + 20]);
        m.size = le32(&dir[pos + 24]);
        m.headerOffset = le32(&dir[pos + 42]);

        // ZIP64 extra field: holds, in this order, whichever of the three
        // values overflowed 32 bits.
        size_t e = pos + 46 + nameLen;
        const size_t extraEnd = e + extraLen;
        while (e + 4 <= extraEnd) {
            const uint16_t id = le16(&dir[e]);
            const size_t len = le16(&dir[e + 2]);
            size_t f = e + 4;
            if (id == 0x0001) {
                if (m.size == 0xFFFFFFFFu && f + 8 <= extraEnd) { m.size = le64(&dir[f]); f += 8; }
                if (stored == 0xFFFFFFFFu && f + 8 <= extraEnd) { stored = le64(&dir[f]); f += 8; }
                if (m.headerOffset == 0xFFFFFFFFu && f + 8 <= extraEnd) { m.headerOffset = le64(&dir[f]); }
            }
            e += 4 + len;
        }
        pos += 46 + nameLen + extraLen + commentLen;

        if (!m.path.empty() && m.path.back() == '/') continue;  // folder entry
        if (method != 0 || stored != m.size) throw Error("package member is compressed: " + m.path);
        index_[lowerAscii(m.path)] = members_.size();
        members_.push_back(std::move(m));
    }
}

const ZipArchive::Member* ZipArchive::find(const std::string& path) const {
    auto it = index_.find(lowerAscii(path));
    return it == index_.end() ? nullptr : &members_[it->second];
}

ReaderPtr ZipArchive::open(const Member& member) const {
    uint8_t head[30];
    file_->readAt(member.headerOffset, head, sizeof(head));
    if (le32(head) != kLocalSig) throw Error("package member header is damaged: " + member.path);
    const uint64_t data = member.headerOffset + 30 + le16(head + 26) + le16(head + 28);
    return slice(file_, data, member.size);
}

ReaderPtr ZipArchive::open(const std::string& path) const {
    const Member* m = find(path);
    if (!m) throw Error("package has no file " + path);
    return open(*m);
}

}  // namespace krol
