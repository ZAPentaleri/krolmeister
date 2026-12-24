// Part of the Krolmeister Project (2019-2026).
// A first look at the games whose logic is in Lua scripts: runs a package's compiled scripts in the Lua
// interpreter with a stand-in for the game engine's own objects, and prints what the scripts ask of them.
//
//   krollua PACKAGE SCRIPT [SCRIPT...]     run the named scripts in order (names as in the archives)
//   krollua PACKAGE write OUT SCRIPT [SCRIPT...]   write each named script's compiled form into the folder OUT,
//                                          for study (it is the game's own content: never to be kept in the project)
//   krollua PACKAGE sweep [SECONDS]        go to every numbered scene in turn for that long each (2 if not said)
//                                          and print what the log says of each
//   krollua PACKAGE loadcheck [SECONDS]    the load check (loadcheck.h): every picture, film (every frame unless
//                                          KROL_FILM_ENDS is set), sound and sheet decoded, every script read by the
//                                          interpreter, then the sweep (0.3 seconds a scene if not said); failures
//                                          printed as "FAILED KIND NAME: WHY"; KROL_SCENE_SETUP names a file of
//                                          set-ups by scene (see there)
//   krollua PACKAGE keptstate FOLDER [remove]   what Clear saved state (DD-035) finds in a folder of saves
//   krollua PACKAGE contentcheck [all]     the package's compiled scripts checked against the released games' (with
//                                          "all", every entry a script can be read from), and the game opened without
//                                          and with the player's go-ahead; KROL_OPEN_UNRECOGNIZED=1 gives the other
//                                          commands the go-ahead
//   krollua PACKAGE play SECONDS OUT [EVERY_MS [click X Y AT_MS | move X Y AT_MS | type TEXT - AT_MS | key CODE - AT_MS
//   | goto SCENE FLAGS AT_MS]...]
//                                          run the game itself (see src/lua/luagame.h) for that long, unheard, and
//                                          save its screen into OUT every so often (shot-MS.png) with its log
//   krollua PACKAGE replay ROUTE [OUT [EVERY_MS]]   a noted run gone again (see replayCommand), its screen kept in OUT
//                                          every so often; KROL_NO_WASTE=1 nothing made that nobody looks at,
//                                          KROL_CHECKPOINTS=FOLDER[,EVERY[,scenes]] checkpoints kept, KROL_RESUME=LINE
//                                          gone on from the nearest one, KROL_REPLAY_SCENES and KROL_REPLAY_STATE what
//                                          two replays are compared by (docs/testing.md, "Replaying a route faster")
//
// Any global a script reads that does not exist comes into being as a recorder: calling it, calling a
// method on it or reading a field of it is printed (once for each different name) and gives back another
// recorder, so that a script runs on to its end and shows everything it reaches for.

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iostream>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "archive/ciftree.h"
#include "game/gfx.h"
#include "game/program_box.h"
#include "game/fonts.h"
#include "client/opening.h"
#include "lua/luagame.h"
#include "lua/script_check.h"
#include "archive/package.h"
#include "testaids/checkpoints.h"
#include "testaids/loadcheck.h"
#include "testaids/savepng.h"
#ifdef KROL_TEST_TOOLS
#include "testaids/testhooks.h"
#endif

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

using namespace krol;

namespace {

// The libraries the tool's own Lua uses beside the game's (its "lua" commands and traces): io, package and loadfile.
int toolLoadfile(lua_State* L) {
    const char* name = luaL_optstring(L, 1, nullptr);
    if (luaL_loadfile(L, name) == 0) return 1;
    lua_pushnil(L);
    lua_insert(L, -2);
    return 2;
}

void openToolLibraries(lua_State* L) {
    for (const auto& [open, name] : {std::pair<lua_CFunction, const char*>{luaopen_io, LUA_IOLIBNAME}, {luaopen_package, LUA_LOADLIBNAME}}) {
        lua_pushcfunction(L, open);
        lua_pushstring(L, name);
        lua_call(L, 1, 0);
    }
    lua_register(L, "loadfile", toolLoadfile);
}

std::vector<std::shared_ptr<const CifTree>> trees;
std::set<std::string> seen;
int depth = 0;

// (KROL_READ_LOG=FILE, sweep and loadcheck: which of the package's members, and which entries of its archives, the
// game read while the scenes were gone to; for the content-use survey. The load check's own decoding of every
// resource is not counted.)
class LoggingReader : public Reader {
public:
    explicit LoggingReader(ReaderPtr inner) : inner_(std::move(inner)) {}
    uint64_t size() const override { return inner_->size(); }
    void readAt(uint64_t offset, void* dst, size_t n) const override {
        inner_->readAt(offset, dst, n);
        if (!on) return;
        std::lock_guard<std::mutex> lock(mutex_);
        reads_.emplace_back(offset, uint64_t(n));
    }
    std::vector<std::pair<uint64_t, uint64_t>> reads() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return reads_;
    }
    const Reader& inner() const { return *inner_; }
    std::atomic<bool> on{true};

private:
    ReaderPtr inner_;
    mutable std::mutex mutex_;
    mutable std::vector<std::pair<uint64_t, uint64_t>> reads_;
};

void writeReadLog(const LoggingReader& log, GamePackage& package, const std::string& out) {
    struct Span {
        uint64_t start, end;
        std::string path;
    };
    std::vector<Span> members;
    for (const ZipArchive::Member& m : package.zip().members()) {
        uint8_t head[30];
        log.inner().readAt(m.headerOffset, head, sizeof(head));
        const uint64_t data = m.headerOffset + 30 + le16(head + 26) + le16(head + 28);
        members.push_back({data, data + m.size, m.path});
    }
    std::sort(members.begin(), members.end(), [](const Span& a, const Span& b) { return a.start < b.start; });
    std::map<std::string, std::vector<Span>> entries;  // archive path -> its entries' payloads
    for (const Span& m : members) {
        const std::string low = lowerAscii(m.path);
        if (low.size() < 4 || (low.substr(low.size() - 4) != ".dat" && low.substr(low.size() - 4) != ".cal")) continue;
        std::vector<Span>& list = entries[m.path];
        try {
            for (const CifEntry& e : package.tree(m.path)->entries()) list.push_back({e.offset, e.offset + e.storedSize, e.name});
        } catch (const std::exception&) {
        }
        std::sort(list.begin(), list.end(), [](const Span& a, const Span& b) { return a.start < b.start; });
    }
    std::set<std::string> touched;
    for (const auto& [offset, n] : log.reads()) {
        auto it = std::upper_bound(members.begin(), members.end(), offset, [](uint64_t o, const Span& s) { return o < s.start; });
        if (it == members.begin()) continue;
        --it;
        if (offset >= it->end) continue;
        touched.insert("M\t" + it->path);
        const auto list = entries.find(it->path);
        if (list == entries.end()) continue;
        const uint64_t from = offset - it->start, to = from + n;
        auto e = std::upper_bound(list->second.begin(), list->second.end(), from, [](uint64_t o, const Span& s) { return o < s.start; });
        if (e != list->second.begin()) --e;
        for (; e != list->second.end() && e->start < to; ++e) {
            if (e->end > from) touched.insert("E\t" + it->path + "\t" + e->path);
        }
    }
    std::ofstream file(out);
    for (const std::string& line : touched) file << line << "\n";
}

const CifEntry* findScript(const std::string& name, const CifTree*& in) {
    for (const auto& tree : trees) {
        const CifEntry* e = tree->find(name);
        if (e && e->type == uint32_t(CifType::Script)) {
            in = tree.get();
            return e;
        }
    }
    return nullptr;
}

void note(const std::string& line) {
    if (seen.insert(line).second) std::printf("%*s%s\n", depth * 2, "", line.c_str());
}

// A short description of a Lua value, for the trace.
std::string describe(lua_State* L, int index, int room = 3) {
    switch (lua_type(L, index)) {
        case LUA_TNIL: return "nil";
        case LUA_TBOOLEAN: return lua_toboolean(L, index) ? "true" : "false";
        case LUA_TNUMBER: {
            char text[32];
            std::snprintf(text, sizeof text, "%g", lua_tonumber(L, index));
            return text;
        }
        case LUA_TSTRING: return std::string("\"") + lua_tostring(L, index) + "\"";
        case LUA_TFUNCTION: return "function";
        case LUA_TUSERDATA: {
            lua_getfenv(L, index);
            lua_getfield(L, -1, "name");
            std::string name = lua_isstring(L, -1) ? lua_tostring(L, -1) : "?";
            lua_pop(L, 2);
            return "<" + name + ">";
        }
        case LUA_TTABLE: {
            if (room <= 0) return "{...}";
            std::string out = "{";
            int count = 0;
            const int table = index < 0 ? lua_gettop(L) + index + 1 : index;
            lua_pushnil(L);
            while (lua_next(L, table)) {
                if (count++ < 8) {
                    out += (count > 1 ? ", " : "");
                    if (lua_type(L, -2) == LUA_TSTRING) out += std::string(lua_tostring(L, -2)) + "=";
                    out += describe(L, -1, room - 1);
                }
                lua_pop(L, 1);
            }
            return out + (count > 8 ? ", ...}" : "}");
        }
        default: return lua_typename(L, lua_type(L, index));
    }
}

int makeRecorder(lua_State* L, const std::string& name);

std::string recorderName(lua_State* L, int index) {
    lua_getfenv(L, index);
    lua_getfield(L, -1, "name");
    std::string name = lua_isstring(L, -1) ? lua_tostring(L, -1) : "?";
    lua_pop(L, 2);
    return name;
}

