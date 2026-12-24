// Part of the Krolmeister Project (2019-2026).

#include "luagame.h"
#include "luagame_internal.h"
#include "../game/fonts.h"
#include "physics.h"
#include "script_check.h"
#include "krolmath.h"
#include "ltable_numbers.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "../game/data.h"
#include "../archive/ciftree.h"
#include "../media/media.h"

#include "../game/gfx.h"
#include "../game/typefaces.h"
#ifdef KROL_TEST_TOOLS
#include "../testaids/testhooks.h"
#include "../testaids/byte_io.h"
#include "lua_snapshot.h"
#endif

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace krol::lua {

using game::Rect;
using game::Surface;

bool LuaGame::isLuaGame(GamePackage& package) {
    // A package whose manifest names the Christensen engine is always a Lua game; one that names the Sikes engine
    // never.
    {
        const std::string engine = package.manifest()["engine"]["name"].str();
        if (engine == "christensen") return true;
        if (engine == "sikes") return false;
    }
    for (const std::string& path : package.list("ciftree")) {
        if (path.size() < 4 || path.substr(path.size() - 4) != ".dat") continue;
        try {
            const std::shared_ptr<const CifTree> tree = package.tree(path);
            // The games of this kind do not agree on a name: a start-up script of the first known, of the
            // next, and (for the kind that has neither) the script holding the game's table of what is known.
            const CifEntry* boot = tree->find("BOOT");
            if (!boot) boot = tree->find("BOOT_SC");
            if (!boot) boot = tree->find("BRAIN_SC");
            if (!boot) continue;
            const Bytes code = tree->load(*boot);
            if (code.size() >= 4 && std::memcmp(code.data(), "\x1bLua", 4) == 0) return true;
        } catch (const std::exception&) {
        }
    }
    return false;
}

namespace {
// A saved piece's file name: its name with anything but letters and figures made plain, so that a player's name
// can never reach outside the folder.
std::string saveFileName(const std::string& name) {
    std::string plain;
    for (unsigned char c : name) {
        const bool kept = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
        if (kept) {
            plain += char(c);
        } else {
            char code[8];
            std::snprintf(code, sizeof code, "_%02x", unsigned(c));
            plain += code;
        }
    }
    return plain + ".luasave";
}
std::string saveFile(const std::string& folder, const std::string& name) { return folder + "/" + saveFileName(name); }

}  // namespace

std::string LuaGame::programText(const std::string& group, const std::string& name) {
    return placedProgramText(*package_, programFiles_, group, name, false);
}

std::string LuaGame::programFileName() {
    std::string file = package_->manifest()["program_texts"]["file"].str();
    const size_t slash = file.find_last_of('/');
    if (slash != std::string::npos) file = file.substr(slash + 1);
    return file;
}

bool LuaGame::saveWrite(const std::string& name, const std::string& text) {
    if (saveFolder_.empty()) return true;
    // Written beside its place and then moved there, so that a sitting cut short cannot leave half a file.
    const std::string file = saveFile(saveFolder_, name), part = file + ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out.write(text.data(), std::streamsize(text.size()));
        if (!out) {
            log("a saved game could not be written: " + file);
            return false;
        }
    }
    if (std::rename(part.c_str(), file.c_str()) != 0) {
        std::remove(file.c_str());
        if (std::rename(part.c_str(), file.c_str()) != 0) {
            log("a saved game could not be put in place: " + file);
            return false;
        }
    }
    return true;
}

std::string LuaGame::saveRead(const std::string& name) {
    if (saveFolder_.empty()) return {};
    std::ifstream in(saveFile(saveFolder_, name), std::ios::binary);
    if (!in) return {};
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

LuaGame::KeptState LuaGame::keptState(GamePackage& package, const std::vector<std::string>& files,
                                      const std::function<std::string(const std::string&)>& /*read*/) {
    KeptState state;
    const auto has = [&](const std::string& name) { return std::find(files.begin(), files.end(), name) != files.end(); };
    if (!isLuaGame(package)) {
        // (The chunk engines: Session::keep, krolweb_keep and the Android client's own file keep it.)
        if (has("progress.kept")) state = {"progress", "", {"progress.kept"}};
        return state;
    }
    // (The script games keep nothing that takes them back: each begins at its boot scene with nobody playing, as
    // krol_start in prelude/88_game_start.lua and framework/41_startup.lua starts it.)
    return state;
}

LuaGame::KeptState LuaGame::keptState(GamePackage& package, const std::string& folder, bool remove) {
    namespace fs = std::filesystem;
    const auto at = [](const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); };
    std::vector<std::string> files;
    std::error_code failed;
    for (const auto& entry : fs::directory_iterator(at(folder), failed)) {
        if (!entry.is_regular_file(failed)) continue;
        const std::u8string name = entry.path().filename().u8string();
        files.emplace_back(name.begin(), name.end());
    }
    const KeptState state = keptState(package, files, [&](const std::string& name) {
        std::ifstream in(at(folder + "/" + name), std::ios::binary);
        std::ostringstream text;
        if (in) text << in.rdbuf();
        return text.str();
    });
    if (remove) {
        for (const std::string& name : state.files) fs::remove(at(folder + "/" + name), failed);
    }
    return state;
}

