// Part of the Krolmeister Project (2019-2026).

// Command-line check of the asset pipeline: opens a package and decodes its contents.
//
//   krolassets <package> [--all] [--sample N]
//   krolassets <package> --switches
//
// Without --all it decodes a spread of N items of each kind (default 40). With --switches it prints only the game's
// behavior switches as the engine resolves them (src/base/game_features.h): "feature NAME" and "layout NAME VALUE".
#include <algorithm>
#include <chrono>
#include <sstream>
#include <fstream>
#include "input/touch.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include <optional>
#include <random>
#include <vector>

#include "chunk/exelogic.h"
#include "base/game_features.h"
#include "base/json.h"
#include "media/media.h"
#include "archive/package.h"

#include "tool_common.h"

using namespace krol;
using krol::tools::extension;
using krol::tools::startsWith;

namespace {

struct Tally {
    int tried = 0;
    int failed = 0;
    std::string firstError;
    void fail(const std::string& what) {
        ++failed;
        if (firstError.empty()) firstError = what;
    }
};

// Time spent decoding film frames, for the films' cost a frame: the mean and the slowest, with its film.
struct FrameTimes {
    unsigned long long frames = 0;
    double totalMs = 0, worstMs = 0;
    std::string worstFilm;
    void add(double ms, const std::string& film) {
        ++frames;
        totalMs += ms;
        if (ms > worstMs) {
            worstMs = ms;
            worstFilm = film;
        }
    }
    void print(const char* label) const {
        if (frames == 0) return;
        std::printf("  %-28s %8.2f ms a frame, slowest %.2f ms (%s)\n", label, totalMs / double(frames), worstMs, worstFilm.c_str());
    }
};

double msSince(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

void report(const char* label, const Tally& t, size_t total) {
    std::printf("  %-28s %6d of %6zu decoded, %d failed%s%s\n", label, t.tried - t.failed, total, t.failed,
                t.failed ? "  first: " : "", t.firstError.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: krolassets <package> [--all] [--sample N]\n");
        return 2;
    }
    size_t sample = 40;
    for (int i = 2; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--all")) sample = 0;
        if (!std::strcmp(argv[i], "--sample") && i + 1 < argc) sample = size_t(std::atoi(argv[++i]));
    }
    int failures = 0;
    try {
        GamePackage package(openFile(argv[1]));
        if (argc > 2 && !std::strcmp(argv[2], "--switches")) {
            const GameSwitches switches = gameSwitches(package.manifest());
            for (const std::string& n : switches.features) std::printf("feature %s\n", n.c_str());
            for (const auto& [n, value] : switches.layouts) std::printf("layout %s %s\n", n.c_str(), value.c_str());
            return 0;
        }
        const GameInfo& info = package.info();
        std::printf("%s (%d) [%s], %zu files, made by %s\n", info.title.c_str(), info.year, info.id.c_str(),
                    package.zip().members().size(), info.createdBy.c_str());

        // Archives: every entry is unpacked; images among them are decoded.
        for (const std::string& path : package.list("ciftree")) {
            const std::string ext = extension(path);
            if (ext == "cif") {
                Tally t;
                ++t.tried;
                try {
                    CifFile f = loadCifFile(*package.open(path), path);
                    if (f.entry.type == uint32_t(CifType::Image) && !f.data.empty()) decodeImage(f.entry, f.data);
                } catch (const std::exception& ex) {
                    t.fail(ex.what());
                }
                if (t.failed) {
                    std::printf("%s: FAILED %s\n", path.c_str(), t.firstError.c_str());
                    ++failures;
                }
                continue;
            }
            if (ext != "dat" && ext != "cal") continue;
            std::shared_ptr<const CifTree> tree;
            try {
                tree = package.tree(path);
            } catch (const std::exception& ex) {
                std::printf("%s: FAILED %s\n", path.c_str(), ex.what());
                ++failures;
                continue;
            }
            std::map<std::string, size_t> kinds;
            Tally images, others;
            size_t imageTotal = 0, otherTotal = 0;
            const auto& entries = tree->entries();
            for (const CifEntry& e : entries) {
                if (e.size == 0) continue;
                const bool image = e.type == uint32_t(CifType::Image) || (tree->flat() && e.type == uint32_t(CifType::Overlay));
                ++(image ? imageTotal : otherTotal);
            }
            const size_t imageStep = sample && imageTotal > sample ? imageTotal / sample : 1;
            const size_t otherStep = sample && otherTotal > sample ? otherTotal / sample : 1;
            size_t imageSeen = 0, otherSeen = 0;
            for (const CifEntry& e : entries) {
                if (e.size == 0) continue;
                const bool image = e.type == uint32_t(CifType::Image) || (tree->flat() && e.type == uint32_t(CifType::Overlay));
                size_t& seen = image ? imageSeen : otherSeen;
                if (seen++ % (image ? imageStep : otherStep) != 0) continue;
                Tally& t = image ? images : others;
                ++t.tried;
                try {
                    const Bytes data = tree->load(e);
                    if (image) {
                        const Image img = decodeImage(e, data);
                        if (img.width == 0 || img.height == 0) throw Error("empty image: " + e.name);
                        ++kinds["image"];
                    } else if (startsWith(data, "DATA", 4)) {
                        ++kinds["chunk script"];
                    } else if (startsWith(data, "\x1bLua", 4)) {
                        ++kinds["Lua bytecode"];
                    } else if (startsWith(data, "XSHEET", 6)) {
                        ++kinds["xsheet"];
                    } else {
                        ++kinds["other"];
                    }
                } catch (const std::exception& ex) {
                    t.fail(e.name + ": " + ex.what());
                }
            }
            std::printf("%s: %s tree, %zu entries\n", path.c_str(), tree->flat() ? "flat" : "hashed", entries.size());
            report("images", images, imageTotal);
            report("scripts and other", others, otherTotal);
            std::string seenKinds;
            for (const auto& kv : kinds) seenKinds += " " + kv.first + "=" + std::to_string(kv.second);
            std::printf("  kinds decoded:%s\n", seenKinds.c_str());
            failures += images.failed + others.failed;
        }

        // Sound.
        {
            const std::vector<std::string> sounds = package.list("sound");
            Tally t;
            const size_t step = sample && sounds.size() > sample ? sounds.size() / sample : 1;
            uint64_t frames = 0;
            for (size_t i = 0; i < sounds.size(); i += step) {
                if (extension(sounds[i]) != "his") continue;
                ++t.tried;
                try {
                    const Sound s = decodeHis(package.open(sounds[i])->readAll());
                    if (s.channels == 0 || s.sampleRate == 0) throw Error("sound has no format");
                    frames += s.samples.size() / s.channels;
                } catch (const std::exception& ex) {
                    t.fail(sounds[i] + ": " + ex.what());
                }
            }
            std::printf("sound:\n");
            report("HIS files", t, sounds.size());
            failures += t.failed;
        }

        // Video.
        {
            const std::vector<std::string> videos = package.list("video");
            Tally avf;
            size_t avfTotal = 0, bink = 0, other = 0;
            for (const std::string& v : videos) {
                const std::string ext = extension(v);
                if (ext == "avf") ++avfTotal;
                else if (ext == "bik" || ext == "bk2") ++bink;
                else ++other;
            }
            const size_t step = sample && avfTotal > sample ? avfTotal / sample : 1;
            FrameTimes avfTimes, bink1Times, bink2Times;
            size_t seen = 0;
            for (const std::string& v : videos) {
                if (extension(v) != "avf" || seen++ % step != 0) continue;
                ++avf.tried;
                try {
                    AvfVideo video(package.open(v));
                    for (uint32_t n = 0; n < video.frameCount(); ++n) {
                        const auto began = std::chrono::steady_clock::now();
                        video.frame(n);
                        avfTimes.add(msSince(began), v);
                    }
                } catch (const std::exception& ex) {
                    avf.fail(v + ": " + ex.what());
                }
            }
            // Bink: decode every frame of a spread of files.
            Tally binkTally;
            const size_t binkStep = sample && bink > sample ? bink / sample : 1;
            size_t binkSeen = 0;
            unsigned long long binkFrames = 0;
            for (const std::string& v : videos) {
                const std::string ext = extension(v);
                if ((ext != "bik" && ext != "bk2") || binkSeen++ % binkStep != 0) continue;
                ++binkTally.tried;
#ifdef KROL_BINK2_TRACE
                std::fprintf(stderr, "film %s\n", v.c_str());
#endif
                try {
                    std::unique_ptr<Video> video = openVideo(package.open(v));
                    const uint32_t count = video->frameCount();
                    for (uint32_t n = 0; n < count; ++n) {
                        const auto began = std::chrono::steady_clock::now();
                        const Image img = video->frame(n);
                        (ext == "bk2" ? bink2Times : bink1Times).add(msSince(began), v);
                        if (img.width != video->width() || img.rgba.empty()) throw Error("bad frame");
                    }
                    binkFrames += count;
                } catch (const std::exception& ex) {
                    binkTally.fail(v + ": " + ex.what());
                }
            }
            std::printf("video:\n");
            report("AVF files (all frames)", avf, avfTotal);
            report("Bink files (all frames)", binkTally, bink);
            std::printf("  %-28s %6llu\n", "Bink frames decoded", binkFrames);
            failures += binkTally.failed;
            if (other) std::printf("  %-28s %6zu present\n", "other files", other);
            avfTimes.print("AVF decoding");
            bink1Times.print("Bink decoding");
            bink2Times.print("Bink 2 decoding");
            failures += avf.failed;
        }
    } catch (const std::exception& ex) {
        std::printf("FAILED: %s\n", ex.what());
        return 1;
    }
    std::printf("%s\n", failures ? "RESULT: failures found" : "RESULT: ok");
    return failures ? 1 : 0;
}
