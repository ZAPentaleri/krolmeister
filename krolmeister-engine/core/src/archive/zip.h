// Part of the Krolmeister Project (2019-2026).

// Reader for uncompressed ZIP archives, the container of a game package (DD-009).
#pragma once

#include <map>

#include "../base/bytes.h"

namespace krol {

class ZipArchive {
public:
    struct Member {
        std::string path;  // as stored
        uint64_t size = 0;
        uint32_t crc32 = 0;
        uint64_t headerOffset = 0;
    };

    explicit ZipArchive(ReaderPtr file);

    const std::vector<Member>& members() const { return members_; }
    // Lookup ignores ASCII case. Returns nullptr if there is no such member.
    const Member* find(const std::string& path) const;
    // A reader over the member's bytes inside the package file.
    ReaderPtr open(const Member& member) const;
    ReaderPtr open(const std::string& path) const;

private:
    ReaderPtr file_;
    std::vector<Member> members_;
    std::map<std::string, size_t> index_;  // lower-case path -> members_ index
};

}  // namespace krol