#ifdef KROL_TEST_TOOLS
void LuaGame::debugScene(const std::string& scene, const std::string& flags) {
    lua_getglobal(L_, "krol_debug_scene");
    lua_pushstring(L_, scene.c_str());
    lua_pushstring(L_, flags.c_str());
    if (lua_pcall(L_, 2, 0, 0) != 0) {
        log(std::string("the test aid stopped: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
    }
}

bool LuaGame::debugAuto(int32_t& x, int32_t& y, std::string& what) {
    lua_getglobal(L_, "krol_debug_auto");
    if (lua_pcall(L_, 0, 3, 0) != 0) {
        what = std::string("the test aid stopped: ") + lua_tostring(L_, -1);
        lua_pop(L_, 1);
        return false;
    }
    const bool found = lua_isnumber(L_, -3) && lua_isnumber(L_, -2);
    if (found) {
        x = int32_t(lua_tonumber(L_, -3));
        y = int32_t(lua_tonumber(L_, -2));
    }
    what = lua_isstring(L_, -1) ? lua_tostring(L_, -1) : "";
    lua_pop(L_, 3);
    return found;
}
#endif

void LuaGame::askToLeave() {
    lua_getglobal(L_, "krol_leave");
    if (!lua_isfunction(L_, -1)) {
        lua_pop(L_, 1);
        askQuit();
        return;
    }
    if (lua_pcall(L_, 0, 0, 0) != 0) {
        log_.push_back(std::string("leaving stopped: ") + (lua_isstring(L_, -1) ? lua_tostring(L_, -1) : "?"));
        lua_pop(L_, 1);
        askQuit();
    }
}

bool LuaGame::typingArea(Rect& area) {
    lua_getglobal(L_, "krol_typing");
    bool wanted = false;
    if (lua_pcall(L_, 0, 4, 0) == 0) {
        if (lua_isnumber(L_, -4)) {
            area = Rect{int32_t(lua_tonumber(L_, -4)), int32_t(lua_tonumber(L_, -3)), int32_t(lua_tonumber(L_, -2)), int32_t(lua_tonumber(L_, -1))};
            wanted = true;
        }
        lua_pop(L_, 4);
    } else {
        lua_pop(L_, 1);
    }
    return wanted;
}

void LuaGame::setModern(bool on) {
    modern_ = on && modernOffered();
    on = modern_;
    lua_getglobal(L_, "KrolBoot");
    if (lua_istable(L_, -1)) {
        lua_pushboolean(L_, on ? 1 : 0);
        lua_setfield(L_, -2, "modern");
    }
    lua_pop(L_, 1);
}

std::string LuaGame::modernFacts() {
    lua_getglobal(L_, "krol_modern_facts");
    if (lua_pcall(L_, 0, 1, 0) != 0) {
        log(std::string("the modern view's facts stopped: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
        return "";
    }
    size_t length = 0;
    const char* text = lua_tolstring(L_, -1, &length);
    std::string raw = text ? std::string(text, length) : std::string();
    lua_pop(L_, 1);
    // The title's awards as recorded (game/awards.h; docs/modern-ui-interface.md, "Awards"), for any client to list.
    if (!raw.empty() && raw.back() == '}') raw.insert(raw.size() - 1, ",\"awards\":" + awards_.json());
    // The game's text is UTF-8 where it is proper UTF-8, and otherwise a byte to a character (Windows-1252), as it is
    // drawn (see game/typefaces.cpp); every character past plain ASCII is written as an escape.
    std::string out;
    out.reserve(raw.size());
    const auto escape = [&out](uint32_t c) {
        char code[8];
        std::snprintf(code, sizeof code, "\\u%04x", unsigned(c));
        out += code;
    };
    for (size_t i = 0; i < raw.size();) {
        const unsigned char b = static_cast<unsigned char>(raw[i]);
        if (b < 0x80) {
            out += char(b);
            ++i;
            continue;
        }
        const size_t more = b >= 0xF0 && b < 0xF5 ? 3 : b >= 0xE0 ? 2 : b >= 0xC2 && b < 0xE0 ? 1 : 0;
        uint32_t c = more == 3 ? b & 0x07u : more == 2 ? b & 0x0Fu : b & 0x1Fu;
        bool proper = more > 0;
        for (size_t k = 1; proper && k <= more; ++k) {
            if (i + k >= raw.size() || (static_cast<unsigned char>(raw[i + k]) & 0xC0) != 0x80) proper = false;
            else c = (c << 6) | (static_cast<unsigned char>(raw[i + k]) & 0x3Fu);
        }
        if (!proper || (more == 2 && c < 0x800) || (more == 3 && (c < 0x10000 || c > 0x10FFFF)) || (c >= 0xD800 && c < 0xE000)) {
            escape(uint32_t(game::ansiCharacter(b)));
            ++i;
            continue;
        }
        if (c >= 0x10000) {
            escape(0xD800 + ((c - 0x10000) >> 10));
            escape(0xDC00 + ((c - 0x10000) & 0x3FF));
        } else {
            escape(c);
        }
        i += more + 1;
    }
    return out;
}

void LuaGame::modernAct(int what, int number) {
    lua_getglobal(L_, "krol_modern_act");
    lua_pushinteger(L_, what);
    lua_pushinteger(L_, number);
    if (lua_pcall(L_, 2, 0, 0) != 0) {
        log(std::string("a modern view's action stopped: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
    }
}

void LuaGame::modernMenu(const std::string& what, const std::string& name) {
    lua_getglobal(L_, "krol_modern_menu");
    lua_pushstring(L_, what.c_str());
    lua_pushstring(L_, name.c_str());
    if (lua_pcall(L_, 2, 0, 0) != 0) {
        log(std::string("the modern view's menu stopped: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
    }
}

Surface LuaGame::modernItemPicture(int item) {
    lua_getglobal(L_, "krol_modern_item");
    lua_pushinteger(L_, item);
    if (lua_pcall(L_, 1, 6, 0) != 0) {
        log(std::string("an item's picture stopped: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
        return Surface();
    }
    std::shared_ptr<const Surface> picture;
    Rect part{0, 0, 0, 0};
    if (lua_isstring(L_, -6)) {
        // (The interface's own archive first, then the game's: as the interface draws its pictures.)
        picture = pictureNamed(lua_tostring(L_, -6));
        if (!picture && lua_isstring(L_, -5)) picture = pictureNamed(lua_tostring(L_, -5));
        part = Rect{int32_t(lua_tonumber(L_, -4)), int32_t(lua_tonumber(L_, -3)), int32_t(lua_tonumber(L_, -2)), int32_t(lua_tonumber(L_, -1))};
    }
    lua_pop(L_, 6);
    if (!picture || picture->width <= 0) return Surface();
    if (part.empty()) part = picture->bounds();
    part = part.clipped(picture->bounds());
    if (part.empty()) return Surface();
    Surface out(part.width(), part.height());
    game::blit(out, 0, 0, *picture, part, out.bounds());
    return out;
}

bool LuaGame::modernSceneOnly(Rect& view) {
    if (!modern_) return false;
    lua_getglobal(L_, "krol_modern_frame");
    if (lua_pcall(L_, 0, 5, 0) != 0) {
        lua_pop(L_, 1);
        return false;
    }
    const bool only = lua_toboolean(L_, -5) != 0;
    if (lua_isnumber(L_, -4)) {
        view = Rect{int32_t(lua_tonumber(L_, -4)), int32_t(lua_tonumber(L_, -3)), int32_t(lua_tonumber(L_, -2)), int32_t(lua_tonumber(L_, -1))};
    }
    lua_pop(L_, 5);
    return only && !view.empty();
}

LuaGame::~LuaGame() {
    movies_.clear();
    if (L_) {
        // (Closed with the number hash its tables were made with; the choice of the interpreter made since is kept.)
        const int now = krol_lua_number_hash_shifted;
        krol_lua_number_hash_shifted = numberHashShifted_;
        lua_close(L_);
        krol_lua_number_hash_shifted = now;
    }
}

void LuaGame::log(const std::string& line) {
#ifdef KROL_TEST_TOOLS
    // (The fallback's place: the global Scene's name, read raw.)
    std::string& where = testhooks::fallbackWhere();
    where.clear();
    if (L_) {
        lua_getglobal(L_, "Scene");
        if (lua_istable(L_, -1)) {
            lua_pushstring(L_, "name");
            lua_rawget(L_, -2);
            if (lua_type(L_, -1) == LUA_TSTRING) where = lua_tostring(L_, -1);
            lua_pop(L_, 1);
        }
        lua_pop(L_, 1);
    }
    testhooks::logLine(line);
#endif
    log_.push_back(line);
}

void LuaGame::missingPicture(const std::string& name, const std::string& why) {
    if (std::find(saidMissing_.begin(), saidMissing_.end(), name) != saidMissing_.end()) return;
    saidMissing_.push_back(name);
    // (The second Dossier game: a picture its data lacks (two of its interface's pieces name one so) is drawn as
    // nothing, silently.)
    if (has(Feature::missingPictureSilent) && !resources_.has(name)) {
        log("picture " + name + ": the game data has no picture of that name; nothing is drawn, as in the original");
        return;
    }
    log("picture " + name + " could not be drawn: " + why);
}

std::vector<std::string> LuaGame::takeLog() {
    std::vector<std::string> out;
    out.swap(log_);
    return out;
}

bool LuaGame::include(const std::string& name, const std::string& archive, int environment) {
    Bytes code;
    try {
        // (The archives named, parted by ";", are searched in their order; then every archive.)
        for (size_t at = 0; code.empty() && at < archive.size();) {
            size_t end = archive.find(';', at);
            if (end == std::string::npos) end = archive.size();
            if (end > at) code = resources_.dataFrom(archive.substr(at, end - at), name);
            at = end + 1;
        }
        if (code.empty()) {
            if (!resources_.has(name)) return false;
            code = resources_.data(name);
        }
    } catch (const std::exception&) {
        return false;
    }
    if (code.size() < 4 || std::memcmp(code.data(), "\x1bLua", 4) != 0) return false;
    if (!openUnrecognized_ && !recognizedScript(code)) {
        log("script " + name + " is not one the engine recognizes; it is passed over");
        return true;
    }
    if (luaL_loadbuffer(L_, reinterpret_cast<const char*>(code.data()), code.size(), name.c_str()) != 0) {
        log("script " + name + " could not be read: " + lua_tostring(L_, -1));
        lua_pop(L_, 1);
        return true;
    }
    if (environment != 0) {
        lua_pushvalue(L_, environment);
        lua_setfenv(L_, -2);
    }
    if (lua_pcall(L_, 0, 0, 0) != 0) {
        log("script " + name + " stopped: " + lua_tostring(L_, -1));
        lua_pop(L_, 1);
    }
    return true;
}

int LuaGame::openMovie(const std::string& name, uint32_t& frames, uint32_t& frameMs, double volume) {
    Movie movie;
    try {
        movie.video = resources_.video(name);
    } catch (const std::exception& ex) {
        log("movie " + name + " could not be opened: " + ex.what());
    }
    // (Said, so that a load check lists the films a script names and the game lacks; nothing is shown.)
    if (!movie.video && !resources_.hasVideo(name)) log("movie " + name + ": the game data has no film of that name");
    if (!movie.video) return 0;
    frames = movie.video->frameCount();
    frameMs = std::max<uint32_t>(movie.video->frameTimeMs(), 1);
    movie.name = name;
    movie.volume = volume;
    // (The track's loudness fixed at the making: the volume times the effects loudness then.)
    if (volume >= 0) {
        movie.loudness = uint32_t(volume * mixer_.kindVolume(game::Mixer::kEffects) + 0.5);
        movie.exactLoudness = volume * mixer_.exactKindVolume(game::Mixer::kEffects);
    }
    const int id = nextMovie_++;
    movies_[id] = std::move(movie);
    return id;
}

void LuaGame::drawMovie(int id, uint32_t frame, const Rect& onScreen, const double* moved, const uint32_t* tint, const Rect* sourceAsked) {
    const auto found = movies_.find(id);
    if (found == movies_.end() || !drawing_) return;
    Movie& m = found->second;
    if (m.shownFrame != frame) {
        try {
            m.shown = game::toSurface(m.video->frame(std::min(frame, m.video->frameCount() - 1)), false);
            m.shownFrame = frame;
        } catch (const std::exception& ex) {
            log(std::string("a movie's frame could not be decoded: ") + ex.what());
            return;
        }
    }
    // (A part of the frame when one is asked for: game 23 keeps several small views of a person in one movie
    // and shows the one that fits the way the room is turned.)
    const Rect source = sourceAsked && !sourceAsked->empty() ? sourceAsked->clipped(m.shown.bounds()) : m.shown.bounds();
    if (source.empty()) return;
    if (moved && tint) {
        drawMoved(m.shown, source, onScreen, moved, tint);
        return;
    }
    const bool stretched = sourceAsked && (source.width() != onScreen.width() || source.height() != onScreen.height());
    if (holeRadius_ != 0 || stretched) {
        const double same[6] = {1, 0, 0, 1, 0, 0};
        const uint32_t plain[4] = {255, 255, 255, 255};
        drawMoved(m.shown, source, onScreen, same, plain);
        return;
    }
    game::blit(screen_, onScreen.left, onScreen.top, m.shown, source, onScreen.clipped(clip_));
}

void LuaGame::setMovieVolume(int id, double volume) {
    const auto found = movies_.find(id);
    if (found == movies_.end()) return;
    found->second.volume = volume;
    found->second.loudness = uint32_t(volume * mixer_.kindVolume(game::Mixer::kEffects) + 0.5);
    found->second.exactLoudness = volume * mixer_.exactKindVolume(game::Mixer::kEffects);
    if (found->second.soundStarted) {
        mixer_.setVolume(kFilmSoundChannel + id, found->second.loudness);
        filmCurve(kFilmSoundChannel + id, found->second.exactLoudness);
    }
}

// (Game 28 with its Bink library: the track's volume, held to at most full, is Bink's DirectSound attenuation, so its
// amplitude is the loudness to the power 5/3, silent at 0.)
void LuaGame::filmCurve(int channel, double exactLoudness) {
    if (!filmBinkLaw_) return;
    mixer_.setChannelLaw(channel, game::Mixer::kBink);
    mixer_.setExactVolume(channel, exactLoudness);
}

// (A film opened with a volume plays its own sound track through the same decoder as the C++ engines' films, as Bink
// plays it in games 28 and the second Dossier game: on a channel of no loudness group, at the loudness fixed when the
// volume was set; it sounds exactly while the film plays, from the film's place, and moves with every seek, rewind and
// loop. Held at full, as Bink's DirectSound path holds it (game 28).)
void LuaGame::movieTrack(int id, bool playing, double fromMs) {
    const auto found = movies_.find(id);
    if (found == movies_.end()) return;
    Movie& m = found->second;
    if (m.volume < 0) return;
    const int channel = kFilmSoundChannel + id;
    if (!m.soundStarted) {
        if (!playing) return;
        m.soundStarted = true;
        try {
            m.track = resources_.videoSound(m.name);
        } catch (const std::exception& ex) {
            log("a movie's sound could not be decoded: " + std::string(ex.what()));
        }
        if (!m.track) return;
        mixer_.play(channel, m.track, 1, m.loudness);
        filmCurve(channel, m.exactLoudness);
        if (fromMs > 0) mixer_.seekMs(channel, int64_t(fromMs));
    } else if (!m.track) {
        return;
    } else if (fromMs >= 0) {
        mixer_.play(channel, m.track, 1, m.loudness);
        filmCurve(channel, m.exactLoudness);
        mixer_.seekMs(channel, int64_t(fromMs));
    }
    mixer_.setChannelPaused(channel, !playing);
}

void LuaGame::holdFrame() {
    if (!drawing_) return;
    if (hasShown_ && shown_.width == screen_.width && shown_.height == screen_.height) {
        screen_.pixels = shown_.pixels;
        screen_.letters = shown_.letters;
    } else {
        game::fill(screen_, screen_.bounds(), game::rgb(0, 0, 0));
    }
}

void LuaGame::closeMovie(int id) {
    // (A film's sound track stops with it.)
    for (const auto& [number, movie] : movies_)
        if ((id == 0 || number == id) && movie.soundStarted) mixer_.stop(kFilmSoundChannel + number);
    if (id == 0) movies_.clear();
    else movies_.erase(id);
}

// A picture by name. "archive:name" asks for the one in that archive first (the interface's pictures share names
// with the game's and are not the same pictures).
std::string LuaGame::capture(const Rect& area) {
    const Rect part = area.clipped(screen_.bounds());
    auto picture = std::make_shared<Surface>(std::max(0, part.right - part.left), std::max(0, part.bottom - part.top));
    for (int32_t y = 0; y < picture->height; ++y)
        for (int32_t x = 0; x < picture->width; ++x)
            picture->pixels[size_t(y) * size_t(picture->width) + size_t(x)] =
                screen_.pixels[size_t(part.top + y) * size_t(screen_.width) + size_t(part.left + x)] | 0xFF000000u;
    const std::string name = keepCapture(std::move(picture));
    if (!drawing_) undrawnCaptures_.insert(name);
    return name;
}

void LuaGame::undrawnUse(const std::string& picture, const char* how) {
    if (undrawnRead_.empty()) undrawnRead_ = std::string(how) + " " + picture;
}

std::string LuaGame::capture(double left, double top, double right, double bottom, int32_t width, int32_t height) {
    width = std::max(0, width);
    height = std::max(0, height);
    auto picture = std::make_shared<Surface>(width, height);
    const double kx = width > 0 ? (right - left) / width : 0, ky = height > 0 ? (bottom - top) / height : 0;
    for (int32_t y = 0; y < height; ++y) {
        const int32_t sy = int32_t(std::floor(top + (y + 0.5) * ky));
        for (int32_t x = 0; x < width; ++x) {
            const int32_t sx = int32_t(std::floor(left + (x + 0.5) * kx));
            uint32_t p = 0;
            if (sx >= 0 && sy >= 0 && sx < screen_.width && sy < screen_.height)
                p = screen_.pixels[size_t(sy) * size_t(screen_.width) + size_t(sx)];
            picture->pixels[size_t(y) * size_t(width) + size_t(x)] = p | 0xFF000000u;
        }
    }
    const std::string name = keepCapture(std::move(picture));
    if (!drawing_) undrawnCaptures_.insert(name);
    return name;
}

// The scene drawn at its own size, then laid on the screen enlarged (games 22 to 25 and 01R: its 640 by 385 scene on
// the 800 by 600 screen). The enlarging blends the four nearest points, as the original's does: its enlarged scene is
// smooth, with about one point in seven the same as the next across where copying the nearest point gives one in three.
// A screenshot taken meanwhile is of the scene's own picture.
void LuaGame::beginScene(int32_t width, int32_t height) {
    if (inScene_ || width <= 0 || height <= 0) return;
    inScene_ = true;
    frameKept_ = std::move(screen_);
    screen_ = Surface(width, height);
    clearClip();
}

void LuaGame::endScene(double x, double y, double scale) {
    if (!inScene_) return;
    inScene_ = false;
    Surface scene = std::move(screen_);
    screen_ = std::move(frameKept_);
    clearClip();
    if (scale <= 0) return;
    if (!drawing_) {
        lastScene_ = std::move(scene);
        lastSceneX_ = x;
        lastSceneY_ = y;
        lastSceneScale_ = scale;
        return;
    }
    const int32_t left = std::max(0, int32_t(std::floor(x))), top = std::max(0, int32_t(std::floor(y)));
    const int32_t right = std::min(screen_.width, int32_t(std::ceil(x + scene.width * scale)));
    const int32_t bottom = std::min(screen_.height, int32_t(std::ceil(y + scene.height * scale)));
    // (Each point as enlargedPoint gives it; where a column takes its two scene points and their weights is the same on
    // every row, so it is worked out once.)
    struct Column { int32_t x0, x1; double wx; };
    std::vector<Column> columns(size_t(std::max(0, right - left)));
    for (int32_t sx = left; sx < right; ++sx) {
        const double fx = std::clamp((sx + 0.5 - x) / scale - 0.5, 0.0, double(scene.width - 1));
        const int32_t x0 = int32_t(fx);
        columns[size_t(sx - left)] = {x0, std::min(x0 + 1, scene.width - 1), fx - x0};
    }
    for (int32_t sy = top; sy < bottom; ++sy) {
        uint32_t* row = &screen_.pixels[size_t(sy) * size_t(screen_.width)];
        const double fy = std::clamp((sy + 0.5 - y) / scale - 0.5, 0.0, double(scene.height - 1));
        const int32_t y0 = int32_t(fy), y1 = std::min(y0 + 1, scene.height - 1);
        const double wy = fy - y0;
        const uint32_t* upper = &scene.pixels[size_t(y0) * size_t(scene.width)];
        const uint32_t* lower = &scene.pixels[size_t(y1) * size_t(scene.width)];
        for (int32_t sx = left; sx < right; ++sx) {
            const Column& col = columns[size_t(sx - left)];
            row[sx] = blendedPoint(upper[col.x0], upper[col.x1], lower[col.x0], lower[col.x1], col.wx, wy);
        }
    }
    // (Kept, moved rather than copied, for a facade summary of the next frames: see captureLastScene.)
    lastScene_ = std::move(scene);
    lastSceneX_ = x;
    lastSceneY_ = y;
    lastSceneScale_ = scale;
}

// One point of the screen from a scene laid at (x, y) enlarged by the scale: the four nearest of the scene's points
// blended (see endScene).
uint32_t LuaGame::enlargedPoint(const Surface& scene, double x, double y, double scale, int32_t sx, int32_t sy) {
    const double fy = std::clamp((sy + 0.5 - y) / scale - 0.5, 0.0, double(scene.height - 1));
    const int32_t y0 = int32_t(fy), y1 = std::min(y0 + 1, scene.height - 1);
    const double wy = fy - y0;
    const double fx = std::clamp((sx + 0.5 - x) / scale - 0.5, 0.0, double(scene.width - 1));
    const int32_t x0 = int32_t(fx), x1 = std::min(x0 + 1, scene.width - 1);
    const double wx = fx - x0;
    return blendedPoint(scene.pixels[size_t(y0) * size_t(scene.width) + size_t(x0)], scene.pixels[size_t(y0) * size_t(scene.width) + size_t(x1)],
                        scene.pixels[size_t(y1) * size_t(scene.width) + size_t(x0)], scene.pixels[size_t(y1) * size_t(scene.width) + size_t(x1)], wx, wy);
}

// Four neighboring points blended: a and b the upper pair, c and d the lower, wx the share across and wy the share down.
uint32_t LuaGame::blendedPoint(uint32_t a, uint32_t b, uint32_t c, uint32_t d, double wx, double wy) {
    const auto channel = [](uint32_t p, int shift) { return int32_t((p >> shift) & 0xFF); };
    uint32_t out[3];
    for (int k = 0; k < 3; ++k) {
        const int shift = 8 * k;
        const double top2 = channel(a, shift) + (channel(b, shift) - channel(a, shift)) * wx;
        const double bottom2 = channel(c, shift) + (channel(d, shift) - channel(c, shift)) * wx;
        out[k] = uint32_t(std::clamp(int32_t(top2 + (bottom2 - top2) * wy + 0.5), 0, 255));
    }
    return game::rgb(out[0], out[1], out[2]);
}

std::string LuaGame::captureLastScene() {
    if (lastScene_.width <= 0 || lastScene_.height <= 0) return std::string();
    auto picture = std::make_shared<Surface>(lastScene_.width, lastScene_.height);
    for (size_t i = 0; i < picture->pixels.size() && i < lastScene_.pixels.size(); ++i) picture->pixels[i] = lastScene_.pixels[i] | 0xFF000000u;
    // (Games 22 to 25 and 01R: the facade copies the frame's render target, into which the interface's panels are drawn
    // as well (they lie between the target's start and its end in the interface's back-to-front order), so whatever the
    // interface drew over the scene's part is in it. Here each of the scene's points is taken from the last frame where
    // the frame no longer shows the scene's own enlarged point there, at the point's middle.)
    const Surface& frame = inScene_ ? frameKept_ : screen_;
    const double x = lastSceneX_, y = lastSceneY_, scale = lastSceneScale_;
    if (drawing_ && scale > 0 && frame.width > 0 && frame.height > 0) {
        for (int32_t py = 0; py < lastScene_.height; ++py) {
            const int32_t sy = int32_t(std::floor(y + (py + 0.5) * scale));
            if (sy < 0 || sy >= frame.height) continue;
            for (int32_t px = 0; px < lastScene_.width; ++px) {
                const int32_t sx = int32_t(std::floor(x + (px + 0.5) * scale));
                if (sx < 0 || sx >= frame.width) continue;
                const uint32_t shown = frame.pixels[size_t(sy) * size_t(frame.width) + size_t(sx)] | 0xFF000000u;
                if (shown != (enlargedPoint(lastScene_, x, y, scale, sx, sy) | 0xFF000000u)) {
                    picture->pixels[size_t(py) * size_t(lastScene_.width) + size_t(px)] = shown;
                }
            }
        }
    }
    const std::string name = keepCapture(std::move(picture));
    if (!drawing_) undrawnCaptures_.insert(name);
    return name;
}

std::string LuaGame::keepCapture(std::shared_ptr<Surface> picture) {
    // (Games 22 to 25 and 01R, as game 22 names them: the milliseconds the computer has run and "_SSPIC"; here the
    // milliseconds of the steady clock. Elsewhere, named as no picture of a game's archives is.)
    std::string name;
    if (has(Feature::captureNamedByClock)) {
        uint64_t ms = uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
        do name = std::to_string(ms++) + "_SSPIC";
        while (captures_.count(name));
    } else {
        do name = "KrolShot" + std::to_string(nextCapture_++);
        while (captures_.count(name));
    }
    captures_[name] = std::move(picture);
    return name;
}

std::string LuaGame::filmPicture(const std::string& film) {
    const std::string name = "film|" + film;
    if (captures_.count(name)) return name;
    const std::unique_ptr<Video> video = resources_.video(film);
    if (!video || video->frameCount() == 0) return "";
    captures_[name] = std::make_shared<const Surface>(game::toSurface(video->frame(0), false));
    return name;
}

std::shared_ptr<const Surface> LuaGame::pictureNamed(const std::string& name) {
    if (auto picture = captured(name)) return picture;
    const size_t colon = name.find(':');
    if (colon != std::string::npos) {
        if (auto picture = resources_.imageFrom(name.substr(0, colon), name.substr(colon + 1))) return picture;
        // (A screenshot given to the interface, which names its pictures with its own archive: the save dialog's.)
        if (auto picture = captured(name.substr(colon + 1))) return picture;
        return resources_.image(name.substr(colon + 1));
    }
    return resources_.image(name);
}

void LuaGame::setHoleMask(double x, double y, const std::string& picture, const Rect& part) {
    setHole(0, 0, 0);
    holePart_ = part;
    try {
        holeMask_ = pictureNamed(picture);
    } catch (const std::exception&) {
        holeMask_.reset();
    }
    if (!holeMask_ || holeMask_->width <= 0) return;
    if (holePart_.empty()) holePart_ = holeMask_->bounds();
    holeX_ = x;
    holeY_ = y;
    holeRadius_ = 1;  // (any number above zero: the shape is the picture's)
}

void LuaGame::setHoleMaskPlaced(const std::string& picture, const Rect& part, const Rect& onScreen, const double m[6]) {
    setHoleMask(0, 0, picture, part);
    if (holeRadius_ == 0) return;
    const double det = m[0] * m[3] - m[1] * m[2];
    if (onScreen.empty() || (det > -1e-9 && det < 1e-9)) {
        setHole(0, 0, 0);
        return;
    }
    holePlaced_ = true;
    holeOn_ = onScreen;
    for (int i = 0; i < 6; ++i) holeM_[i] = m[i];
}

void LuaGame::drawImage(const std::string& name, const Rect& source, int32_t x, int32_t y) {
#ifdef KROL_TEST_TOOLS
    if (testPointerNext_) {
        testPointer_ = {true, name, source, x, y};
        testPointerNext_ = false;
    }
#endif
    try {
        const std::shared_ptr<const Surface> picture = pictureNamed(name);
        if (!drawing_) return;
        if (holeRadius_ != 0) {
            const Rect from = source.empty() ? picture->bounds() : source;
            const double same[6] = {1, 0, 0, 1, 0, 0};
            const uint32_t plain[4] = {255, 255, 255, 255};
            drawMoved(*picture, from, Rect{x, y, x + from.width(), y + from.height()}, same, plain);
            return;
        }
        game::blit(screen_, x, y, *picture, source.empty() ? picture->bounds() : source, clip_);
    } catch (const std::exception& ex) {
        missingPicture(name, ex.what());
    }
}

void LuaGame::fillRect(const Rect& area, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    const Rect in = area.clipped(clip_);
    if (in.empty() || a == 0 || !drawing_) return;
    for (int32_t y = in.top; y < in.bottom; ++y) {
        uint32_t* row = &screen_.pixels[size_t(y) * screen_.width];
        for (int32_t x = in.left; x < in.right; ++x) {
            const uint32_t p = row[x];
            const uint32_t pr = p & 0xFF, pg = (p >> 8) & 0xFF, pb = (p >> 16) & 0xFF;
            row[x] = game::rgb((r * a + pr * (255 - a)) / 255, (g * a + pg * (255 - a)) / 255, (b * a + pb * (255 - a)) / 255);
        }
    }
}

void LuaGame::drawImageMoved(const std::string& name, const Rect& sourceAsked, const Rect& onScreen, const double m[6], const uint32_t tint[4]) {
    std::shared_ptr<const Surface> picture;
    try {
        picture = pictureNamed(name);
    } catch (const std::exception& ex) {
        missingPicture(name, ex.what());
        return;
    }
    drawMoved(*picture, sourceAsked, onScreen, m, tint);
}

void LuaGame::drawMoved(const Surface& from, const Rect& sourceAsked, const Rect& onScreen, const double m[6], const uint32_t tint[4]) {
    const Surface* picture = &from;
    const Rect source = (sourceAsked.empty() ? picture->bounds() : sourceAsked).clipped(picture->bounds());
    if (source.empty() || onScreen.empty() || tint[0] == 0 || !drawing_) return;
    const double det = m[0] * m[3] - m[1] * m[2];
    if (det > -1e-9 && det < 1e-9) return;
    // Where the rectangle's corners go, for the part of the screen to visit.
    double minX = 1e18, minY = 1e18, maxX = -1e18, maxY = -1e18;
    const double corners[4][2] = {{double(onScreen.left), double(onScreen.top)}, {double(onScreen.right), double(onScreen.top)},
                                  {double(onScreen.left), double(onScreen.bottom)}, {double(onScreen.right), double(onScreen.bottom)}};
    for (const auto& c : corners) {
        const double x = c[0] * m[0] + c[1] * m[2] + m[4], y = c[0] * m[1] + c[1] * m[3] + m[5];
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
    }
    if (maxX < 0 || maxY < 0 || minX > screen_.width || minY > screen_.height) return;
    const Rect visit = Rect{int32_t(std::max(minX, 0.0)) - 1, int32_t(std::max(minY, 0.0)) - 1, int32_t(std::min(maxX, 4000.0)) + 2,
                            int32_t(std::min(maxY, 4000.0)) + 2}.clipped(clip_);
    const double sx = double(source.width()) / onScreen.width(), sy = double(source.height()) / onScreen.height();
    // (Games 22 to 25, 01R and D01: after every sprite begin the picture's filtering is set to the linear one, so a
    // picture moved by other than whole points, scaled or turned is drawn from the four nearest points blended, clamped
    // at the picture's edges. A move by whole points at its own size takes each point as it is.)
    const bool wholeMove = m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 1 && m[4] == std::floor(m[4]) && m[5] == std::floor(m[5]) &&
                           source.width() == onScreen.width() && source.height() == onScreen.height();
    const bool smooth = has(Feature::spritesFilteredLinear) && !wholeMove;
    if (wholeMove && holeRadius_ == 0) {
        // (Moved by whole points at its own size, with no hole: each screen point takes the picture's point that many
        // points back, as the general way below works it out, here counted in whole numbers.)
        const int32_t offX = int32_t(m[4]) + onScreen.left - source.left, offY = int32_t(m[5]) + onScreen.top - source.top;
        const int32_t fromX = std::max(visit.left, source.left + offX), toX = std::min(visit.right, source.right + offX);
        const int32_t fromY = std::max(visit.top, source.top + offY), toY = std::min(visit.bottom, source.bottom + offY);
        for (int32_t y = fromY; y < toY; ++y) {
            uint32_t* row = &screen_.pixels[size_t(y) * screen_.width];
            const uint32_t* from = &picture->pixels[size_t(y - offY) * picture->width];
            for (int32_t x = fromX; x < toX; ++x) {
                const uint32_t p = from[x - offX];
                const uint32_t a = (p >> 24) * tint[0] / 255;
                if (a == 0) continue;
                const uint32_t r = (p & 0xFF) * tint[1] / 255, g = ((p >> 8) & 0xFF) * tint[2] / 255, b = ((p >> 16) & 0xFF) * tint[3] / 255;
                const uint32_t q = row[x];
                row[x] = game::rgb((r * a + (q & 0xFF) * (255 - a)) / 255, (g * a + ((q >> 8) & 0xFF) * (255 - a)) / 255,
                                   (b * a + ((q >> 16) & 0xFF) * (255 - a)) / 255);
            }
        }
        return;
    }
    for (int32_t y = visit.top; y < visit.bottom; ++y) {
        uint32_t* row = &screen_.pixels[size_t(y) * screen_.width];
        for (int32_t x = visit.left; x < visit.right; ++x) {
            // Back through the transform to the untransformed rectangle, and from there into the picture.
            if (holeRadius_ != 0) {
                // (A radius below zero turns it about: only what is inside the round is drawn.)
                const double dx = x + 0.5 - holeX_, dy = y + 0.5 - holeY_;
                bool inside = dx * dx + dy * dy < holeRadius_ * holeRadius_;
                if (holeMask_ && holePlaced_) {
                    // (The mask laid into its rectangle through its matrix, as a picture is drawn: the point taken back
                    // through the matrix, and from the rectangle into the mask's part.)
                    const double hd = holeM_[0] * holeM_[3] - holeM_[1] * holeM_[2];
                    const double hx = x + 0.5 - holeM_[4], hy = y + 0.5 - holeM_[5];
                    const double ux = (hx * holeM_[3] - hy * holeM_[2]) / hd, uy = (hy * holeM_[0] - hx * holeM_[1]) / hd;
                    const double fx = (ux - holeOn_.left) * holePart_.width() / holeOn_.width();
                    const double fy = (uy - holeOn_.top) * holePart_.height() / holeOn_.height();
                    const int32_t mx = holePart_.left + int32_t(std::floor(fx)), my = holePart_.top + int32_t(std::floor(fy));
                    inside = fx >= 0 && fy >= 0 && mx < holePart_.right && my < holePart_.bottom && mx >= 0 && my >= 0 &&
                             mx < holeMask_->width && my < holeMask_->height &&
                             (holeMask_->pixels[size_t(my) * size_t(holeMask_->width) + size_t(mx)] >> 24) != 0;
                } else if (holeMask_) {
                    // (The mask's own shape: where the picture, its middle at the hole's place, is not see-through.)
                    // (The part of the mask picture the record names, its middle at the point: the left and top
                    // edges half its size away, rounded up, as the original places it.)
                    const int32_t mx = holePart_.left + int32_t(std::floor(dx)) + (holePart_.width() + 1) / 2;
                    const int32_t my = holePart_.top + int32_t(std::floor(dy)) + (holePart_.height() + 1) / 2;
                    inside = mx >= holePart_.left && my >= holePart_.top && mx < holePart_.right && my < holePart_.bottom &&
                             mx >= 0 && my >= 0 && mx < holeMask_->width && my < holeMask_->height &&
                             (holeMask_->pixels[size_t(my) * size_t(holeMask_->width) + size_t(mx)] >> 24) != 0;
                }
                if (inside == (holeRadius_ > 0)) continue;
            }
            const double px = x + 0.5 - m[4], py = y + 0.5 - m[5];
            const double ux = (px * m[3] - py * m[2]) / det, uy = (py * m[0] - px * m[1]) / det;
            const double fx = (ux - onScreen.left) * sx, fy = (uy - onScreen.top) * sy;
            if (fx < 0 || fy < 0 || fx >= source.width() || fy >= source.height()) continue;
            uint32_t p = picture->pixels[size_t(source.top + int32_t(fy)) * picture->width + size_t(source.left + int32_t(fx))];
            if (smooth) {
                const double tx = source.left + fx - 0.5, ty = source.top + fy - 0.5;
                const double fx0 = std::floor(tx), fy0 = std::floor(ty);
                const double wx = tx - fx0, wy = ty - fy0;
                const int32_t lastX = int32_t(picture->width) - 1, lastY = int32_t(picture->height) - 1;
                const int32_t x0 = std::clamp(int32_t(fx0), 0, lastX), x1 = std::clamp(int32_t(fx0) + 1, 0, lastX);
                const int32_t y0 = std::clamp(int32_t(fy0), 0, lastY), y1 = std::clamp(int32_t(fy0) + 1, 0, lastY);
                const uint32_t p00 = picture->pixels[size_t(y0) * picture->width + size_t(x0)], p10 = picture->pixels[size_t(y0) * picture->width + size_t(x1)];
                const uint32_t p01 = picture->pixels[size_t(y1) * picture->width + size_t(x0)], p11 = picture->pixels[size_t(y1) * picture->width + size_t(x1)];
                uint32_t blended = 0;
                for (int shift = 0; shift < 32; shift += 8) {
                    const double c = ((p00 >> shift) & 0xFF) * (1 - wx) * (1 - wy) + ((p10 >> shift) & 0xFF) * wx * (1 - wy) +
                                     ((p01 >> shift) & 0xFF) * (1 - wx) * wy + ((p11 >> shift) & 0xFF) * wx * wy;
                    blended |= uint32_t(std::clamp(int32_t(c + 0.5), 0, 255)) << shift;
                }
                p = blended;
            }
            const uint32_t a = (p >> 24) * tint[0] / 255;
            if (a == 0) continue;
            const uint32_t r = (p & 0xFF) * tint[1] / 255, g = ((p >> 8) & 0xFF) * tint[2] / 255, b = ((p >> 16) & 0xFF) * tint[3] / 255;
            const uint32_t q = row[x];
            row[x] = game::rgb((r * a + (q & 0xFF) * (255 - a)) / 255, (g * a + ((q >> 8) & 0xFF) * (255 - a)) / 255,
                               (b * a + ((q >> 16) & 0xFF) * (255 - a)) / 255);
        }
    }
}

void LuaGame::setTextLook(game::TextLook look) { fonts_->look(look); }

void LuaGame::setFont(const std::string& kind, Bytes file) {
    if (!fonts_->set(kind, std::move(file))) log("the typeface given for " + kind + " could not be read");
}

double LuaGame::drawText(const std::string& text, const std::string& kind, double height, const Rect& in, int alignX, int alignY, bool wrap,
                         const uint32_t color[4], bool measureOnly) {
    return fonts_->draw(measureOnly || !drawing_ ? nullptr : &screen_, clip_, text, kind, height, in, alignX, alignY, wrap, color, measureOnly ? &textWide_ : nullptr);
}

void LuaGame::start() {
    lua_getglobal(L_, "krol_start");
    lua_newtable(L_);
    // An order for a game whose start-up scripts have plain names and that is neither the first Dossier game nor game
    // 19 (which take `plainFlagsFirst`); no packaged title reaches it.
    const std::vector<const char*> plainFontFirst = {"FONT", "FLAGS", "INVENTORY", "CURSORS", "AUTOTEXT", "CONVO", "UI_TEXT", "BOOT", "PUI_DEFAULT_BOOT", "UI_MAIN"};
    // (The first Dossier game: the flags, items, pointer shapes, text, spoken lines and boot script; then the player's
    // part: its archive's boot script, its text, the typefaces, and the interface.)
    const std::vector<const char*> plainFlagsFirst = {"FLAGS", "INVENTORY", "CURSORS", "AUTOTEXT", "CONVO", "BOOT", "PUI_DEFAULT_BOOT", "UI_TEXT", "FONT", "UI_MAIN"};
    // (Games 22 to 25 and 01R: the flags, the values and the strings (game 22 has neither), the
    // items, the pointer shapes and the boot script, then the boot's text files; then the starting player's part (its
    // archive's boot script, its text, the typefaces and the interface's main scene), then the managers' stream. The
    // prelude runs the typefaces' script in the player's part, where the managers' entry stands here (see
    // `KrolBoot.runStartScripts`). Games 20, 21 and D02 take their own list, 26 to 32 the framework's.)
    const std::vector<const char*> withManagers = {"FLAGS_SC", "VARS_SC", "STRS_SC", "INVENTORY_SC", "CURSORS_SC", "BOOT_SC", "FONT_SC", "MANAGERMAIN_SC"};
    // (Games 26 to 32: the start-up scripts in the original's order (the brain's from game 27
    // on), then the system streams' scenes (managers, cheats, main, interface) and the four scripts every scene's state
    // runs first. These are the entries' names; framework/41_startup.lua takes each from the package's program text where it has
    // it, and runs them (see `krol_start` there).)
    const std::vector<const char*> framework = {"FLAGS_SC", "VARS_SC", "STRS_SC", "BRAIN_SC", "FONTS_SC", "INVENTORYINIT_SC", "CURSORS_SC",
                                                "ENVS_SC", "AUTOTEXTBOOT_SC", "BUILDNUMBER_SC", "MANAGER_MAIN_SC", "CHEAT_MAIN_SC", "S0", "UI_MAIN_SC",
                                                "MATH_SC", "FADER_SC", "STRING_SC", "SCRIPTINGSHORTCUTS_SC"};
    if (!resources_.has("BOOT") && !resources_.has("BOOT_SC") && !resources_.has("AUTOTEXTBOOT_SC")) {
        log("this game is of a later scripted kind (its interface too is built by scripts), which the engine does not run yet");
        lua_pop(L_, 2);
        return;
    }
    // (Games 20 and 21: the flags, items, pointer shapes and boot script; then the boot's text files, the starting
    // player's part (its boot script and its text), the typefaces and the interface, which the prelude runs where the
    // typefaces' script stands here (see KrolBoot.runStartScripts). Game 19 takes the first Dossier game's order; the
    // second Dossier game, that of games 20 and 21.)
    const std::vector<const char*> shortList = {"FLAGS_SC", "INVENTORY_SC", "CURSORS_SC", "BOOT_SC", "FONT_SC"};
    const std::vector<const char*>& scripts = resources_.has("BOOT") ? (has(Feature::startListFontAfterBoot) ? plainFlagsFirst : plainFontFirst)
                                             : has(Feature::startListFramework) ? framework
                                             : has(Feature::startListShort) ? shortList : withManagers;
    // (The second Dossier game: the names in its start list are the original's own, from the package (rule
    // "startup-scripts"), upper-cased as the prelude knows them; the list above stands in where the package lacks
    // them.)
    static const char* const packageNameKeys[] = {"flags", "inventory", "cursors", "boot", "font"};
    const bool namesFromPackage = has(Feature::startNamesFromPackage) && &scripts == &shortList;
    int n = 0;
    for (size_t i = 0; i < scripts.size(); ++i) {
        std::string script = scripts[i];
        if (namesFromPackage && i < sizeof(packageNameKeys) / sizeof(packageNameKeys[0])) {
            std::string placed = programText("startup-scripts", packageNameKeys[i]);
            if (!placed.empty()) {
                for (char& c : placed) c = char(std::toupper(static_cast<unsigned char>(c)));
                script = placed;
            }
        }
        lua_pushstring(L_, script.c_str());
        lua_rawseti(L_, -2, ++n);
    }
    if (lua_pcall(L_, 1, 0, 0) != 0) {
        log(std::string("start stopped: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
    }
}

void LuaGame::pointer(int32_t x, int32_t y, bool down, bool rightDown) {
    pointerX_ = x;
    pointerY_ = y;
    // (Clicks as games 22 to 25 and 01R keep them, as in game 22: a button's going down marks it pressed and forgets
    // any press of the other; its letting go after that marks a click, told at the next frame. So a press and a letting
    // go between two frames still make a click. See krol.pointer.)
    if (down && !pointerDown_) {
        leftState_ = 1;
        rightState_ = 0;
    } else if (!down && pointerDown_ && leftState_ == 1) {
        leftState_ = 2;
    }
    if (rightDown && !rightDown_) {
        rightState_ = 1;
        leftState_ = 0;
    } else if (!rightDown && rightDown_ && rightState_ == 1) {
        rightState_ = 2;
    }
    pointerDown_ = down;
    rightDown_ = rightDown;
}

bool LuaGame::wantsSlider() {
    lua_getglobal(L_, "krol_slide_wanted");
    const bool wanted = lua_toboolean(L_, -1) != 0;
    lua_pop(L_, 1);
    return wanted;
}

void LuaGame::sliderRange(double& left, double& right) {
    left = 0;
    right = double(screen_.width);
    lua_getglobal(L_, "krol_slide_left");
    lua_getglobal(L_, "krol_slide_right");
    if (lua_isnumber(L_, -2) && lua_isnumber(L_, -1) && lua_tonumber(L_, -1) > lua_tonumber(L_, -2) + 1) {
        left = lua_tonumber(L_, -2);
        right = lua_tonumber(L_, -1);
    }
    lua_pop(L_, 2);
}

double LuaGame::sliderShare() {
    double left, right;
    sliderRange(left, right);
    return std::clamp((double(pointerX_) - left) / (right - 1 - left), 0.0, 1.0);
}

void LuaGame::slide(double share) {
    double left, right;
    sliderRange(left, right);
    pointerX_ = int32_t(left + std::clamp(share, 0.0, 1.0) * (right - 1 - left) + 0.5);
    if (pointerY_ < 0) pointerY_ = screen_.height / 2;
}

// A frame that goes on and on is stopped: the scripts or the engine's own Lua are in a loop with no end, and the game
// would stand frozen for good. The frame is given up with a line in the log saying where it was; the next frame is
// tried as usual. (The measure, some hundreds of millions of steps, is far beyond what any frame takes.)
namespace {
uint32_t frameSteps = 0;
void frameHook(lua_State* L, lua_Debug*) {
    if (++frameSteps > 300) {
        // (Not counted afresh: every level of the scripts that would catch the error and go on is stopped in turn.)
        std::string where = "a frame ran without end and was given up, at";
        lua_Debug level;
        for (int depth = 0; depth < 8 && lua_getstack(L, depth, &level); ++depth) {
            if (!lua_getinfo(L, "Sl", &level)) break;
            std::string file = level.short_src;
            const size_t slash = file.find_last_of("\\/");
            if (slash != std::string::npos) file = file.substr(slash + 1);
            where += " " + file + ":" + std::to_string(level.currentline);
        }
        if (frameSteps == 301) std::fprintf(stderr, "%s\n", where.c_str());
        lua_pushstring(L, where.c_str());
        lua_error(L);
    }
}
}  // namespace

void LuaGame::tick(uint32_t deltaMs) {
    mixer_.pass(deltaMs);  // (with no device pulling the mix: see Mixer::setGameClock)
    const bool guarded = lua_gethook(L_) == nullptr || lua_gethook(L_) == frameHook;
    if (guarded) {
        frameSteps = 0;
        lua_sethook(L_, frameHook, LUA_MASKCOUNT, 1000000);
    }
    clicked_ = pointerWasDown_ && !pointerDown_;
    pressedNow_ = pointerDown_ && !pointerWasDown_;
    pointerWasDown_ = pointerDown_;
    rightClicked_ = rightWasDown_ && !rightDown_;
    rightWasDown_ = rightDown_;
    clickEvent_ = leftState_ == 2;
    if (clickEvent_) leftState_ = 0;
    rightClickEvent_ = rightState_ == 2;
    if (rightClickEvent_) rightState_ = 0;
    wheelNotches_ = wheelUnits_ / 120;
    wheelUnits_ -= wheelNotches_ * 120;
    wheelMessages_.swap(wheelQueue_);
    wheelQueue_.clear();
    pointerLeftNow_ = pointerLeftQueued_;
    pointerLeftQueued_ = false;
    clearClip();
    setHole(0, 0, 0);
    if (drawing_) game::fill(screen_, screen_.bounds(), game::rgb(0, 0, 0));
#ifdef KROL_TEST_TOOLS
    testPointer_.drawn = false;
    testPointerNext_ = false;
    testInTick_ = true;
#endif
    lua_getglobal(L_, "krol_tick");
    lua_pushinteger(L_, lua_Integer(deltaMs));
    if (lua_pcall(L_, 1, 0, 0) != 0) {
        log(std::string("a frame stopped: ") + lua_tostring(L_, -1));
        lua_pop(L_, 1);
    }
#ifdef KROL_TEST_TOOLS
    testInTick_ = false;
#endif
    // (A frame stopped while its scene was being drawn: the screen is the whole frame again, the scene left off.)
    if (inScene_) endScene(0, 0, 0);
    // (Games 26 to 32: the frame shown kept, for a frame the original does not draw: see holdFrame.)
    if (has(Feature::shownFrameHeld) && drawing_) {
        shown_.width = screen_.width;
        shown_.height = screen_.height;
        shown_.pixels = screen_.pixels;
        shown_.letters = screen_.letters;
        hasShown_ = true;
    }
    typed_.clear();
    keys_.clear();
    wheelNotches_ = 0;
    wheelMessages_.clear();
    pointerLeftNow_ = false;
    // (The guard is left on: what the platform asks of the scripts between frames is watched too, counted with the
    // frame.)
}

#ifdef KROL_TEST_TOOLS
namespace {

void putSurface(testaids::ByteWriter& w, const Surface& s) {
    w.u32(uint32_t(s.width));
    w.u32(uint32_t(s.height));
    w.bytes(s.pixels.data(), s.pixels.size() * sizeof(uint32_t));
}

Surface takeSurface(testaids::ByteReader& r) {
    Surface s;
    s.width = int32_t(r.u32());
    s.height = int32_t(r.u32());
    const Bytes pixels = r.bytes();
    s.pixels.resize(pixels.size() / sizeof(uint32_t));
    if (!pixels.empty()) std::memcpy(s.pixels.data(), pixels.data(), s.pixels.size() * sizeof(uint32_t));
    return s;
}

}  // namespace

bool LuaGame::snapshot(std::map<std::string, Bytes>& parts, std::string& why) {
    if (inScene_ || !log_.empty()) {
        why = "a frame is under way";
        return false;
    }
    if (!snapshotLua(L_, this, parts["lua"], why)) return false;
    parts["chance"] = chanceState();
    if (!mixer_.snapshot(parts["mixer"], [this](const Sound* s) { return resources_.soundName(s); })) {
        why = "a sound of no name is playing";
        return false;
    }
    testaids::ByteWriter w;
    w.u32(uint32_t(movies_.size()));
    for (const auto& [id, m] : movies_) {
        w.i64(id);
        w.text(m.name);
        w.f64(m.volume);
        w.u32(m.loudness);
        w.f64(m.exactLoudness);
        w.u8(m.soundStarted);
        w.text(m.track ? resources_.soundName(m.track.get()) : std::string());
    }
    w.i64(nextMovie_);
    w.u32(uint32_t(captures_.size()));
    for (const auto& [name, picture] : captures_) {
        w.text(name);
        putSurface(w, *picture);
    }
    w.i64(nextCapture_);
    w.u32(uint32_t(undrawnCaptures_.size()));
    for (const std::string& name : undrawnCaptures_) w.text(name);
    w.u8(bytesUndrawn_);
    w.text(undrawnRead_);
    putSurface(w, screen_);
    putSurface(w, shown_);
    w.u8(hasShown_);
    putSurface(w, lastScene_);
    w.f64(lastSceneX_);
    w.f64(lastSceneY_);
    w.f64(lastSceneScale_);
    for (int32_t v : {pointerX_, pointerY_, int32_t(wheelUnits_), int32_t(wheelNotches_), int32_t(messageUnits_), int32_t(wheelLines_),
                      int32_t(doubleClickMs_), int32_t(doubleClickWidth_), int32_t(doubleClickHeight_), int32_t(leftState_),
                      int32_t(rightState_), int32_t(windowMode_), int32_t(windowModeChosen_)}) {
        w.i64(v);
    }
    for (bool b : {pointerLeftQueued_, pointerLeftNow_, windowActive_, copied_, pointerDown_, pointerWasDown_, clicked_, pressedNow_,
                   rightDown_, rightWasDown_, rightClicked_, clickEvent_, rightClickEvent_, quitAsked_, modern_}) {
        w.u8(b);
    }
    w.text(typed_);
    w.u32(uint32_t(keys_.size()));
    for (int k : keys_) w.i64(k);
    w.u32(uint32_t(wheelQueue_.size()));
    for (int n : wheelQueue_) w.i64(n);
    w.u32(uint32_t(wheelMessages_.size()));
    for (int n : wheelMessages_) w.i64(n);
    w.text(clipboard_);
    w.f64(textWide_);
    w.text(endMessage_);
    w.text(endCaption_);
    w.u32(uint32_t(saidMissing_.size()));
    for (const std::string& said : saidMissing_) w.text(said);
    parts["engine"] = std::move(w.out);
    return true;
}

bool LuaGame::restoreSnapshot(const std::map<std::string, Bytes>& parts, std::string& why) {
    const auto at = [&](const char* tag) -> const Bytes& {
        const auto found = parts.find(tag);
        if (found == parts.end()) throw Error(std::string("a checkpoint has no ") + tag);
        return found->second;
    };
    try {
        closeMovie(0);
        if (!restoreLua(L_, this, at("lua"), why)) return false;
        setChanceState(at("chance"));
        mixer_.restoreSnapshot(at("mixer"), [this](const std::string& name) { return resources_.soundNamed(name); });
        testaids::ByteReader r(at("engine"));
        for (uint32_t n = r.u32(); n > 0; --n) {
            const int id = int(r.i64());
            Movie m;
            m.name = r.text();
            m.volume = r.f64();
            m.loudness = r.u32();
            m.exactLoudness = r.f64();
            m.soundStarted = r.u8() != 0;
            const std::string track = r.text();
            m.video = resources_.video(m.name);
            if (!m.video) throw Error("a checkpoint's film " + m.name + " could not be opened again");
            if (!track.empty()) m.track = resources_.soundNamed(track);
            movies_[id] = std::move(m);
        }
        nextMovie_ = int(r.i64());
        captures_.clear();
        for (uint32_t n = r.u32(); n > 0; --n) {
            const std::string name = r.text();
            captures_[name] = std::make_shared<const Surface>(takeSurface(r));
        }
        nextCapture_ = int(r.i64());
        undrawnCaptures_.clear();
        for (uint32_t n = r.u32(); n > 0; --n) undrawnCaptures_.insert(r.text());
        bytesUndrawn_ = r.u8() != 0;
        undrawnRead_ = r.text();
        screen_ = takeSurface(r);
        shown_ = takeSurface(r);
        hasShown_ = r.u8() != 0;
        lastScene_ = takeSurface(r);
        lastSceneX_ = r.f64();
        lastSceneY_ = r.f64();
        lastSceneScale_ = r.f64();
        for (int* v : {&pointerX_, &pointerY_, &wheelUnits_, &wheelNotches_, &messageUnits_, &wheelLines_, &doubleClickMs_, &doubleClickWidth_,
                       &doubleClickHeight_, &leftState_, &rightState_, &windowMode_, &windowModeChosen_}) {
            *v = int(r.i64());
        }
        for (bool* b : {&pointerLeftQueued_, &pointerLeftNow_, &windowActive_, &copied_, &pointerDown_, &pointerWasDown_, &clicked_, &pressedNow_,
                        &rightDown_, &rightWasDown_, &rightClicked_, &clickEvent_, &rightClickEvent_, &quitAsked_, &modern_}) {
            *b = r.u8() != 0;
        }
        typed_ = r.text();
        keys_.clear();
        for (uint32_t n = r.u32(); n > 0; --n) keys_.push_back(int(r.i64()));
        wheelQueue_.clear();
        for (uint32_t n = r.u32(); n > 0; --n) wheelQueue_.push_back(int(r.i64()));
        wheelMessages_.clear();
        for (uint32_t n = r.u32(); n > 0; --n) wheelMessages_.push_back(int(r.i64()));
        clipboard_ = r.text();
        textWide_ = r.f64();
        endMessage_ = r.text();
        endCaption_ = r.text();
        saidMissing_.clear();
        for (uint32_t n = r.u32(); n > 0; --n) saidMissing_.push_back(r.text());
        clearClip();
        setHole(0, 0, 0);
        log_.clear();
        return true;
    } catch (const std::exception& ex) {
        why = ex.what();
        return false;
    }
}
#endif

}  // namespace krol::lua
