// Part of the Krolmeister Project (2019-2026).

// File access on Windows, in place of platform_posix.cpp. (Both are always built;
// each is empty on the other's platform.) Paths are UTF-8, as everywhere in the
// core, and are opened as Windows' own wide names, so any name a player gives works.
#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// (The C runtime's descriptor calls, by their own header.)
#include <corecrt_io.h>

#include <string>

#include "../archive/package.h"

namespace krol {

namespace {

std::wstring wide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), out.data(), n);
    return out;
}

std::string lastError() {
    char* text = nullptr;
    const DWORD code = GetLastError();
    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   code, 0, reinterpret_cast<char*>(&text), 0, nullptr);
    std::string out = text ? text : ("error " + std::to_string(code));
    if (text) LocalFree(text);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == '.')) out.pop_back();
    return out;
}

// (A read names its own place in the file, so readers on several threads do not disturb one another.)
class HandleReader final : public Reader {
public:
    HandleReader(HANDLE handle, bool owned) : handle_(handle), owned_(owned) {
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(handle_, &size)) throw Error("cannot inspect file: " + lastError());
        size_ = uint64_t(size.QuadPart);
    }
    ~HandleReader() override {
        if (owned_) CloseHandle(handle_);
    }
    uint64_t size() const override { return size_; }
    void readAt(uint64_t offset, void* dst, size_t n) const override {
        auto* out = static_cast<uint8_t*>(dst);
        while (n > 0) {
            OVERLAPPED at{};
            at.Offset = DWORD(offset & 0xFFFFFFFFu);
            at.OffsetHigh = DWORD(offset >> 32);
            const DWORD want = DWORD(n > 0x40000000u ? 0x40000000u : n);
            DWORD got = 0;
            if (!ReadFile(handle_, out, want, &got, &at)) {
                if (GetLastError() == ERROR_HANDLE_EOF) throw Error("read past the end of the file");
                throw Error("read failed: " + lastError());
            }
            if (got == 0) throw Error("read past the end of the file");
            out += got;
            offset += got;
            n -= got;
        }
    }

private:
    HANDLE handle_;
    bool owned_;
    uint64_t size_ = 0;
};

}  // namespace

ReaderPtr openFileDescriptor(int fd, bool closeWhenDone) {
    // (A C runtime descriptor: read through its Windows handle. Closing it, if asked, closes the descriptor.)
    const HANDLE handle = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
    if (handle == INVALID_HANDLE_VALUE) throw Error("not an open file");
    auto reader = std::make_shared<HandleReader>(handle, false);
    if (!closeWhenDone) return reader;
    struct Closing final : Reader {
        std::shared_ptr<HandleReader> inner;
        int fd;
        ~Closing() override { _close(fd); }
        uint64_t size() const override { return inner->size(); }
        void readAt(uint64_t offset, void* dst, size_t n) const override { inner->readAt(offset, dst, n); }
    };
    auto closing = std::make_shared<Closing>();
    closing->inner = reader;
    closing->fd = fd;
    return closing;
}

ReaderPtr openFile(const std::string& path) {
    const HANDLE handle = CreateFileW(wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw Error("cannot open " + path + ": " + lastError());
    return std::make_shared<HandleReader>(handle, true);
}

}  // namespace krol

#endif  // _WIN32
