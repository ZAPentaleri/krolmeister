// Part of the Krolmeister Project (2019-2026).

// What the command-line test tools share: a file's extension, a look at its first bytes, and a whole file read.
#pragma once

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "base/bytes.h"

namespace krol::tools {

// A path's extension, in lower case ("" for none).
inline std::string extension(const std::string& path) {
    const size_t dot = path.rfind('.');
    return dot == std::string::npos ? "" : lowerAscii(path.substr(dot + 1));
}

// Whether the bytes begin with the n bytes of magic.
inline bool startsWith(const Bytes& d, const char* magic, size_t n) {
    return d.size() >= n && std::memcmp(d.data(), magic, n) == 0;
}

// A whole file's bytes as text; throws Error when it cannot be opened.
inline std::string readText(const char* path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw Error(std::string("cannot open ") + path);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

}  // namespace krol::tools
