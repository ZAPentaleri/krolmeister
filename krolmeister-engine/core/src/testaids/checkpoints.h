// Part of the Krolmeister Project (2019-2026).

// (Test tools only: built when KROL_TEST_TOOLS is defined, never into a client.) Checkpoints of a replay: the whole
// state of a game as it stands at a line of a route, kept in a file of a folder, so that a replay can go on from the
// nearest one before a given line instead of from the start (krolrun's "checkpoints" and "relive FILE from LINE",
// krollua's KROL_CHECKPOINTS and KROL_RESUME; see docs/testing.md). A checkpoint holds what the test tool asked to
// keep, in tagged sections, under a head that names the program that made it, the package and the route: one made by
// another build of the program, from another package or along another route is refused.
#pragma once

#ifdef KROL_TEST_TOOLS

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "../archive/package.h"
#include "../base/bytes.h"
#include "byte_io.h"

#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void* module, char* name, unsigned long size);
#endif

namespace krol::testaids {

inline uint64_t fnv64(const void* p, size_t n, uint64_t h = 1469598103934665603ull) {
    for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const unsigned char*>(p)[i]) * 1099511628211ull;
    return h;
}

// The program running, by its file's bytes: any change to the engine or the tool changes it.
inline uint64_t programId(const char* argv0) {
    std::string path = argv0 ? argv0 : "";
#ifdef _WIN32
    char own[4096];
    const unsigned long n = GetModuleFileNameA(nullptr, own, (unsigned long)sizeof own);
    if (n > 0 && n < sizeof own) path.assign(own, n);
#else
    std::error_code error;
    const auto self = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) path = self.string();
#endif
    std::ifstream f(path, std::ios::binary);
    const Bytes all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return fnv64(all.data(), all.size());
}

// The package, by each member's path, size and checksum.
inline uint64_t packageId(GamePackage& package) {
    uint64_t h = 1469598103934665603ull;
    for (const ZipArchive::Member& m : package.zip().members()) {
        h = fnv64(m.path.data(), m.path.size(), h);
        h = fnv64(&m.size, sizeof m.size, h);
        h = fnv64(&m.crc32, sizeof m.crc32, h);
    }
    return h;
}

// A file's bytes (the route).
inline uint64_t fileId(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    const Bytes all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return fnv64(all.data(), all.size());
}

struct CheckpointHead {
    uint64_t program = 0, package = 0, route = 0;
    uint32_t line = 0;  // the route line the replay goes on with (counted from 1)
};

constexpr char kCheckpointMagic[8] = {'K', 'R', 'O', 'L', 'C', 'K', 'P', 'T'};
constexpr uint32_t kCheckpointVersion = 1;

// The file a checkpoint at a line is kept in.
inline std::string checkpointPath(const std::string& folder, uint32_t line) {
    char name[32];
    std::snprintf(name, sizeof name, "/cp-%08u.krolcp", unsigned(line));
    return folder + name;
}

inline void writeCheckpoint(const std::string& folder, const CheckpointHead& head, const std::map<std::string, Bytes>& sections) {
    std::filesystem::create_directories(folder);
    ByteWriter w;
    w.out.assign(kCheckpointMagic, kCheckpointMagic + 8);
    w.u32(kCheckpointVersion);
    w.u64(head.program);
    w.u64(head.package);
    w.u64(head.route);
    w.u32(head.line);
    w.u32(uint32_t(sections.size()));
    for (const auto& [tag, body] : sections) {
        w.text(tag);
        w.bytes(body.data(), body.size());
    }
    const std::string path = checkpointPath(folder, head.line);
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(w.out.data()), std::streamsize(w.out.size()));
}

inline bool readCheckpoint(const std::string& path, CheckpointHead& head, std::map<std::string, Bytes>& sections) {
    std::ifstream f(path, std::ios::binary);
    const Bytes all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (all.size() < 12 || std::memcmp(all.data(), kCheckpointMagic, 8) != 0) return false;
    ByteReader r(all);
    r.at = 8;
    if (r.u32() != kCheckpointVersion) return false;
    head.program = r.u64();
    head.package = r.u64();
    head.route = r.u64();
    head.line = r.u32();
    const uint32_t n = r.u32();
    for (uint32_t i = 0; i < n; ++i) {
        const std::string tag = r.text();
        sections[tag] = r.bytes();
    }
    return true;
}

// The checkpoint of the folder to go on from for a replay that is to reach `line`: the one at the latest line not past
// it whose head names this program, package and route. False if there is none; `why` then says what was found.
inline bool findCheckpoint(const std::string& folder, const CheckpointHead& want, uint32_t line, std::string& path, std::string& why) {
    std::error_code error;
    uint32_t best = 0;
    size_t stale = 0, later = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        const std::string p = entry.path().string();
        if (entry.path().extension() != ".krolcp") continue;
        std::ifstream f(p, std::ios::binary);
        Bytes head(8 + 4 + 8 * 3 + 4);
        f.read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size()));
        if (!f || std::memcmp(head.data(), kCheckpointMagic, 8) != 0) continue;
        ByteReader r(head);
        r.at = 8;
        if (r.u32() != kCheckpointVersion) {
            ++stale;
            continue;
        }
        const uint64_t program = r.u64(), package = r.u64(), route = r.u64();
        const uint32_t at = r.u32();
        if (program != want.program || package != want.package || route != want.route) {
            ++stale;
            continue;
        }
        if (at > line) {
            ++later;
            continue;
        }
        if (at >= best) {
            best = at;
            path = p;
        }
    }
    if (best > 0) return true;
    why = "no checkpoint at or before line " + std::to_string(line) + " in " + folder + " (" + std::to_string(stale) +
          " made by another program, package or route, refused; " + std::to_string(later) + " later)";
    return false;
}

}  // namespace krol::testaids

#endif
