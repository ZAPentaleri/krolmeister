// Part of the Krolmeister Project (2019-2026).
// The compiled scripts of a package checked against the fingerprints of the released games' scripts (see
// script_check.h).
#include "script_check.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <set>

#include "../archive/ciftree.h"
#include "../base/sha256.h"

namespace krol::lua {

// (The list, sorted, kFingerprintBytes bytes to a fingerprint; made by the build, script_fingerprints.cpp.in.)
extern const unsigned char kScriptFingerprints[];
extern const size_t kScriptFingerprintsSize;

namespace {

constexpr size_t kFingerprintBytes = 16;

bool listed(const Sha256Digest& digest) {
    const size_t count = kScriptFingerprintsSize / kFingerprintBytes;
    size_t low = 0, high = count;
    while (low < high) {
        const size_t mid = low + (high - low) / 2;
        const int order = std::memcmp(kScriptFingerprints + mid * kFingerprintBytes, digest.data(), kFingerprintBytes);
        if (order == 0) return true;
        if (order < 0) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return false;
}

std::string extensionOf(const std::string& path) {
    const size_t dot = path.find_last_of('.'), slash = path.find_last_of('/');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
    std::string out = path.substr(dot + 1);
    for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// A standalone CIF file's entry type, from its header alone; -1 if it is no CIF file.
int standaloneType(const Reader& file) {
    static const char kFlat[] = "CIF FILE HerInteractive\0\3\0\0\0";
    const uint64_t size = file.size();
    if (size >= 48) {
        const Bytes head = file.read(0, 48);
        if (std::memcmp(head.data(), kFlat, sizeof kFlat - 1) == 0) return int(le32(&head[28]));
    }
    if (size >= 0x1C + 53) {
        const Bytes head = file.read(0, 0x1C + 53);
        if (std::memcmp(head.data(), "CIF FILE", 8) == 0) return head[0x1C + 52];
    }
    return -1;
}

}  // namespace

bool recognizedScript(const Bytes& code) {
    if (code.empty() || code[0] != 0x1b) return true;
    return listed(sha256(code.data(), code.size()));
}

std::string ScriptCheck::key() const {
    if (unrecognized.empty()) return "";
    std::string joined;
    for (const std::string& one : unrecognized) joined += one + "\n";
    return hexDigest(sha256(reinterpret_cast<const uint8_t*>(joined.data()), joined.size()), kFingerprintBytes);
}

ScriptCheck checkScripts(GamePackage& package, bool everyEntry) {
    ScriptCheck out;
    std::set<std::string> unknown;
    const auto look = [&](const Bytes& code) {
        if (code.empty() || code[0] != 0x1b) return;
        ++out.compiled;
        const Sha256Digest digest = sha256(code.data(), code.size());
        if (!listed(digest)) unknown.insert(hexDigest(digest, kFingerprintBytes));
    };
    const uint32_t script = uint32_t(CifType::Script);
    for (const std::string& path : package.list("ciftree")) {
        const std::string ending = extensionOf(path);
        try {
            if (ending == "dat" || ending == "cal") {
                const std::shared_ptr<const CifTree> tree = package.tree(path);
                for (const CifEntry& entry : tree->entries()) {
                    if (everyEntry || entry.type == script) look(tree->load(entry));
                }
            } else if (ending == "cif") {
                const ReaderPtr file = package.open(path);
                if (everyEntry || standaloneType(*file) == int(script)) look(loadCifFile(*file, path).data);
            }
        } catch (const std::exception&) {
            // (An archive or file the engine cannot read gives it no script either.)
        }
    }
    if (everyEntry) {
        for (const char* folder : {"font", "art", "iff"}) {
            for (const std::string& path : package.list(folder)) {
                try {
                    look(package.open(path)->readAll());
                } catch (const std::exception&) {
                }
            }
        }
    }
    out.unrecognized.assign(unknown.begin(), unknown.end());
    return out;
}

}  // namespace krol::lua