int recorderIndex(lua_State* L) {
    const std::string name = recorderName(L, 1);
    // What was stored in it comes back as it was.
    lua_getfenv(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 2);
    const std::string field = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : describe(L, 2);
    note("read  " + name + "." + field);
    return makeRecorder(L, name + "." + field);
}

int recorderNewIndex(lua_State* L) {
    lua_getfenv(L, 1);
    lua_pushvalue(L, 2);
    lua_pushvalue(L, 3);
    lua_rawset(L, -3);
    return 0;
}

int recorderCall(lua_State* L) {
    const std::string name = recorderName(L, 1);
    std::string args;
    // (A method call passes the object first; it is left out of what is printed if it is a recorder.)
    for (int i = 2; i <= lua_gettop(L); ++i) {
        if (i == 2 && lua_type(L, i) == LUA_TUSERDATA) continue;
        args += (args.empty() ? "" : ", ") + describe(L, i);
    }
    const size_t dot = name.rfind('.');
    // Every different call of the engine's own objects is printed; the same call with other numbers is not.
    std::string shape;
    for (char c : args) shape += (c >= '0' && c <= '9') ? '#' : c;
    if (seen.insert("call " + name + "(" + shape + ")").second) std::printf("%*scall  %s(%s)\n", depth * 2, "", name.c_str(), args.c_str());
    return makeRecorder(L, (dot == std::string::npos ? name : name.substr(dot + 1)) + "()");
}

int recorderOther(lua_State* L) {  // arithmetic, comparison and the like: a recorder again, or false
    lua_pushnumber(L, 0);
    return 1;
}

int makeRecorder(lua_State* L, const std::string& name) {
    lua_newuserdata(L, 1);
    lua_newtable(L);
    lua_pushstring(L, name.c_str());
    lua_setfield(L, -2, "name");
    lua_setfenv(L, -2);
    luaL_getmetatable(L, "recorder");
    lua_setmetatable(L, -2);
    return 1;
}

int missingGlobal(lua_State* L) {
    const std::string name = lua_tostring(L, 2);
    note("global " + name);
    makeRecorder(L, name);
    lua_pushvalue(L, 2);
    lua_pushvalue(L, -2);
    lua_rawset(L, 1);  // the same recorder from now on
    return 1;
}

int runScript(lua_State* L, const std::string& name) {
    const CifTree* tree = nullptr;
    const CifEntry* entry = findScript(name, tree);
    if (!entry) {
        std::printf("%*s(no script named %s)\n", depth * 2, "", name.c_str());
        return 0;
    }
    const Bytes code = tree->load(*entry);
    if (luaL_loadbuffer(L, reinterpret_cast<const char*>(code.data()), code.size(), name.c_str()) != 0) {
        std::printf("%*s%s could not be loaded: %s\n", depth * 2, "", name.c_str(), lua_tostring(L, -1));
        lua_pop(L, 1);
        return 0;
    }
    std::printf("%*s-- %s\n", depth * 2, "", name.c_str());
    ++depth;
    if (lua_pcall(L, 0, 0, 0) != 0) {
        std::printf("%*sstopped: %s\n", depth * 2, "", lua_tostring(L, -1));
        lua_pop(L, 1);
    }
    --depth;
    return 0;
}

// Scene:Include("NAME") runs another script: that much of the engine is real, so that the scripts' own
// framework (which is itself Lua) comes into being.
int sceneInclude(lua_State* L) {
    const char* name = lua_tostring(L, lua_gettop(L));
    if (name) runScript(L, name);
    return 0;
}

}  // namespace

// KROL_SOUND_OFF=1: the game run as a client runs it with sound off, its mixer on the game's own clock (see
// Mixer::setGameClock): the mix pulled here then gives silence and moves nothing.
bool soundOff() {
    const char* off = std::getenv("KROL_SOUND_OFF");
    return off && std::strcmp(off, "0") != 0;
}

// A rough measure of where the scripts spend their time (KROL_PROFILE set): every thousand Lua instructions the
// line being run is counted, and the lines counted most are printed when the play ends.
std::map<std::string, uint64_t> profileCounts;
void profileHook(lua_State* L, lua_Debug* ar) {
    if (!lua_getinfo(L, "Sl", ar)) return;
    std::string where = ar->short_src;
    const size_t slash = where.find_last_of("\\/");
    if (slash != std::string::npos) where = where.substr(slash + 1);
    ++profileCounts[where + ":" + std::to_string(ar->currentline)];
    ++profileCounts[where + " (whole file)"];
}

// What the mixer plays, written to a sound file: KROL_SOUND=FILE or FILE,FROM,TO (seconds of game time). Two
// channels of 16 bits at 22050 a second, as the tools mix it. For checking sound without ears: see
// tests/check_sound.py.
struct SoundOut {
    std::FILE* file = nullptr;
    uint32_t from = 0, to = UINT32_MAX, written = 0;
    SoundOut() {
        const char* asked = std::getenv("KROL_SOUND");
        if (!asked) return;
        std::string name = asked;
        const size_t comma = name.find(',');
        if (comma != std::string::npos) {
            double a = 0, b = 1e9;
            std::sscanf(name.c_str() + comma + 1, "%lf,%lf", &a, &b);
            from = uint32_t(a * 1000);
            to = b >= 4e6 ? UINT32_MAX : uint32_t(b * 1000);
            name.resize(comma);
        }
        file = std::fopen(name.c_str(), "wb");
        if (file) header();
    }
    void put32(uint32_t v) { std::fwrite(&v, 4, 1, file); }
    void put16(uint16_t v) { std::fwrite(&v, 2, 1, file); }
    void header() {
        std::fseek(file, 0, SEEK_SET);
        std::fwrite("RIFF", 1, 4, file);
        put32(36 + written);
        std::fwrite("WAVEfmt ", 1, 8, file);
        put32(16);
        put16(1);
        put16(2);
        put32(22050);
        put32(22050 * 4);
        put16(4);
        put16(16);
        std::fwrite("data", 1, 4, file);
        put32(written);
    }
    void add(uint32_t atMs, const std::vector<int16_t>& samples) {
        if (!file || atMs < from || atMs >= to) return;
        std::fwrite(samples.data(), 2, samples.size(), file);
        written += uint32_t(samples.size() * 2);
    }
    ~SoundOut() {
        if (!file) return;
        header();
        std::fclose(file);
    }
};

