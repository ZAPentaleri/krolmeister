// Part of the Krolmeister Project (2019-2026).

// The load check the test tools share (krolrun's "loadcheck" line for the chunk engines, krollua's "loadcheck" for
// the Lua engines): every picture, film, sound, chunk file and sheet a package holds is opened and decoded with
// Krolmeister's own decoders, and (chunk engines) every name a scene's chunks hold that looks like a file's is
// looked for among the package's pictures, films, sounds and entries. It plays nothing: a test aid only, built into
// the command-line tools and never into a client.
#pragma once

#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "archive/ciftree.h"
#include "game/data.h"
#include "game/resources.h"
#include "media/media.h"
#include "archive/package.h"

namespace krol::tools {

struct LoadCheck {
    // One line per thing that failed, in the form "KIND NAME: WHY".
    std::vector<std::string> failures;
    // How many of each kind were tried.
    std::map<std::string, size_t> tried;
    void fail(const std::string& kind, const std::string& name, const std::string& why) {
        failures.push_back(kind + " " + name + ": " + why);
    }
};

inline std::string loadCheckExtension(const std::string& path) {
    const size_t dot = path.rfind('.');
    const size_t slash = path.find_last_of('/');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
    return lowerAscii(path.substr(dot + 1));
}

inline std::string loadCheckStem(const std::string& path) {
    const size_t slash = path.find_last_of('/');
    const size_t start = slash == std::string::npos ? 0 : slash + 1;
    const size_t dot = path.find_last_of('.');
    return lowerAscii(path.substr(start, dot == std::string::npos || dot < start ? std::string::npos : dot - start));
}

// Every film, sound, picture, sheet and chunk file the package holds, opened and decoded. `allFrames`: every frame
// of every film (otherwise the first and the last). `script`: what is done with a Lua script's compiled form
// (returns an error's words, or empty); none for the chunk engines.
inline void checkPackageResources(GamePackage& package, game::Resources& resources, LoadCheck& check, bool allFrames,
                                  const std::function<std::string(const std::string&, const Bytes&)>& script = {}) {
    const auto entryKind = [&](const std::string& name, const CifEntry& e, const Bytes& data, bool flat) {
        const bool image = e.type == uint32_t(CifType::Image) || (flat && e.type == uint32_t(CifType::Overlay));
        if (image) {
            ++check.tried["picture"];
            const Image img = decodeImage(e, data);
            if (img.width == 0 || img.height == 0) check.fail("picture", name, "decodes to an empty picture");
        } else if (e.type == uint32_t(CifType::XSheet) || (data.size() >= 6 && std::equal(data.begin(), data.begin() + 6, "XSHEET"))) {
            ++check.tried["sheet"];
            if (data.size() < 6 || !std::equal(data.begin(), data.begin() + 6, "XSHEET")) check.fail("sheet", name, "has no XSHEET head");
        } else if (data.size() >= 4 && std::equal(data.begin(), data.begin() + 4, "\x1bLua")) {
            ++check.tried["script"];
            if (script) {
                const std::string why = script(name, data);
                if (!why.empty()) check.fail("script", name, why);
            }
        } else if (e.type == uint32_t(CifType::Script) && data.size() >= 4 && std::equal(data.begin(), data.begin() + 4, "DATA")) {
            ++check.tried["chunk file"];
            game::parseChunks(data);
        }
    };
    // The archives' entries, and the loose CIF files (game 32's scripts, the frames of games 2 on).
    for (const std::string& path : package.list("ciftree")) {
        const std::string ext = loadCheckExtension(path);
        if (ext == "cif") {
            try {
                const CifFile f = loadCifFile(*package.open(path), loadCheckStem(path));
                entryKind(path, f.entry, f.data, true);
            } catch (const std::exception& ex) {
                check.fail("file", path, ex.what());
            }
            continue;
        }
        if (ext != "dat" && ext != "cal") continue;
        std::shared_ptr<const CifTree> tree;
        try {
            tree = package.tree(path);
        } catch (const std::exception& ex) {
            check.fail("archive", path, ex.what());
            continue;
        }
        for (const CifEntry& e : tree->entries()) {
            if (e.size == 0) continue;
            try {
                entryKind(e.name, e, tree->load(e), tree->flat());
            } catch (const std::exception& ex) {
                check.fail("entry", path + ":" + e.name, ex.what());
            }
        }
    }
    // (The earliest form: loose chunk files, BMP pictures and font strips.)
    for (const char* folder : {"iff", "art", "font"}) {
        for (const std::string& path : package.list(folder)) {
            const std::string ext = loadCheckExtension(path);
            try {
                if (ext == "iff") {
                    ++check.tried["chunk file"];
                    game::parseChunks(package.open(path)->readAll());
                } else if (ext == "bmp") {
                    ++check.tried[std::string(folder) == "font" ? "font" : "picture"];
                    // (Through the engine's own reading of a loose picture, which takes what is not a BMP as the
                    // archives' pictures are taken.)
                    const game::Picture picture = resources.picture(loadCheckStem(path));
                    if (!picture.surface || picture.surface->width == 0 || picture.surface->height == 0) {
                        check.fail("picture", path, "decodes to an empty picture");
                    }
                }
            } catch (const std::exception& ex) {
                check.fail(ext == "iff" ? "chunk file" : "picture", path, ex.what());
            }
        }
    }
    // Films: through the engine's own opening (its Bink 2 library, its palette), and their sound tracks.
    std::set<std::string> filmStems;
    for (const std::string& path : package.list("video")) {
        const std::string ext = loadCheckExtension(path);
        if (ext != "avf" && ext != "bik" && ext != "bk2" && ext != "avi") continue;
        const std::string stem = loadCheckStem(path);
        if (!filmStems.insert(stem).second) continue;
        ++check.tried["film"];
        uint32_t asked = 0;  // (the frame being decoded, named in a failure)
        try {
            std::unique_ptr<Video> film = resources.video(stem);
            if (!film) {
                check.fail("film", path, "not opened");
                continue;
            }
            const uint32_t count = film->frameCount();
            if (count == 0) check.fail("film", path, "has no frames");
            for (uint32_t n = 0; n < count; ++n) {
                if (!allFrames && n != 0 && n + 1 != count) continue;
                asked = n;
                const Image img = film->frame(n);
                if (img.width == 0 || img.rgba.empty()) {
                    check.fail("film", path, "frame " + std::to_string(n) + " is empty");
                    break;
                }
            }
            if (ext == "bik" || ext == "avi") resources.videoSound(stem);
        } catch (const std::exception& ex) {
            check.fail("film", path, std::string(ex.what()) + " (asked for frame " + std::to_string(asked) + ")");
        }
    }
    // Sounds.
    for (const std::string& path : package.list("sound")) {
        const std::string ext = loadCheckExtension(path);
        if (ext != "his" && ext != "dwd") continue;
        ++check.tried["sound"];
        try {
            const Bytes file = package.open(path)->readAll();
            const Sound s = ext == "dwd" ? decodeDwd(file) : decodeHis(file);
            if (s.channels == 0 || s.sampleRate == 0) check.fail("sound", path, "has no format");
        } catch (const std::exception& ex) {
            check.fail("sound", path, ex.what());
        }
    }
}

// Every name the package's pictures, films, sounds and entries go by, in lower case (endings left off).
inline std::set<std::string> packageNames(GamePackage& package, const game::Resources& resources) {
    std::set<std::string> names;
    for (const std::string& n : resources.names()) names.insert(lowerAscii(n));
    for (const char* folder : {"video", "sound", "art", "font", "iff", "ciftree"}) {
        for (const std::string& path : package.list(folder)) names.insert(loadCheckStem(path));
    }
    return names;
}

// The names in a chunk's bytes that look like a file's (a run of letters, digits, "_", "-" and "." of 2 to 32,
// with a zero before it, or at the start, and a zero after it, holding a letter), from byte `from` on.
inline std::vector<std::string> fileLikeNames(const Bytes& data, size_t from) {
    std::vector<std::string> out;
    const auto nameChar = [](uint8_t c) { return std::isalnum(c) || c == '_' || c == '-' || c == '.'; };
    for (size_t i = from; i < data.size(); ++i) {
        if (!nameChar(data[i]) || (i > from && data[i - 1] != 0)) continue;
        size_t end = i;
        bool letter = false;
        while (end < data.size() && nameChar(data[end])) letter |= std::isalpha(data[end]) != 0, ++end;
        if (end < data.size() && data[end] == 0 && end - i >= 2 && end - i <= 32 && letter) {
            out.emplace_back(reinterpret_cast<const char*>(data.data() + i), end - i);
        }
        i = end;
    }
    return out;
}

inline void printLoadCheck(const LoadCheck& check, std::FILE* to) {
    for (const auto& [kind, count] : check.tried) std::fprintf(to, "tried %s %zu\n", kind.c_str(), count);
    for (const std::string& line : check.failures) std::fprintf(to, "FAILED %s\n", line.c_str());
}

}  // namespace krol::tools
