// Part of the Krolmeister Project (2019-2026).

// File access through POSIX descriptors. A port to a platform without them
// supplies its own Reader in place of this file. (Windows: platform_windows.cpp.
// Both are always built; each is empty on the other's platform.)
#ifndef _WIN32
#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../archive/package.h"

namespace krol {

namespace {

class FdReader final : public Reader {
public:
    FdReader(int fd, bool owned) : fd_(fd), owned_(owned) {
        struct stat st {};
        if (fstat(fd_, &st) != 0) throw Error(std::string("cannot inspect file: ") + std::strerror(errno));
        size_ = uint64_t(st.st_size);
    }
    ~FdReader() override {
        if (owned_) close(fd_);
    }
    uint64_t size() const override { return size_; }
    void readAt(uint64_t offset, void* dst, size_t n) const override {
        auto* out = static_cast<uint8_t*>(dst);
        while (n > 0) {
#ifdef __EMSCRIPTEN__
            const ssize_t got = pread(fd_, out, n, off_t(offset));  // its file offsets are 64 bits wide already
#else
            const ssize_t got = pread64(fd_, out, n, off64_t(offset));
#endif
            if (got < 0) {
                if (errno == EINTR) continue;
                throw Error(std::string("read failed: ") + std::strerror(errno));
            }
            if (got == 0) throw Error("read past the end of the file");
            out += got;
            offset += uint64_t(got);
            n -= size_t(got);
        }
    }

private:
    int fd_;
    bool owned_;
    uint64_t size_ = 0;
};

}  // namespace

ReaderPtr openFileDescriptor(int fd, bool closeWhenDone) {
    return std::make_shared<FdReader>(fd, closeWhenDone);
}

ReaderPtr openFile(const std::string& path) {
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) throw Error("cannot open " + path + ": " + std::strerror(errno));
    return std::make_shared<FdReader>(fd, true);
}

}  // namespace krol

#endif  // _WIN32