namespace {

// A line the game has said, added to the running mark of a route. The address that Lua's tostring gives a
// table, function, thread or userdata differs from run to run, so its digits are left out of the mark.
// A traceback's line numbers in the engine's own Lua ("prelude:N", "framework:N") change with any edit
// to that Lua, so they are left out too; the chunk name itself still counts.
uint32_t addSaid(uint32_t said, const std::string& line) {
    static const char* const kinds[] = {"userdata: ", "table: ", "function: ", "thread: "};
    static const char* const ownChunks[] = {"prelude:", "framework:"};
    const auto digitAt = [&line](size_t at) {
        return at < line.size() && std::isdigit(static_cast<unsigned char>(line[at]));
    };
    for (size_t i = 0; i < line.size();) {
        size_t skip = 0;
        bool hex = true;
        for (const char* kind : kinds) {
            const size_t n = std::strlen(kind);
            if (line.compare(i, n, kind) == 0) {
                skip = n;
                break;
            }
        }
        const bool wordStart = i == 0 || !(std::isalnum(static_cast<unsigned char>(line[i - 1])) || line[i - 1] == '_');
        for (const char* chunk : ownChunks) {
            const size_t n = std::strlen(chunk);
            if (skip == 0 && wordStart && line.compare(i, n, chunk) == 0 && digitAt(i + n)) {
                skip = n;
                hex = false;
                break;
            }
        }
        if (skip == 0) {
            said = (said ^ static_cast<unsigned char>(line[i])) * 16777619u;
            ++i;
            continue;
        }
        for (size_t k = 0; k < skip; ++k) said = (said ^ static_cast<unsigned char>(line[i + k])) * 16777619u;
        i += skip;
        if (!hex) {
            while (digitAt(i)) ++i;
            continue;
        }
        if (line.compare(i, 2, "0x") == 0) i += 2;
        while (i < line.size() && std::isxdigit(static_cast<unsigned char>(line[i]))) ++i;
    }
    return said;
}

// A digest of what the scripts hold, for comparing two replays at their marks (KROL_REPLAY_STATE): every value reached
// from the globals through keys that are strings, numbers or truth values, in the order of those keys, each table
// counted once (met again, by the place it was first met at); a record object (krol.object) by its fields. Functions,
// threads and the values under other keys are counted by kind and number alone, as their addresses differ from run
// to run.
class StateDigest {
public:
    // (With a listing, every value is also written to it as a line "path = value", to find where two states part.)
    explicit StateDigest(lua_State* L, std::FILE* listing = nullptr) : L_(L), listing_(listing) {}
    uint64_t globals() {
        lua_pushvalue(L_, LUA_GLOBALSINDEX);
        value(-1);
        lua_pop(L_, 1);
        return h_;
    }

private:
    void list(const char* what) {
        if (listing_) std::fprintf(listing_, "%s = %s\n", path_.c_str(), what);
    }
    void mix(const void* p, size_t n) {
        for (size_t i = 0; i < n; ++i) h_ = (h_ ^ static_cast<const unsigned char*>(p)[i]) * 1099511628211ull;
    }
    void mixNumber(double d) { mix(&d, sizeof d); }
    // (A picture of the screen that games 22 to 25 and 01R name by the computer's clock ("DIGITS_SSPIC", see
    // LuaGame::keepCapture) is counted without its digits, which differ from run to run.)
    void mixText(const char* s, size_t n) {
        static const char kClockNamed[] = "_SSPIC";
        const size_t tail = sizeof kClockNamed - 1;
        if (n > tail && std::memcmp(s + n - tail, kClockNamed, tail) == 0 &&
            std::all_of(s, s + n - tail, [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; })) {
            s += n - tail;
            n = tail;
        }
        mix(&n, sizeof n);
        mix(s, n);
    }
    void value(int at) {
        const int type = lua_type(L_, at);
        mix(&type, sizeof type);
        switch (type) {
            case LUA_TBOOLEAN: {
                const int b = lua_toboolean(L_, at);
                mix(&b, sizeof b);
                list(b ? "true" : "false");
                break;
            }
            case LUA_TNUMBER: {
                mixNumber(lua_tonumber(L_, at));
                char text[40];
                std::snprintf(text, sizeof text, "%.17g", lua_tonumber(L_, at));
                list(text);
                break;
            }
            case LUA_TSTRING: {
                size_t n = 0;
                const char* s = lua_tolstring(L_, at, &n);
                mixText(s, n);
                if (listing_) list(("\"" + std::string(s, std::min<size_t>(n, 200)) + "\"").c_str());
                break;
            }
            case LUA_TTABLE: table(at); break;
            case LUA_TUSERDATA: {
                list("object");
                lua_getfenv(L_, at);
                if (lua_istable(L_, -1)) table(-1);
                lua_pop(L_, 1);
                break;
            }
            default: list(lua_typename(L_, type)); break;
        }
    }
    void table(int at) {
        const void* self = lua_topointer(L_, at);
        const auto seen = met_.find(self);
        if (seen != met_.end()) {
            mixNumber(double(seen->second));
            if (listing_) list(("(table " + std::to_string(seen->second) + ")").c_str());
            return;
        }
        if (listing_) list(("table " + std::to_string(met_.size())).c_str());
        met_[self] = met_.size();
        const int t = lua_gettop(L_) + (at < 0 ? at + 1 : at - lua_gettop(L_));
        struct Key {
            int type;
            double number;
            std::string text;
            bool operator<(const Key& o) const {
                return type != o.type ? type < o.type : type == LUA_TSTRING ? text < o.text : number < o.number;
            }
        };
        std::vector<Key> keys;
        size_t others = 0;
        lua_pushnil(L_);
        while (lua_next(L_, t) != 0) {
            const int kt = lua_type(L_, -2);
            if (kt == LUA_TSTRING) {
                size_t n = 0;
                const char* s = lua_tolstring(L_, -2, &n);
                keys.push_back({kt, 0, std::string(s, n)});
            } else if (kt == LUA_TNUMBER) {
                keys.push_back({kt, lua_tonumber(L_, -2), {}});
            } else if (kt == LUA_TBOOLEAN) {
                keys.push_back({kt, double(lua_toboolean(L_, -2)), {}});
            } else {
                ++others;
            }
            lua_pop(L_, 1);
        }
        std::sort(keys.begin(), keys.end());
        mixNumber(double(others));
        if (listing_ && others) list(("(" + std::to_string(others) + " under other keys)").c_str());
        for (const Key& k : keys) {
            mix(&k.type, sizeof k.type);
            if (k.type == LUA_TSTRING) mixText(k.text.data(), k.text.size());
            else mixNumber(k.number);
            if (k.type == LUA_TSTRING) lua_pushlstring(L_, k.text.data(), k.text.size());
            else if (k.type == LUA_TNUMBER) lua_pushnumber(L_, k.number);
            else lua_pushboolean(L_, k.number != 0);
            lua_rawget(L_, t);
            const size_t was = path_.size();
            if (listing_) {
                char number[40];
                std::snprintf(number, sizeof number, "[%.17g]", k.number);
                path_ += k.type == LUA_TSTRING ? "." + k.text : std::string(number);
            }
            value(-1);
            path_.resize(was);
            lua_pop(L_, 1);
        }
    }
    lua_State* L_;
    std::FILE* listing_ = nullptr;
    std::string path_;
    uint64_t h_ = 1469598103934665603ull;
    std::map<const void*, size_t> met_;
};

// KROL_NO_WASTE=1 (replay): the game run undrawn and unmixed (LuaGame::setDrawing, Mixer::setSamplesLeftOut), save for
// the frames whose screens are kept; not when the sound is to be written out (KROL_SOUND).
bool noWasteAsked() {
    const char* asked = std::getenv("KROL_NO_WASTE");
    return asked && std::strcmp(asked, "0") != 0 && std::getenv("KROL_SOUND") == nullptr;
}

// The test tools run compiled scripts not among the released games' only with KROL_OPEN_UNRECOGNIZED=1, the player's
// go-ahead given.
void toolOpening(krol::lua::LuaGame& game) {
    const char* asked = std::getenv("KROL_OPEN_UNRECOGNIZED");
    if (asked && std::strcmp(asked, "0") != 0) game.setOpenUnrecognized(true);
}

int playCommand(int argc, char** argv) {
    auto package = std::make_shared<GamePackage>(openFile(argv[1]));
    krol::lua::LuaGame game(package);
    toolOpening(game);
    openToolLibraries(game.state());
    if (soundOff()) game.mixer().setGameClock(true);  // (KROL_SOUND_OFF=1, see soundOff)
    // (KROL_BONUS=0: the player's "Bonus Edition Content" setting off, DD-025.)
    if (const char* bonus = std::getenv("KROL_BONUS")) game.setBonusEdition(std::strcmp(bonus, "0") != 0);
    if (const auto look = krol::tools::askedTextLook()) game.setTextLook(*look);
    // (real sound only when it is to be written out)
    game.resources().setSilent(std::getenv("KROL_SOUND") == nullptr);
    // (KROL_POINTER, if set, has the game's own pointer drawn into the screens kept.)
    if (std::getenv("KROL_POINTER")) game.showPointer(true);
    if (std::getenv("KROL_PROFILE")) lua_sethook(game.state(), profileHook, LUA_MASKCOUNT, 1000);
    // (KROL_TRACE, a number of seconds of game time: from then on every call the scripts make of the
    // engine's own functions is written to the error stream before it is made, with what it is given.
    // For finding which call a run stops in.)
    if (std::getenv("KROL_TRACE")) {
        lua_pushnumber(game.state(), std::atof(std::getenv("KROL_TRACE")));
        lua_setglobal(game.state(), "krol_trace_from");
        luaL_dostring(game.state(),
            "for name, f in pairs(krol) do "
            "  krol[name] = function(...) "
            "    if os.clock() >= krol_trace_from then "
            "      local said = { name } "
            "      for i = 1, select('#', ...) do said[#said + 1] = tostring((select(i, ...))) end "
            "      io.stderr:write(table.concat(said, ' '), '\\n') "
            "    end "
            "    return f(...) "
            "  end "
            "end");
    }
    // (And the time spent inside each of the engine's own functions the scripts call, by the clock.)
    if (std::getenv("KROL_PROFILE")) {
        luaL_dostring(game.state(),
            "krol_times, krol_calls = {}, {} "
            "for name, f in pairs(krol) do "
            "  krol[name] = function(...) "
            "    local t = os.clock() "
            "    local a, b, c, d, e, g = f(...) "
            "    krol_times[name] = (krol_times[name] or 0) + os.clock() - t "
            "    krol_calls[name] = (krol_calls[name] or 0) + 1 "
            "    return a, b, c, d, e, g "
            "  end "
            "end");
    }
    // (KROL_SAVES names a folder for players and saved games; without it nothing is kept.)
    if (const char* saves = std::getenv("KROL_SAVES")) game.setSaveFolder(saves);
    // The stand-in typefaces, from a folder "fonts" beside where this is run (a copy of third_party/fonts).
    for (const krol::lua::StandInFont& face : krol::lua::kStandInFonts) {
        try {
            game.setFont(face.kind, openFile(std::string("fonts/") + face.file)->readAll());
        } catch (const std::exception& ex) {
            std::printf("typeface %s not found: %s\n", face.kind, ex.what());
        }
    }
    const uint32_t total = uint32_t(std::atof(argv[3]) * 1000), every = argc > 5 ? uint32_t(std::atoi(argv[5])) : 1000;
    const std::string out = argv[4];
    struct Click { int x, y; uint32_t at; };
    struct Typing { std::string text; uint32_t at; };
    std::vector<Typing> typings;
    struct Key { int code; uint32_t at; };
    std::vector<Key> keys;
    struct Jump { std::string scene, flags; uint32_t at; };
    std::vector<Jump> jumps;
    // ("lua CODE - AT": a line of Lua run in the game at a time, for a test that needs the game in a state.)
    struct Chunk { std::string code; uint32_t at; };
    std::vector<Chunk> chunks;
    std::vector<Click> clicks, moves;  // (a move puts the pointer somewhere without pressing)
    // ("auto - - AT": from then on the test aid pairs things by itself, a click every two and a half seconds.)
    uint32_t autoFrom = UINT32_MAX, autoNext = 0;
    std::string autoSaid;
    int32_t autoX = 0, autoY = 0;
    uint32_t autoClickAt = UINT32_MAX;
    for (int i = 6; i + 3 < argc; i += 4) {
        if (!std::strcmp(argv[i], "click")) clicks.push_back({std::atoi(argv[i + 1]), std::atoi(argv[i + 2]), uint32_t(std::atoi(argv[i + 3]))});
        if (!std::strcmp(argv[i], "auto")) autoFrom = uint32_t(std::atoi(argv[i + 3]));
        // (A key of the keyboard takes four words too: its number as Windows gives it, with a minus sign
        // before it for the key let go; the third word is unused.)
        if (!std::strcmp(argv[i], "key")) keys.push_back({std::atoi(argv[i + 1]), uint32_t(std::atoi(argv[i + 3]))});
        if (!std::strcmp(argv[i], "move")) moves.push_back({std::atoi(argv[i + 1]), std::atoi(argv[i + 2]), uint32_t(std::atoi(argv[i + 3]))});
        // (A jump to a scene takes four words too: the scene, flags to set parted by commas or "-", the time.)
        if (!std::strcmp(argv[i], "lua")) chunks.push_back({argv[i + 1], uint32_t(std::atoi(argv[i + 3]))});
        if (!std::strcmp(argv[i], "goto")) jumps.push_back({argv[i + 1], std::strcmp(argv[i + 2], "-") ? argv[i + 2] : "", uint32_t(std::atoi(argv[i + 3]))});
        // (Typed text takes four words as a click does, the third unused; "_" in it is Enter.)
        if (!std::strcmp(argv[i], "type")) {
            std::string text = argv[i + 1];
            for (char& c : text) {
                if (c == '_') c = '\n';
                if (c == '~') c = '\b';  // (and "~" is the key that rubs out)
            }
            typings.push_back({text, uint32_t(std::atoi(argv[i + 3]))});
        }
    }
    // (KROL_ROUTE names a file to note the run in: every move, press and release of the pointer and
    // everything typed, each with its time, and at every change of scene a mark made from all the
    // game has said so far. "replay" goes such a run again and checks the marks.)
    std::FILE* route = std::getenv("KROL_ROUTE") ? std::fopen(std::getenv("KROL_ROUTE"), "w") : nullptr;
    uint32_t said = 2166136261u, now = 0;
    const auto say = [&] {
        for (const std::string& line : game.takeLog()) {
            std::printf("%s\n", line.c_str());
            said = addSaid(said, line);
            if (route && line.compare(0, 6, "scene ") == 0) std::fprintf(route, "%u mark %u %s\n", now, said, line.c_str() + 6);
        }
    };
    const auto point = [&](int32_t x, int32_t y, bool down) {
        if (route) std::fprintf(route, "%u %s %d %d\n", now, down ? "down" : "up", x, y);
        game.pointer(x, y, down);
    };
    game.start();
    say();
    std::vector<int16_t> audio(2 * 22050 * 33 / 1000);
    SoundOut soundOut;
    for (uint32_t t = 0; t <= total; t += 33) {
        now = t;
        for (const Click& c : clicks) {
            if (t >= c.at && t < c.at + 33) point(c.x, c.y, true);
            else if (t >= c.at + 33 && t < c.at + 66) point(c.x, c.y, false);
        }
        for (const Click& m : moves) {
            if (t >= m.at && t < m.at + 33) point(m.x, m.y, false);
        }
        for (const Jump& jump : jumps) {
            if (t >= jump.at && t < jump.at + 33) game.debugScene(jump.scene, jump.flags);
        }
        for (const Chunk& chunk : chunks) {
            // (It runs among the globals of the scene the game's own stream is in.)
            const std::string code = "setfenv(1, krol_debug_env()) " + chunk.code;
            if (t >= chunk.at && t < chunk.at + 33 && luaL_dostring(game.state(), code.c_str()) != 0) {
                std::printf("lua stopped: %s\n", lua_tostring(game.state(), -1));
                lua_pop(game.state(), 1);
            }
        }
        for (const Key& key : keys) {
            if (t >= key.at && t < key.at + 33) {
                if (route) std::fprintf(route, "%u key %d\n", t, key.code);
                game.key(key.code < 0 ? -key.code : key.code, key.code > 0);
            }
        }
        for (const Typing& typing : typings) {
            if (t >= typing.at && t < typing.at + 33) {
                if (route) {
                    std::string shown = typing.text;
                    for (char& c : shown) {
                        if (c == '\n') c = '_';
                        if (c == '\b') c = '~';
                    }
                    std::fprintf(route, "%u type %s\n", t, shown.c_str());
                }
                game.type(typing.text);
            }
        }
        if (t >= autoFrom && t >= autoNext) {
            autoNext = t + 2500;
            std::string what;
            if (game.debugAuto(autoX, autoY, what)) {
                // (A place beyond the picture's edge is in a room wider than the screen: the pointer goes to
                // that edge, which scrolls the room, and the place is asked for again next time.)
                autoX = std::clamp(autoX, 0, int32_t(game.screen().width) - 1);
                autoY = std::clamp(autoY, 0, int32_t(game.screen().height) - 1);
                point(autoX, autoY, false);
                // (A game against the clock is played faster: a click every four tenths of a second.)
                const bool quick = what.compare(0, 9, "smoothie:") == 0;
                // (The data-mine game's piece takes a moment to come under the pointer
                // before it can be dropped.)
                const bool data = what.compare(0, 5, "data:") == 0;
                autoClickAt = t + (quick ? 100 : 400);
                if (quick) autoNext = t + 400;
                if (data) autoNext = t + 1000;
                // (The bombs game: the bomb comes under the pointer, then is dropped, about once a second.)
                if (what.compare(0, 6, "bombs:") == 0) {
                    autoClickAt = t + 500;
                    autoNext = t + 1200;
                }
                // (The lock-picking game is against the clock too, if less so.)
                if (what.compare(0, 5, "lock:") == 0) {
                    autoClickAt = t + 200;
                    autoNext = t + 800;
                }
                // (A move alone, where the aid says so: the pointer goes there and nothing is pressed.)
                if (what.find("(move only)") != std::string::npos) {
                    autoClickAt = UINT32_MAX;
                    autoNext = t + 400;
                }
                std::printf("%u auto: %s at %d,%d\n", t, what.c_str(), autoX, autoY);
            } else if (what != autoSaid) {
                std::printf("%u auto: %s\n", t, what.c_str());
            }
            autoSaid = what;
        }
        if (autoClickAt != UINT32_MAX && t >= autoClickAt) {
            if (t < autoClickAt + 33) point(autoX, autoY, true);
            else {
                point(autoX, autoY, false);
                autoClickAt = UINT32_MAX;
            }
        }
        game.tick(33);
        game.mixer().mix(audio.data(), audio.size() / 2, 22050);
        soundOut.add(t, audio);
        say();
        if (game.quitAsked()) {
            std::printf("the game asked to be left at %u\n", t);
            break;
        }
        if (t % every < 33) krol::tools::savePng(out + "/shot-" + std::to_string(t) + ".png", game.screen());
    }
    if (route) {
        std::fprintf(route, "%u end %u\n", now, said);
        std::fclose(route);
    }
    if (!profileCounts.empty()) {
        luaL_dostring(game.state(),
            "local rows = {} "
            "for name, t in pairs(krol_times) do rows[#rows + 1] = { name, t } end "
            "table.sort(rows, function(a, b) return a[2] > b[2] end) "
            "for i = 1, math.min(#rows, 14) do print(string.format('clock %8.2f s %9d calls %s', rows[i][2], krol_calls[rows[i][1]], rows[i][1])) end");
        std::vector<std::pair<uint64_t, std::string>> rows;
        uint64_t all = 0;
        for (const auto& row : profileCounts) {
            rows.push_back({row.second, row.first});
            if (row.first.find("(whole file)") != std::string::npos) all += row.second;
        }
        std::sort(rows.rbegin(), rows.rend());
        std::printf("profile: %llu thousand instructions\n", static_cast<unsigned long long>(all));
        for (size_t i = 0; i < rows.size() && i < 40; ++i) std::printf("profile %6.2f%% %s\n", 100.0 * double(rows[i].first) / double(all), rows[i].second.c_str());
    }
    return 0;
}

// krollua PACKAGE keptstate FOLDER [remove]: what Clear saved state (DD-035) finds in a folder of saves, as
// "kind name" and then each file, one a line; with "remove", those files are removed.
int keptStateCommand(int argc, char** argv) {
    GamePackage package(openFile(argv[1]));
    const bool remove = argc >= 5 && !std::strcmp(argv[4], "remove");
    const krol::lua::LuaGame::KeptState state = krol::lua::LuaGame::keptState(package, argv[3], remove);
    std::printf("%s %s\n", state.kind.empty() ? "-" : state.kind.c_str(), state.name.c_str());
    for (const std::string& file : state.files) std::printf("%s\n", file.c_str());
    return 0;
}

// krollua PACKAGE serve: the game played by another program, a command a line on the standard input, each
// answered on the standard output with what the game said meanwhile and a line "." at its end:
//   tick MS            the game goes on so long (in frames of 33 ms)
//   up X Y / down X Y  the pointer moved there, its button up or down; rdown X Y the right button down
//   click X Y          down, a frame, up, a frame
//   key CODE           a key by Windows' number, minus for let go; type TEXT ("_" Enter, "~" rub out)
//   lua CODE           a line of Lua run among the main scene's globals; what it returns is answered
//   shot FILE          the screen kept as a picture (in the modern view, the scene's part alone while that is
//                      all the view shows)
//   modern on|off      the modern presentation (the platform's own controls; see "the
//                      modern view" in the prelude)
//   facts              what the modern view shows, as the platform is given it
//   act WHAT N         something done with its controls; menu WHAT [NAME] one of its menu's things
//   item N FILE        an item's small picture, kept as a picture
//   picture NAME L T R B FILE   a part of one of the game's pictures (0 0 0 0: the whole), kept as a picture
//   wheel UNITS        one wheel message (120 a notch); leave  the pointer leaving the window;
//   active 0|1         the window's activation; wheellines N  the system's wheel lines a notch
//   pointer on|off     the game's own pointer drawn into the picture, or not
//   heard              frames of sound mixed, and those not silent, since last asked (tools/smoke_floor.py)
//   glyphs [reset], pointercheck   (a build with KROL_TEST_TOOLS) letters drawn as text; the pointer the last
//                      frame drew, measured against its picture's own see-through pixels (as krolrun's "smoke")
//   quit
// (What is done through the modern view's commands is not noted in a route: a replay has the classic view.)
// Run with KROL_ROUTE, everything done but "lua" and "shot" is noted, as "play" notes it, so that the run
// can be gone again by "replay" with nothing choosing. ("lua" is for looking, not for changing the game:
// what it changes is not noted.)
int serveCommand(char** argv) {
    auto package = std::make_shared<GamePackage>(openFile(argv[1]));
    krol::lua::LuaGame game(package);
    toolOpening(game);
    openToolLibraries(game.state());
    if (soundOff()) game.mixer().setGameClock(true);  // (KROL_SOUND_OFF=1, see soundOff)
    // (KROL_BONUS=0: the player's "Bonus Edition Content" setting off, DD-025.)
    if (const char* bonus = std::getenv("KROL_BONUS")) game.setBonusEdition(std::strcmp(bonus, "0") != 0);
    if (const auto look = krol::tools::askedTextLook()) game.setTextLook(*look);
    game.resources().setSilent(std::getenv("KROL_SOUND") == nullptr);
    if (std::getenv("KROL_POINTER")) game.showPointer(true);
    if (const char* saves = std::getenv("KROL_SAVES")) game.setSaveFolder(saves);
    for (const krol::lua::StandInFont& face : krol::lua::kStandInFonts) {
        try {
            game.setFont(face.kind, openFile(std::string("fonts/") + face.file)->readAll());
        } catch (const std::exception&) {
        }
    }
    // (For short confirming runs of what the clients hand the game: KROL_DEBUG_OUTPUT=1 the hidden DebugOutput
    // setting on; KROL_BOXES a box shower that prints each box and returns at once, as OK pressed; KROL_LINKS
    // a link opener that prints each link and answers yes, or no when it is "0".)
    if (const char* debugOutput = std::getenv("KROL_DEBUG_OUTPUT")) game.setDebugOutput(std::strcmp(debugOutput, "0") != 0);
    struct PrintedBoxes : krol::game::BoxShower {
        void show(const std::string& text, const std::string& caption, Mark mark) override {
            std::printf("box (%s) [%s]: %s\n", mark == Mark::Stop ? "stop" : "warning", caption.c_str(), text.c_str());
        }
    };
    if (std::getenv("KROL_BOXES")) game.setBoxShower(std::make_shared<PrintedBoxes>());
    if (const char* links = std::getenv("KROL_LINKS")) {
        const bool yes = std::strcmp(links, "0") != 0;
        game.setLinkOpener([yes](const std::string& url) {
            std::printf("link opened: %s (answered %s)\n", url.c_str(), yes ? "yes" : "no");
            return yes;
        });
    }
    std::FILE* route = std::getenv("KROL_ROUTE") ? std::fopen(std::getenv("KROL_ROUTE"), "w") : nullptr;
    uint32_t said = 2166136261u, now = 0;
    std::vector<std::string> told;
    const auto say = [&] {
        for (const std::string& line : game.takeLog()) {
            told.push_back(line);
            said = addSaid(said, line);
            if (route && line.compare(0, 6, "scene ") == 0) std::fprintf(route, "%u mark %u %s\n", now, said, line.c_str() + 6);
        }
    };
    std::vector<int16_t> audio(2 * 22050 * 33 / 1000);
    unsigned long long mixedFrames = 0, heardFrames = 0;  // (since last asked by "heard")
    const auto frame = [&] {
        game.tick(33);
        game.mixer().mix(audio.data(), audio.size() / 2, 22050);
        for (size_t i = 0; i + 1 < audio.size(); i += 2) {
            ++mixedFrames;
            if (audio[i] != 0 || audio[i + 1] != 0) ++heardFrames;
        }
        say();
        now += 33;
    };
    const auto point = [&](const char* what, int32_t x, int32_t y) {
        if (route) std::fprintf(route, "%u %s %d %d\n", now, what, x, y);
        const bool right = !std::strcmp(what, "rdown");
        game.pointer(x, y, !std::strcmp(what, "down"), right);
    };
    game.start();
    say();
    std::printf("ready\n.\n");
    std::fflush(stdout);
    for (std::string line; std::getline(std::cin, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string what;
        words >> what;
        std::string rest;
        std::getline(words >> std::ws, rest);
        told.clear();
        std::vector<std::string> answer;
        if (what == "quit") break;
        if (what == "tick") {
            const uint32_t ms = uint32_t(std::atoi(rest.c_str()));
            for (uint32_t t = 0; t < ms; t += 33) frame();
        } else if (what == "up" || what == "down" || what == "rdown") {
            int x = 0, y = 0;
            std::sscanf(rest.c_str(), "%d %d", &x, &y);
            point(what.c_str(), x, y);
        } else if (what == "click") {
            int x = 0, y = 0;
            std::sscanf(rest.c_str(), "%d %d", &x, &y);
            point("down", x, y);
            frame();
            point("up", x, y);
            frame();
        } else if (what == "key") {
            const int code = std::atoi(rest.c_str());
            if (route) std::fprintf(route, "%u key %d\n", now, code);
            game.key(code < 0 ? -code : code, code > 0);
        } else if (what == "type") {
            if (route) std::fprintf(route, "%u type %s\n", now, rest.c_str());
            std::string text = rest;
            for (char& c : text) {
                if (c == '_') c = '\n';
                if (c == '~') c = '\b';
            }
            game.type(text);
        } else if (what == "lua") {
            lua_State* L = game.state();
            const int top = lua_gettop(L);
            const std::string code = "setfenv(1, krol_debug_env()) " + rest;
            if (luaL_loadstring(L, code.c_str()) != 0 || lua_pcall(L, 0, LUA_MULTRET, 0) != 0) {
                answer.push_back(std::string("lua stopped: ") + lua_tostring(L, -1));
            } else {
                for (int i = top + 1; i <= lua_gettop(L); ++i) {
                    lua_getglobal(L, "tostring");
                    lua_pushvalue(L, i);
                    lua_call(L, 1, 1);
                    const char* s = lua_tostring(L, -1);
                    answer.push_back(std::string("= ") + (s ? s : "?"));
                    lua_pop(L, 1);
                }
            }
            lua_settop(L, top);
            say();
        } else if (what == "shot") {
            krol::game::Rect view;
            if (game.modernSceneOnly(view)) {
                const krol::game::Rect part = view.clipped(game.screen().bounds());
                krol::game::Surface cut(part.width(), part.height());
                krol::game::blit(cut, 0, 0, game.screen(), part, cut.bounds());
                krol::tools::savePng(rest, cut);
            } else {
                krol::tools::savePng(rest, game.screen());
            }
        } else if (what == "modern") {
            game.setModern(rest != "off");
        } else if (what == "pointer") {
            game.showPointer(rest != "off");
        } else if (what == "heard") {
            answer.push_back("= " + std::to_string(heardFrames) + " of " + std::to_string(mixedFrames));
            heardFrames = mixedFrames = 0;
#ifdef KROL_TEST_TOOLS
        } else if (what == "glyphs") {
            answer.push_back("= " + std::to_string(krol::testhooks::glyphsDrawn()));
            if (rest == "reset") krol::testhooks::glyphsDrawn() = 0;
        } else if (what == "pointercheck") {
            // (As krolrun's "smoke pointer": the pointer the last frame drew, against
            // its picture's own pixels.)
            const auto& d = game.testPointerDrawn();
            const krol::game::Surface& shownNow = game.screen();
            const krol::game::Surface& before = game.testWithoutPointer();
            const bool same = before.width == shownNow.width && before.height == shownNow.height;
            size_t changed = 0;
            if (same) {
                for (size_t i = 0; i < shownNow.pixels.size(); ++i) changed += (shownNow.pixels[i] & 0xFFFFFFu) != (before.pixels[i] & 0xFFFFFFu);
            }
            std::string line = "= drawn " + std::string(d.drawn ? "1" : "0") + " changed " + std::to_string(changed) + " picture " +
                               (d.picture.empty() ? "-" : d.picture) + " source " + std::to_string(d.source.left) + "," +
                               std::to_string(d.source.top) + "," + std::to_string(d.source.right) + "," +
                               std::to_string(d.source.bottom);
            std::shared_ptr<const krol::game::Surface> pic;
            try {
                if (d.drawn) pic = game.pictureNamed(d.picture);
            } catch (const std::exception&) {
            }
            if (d.drawn && pic && same) {
                const krol::game::Rect src = (d.source.empty() ? pic->bounds() : d.source).clipped(pic->bounds());
                size_t opaque = 0, mismatched = 0, through = 0, keyed = 0, inside = 0;
                for (int32_t y = 0; y < src.height(); ++y) {
                    for (int32_t x = 0; x < src.width(); ++x) {
                        const int32_t sx = d.x + x, sy = d.y + y;
                        if (sx < 0 || sy < 0 || sx >= shownNow.width || sy >= shownNow.height) continue;
                        const uint32_t p = pic->pixels[size_t(src.top + y) * size_t(pic->width) + size_t(src.left + x)];
                        const uint32_t shown = shownNow.pixels[size_t(sy) * size_t(shownNow.width) + size_t(sx)] & 0xFFFFFFu;
                        const uint32_t under = before.pixels[size_t(sy) * size_t(shownNow.width) + size_t(sx)] & 0xFFFFFFu;
                        if (shown != under) {
                            ++inside;
                            if (shown == 0x00FF00u || shown == 0xFF00FFu) ++keyed;
                        }
                        if ((p >> 24) == 255) {
                            ++opaque;
                            if (shown != (p & 0xFFFFFFu)) ++mismatched;
                        } else if ((p >> 24) == 0 && shown != under) {
                            ++through;
                        }
                    }
                }
                int edges = 0;
                const auto edge = [&](int32_t x0, int32_t y0, int32_t dx, int32_t dy, int32_t n) {
                    if (n < 6) return;
                    const uint32_t first = pic->pixels[size_t(y0) * size_t(pic->width) + size_t(x0)];
                    for (int32_t k = 0; k < n; ++k) {
                        const uint32_t p = pic->pixels[size_t(y0 + dy * k) * size_t(pic->width) + size_t(x0 + dx * k)];
                        if ((p >> 24) != 255 || p != first) return;
                    }
                    ++edges;
                };
                if (!src.empty()) {
                    edge(src.left, src.top, 1, 0, src.width());
                    edge(src.left, src.bottom - 1, 1, 0, src.width());
                    edge(src.left, src.top, 0, 1, src.height());
                    edge(src.right - 1, src.top, 0, 1, src.height());
                }
                line += " at " + std::to_string(d.x) + " " + std::to_string(d.y) + " " + std::to_string(src.width()) + " " +
                        std::to_string(src.height()) + " opaque " + std::to_string(opaque) + " mismatched " + std::to_string(mismatched) +
                        " through " + std::to_string(through) + " keyed " + std::to_string(keyed) + " outside " +
                        std::to_string(changed - std::min(changed, inside)) + " edges " + std::to_string(edges);
            }
            answer.push_back(line);
#endif
        } else if (what == "wheel") {
            // (wheel UNITS: one wheel message in the system's units, 120 a notch, more than
            // zero away from the player.)
            const int units = std::atoi(rest.c_str());
            if (route) std::fprintf(route, "%u wheel %d\n", now, units);
            game.wheel(units);
        } else if (what == "leave") {
            game.pointerLeft();  // (the pointer leaving the window, as a client reports it)
        } else if (what == "active") {
            game.windowActive(rest != "0");  // (the window's activation, as a client reports it)
        } else if (what == "wheellines") {
            game.setWheelLines(std::atoi(rest.c_str()));
        } else if (what == "facts") {
            answer.push_back("= " + game.modernFacts());
        } else if (what == "act") {
            int w = 0, n = 0;
            std::sscanf(rest.c_str(), "%d %d", &w, &n);
            game.modernAct(w, n);
            say();
        } else if (what == "menu") {
            std::istringstream parts(rest);
            std::string doing, name;
            parts >> doing;
            std::getline(parts >> std::ws, name);
            game.modernMenu(doing, name);
            say();
        } else if (what == "picture") {
            // (picture NAME L T R B FILE: a part of one of the game's pictures, kept as a picture.)
            std::istringstream parts(rest);
            std::string name, file;
            krol::game::Rect part;
            parts >> name >> part.left >> part.top >> part.right >> part.bottom;
            std::getline(parts >> std::ws, file);
            const std::shared_ptr<const krol::game::Surface> whole = game.pictureNamed(name);
            if (!whole) {
                answer.push_back("= none");
            } else {
                if (part.empty()) part = whole->bounds();
                part = part.clipped(whole->bounds());
                krol::game::Surface cut(part.width(), part.height());
                krol::game::blit(cut, 0, 0, *whole, part, cut.bounds());
                krol::tools::savePng(file, cut);
                answer.push_back("= " + std::to_string(part.width()) + "x" + std::to_string(part.height()));
            }
        } else if (what == "item") {
            std::istringstream parts(rest);
            int n = 0;
            std::string file;
            parts >> n;
            std::getline(parts >> std::ws, file);
            const krol::game::Surface picture = game.modernItemPicture(n);
            if (picture.width > 0) krol::tools::savePng(file, picture);
            answer.push_back("= " + std::to_string(picture.width) + "x" + std::to_string(picture.height));
        } else if (!what.empty()) {
            answer.push_back("unknown command " + what);
        }
        for (const std::string& t : told) std::printf("%s\n", t.c_str());
        for (const std::string& a : answer) std::printf("%s\n", a.c_str());
        std::printf("@ %u\n.\n", now);
        std::fflush(stdout);
    }
    if (route) {
        // (The last frame run was at now less one frame: the replay checks the end after that frame.)
        std::fprintf(route, "%u end %u\n", now ? now - 33 : 0, said);
        std::fclose(route);
    }
    return 0;
}

// krollua PACKAGE replay ROUTE [OUT [EVERY]]: a noted run gone again. What was done to the game is done
// again at the same times, with nothing choosing for itself; at every mark the game must have said just
// what it had said then. Ends with the run; the last line says how it went.
int replayCommand(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // (each line out as it is written: a long replay can be followed)
    auto package = std::make_shared<GamePackage>(openFile(argv[1]));
    krol::lua::LuaGame game(package);
    toolOpening(game);
    openToolLibraries(game.state());
    if (soundOff()) game.mixer().setGameClock(true);  // (KROL_SOUND_OFF=1, see soundOff)
    // (KROL_BONUS=0: the player's "Bonus Edition Content" setting off, DD-025.)
    if (const char* bonus = std::getenv("KROL_BONUS")) game.setBonusEdition(std::strcmp(bonus, "0") != 0);
    if (const auto look = krol::tools::askedTextLook()) game.setTextLook(*look);
    // (real sound only when it is to be written out)
    game.resources().setSilent(std::getenv("KROL_SOUND") == nullptr);
    if (const char* saves = std::getenv("KROL_SAVES")) game.setSaveFolder(saves);
    for (const krol::lua::StandInFont& face : krol::lua::kStandInFonts) {
        try {
            game.setFont(face.kind, openFile(std::string("fonts/") + face.file)->readAll());
        } catch (const std::exception& ex) {
            std::printf("typeface %s not found: %s\n", face.kind, ex.what());
        }
    }
    struct Step { uint32_t at; std::string what, rest; uint32_t line; };
    std::vector<Step> steps;
    {
        std::ifstream in(argv[3]);
        if (!in) {
            std::printf("FAILED: the run %s could not be read\n", argv[3]);
            return 1;
        }
        uint32_t number = 0;
        for (std::string line; std::getline(in, line);) {
            ++number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::istringstream words(line);
            Step step;
            step.line = number;
            if (!(words >> step.at >> step.what)) continue;
            std::getline(words >> std::ws, step.rest);
            steps.push_back(step);
        }
    }
    // (KROL_CHECKPOINTS=FOLDER[,EVERY[,scenes]]: checkpoints of the whole game kept in the folder (see
    // testaids/checkpoints.h, LuaGame::snapshot) between two frames, once EVERY lines of the run (1000 if not said)
    // have gone since the last, or with "scenes" at the first frame after that in which a scene was entered.
    // KROL_RESUME=LINE: the replay goes on from the checkpoint of the folder nearest before that line of the run;
    // a replay gone on so keeps none.)
    std::string checkpointFolder;
    uint32_t checkpointEvery = 1000;
    bool checkpointScenes = false;
    if (const char* asked = std::getenv("KROL_CHECKPOINTS")) {
        std::istringstream parts(asked);
        std::string part;
        for (int i = 0; std::getline(parts, part, ','); ++i) {
            if (i == 0) checkpointFolder = part;
            else if (part == "scenes") checkpointScenes = true;
            else checkpointEvery = uint32_t(std::max(1, std::atoi(part.c_str())));
        }
    }
    const uint32_t resumeLine = std::getenv("KROL_RESUME") ? uint32_t(std::atol(std::getenv("KROL_RESUME"))) : 0;
    krol::testaids::CheckpointHead head;
    if (!checkpointFolder.empty()) {
        head.program = krol::testaids::programId(argv[0]);
        head.package = krol::testaids::packageId(*package);
        head.route = krol::testaids::fileId(argv[3]);
    }
    const std::string out = argc > 4 ? argv[4] : "";
    const uint32_t every = argc > 5 ? uint32_t(std::atoi(argv[5])) : 0;
    const uint32_t probeEvery = std::getenv("KROL_PROBE") ? uint32_t(std::atoi(std::getenv("KROL_PROBE"))) : 0;
    uint32_t said = 2166136261u;
    size_t marks = 0, astray = 0, scenes = 0;
    std::string lastScene;
    std::vector<std::pair<uint32_t, std::string>> seen;  // the mark after each scene line, as met
    // (KROL_REPLAY_SCENES: each scene printed with its time as it is entered, to compare two replays' ways.)
    const bool printScenes = std::getenv("KROL_REPLAY_SCENES") != nullptr;
    // (KROL_REPLAY_STATE: at every mark and at the end, the time, the scripts' chance and a digest of what they hold
    // (see StateDigest), to compare two replays' states.)
    const bool printState = std::getenv("KROL_REPLAY_STATE") != nullptr;
    bool stateListed = false;
    const bool noWaste = noWasteAsked();
    if (noWaste) game.mixer().setSamplesLeftOut(true);
#ifdef KROL_TEST_TOOLS
    if (noWaste) game.setDrawing(false);
#endif
    std::string undrawnRead;  // (no-waste: the first use of a picture of the undrawn screen, and when)
    uint32_t now = 0;
    const auto say = [&] {
        for (const std::string& line : game.takeLog()) {
            said = addSaid(said, line);
            if (printScenes && line.compare(0, 6, "scene ") == 0)
                std::printf("%u %s chance %016llx\n", now, line.c_str(), (unsigned long long)krol::lua::randomState());
            if (line.compare(0, 6, "scene ") == 0) {
                seen.emplace_back(said, line.substr(6));
                lastScene = line.substr(6);
                ++scenes;
            }
        }
    };
    game.start();
    say();
    std::vector<int16_t> audio(2 * 22050 * 33 / 1000);
    SoundOut soundOut;
    const uint32_t last = steps.empty() ? 0 : steps.back().at;
    size_t next = 0, checked = 0;
    uint32_t first = 0;  // (the first frame's time: later when gone on from a checkpoint)
    // (What the replay itself has counted, kept with a checkpoint.)
    const auto keepReplay = [&](uint32_t t) {
        krol::testaids::ByteWriter w;
        w.u32(t);
        w.u64(next);
        w.u64(checked);
        w.u32(said);
        w.u64(marks);
        w.u64(astray);
        w.u64(scenes);
        w.text(lastScene);
        w.text(undrawnRead);
        w.u32(uint32_t(seen.size()));
        for (const auto& [mark, scene] : seen) {
            w.u32(mark);
            w.text(scene);
        }
        return std::move(w.out);
    };
    if (resumeLine > 0) {
        std::string path, why;
        std::map<std::string, Bytes> parts;
        if (checkpointFolder.empty() || !krol::testaids::findCheckpoint(checkpointFolder, head, resumeLine, path, why) ||
            !krol::testaids::readCheckpoint(path, head, parts) || !game.restoreSnapshot(parts, why)) {
            std::printf("FAILED: replay from line %u: %s\n", unsigned(resumeLine), checkpointFolder.empty() ? "KROL_CHECKPOINTS names no folder" : why.c_str());
            return 1;
        }
        krol::testaids::ByteReader r(parts["replay"]);
        first = r.u32() + 33;
        next = size_t(r.u64());
        checked = size_t(r.u64());
        said = r.u32();
        marks = size_t(r.u64());
        astray = size_t(r.u64());
        scenes = size_t(r.u64());
        lastScene = r.text();
        undrawnRead = r.text();
        seen.clear();
        for (uint32_t n = r.u32(); n > 0; --n) {
            const uint32_t mark = r.u32();
            seen.emplace_back(mark, r.text());
        }
        std::fprintf(stderr, "going on from the checkpoint at line %u, %u ms (%s)\n", unsigned(head.line), unsigned(first), path.c_str());
    }
    uint32_t lastCheckpoint = 0;
    size_t scenesAtCheckpoint = scenes, checkpointsKept = 0, checkpointsMissed = 0;
    std::string checkpointWhy;
    for (uint32_t t = first; t <= last; t += 33) {
        // (What was done in this frame, before the frame; the marks made in it, after.)
        size_t after = next;
        for (; after < steps.size() && steps[after].at <= t; ++after) {
            const Step& step = steps[after];
            int x = 0, y = 0;
            if (step.what == "down" || step.what == "up") {
                std::sscanf(step.rest.c_str(), "%d %d", &x, &y);
                game.pointer(x, y, step.what == "down");
            } else if (step.what == "rdown") {
                // (The right button pressed; it is let go by the next "up".)
                std::sscanf(step.rest.c_str(), "%d %d", &x, &y);
                game.pointer(x, y, false, true);
            } else if (step.what == "type") {
                std::string text = step.rest;
                for (char& c : text) {
                    if (c == '_') c = '\n';
                if (c == '~') c = '\b';  // (and "~" is the key that rubs out)
                }
                game.type(text);
            } else if (step.what == "key") {
                const int code = std::atoi(step.rest.c_str());
                game.key(code < 0 ? -code : code, code > 0);
            } else if (step.what == "wheel") {
                game.wheel(std::atoi(step.rest.c_str()));
            }
        }
        const bool shot = every != 0 && !out.empty() && t % every < 33;
#ifdef KROL_TEST_TOOLS
        // (No-waste: a frame whose screen is kept is drawn whole, as every frame draws its screen afresh.)
        if (noWaste) game.setDrawing(shot);
#endif
        game.tick(33);
        game.mixer().mix(audio.data(), audio.size() / 2, 22050);
        soundOut.add(t, audio);
        now = t;
        say();
        if (undrawnRead.empty() && !game.undrawnRead().empty()) undrawnRead = std::to_string(t) + " ms: " + game.undrawnRead();
        for (; next < after; ++next) {
            const Step& step = steps[next];
            if (step.what != "mark" && step.what != "end") continue;
            ++marks;
            uint32_t wanted = 0;
            char name[128] = "";
            std::sscanf(step.rest.c_str(), "%u %127s", &wanted, name);
            if (printState) {
                // (KROL_REPLAY_STATE_LIST=MS,FILE: at the first mark from that time on, what the digest went over is
                // written to the file, a line a value.)
                std::FILE* listing = nullptr;
                if (const char* asked = std::getenv("KROL_REPLAY_STATE_LIST"); asked && !stateListed) {
                    const char* comma = std::strchr(asked, ',');
                    if (comma && t >= uint32_t(std::atol(asked))) {
                        listing = std::fopen(comma + 1, "w");
                        stateListed = true;
                    }
                }
                std::printf("%u state %016llx chance %016llx said %u\n", t, (unsigned long long)StateDigest(game.state(), listing).globals(),
                            (unsigned long long)krol::lua::randomState(), said);
                if (listing) std::fclose(listing);
            }
            bool fits = false;
            if (step.what == "end") {
                fits = wanted == said;
            } else {
                // (The marks of a frame come in the order the scenes were entered in it.)
                fits = checked < seen.size() && seen[checked].first == wanted;
                ++checked;
            }
            if (!fits && ++astray == 1) {
                std::printf("FAILED: astray at %u ms (mark %zu, scene %s): the game has not said what it said then; it stands in scene %s\n",
                            step.at, marks, name, lastScene.c_str());
            }
        }
        // (KROL_PROBE, a number of milliseconds: so often, what the self-playing aid would do next is
        // printed, without its being done. For looking into a fault; a kept test does not use it.)
        if (probeEvery != 0 && t % probeEvery < 33) {
            int32_t px = 0, py = 0;
            std::string what;
            game.debugAuto(px, py, what);
            std::printf("%u probe: %s\n", t, what.substr(0, 160).c_str());
        }
        if (shot) krol::tools::savePng(out + "/shot-" + std::to_string(t) + ".png", game.screen());
        if (!checkpointFolder.empty() && resumeLine == 0 && next < steps.size() && steps[next].line >= lastCheckpoint + checkpointEvery &&
            (!checkpointScenes || scenes != scenesAtCheckpoint)) {
            std::map<std::string, Bytes> parts;
            std::string why;
            if (game.snapshot(parts, why)) {
                parts["replay"] = keepReplay(t);
                head.line = steps[next].line;
                krol::testaids::writeCheckpoint(checkpointFolder, head, parts);
                lastCheckpoint = head.line;
                scenesAtCheckpoint = scenes;
                ++checkpointsKept;
            } else if (++checkpointsMissed == 1) {
                checkpointWhy = std::to_string(t) + " ms: " + why;
            }
        }
    }
    if (!checkpointFolder.empty() && resumeLine == 0) {
        std::fprintf(stderr, "checkpoints kept: %zu in %s; %zu times none could be kept%s%s\n", checkpointsKept, checkpointFolder.c_str(),
                     checkpointsMissed, checkpointsMissed ? ", the first at " : "", checkpointWhy.c_str());
    }
    std::printf("%s: %zu marks checked, %zu astray; %zu scenes entered, the last %s\n", astray == 0 ? "ok" : "FAILED", marks, astray, scenes,
                lastScene.c_str());
    // (A replay undrawn whose game read the points of a picture of the screen may have gone otherwise than a drawn one:
    // it does not count as passed.)
    if (!undrawnRead.empty()) {
        std::printf("FAILED: no-waste: at %s, a picture of the undrawn screen; replay without KROL_NO_WASTE\n", undrawnRead.c_str());
        return 1;
    }
    return astray == 0 ? 0 : 1;
}

int sweepCommand(int argc, char** argv) {
    const bool loadCheck = !std::strcmp(argv[2], "loadcheck");
    // Every numbered scene is gone to in turn, by the test aid, and run for a moment; what the log says
    // of each is printed under its name. Nothing is heard and no screen is kept.
    const char* readLogFile = std::getenv("KROL_READ_LOG");
    std::shared_ptr<LoggingReader> readLog = readLogFile ? std::make_shared<LoggingReader>(openFile(argv[1])) : nullptr;
    auto package = std::make_shared<GamePackage>(readLog ? ReaderPtr(readLog) : openFile(argv[1]));
    std::vector<std::string> scenes;
    const auto numberedScene = [](const std::string& name) {
        if (name.size() < 2 || (name[0] != 's' && name[0] != 'S')) return false;
        for (size_t i = 1; i < name.size(); ++i) {
            if (name[i] < '0' || name[i] > '9') return false;
        }
        return true;
    };
    for (const std::string& path : package->list("ciftree")) {
        const std::string ending = path.size() < 4 ? "" : path.substr(path.size() - 4);
        if (ending == ".dat") {
            for (const CifEntry& e : package->tree(path)->entries()) {
                if (e.type == uint32_t(CifType::Script) && numberedScene(e.name)) scenes.push_back(e.name);
            }
        } else if (ending == ".cif" || ending == ".CIF") {
            // (A loose CIF file, as game 32 keeps its scripts: one entry, named by the file; a numbered
            // scene when that entry is a script.)
            const size_t slash = path.find_last_of('/');
            const std::string name = path.substr(slash == std::string::npos ? 0 : slash + 1);
            const std::string stem = name.substr(0, name.size() - 4);
            if (!numberedScene(stem)) continue;
            try {
                if (loadCifFile(*package->open(path), stem).entry.type == uint32_t(CifType::Script)) scenes.push_back(stem);
            } catch (const std::exception&) {
            }
        }
    }
    // (KROL_SWEEP_ONLY=S1062,S4103: only those scenes, for a short test of the ones a fix is for.)
    if (const char* only = std::getenv("KROL_SWEEP_ONLY")) {
        const std::string wanted = std::string(",") + only + ",";
        std::vector<std::string> kept;
        for (const std::string& s : scenes) {
            std::string upper = s;
            for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
            if (wanted.find("," + upper + ",") != std::string::npos) kept.push_back(s);
        }
        scenes = kept;
    }
    krol::lua::LuaGame game(package);
    toolOpening(game);
    openToolLibraries(game.state());
    if (soundOff()) game.mixer().setGameClock(true);  // (KROL_SOUND_OFF=1, see soundOff)
    // (KROL_BONUS=0: the player's "Bonus Edition Content" setting off, DD-025.)
    if (const char* bonus = std::getenv("KROL_BONUS")) game.setBonusEdition(std::strcmp(bonus, "0") != 0);
    if (const auto look = krol::tools::askedTextLook()) game.setTextLook(*look);
    // (real sound only when it is to be written out)
    game.resources().setSilent(std::getenv("KROL_SOUND") == nullptr);
    for (const krol::lua::StandInFont& face : krol::lua::kStandInFonts) {
        try {
            game.setFont(face.kind, openFile(std::string("fonts/") + face.file)->readAll());
        } catch (const std::exception&) {
        }
    }
    const uint32_t each = argc > 3 ? uint32_t(std::atof(argv[3]) * 1000) : loadCheck ? 300 : 2000;
    if (loadCheck) {
        // (The load check, loadcheck.h: every picture, film, sound and sheet decoded and every script's
        // compiled form read by the interpreter, before the scenes are gone to.)
        krol::tools::LoadCheck check;
        if (readLog) readLog->on = false;
        lua_State* reader = luaL_newstate();
        const auto readScript = [&](const std::string& name, const Bytes& code) -> std::string {
            std::string why;
            if (luaL_loadbuffer(reader, reinterpret_cast<const char*>(code.data()), code.size(), name.c_str()) != 0) why = lua_tostring(reader, -1);
            lua_settop(reader, 0);
            return why;
        };
        krol::tools::checkPackageResources(*package, game.resources(), check, std::getenv("KROL_FILM_ENDS") == nullptr, readScript);
        lua_close(reader);
        krol::tools::printLoadCheck(check, stdout);
        std::fflush(stdout);
        if (readLog) readLog->on = true;
    }
    std::vector<int16_t> audio(2 * 22050 * 33 / 1000);
    SoundOut soundOut;
    game.start();
    for (uint32_t t = 0; t < 1000; t += 33) game.tick(33);
    game.takeLog();
    std::printf("%zu scenes\n", scenes.size());
    const bool progress = std::getenv("KROL_SWEEP_PROGRESS") != nullptr;  // (each scene named as it begins)
    // (KROL_SCENE_SETUP, a file of lines "SCENE<tab>LUA": the state normal play would bring before that scene,
    // set by running the Lua in the game's own state just before the scene is gone to. Upper case names.)
    std::map<std::string, std::string> setups;
    if (const char* setupFile = std::getenv("KROL_SCENE_SETUP")) {
        std::ifstream in(setupFile);
        std::string line;
        while (std::getline(in, line)) {
            const size_t tab = line.find('\t');
            if (line.empty() || line[0] == '#' || tab == std::string::npos) continue;
            std::string name = line.substr(0, tab);
            for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
            setups[name] += line.substr(tab + 1) + "\n";
        }
    }
    for (const std::string& scene : scenes) {
        if (progress) {
            std::fprintf(stderr, "> %s\n", scene.c_str());
            std::fflush(stderr);
        }
        std::string upper = scene;
        for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
        const auto setup = setups.find(upper);
        if (setup != setups.end()) {
            lua_State* state = game.state();
            if (luaL_loadbuffer(state, setup->second.data(), setup->second.size(), "setup") != 0 || lua_pcall(state, 0, 0, 0) != 0) {
                std::printf("%s: the set-up stopped: %s\n", scene.c_str(), lua_tostring(state, -1));
                lua_pop(state, 1);
            }
        }
        game.debugScene(scene, "");
        game.pointer(400, 300, false);
        for (uint32_t t = 0; t < each; t += 33) {
            game.tick(33);
            game.mixer().mix(audio.data(), audio.size() / 2, 22050);
        }
        for (const std::string& line : game.takeLog()) {
            if (line.compare(0, 6, "scene ") == 0 || line.compare(0, 7, "stream ") == 0) continue;
            std::printf("%s: %s\n", scene.c_str(), line.c_str());
        }
        std::fflush(stdout);
    }
    if (readLog) {
        readLog->on = false;
        writeReadLog(*readLog, *package, readLogFile);
    }
    return 0;
}

int writeCommand(int argc, char** argv) {
    // The compiled form of each named script, as it lies in the archives, to a file of its own name.
    for (int i = 4; i < argc; ++i) {
        const CifTree* tree = nullptr;
        const CifEntry* entry = findScript(argv[i], tree);
        if (!entry) {
            std::printf("(no script named %s)\n", argv[i]);
            continue;
        }
        const Bytes code = tree->load(*entry);
        std::ofstream(std::string(argv[3]) + "/" + argv[i] + ".luac", std::ios::binary)
            .write(reinterpret_cast<const char*>(code.data()), std::streamsize(code.size()));
        std::printf("%s: %zu bytes\n", argv[i], code.size());
    }
    return 0;
}

// With no command: the named scripts run in order, every global they reach for that does not exist printed as
// it is reached for (see makeRecorder).
void traceCommand(int argc, char** argv) {
lua_State* L = luaL_newstate();
luaL_openlibs(L);
luaL_newmetatable(L, "recorder");
const luaL_Reg meta[] = {{"__index", recorderIndex}, {"__newindex", recorderNewIndex}, {"__call", recorderCall},
                         {"__add", recorderOther}, {"__sub", recorderOther}, {"__mul", recorderOther}, {"__div", recorderOther},
                         {"__unm", recorderOther}, {"__concat", recorderOther}, {"__len", recorderOther}, {nullptr, nullptr}};
luaL_register(L, nullptr, meta);
lua_pop(L, 1);
// Globals that do not exist become recorders.
lua_newtable(L);
lua_pushcfunction(L, missingGlobal);
lua_setfield(L, -2, "__index");
lua_setmetatable(L, LUA_GLOBALSINDEX);
// Scene, with a real Include.
makeRecorder(L, "Scene");
lua_getfenv(L, -1);
lua_pushcfunction(L, sceneInclude);
lua_setfield(L, -2, "Include");
lua_pop(L, 1);
lua_setglobal(L, "Scene");
for (int i = 2; i < argc; ++i) runScript(L, argv[i]);
lua_close(L);
}

}  // namespace

// The lines of a game's log over a few seconds that say a script was passed over.
size_t passedOver(krol::lua::LuaGame& game) {
    size_t count = 0;
    for (int t = 0; t < 100; ++t) {
        game.tick(33);
        for (const std::string& line : game.takeLog()) {
            if (line.find("is not one the engine recognizes") != std::string::npos) ++count;
        }
    }
    return count;
}

// krollua PACKAGE contentcheck [all]: the package's compiled scripts checked as a client checks them, then the game
// opened as a client opens it, without the player's go-ahead and with it, and run a few seconds; and the engine itself
// run without the go-ahead, as a client that skipped the check would run it.
int contentCheckCommand(int argc, char** argv) {
    auto package = std::make_shared<GamePackage>(openFile(argv[1]));
    const bool every = argc >= 4 && !std::strcmp(argv[3], "all");
    const krol::lua::ScriptCheck check = krol::lua::checkScripts(*package, every);
    const std::string key = krol::client::unrecognizedContent(package);
    std::printf("compiled scripts: %zu, unrecognized: %zu\n", check.compiled, check.unrecognized.size());
    std::printf("key: %s\n", key.empty() ? "none" : key.c_str());
    krol::client::OpeningSettings settings;
    settings.seedChanceFromClock = false;
    for (const bool goAhead : {false, true}) {
        settings.openAnyway = goAhead ? key : std::string();
        std::string said;
        try {
            krol::client::OpenedGame opened = krol::client::openGame(package, settings, std::nullopt, said);
            const size_t count = opened.lua ? passedOver(*opened.lua) : 0;
            std::printf("%s: opened, %zu scripts passed over\n", goAhead ? "with the go-ahead" : "without the go-ahead", count);
        } catch (const krol::client::UnrecognizedContent& refused) {
            std::printf("%s: refused, key %s\n", goAhead ? "with the go-ahead" : "without the go-ahead", refused.key.c_str());
        }
    }
    if (krol::lua::LuaGame::isLuaGame(*package)) {
        krol::lua::LuaGame game(package);
        game.start();
        std::printf("the engine without the go-ahead: %zu scripts passed over\n", passedOver(game));
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: krollua PACKAGE SCRIPT [SCRIPT...]\n");
        return 2;
    }
    try {
        if (!std::strcmp(argv[2], "play") && argc >= 5) return playCommand(argc, argv);
        if (!std::strcmp(argv[2], "keptstate") && argc >= 4) return keptStateCommand(argc, argv);
        if (!std::strcmp(argv[2], "serve")) return serveCommand(argv);
        if (!std::strcmp(argv[2], "contentcheck")) return contentCheckCommand(argc, argv);
        if (!std::strcmp(argv[2], "replay") && argc >= 4) return replayCommand(argc, argv);
        if (!std::strcmp(argv[2], "sweep") || !std::strcmp(argv[2], "loadcheck")) return sweepCommand(argc, argv);
        GamePackage package(openFile(argv[1]));
        for (const std::string& path : package.list("ciftree")) {
            if (path.size() > 4 && path.substr(path.size() - 4) == ".dat") trees.push_back(package.tree(path));
        }
        if (!std::strcmp(argv[2], "write") && argc >= 5) return writeCommand(argc, argv);
        traceCommand(argc, argv);
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "krollua: %s\n", ex.what());
        return 1;
    }
    return 0;
}
