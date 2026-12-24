// Part of the Krolmeister Project (2019-2026).

#include "bytes.h"

#include <cstring>

#include "../testaids/testhooks.h"

namespace krol {

Bytes Reader::read(uint64_t offset, size_t n) const {
    if (offset > size() || n > size() - offset) throw Error("read past the end of a file");
    Bytes out(n);
    if (n) readAt(offset, out.data(), n);
    return out;
}

Bytes Reader::readAll() const {
    return read(0, static_cast<size_t>(size()));
}

namespace {

class SliceReader final : public Reader {
public:
    SliceReader(ReaderPtr parent, uint64_t offset, uint64_t length)
        : parent_(std::move(parent)), offset_(offset), length_(length) {}
    uint64_t size() const override { return length_; }
    void readAt(uint64_t offset, void* dst, size_t n) const override {
        if (offset > length_ || n > length_ - offset) throw Error("read past the end of a slice");
        parent_->readAt(offset_ + offset, dst, n);
    }

private:
    ReaderPtr parent_;
    uint64_t offset_;
    uint64_t length_;
};

class MemoryReader final : public Reader {
public:
    explicit MemoryReader(Bytes data) : data_(std::move(data)) {}
    uint64_t size() const override { return data_.size(); }
    void readAt(uint64_t offset, void* dst, size_t n) const override {
        if (offset > data_.size() || n > data_.size() - offset) throw Error("read past the end of a buffer");
        std::memcpy(dst, data_.data() + offset, n);
    }

private:
    Bytes data_;
};

}  // namespace

ReaderPtr slice(ReaderPtr parent, uint64_t offset, uint64_t length) {
    if (offset > parent->size() || length > parent->size() - offset) throw Error("slice lies outside its parent");
    return std::make_shared<SliceReader>(std::move(parent), offset, length);
}

ReaderPtr memoryReader(Bytes data) {
    return std::make_shared<MemoryReader>(std::move(data));
}

std::string fieldText(const uint8_t* p, size_t n) {
    size_t len = 0;
    while (len < n && p[len]) ++len;
#ifdef KROL_TEST_TOOLS
    testhooks::field(std::string(reinterpret_cast<const char*>(p), len));
#endif
    return std::string(reinterpret_cast<const char*>(p), len);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return s;
}

}  // namespace krol
