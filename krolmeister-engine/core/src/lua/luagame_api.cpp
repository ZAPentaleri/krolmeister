// Part of the Krolmeister Project (2019-2026).

#include "luagame.h"
#include "luagame_internal.h"
#include "../base/game_features.h"
#include "../game/fonts.h"
#include "physics.h"
#include "lua_libraries.h"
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

#include "../base/formnames.h"
#include "../game/data.h"
#include "../archive/ciftree.h"
#include "../media/media.h"

#include "../game/gfx.h"
#include "../game/typefaces.h"
#ifdef KROL_TEST_TOOLS
#include "../testaids/testhooks.h"
#include "../testaids/byte_io.h"
#endif
#include "../base/fallback.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace krol::lua {

using game::Rect;
using game::Surface;

// The engine's own Lua, built into the program from the parts in src/lua/prelude/ (see the core's CMakeLists.txt).
extern const char kPrelude[];
// (And games 26 to 32's manager framework, from the parts in src/lua/framework/, run after it for games 26 to 32.)
extern const char kFramework[];

namespace {

LuaGame& self(lua_State* L) { return *static_cast<LuaGame*>(lua_touserdata(L, lua_upvalueindex(1))); }

// krol.log(text): a line in the engine's log.
int lLog(lua_State* L) {
    self(L).log(luaL_checkstring(L, 1));
    return 0;
}

// krol.include(name [, archive [, environment]]) -> found: runs a compiled script of the game's (LuaGame::include);
// archive may name several archives parted by ";", searched in that order before every archive.
int lInclude(lua_State* L) {
    lua_pushboolean(L, self(L).include(luaL_checkstring(L, 1), luaL_optstring(L, 2, ""), lua_istable(L, 3) ? 3 : 0));
    return 1;
}

// krol.movie_open(name [, volume 0 to 1]) -> id, frames, frame time in ms, width, height, and the file's own rate as
// frames and seconds where its format gives one; nothing if there is no such film. (With a volume, the film's own
// sound track plays at it: LuaGame::openMovie.)
int lMovieOpen(lua_State* L) {
    uint32_t frames = 0, frameMs = 0;
    const double volume = lua_isnumber(L, 2) ? std::clamp(double(lua_tonumber(L, 2)), 0.0, 1.0) : -1.0;
    const int id = self(L).openMovie(luaL_checkstring(L, 1), frames, frameMs, volume);
    if (id == 0) return 0;
    lua_pushinteger(L, id);
    lua_pushinteger(L, lua_Integer(frames));
    lua_pushinteger(L, lua_Integer(frameMs));
    lua_pushinteger(L, lua_Integer(self(L).movieWidth(id)));
    lua_pushinteger(L, lua_Integer(self(L).movieHeight(id)));
    uint32_t rateNum = 0, rateDen = 0;
    if (!self(L).movieRate(id, rateNum, rateDen)) return 5;
    lua_pushinteger(L, lua_Integer(rateNum));
    lua_pushinteger(L, lua_Integer(rateDen));
    return 7;
}

// krol.movie_draw(id, frame, l, t, r, b [, a, b, c, d, tx, ty, alpha, red, green, blue]): a frame of a film drawn
// into a rectangle of the screen, moved by the transform and tinted if they are given.
int lMovieDraw(lua_State* L) {
    const Rect on{int32_t(luaL_checknumber(L, 3)), int32_t(luaL_checknumber(L, 4)), int32_t(luaL_checknumber(L, 5)), int32_t(luaL_checknumber(L, 6))};
    if (lua_gettop(L) < 12) {
        self(L).drawMovie(int(luaL_checkinteger(L, 1)), uint32_t(luaL_checknumber(L, 2)), on);
        return 0;
    }
    double m[6];
    for (int i = 0; i < 6; ++i) m[i] = luaL_optnumber(L, 7 + i, i == 0 || i == 3 ? 1.0 : 0.0);
    uint32_t tint[4];
    for (int i = 0; i < 4; ++i) tint[i] = uint32_t(std::clamp(luaL_optnumber(L, 13 + i, 255), 0.0, 255.0));
    self(L).drawMovie(int(luaL_checkinteger(L, 1)), uint32_t(luaL_checknumber(L, 2)), on, m, tint);
    return 0;
}

// krol.movie_draw_part(id, frame, sl, st, sr, sb, l, t, r, b [, a, b, c, d, tx, ty, alpha, red, green, blue]): a part
// of a movie's frame (sl..sb) drawn into a rectangle, stretched to it if they differ in size.
int lMovieDrawPart(lua_State* L) {
    const Rect source{int32_t(luaL_checknumber(L, 3)), int32_t(luaL_checknumber(L, 4)), int32_t(luaL_checknumber(L, 5)), int32_t(luaL_checknumber(L, 6))};
    const Rect on{int32_t(luaL_checknumber(L, 7)), int32_t(luaL_checknumber(L, 8)), int32_t(luaL_checknumber(L, 9)), int32_t(luaL_checknumber(L, 10))};
    double m[6];
    for (int i = 0; i < 6; ++i) m[i] = luaL_optnumber(L, 11 + i, i == 0 || i == 3 ? 1.0 : 0.0);
    uint32_t tint[4];
    for (int i = 0; i < 4; ++i) tint[i] = uint32_t(std::clamp(luaL_optnumber(L, 17 + i, 255), 0.0, 255.0));
    self(L).drawMovie(int(luaL_checkinteger(L, 1)), uint32_t(luaL_checknumber(L, 2)), on, m, tint, &source);
    return 0;
}

// krol.movie_volume(id, volume 0 to 1): how loud a film's own sound track is (LuaGame::setMovieVolume).
int lMovieVolume(lua_State* L) {
    self(L).setMovieVolume(int(luaL_checkinteger(L, 1)), std::clamp(double(luaL_checknumber(L, 2)), 0.0, 1.0));
    return 0;
}

// krol.movie_track(id, playing [, from ms]): a film's own sound track follows the film (LuaGame::movieTrack).
int lMovieTrack(lua_State* L) {
    self(L).movieTrack(int(luaL_checkinteger(L, 1)), lua_toboolean(L, 2) != 0, luaL_optnumber(L, 3, -1));
    return 0;
}

// krol.hold_frame(): the last frame shown stays on the screen this frame (LuaGame::holdFrame).
int lHoldFrame(lua_State* L) {
    self(L).holdFrame();
    return 0;
}

// (With a movie's number, that one; with none, all of them.)
int lMoviesClose(lua_State* L) {
    self(L).closeMovie(int(luaL_optinteger(L, 1, 0)));
    return 0;
}

// krol.sound_play(channel, name [, loop [, volume 0 to 1 [, pitch]]]) -> started: a sound on a channel, once or (loop)
// until stopped. (A pitch other than 1 plays it at that many times its own rate, faster and higher, as an OpenAL
// source's pitch does in games 29 to 32.)
int lSoundPlay(lua_State* L) {
    LuaGame& g = self(L);
    const int channel = int(luaL_checkinteger(L, 1));
    std::shared_ptr<const Sound> sound;
    try {
        sound = g.resources().sound(luaL_checkstring(L, 2));
    } catch (const std::exception& ex) {
        g.log(std::string("sound could not be decoded: ") + ex.what());
    }
    if (!sound) {
        // (Said, so that a load check lists the sounds a script names and the game lacks; nothing is heard.)
        // ("silence" is no file and is never reported missing.)
        const std::string asked = luaL_checkstring(L, 2);
        if (lowerAscii(asked) != "silence" && !g.resources().hasSound(asked)) g.log(std::string("sound ") + luaL_checkstring(L, 2) + ": the game data has no sound of that name");
        lua_pushboolean(L, 0);
        return 1;
    }
    const double volume = std::clamp(luaL_optnumber(L, 4, 1.0), 0.0, 1.0);
    g.mixer().play(channel, sound, lua_toboolean(L, 3) ? 0 : 1, uint32_t(volume * 100));
    g.mixer().setExactVolume(channel, volume * 100);
    const double pitch = luaL_optnumber(L, 5, 1.0);
    if (pitch > 0 && pitch != 1.0 && sound->sampleRate > 0)
        g.mixer().setRate(channel, uint32_t(std::lround(double(sound->sampleRate) * pitch)));
    lua_pushboolean(L, 1);
    return 1;
}

// krol.sound_pitch(channel, name, pitch): the sound playing on a channel, the named one, played from now at that many
// times its own rate (games 29 to 32: a sound record's `pitch` set while its sound plays, an OpenAL source's pitch).
int lSoundPitch(lua_State* L) {
    LuaGame& g = self(L);
    const int channel = int(luaL_checkinteger(L, 1));
    const double pitch = luaL_checknumber(L, 3);
    std::shared_ptr<const Sound> sound;
    try {
        sound = g.resources().sound(luaL_checkstring(L, 2));
    } catch (const std::exception&) {
    }
    if (!sound || pitch <= 0 || sound->sampleRate <= 0) return 0;
    g.mixer().setRate(channel, pitch == 1.0 ? 0u : uint32_t(std::lround(double(sound->sampleRate) * pitch)));
    return 0;
}

// How long a sound lasts, in seconds (zero if it cannot be found).
int lSoundLength(lua_State* L) {
    LuaGame& g = self(L);
    std::shared_ptr<const Sound> sound;
    try {
        sound = g.resources().sound(luaL_checkstring(L, 1));
    } catch (const std::exception&) {
    }
    double seconds = 0;
    if (sound && sound->sampleRate > 0 && sound->channels > 0)
        seconds = double(sound->samples.size()) / double(sound->channels) / double(sound->sampleRate);
    else if (lowerAscii(luaL_checkstring(L, 1)) != "silence" && *luaL_checkstring(L, 1)) KROL_FALLBACK("lua.sound.length_missing", luaL_checkstring(L, 1));
    lua_pushnumber(L, seconds);
    return 1;
}

// krol.sound_playing(channel) -> whether a sound is playing on it.
int lSoundPlaying(lua_State* L) {
    lua_pushboolean(L, self(L).mixer().playing(int(luaL_checkinteger(L, 1))));
    return 1;
}

// krol.sound_stop(channel): the channel falls silent.
int lSoundStop(lua_State* L) {
    self(L).mixer().stop(int(luaL_checkinteger(L, 1)));
    return 0;
}

// krol.pointer() -> x, y, clicked, pressed now, held down, right-clicked: the pointer as the last frame left it
// (clicked and pressed by the button's state at this frame against the last's); then the left and the right click as
// the buttons' going down and up made them since the last frame (see LuaGame::pointer); then whether the right button
// is held down.
int lPointer(lua_State* L) {
    LuaGame& g = self(L);
    lua_pushinteger(L, g.pointerX());
    lua_pushinteger(L, g.pointerY());
    lua_pushboolean(L, g.clicked());
    lua_pushboolean(L, g.pressedNow());
    lua_pushboolean(L, g.pointerDown());
    lua_pushboolean(L, g.rightClicked());
    lua_pushboolean(L, g.clickEvent());
    lua_pushboolean(L, g.rightClickEvent());
    lua_pushboolean(L, g.rightDown());
    return 9;
}

// An object as the scripts know the engine's records: a userdata (the scripts test for that) whose fields
// are kept in a table of its own. krol.object(fields, metatable) makes one; krol.backing(object) gives its table.
int lObject(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    luaL_checktype(L, 2, LUA_TTABLE);
    lua_newuserdata(L, 1);
    lua_pushvalue(L, 1);
    lua_setfenv(L, -2);
    lua_pushvalue(L, 2);
    lua_setmetatable(L, -2);
    return 1;
}

// krol.backing(object) -> the table that holds an object's fields (see krol.object).
int lBacking(lua_State* L) {
    if (lua_type(L, 1) != LUA_TUSERDATA) return 0;
    lua_getfenv(L, 1);
    return 1;
}

// krol.single(number) -> the number as a single-precision float holds it (for values the originals keep as floats).
int lSingle(lua_State* L) {
    lua_pushnumber(L, double(float(luaL_checknumber(L, 1))));
    return 1;
}

// Reading and writing a value's fields (a point's, a rectangle's, a color's, a matrix's): done here and not in
// Lua because the scripts do it thousands of times a frame. A field is looked for among the value's own numbers,
// then among those worked out from them (a rectangle's width), then among its kind's methods.
// (Upvalues: the kind's table, and its table of worked-out fields or nil.)
int lValueIndex(lua_State* L) {
    lua_getfenv(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 2);
    if (lua_istable(L, lua_upvalueindex(2))) {
        lua_pushvalue(L, 2);
        lua_rawget(L, lua_upvalueindex(2));
        if (lua_isfunction(L, -1)) {
            lua_pushvalue(L, 1);
            lua_call(L, 1, 1);
            return 1;
        }
        lua_pop(L, 1);
    }
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(1));
    return 1;
}

int lValueNewIndex(lua_State* L) {
    lua_getfenv(L, 1);
    lua_pushvalue(L, 2);
    lua_pushvalue(L, 3);
    lua_rawset(L, -3);
    return 0;
}

// (Games 22 to 25 and 01R's rectangles and points, as game 22 keeps them: whole numbers, a number
// written to a side or to x or y rounded to the nearest, halves to the even one, as the Lua library's conversion
// does there; a rectangle's width or height written moves its right or bottom side, from its left or top. Other
// fields as any value's. Upvalue: 1 for a rectangle, 2 for a point.)
int lWholeNewIndex(lua_State* L) {
    if (lua_type(L, 2) == LUA_TSTRING && lua_type(L, 3) == LUA_TNUMBER) {
        const char* key = lua_tostring(L, 2);
        const double whole = std::nearbyint(lua_tonumber(L, 3));
        if (lua_tointeger(L, lua_upvalueindex(1)) == 2) {
            if (!std::strcmp(key, "x") || !std::strcmp(key, "y")) {
                lua_getfenv(L, 1);
                lua_pushvalue(L, 2);
                lua_pushnumber(L, whole);
                lua_rawset(L, -3);
                return 0;
            }
            return lValueNewIndex(L);
        }
        const bool width = std::strcmp(key, "width") == 0, height = std::strcmp(key, "height") == 0;
        if (width || height) {
            lua_getfenv(L, 1);
            lua_getfield(L, -1, width ? "left" : "top");
            const double from = lua_tonumber(L, -1);
            lua_pop(L, 1);
            lua_pushnumber(L, from + whole);
            lua_setfield(L, -2, width ? "right" : "bottom");
            return 0;
        }
        if (!std::strcmp(key, "left") || !std::strcmp(key, "top") || !std::strcmp(key, "right") || !std::strcmp(key, "bottom")) {
            lua_getfenv(L, 1);
            lua_pushvalue(L, 2);
            lua_pushnumber(L, whole);
            lua_rawset(L, -3);
            return 0;
        }
    }
    return lValueNewIndex(L);
}

// Reading and writing a record's fields: the plain case here, for speed; "active", and a field the record does
// not have, are left to the Lua function kept for them. (Upvalues: that function, and a table of fields whose reading
// is left to it too, or nil: game 21's `transform`, see prelude/52_scene_owned_records.lua.)
int lRecordIndex(lua_State* L) {
    bool plain = lua_type(L, 2) != LUA_TSTRING || std::strcmp(lua_tostring(L, 2), "active") != 0;
    if (plain && lua_type(L, 2) == LUA_TSTRING && lua_istable(L, lua_upvalueindex(2))) {
        lua_pushvalue(L, 2);
        lua_rawget(L, lua_upvalueindex(2));
        plain = lua_isnil(L, -1);
        lua_pop(L, 1);
    }
    if (plain) {
        lua_getfenv(L, 1);
        lua_pushvalue(L, 2);
        lua_rawget(L, -2);
        if (!lua_isnil(L, -1)) return 1;
        lua_pop(L, 2);
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    lua_call(L, 2, 1);
    return 1;
}

// (A transformer's step set by its name is left to the Lua function too: the step takes it, not the record.)
bool isNamedStep(lua_State* L) {
    if (lua_type(L, 2) != LUA_TSTRING) return false;
    lua_getfenv(L, 1);
    lua_getfield(L, -1, "stepNamed");
    bool named = false;
    if (lua_istable(L, -1)) {
        lua_pushvalue(L, 2);
        lua_rawget(L, -2);
        named = !lua_isnil(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 2);
    return named;
}

// (A field named in the table given as `krol.record_meta`'s fourth argument is left to the Lua function too: games 26
// to 32 check and pass on the fields a record's children inherit, see framework/16_record_field_access.lua.)
bool isGuardedField(lua_State* L) {
    if (lua_type(L, 2) != LUA_TSTRING || !lua_istable(L, lua_upvalueindex(2))) return false;
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(2));
    const bool guarded = !lua_isnil(L, -1);
    lua_pop(L, 1);
    return guarded;
}

int lRecordNewIndex(lua_State* L) {
    if (lua_type(L, 2) == LUA_TSTRING && (std::strcmp(lua_tostring(L, 2), "active") == 0 || isNamedStep(L) || isGuardedField(L))) {
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_pushvalue(L, 1);
        lua_pushvalue(L, 2);
        lua_pushvalue(L, 3);
        lua_call(L, 3, 0);
        return 0;
    }
    lua_getfenv(L, 1);
    // (A field a script gives the record that it did not have is marked in the record's "krolScriptSet", so that
    // `Methods:Clean` can tell a script's own fields from the engine's.)
    if (lua_type(L, 2) == LUA_TSTRING && !lua_isnil(L, 3)) {
        lua_pushvalue(L, 2);
        lua_rawget(L, -2);
        const bool fresh = lua_isnil(L, -1);
        lua_pop(L, 1);
        if (fresh) {
            lua_getfield(L, -1, "krolScriptSet");
            if (!lua_istable(L, -1)) {
                lua_pop(L, 1);
                lua_newtable(L);
                lua_pushvalue(L, -1);
                lua_setfield(L, -3, "krolScriptSet");
            }
            lua_pushvalue(L, 2);
            lua_pushboolean(L, 1);
            lua_rawset(L, -3);
            lua_pop(L, 1);
        }
    }
    lua_pushvalue(L, 2);
    lua_pushvalue(L, 3);
    lua_rawset(L, -3);
    return 0;
}

// krol.record_meta(meta, reader, writer [, guarded [, readGuarded]]): gives the records' metatable the two above, with
// the Lua functions that take the cases they leave (with `guarded`, the fields named in it that the writer takes too;
// with `readGuarded`, those the reader takes too).
int lRecordMeta(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    lua_pushvalue(L, 2);
    if (lua_istable(L, 5)) lua_pushvalue(L, 5);
    else lua_pushnil(L);
    lua_pushcclosure(L, lRecordIndex, 2);
    lua_setfield(L, 1, "__index");
    lua_pushvalue(L, 3);
    if (lua_istable(L, 4)) lua_pushvalue(L, 4);
    else lua_pushnil(L);
    lua_pushcclosure(L, lRecordNewIndex, 2);
    lua_setfield(L, 1, "__newindex");
    return 0;
}

// krol.value_meta(kind, computed, whole): gives a kind of value the two above (with whole, 1 or 2, the writer of
// whole numbers for a rectangle or a point).
int lValueMeta(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_pushvalue(L, 1);
    if (lua_istable(L, 2)) lua_pushvalue(L, 2);
    else lua_pushnil(L);
    lua_pushcclosure(L, lValueIndex, 2);
    lua_setfield(L, 1, "__index");
    const lua_Integer whole = lua_isnumber(L, 3) ? lua_tointeger(L, 3) : 0;
    if (whole == 1 || whole == 2) {
        lua_pushinteger(L, whole);
        lua_pushcclosure(L, lWholeNewIndex, 1);
    } else {
        lua_pushcfunction(L, lValueNewIndex);
    }
    lua_setfield(L, 1, "__newindex");
    return 0;
}

// krol.image_draw(name, sl, st, sr, sb, x, y): a part of a picture drawn at a place of the screen (the whole
// picture if the part is empty).
int lImageDraw(lua_State* L) {
    const Rect source{int32_t(luaL_optnumber(L, 2, 0)), int32_t(luaL_optnumber(L, 3, 0)), int32_t(luaL_optnumber(L, 4, 0)), int32_t(luaL_optnumber(L, 5, 0))};
    self(L).drawImage(luaL_checkstring(L, 1), source, int32_t(luaL_checknumber(L, 6)), int32_t(luaL_checknumber(L, 7)));
    return 0;
}

// A point of a picture: its name, and the point across and down. Gives its opacity, red, green and blue (0 to
// 255), or nothing if there is no such picture or the point lies outside it. With a fourth argument true, a picture of
// the game's archives is read with no key color, whatever the game's own setting (game 20's Ref).
int lImagePixel(lua_State* L) {
    try {
        const std::string name = luaL_checkstring(L, 1);
        if (self(L).takenUndrawn(name)) self(L).undrawnUse(name, "a point read of");
        const bool unkeyed = lua_toboolean(L, 4) && name.find(':') == std::string::npos && !self(L).captured(name);
        const std::shared_ptr<const Surface> picture = unkeyed ? self(L).resources().image(name, false) : self(L).pictureNamed(name);
        const int32_t x = int32_t(std::floor(luaL_checknumber(L, 2))), y = int32_t(std::floor(luaL_checknumber(L, 3)));
        if (!picture || x < 0 || y < 0 || x >= picture->width || y >= picture->height) return 0;
        const uint32_t p = picture->pixels[size_t(y) * size_t(picture->width) + size_t(x)];
        lua_pushinteger(L, lua_Integer(p >> 24));
        lua_pushinteger(L, lua_Integer(p & 0xFF));
        lua_pushinteger(L, lua_Integer((p >> 8) & 0xFF));
        lua_pushinteger(L, lua_Integer((p >> 16) & 0xFF));
        return 4;
    } catch (const std::exception&) {
        return 0;
    }
}

// An entry of the game's archives, whole, as a string of bytes; nothing if there is none. (For what the engine's
// Lua reads itself: the later games' animation sheets.)
int lData(lua_State* L) {
    try {
        const Bytes bytes = self(L).resources().data(luaL_checkstring(L, 1));
        lua_pushlstring(L, reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return 1;
    } catch (const std::exception&) {
        return 0;
    }
}

// krol.script(name) -> the chunk of a script of the game's, source or compiled, or nil and the reason.
int lScript(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    Bytes bytes;
    try {
        bytes = self(L).resources().data(name);
    } catch (const std::exception&) {
        lua_pushnil(L);
        lua_pushliteral(L, "no such script");
        return 2;
    }
    if (!self(L).openUnrecognized() && !recognizedScript(bytes)) {
        self(L).log(std::string("script ") + name + " is not one the engine recognizes; it is passed over");
        lua_pushnil(L);
        lua_pushliteral(L, "not a recognized script");
        return 2;
    }
    if (luaL_loadbuffer(L, reinterpret_cast<const char*>(bytes.data()), bytes.size(), name) == 0) return 1;
    lua_pushnil(L);
    lua_insert(L, -2);
    return 2;
}

// A picture's width and height, or nothing if there is no such picture.
int lImageSize(lua_State* L) {
    try {
        const std::shared_ptr<const Surface> picture = self(L).pictureNamed(luaL_checkstring(L, 1));
        if (!picture) return 0;
        lua_pushinteger(L, picture->width);
        lua_pushinteger(L, picture->height);
        return 2;
    } catch (const std::exception&) {
        return 0;
    }
}

// krol.film_place(name) -> left, top, right, bottom: the place on the screen a Bink 2 film keeps at its end (see
// Resources::filmPlace); nothing for a film of another form or none of that name.
int lFilmPlace(lua_State* L) {
    try {
        Rect place;
        if (!self(L).resources().filmPlace(luaL_checkstring(L, 1), place)) return 0;
        lua_pushinteger(L, place.left);
        lua_pushinteger(L, place.top);
        lua_pushinteger(L, place.right);
        lua_pushinteger(L, place.bottom);
        return 4;
    } catch (const std::exception&) {
        return 0;
    }
}

// krol.installed_setting(key) -> the whole number the installed game's settings file gives for the key (see
// Resources::installedSetting); nothing if it has none.
int lInstalledSetting(lua_State* L) {
    try {
        int value = 0;
        if (!self(L).resources().installedSetting(luaL_checkstring(L, 1), value)) return 0;
        lua_pushinteger(L, value);
        return 1;
    } catch (const std::exception&) {
        return 0;
    }
}

// krol.image_default_rects(name) -> source and onScreen (left, top, right, bottom each), as an overlay's DefaultRects
// takes them from what it shows: a name ending "_BG", "_ANIM" or "_CNV" (any capitals) is a film, both rectangles its
// whole frame at the origin; else a picture, its source the whole picture and its onScreen the place a flat overlay
// entry keeps after it, or the whole picture at the origin. Nothing if there is no such film or picture.
int lImageDefaultRects(lua_State* L) {
    try {
        const std::string name = luaL_checkstring(L, 1);
        const std::string lower = lowerAscii(name);
        const auto endsWith = [&](const char* tail) {
            const size_t n = std::strlen(tail);
            return lower.size() >= n && lower.compare(lower.size() - n, n, tail) == 0;
        };
        Rect source, onScreen;
        if (endsWith("_bg") || endsWith("_anim") || endsWith("_cnv")) {
            const std::unique_ptr<Video> film = self(L).resources().video(name);
            if (!film) return 0;
            source = onScreen = Rect{0, 0, int32_t(film->width()), int32_t(film->height())};
        } else {
            const std::shared_ptr<const Surface> picture = self(L).pictureNamed(name);
            if (!picture) return 0;
            source = onScreen = Rect{0, 0, picture->width, picture->height};
            self(L).resources().placement(name, onScreen);
        }
        for (const Rect& r : {source, onScreen}) {
            lua_pushinteger(L, r.left);
            lua_pushinteger(L, r.top);
            lua_pushinteger(L, r.right);
            lua_pushinteger(L, r.bottom);
        }
        return 8;
    } catch (const std::exception&) {
        return 0;
    }
}

// krol.film_picture(name) -> the name of a picture that is the film's first frame (see LuaGame::filmPicture); nothing
// if there is no such film.
int lFilmPicture(lua_State* L) {
    try {
        const std::string name = self(L).filmPicture(luaL_checkstring(L, 1));
        if (name.empty()) return 0;
        lua_pushstring(L, name.c_str());
        return 1;
    } catch (const std::exception&) {
        return 0;
    }
}

// The scripts' math.random and math.randomseed, dealt the same on every platform. Lua's own call the C library's
// rand(), which each platform makes differently; these work as the browser build's library (musl) does, a generator
// shared by all the program, so its games and the routes recorded with them go the same way on Android and on Windows
// too. (What Lua makes of the number is its own, unchanged.)
// The scripts' other math functions, the same on every platform: from the engine's own math (krolmath.h, DD-024), not
// the C library's, whose last digits differ from platform to platform.
template <double (*F)(double)>
int lMath1(lua_State* L) {
    lua_pushnumber(L, F(luaL_checknumber(L, 1)));
    return 1;
}
template <double (*F)(double, double)>
int lMath2(lua_State* L) {
    lua_pushnumber(L, F(luaL_checknumber(L, 1), luaL_checknumber(L, 2)));
    return 1;
}

uint64_t luaRandomSeed = 0;
int luaRand() {
    luaRandomSeed = 6364136223846793005ULL * luaRandomSeed + 1;
    return int(luaRandomSeed >> 33);
}
int lMathRandom(lua_State* L) {
    constexpr int kRandMax = 0x7FFFFFFF;
    const lua_Number r = lua_Number(luaRand() % kRandMax) / lua_Number(kRandMax);
    switch (lua_gettop(L)) {
        case 0:
            lua_pushnumber(L, r);
            break;
        case 1: {
            const int u = luaL_checkint(L, 1);
            luaL_argcheck(L, 1 <= u, 1, "interval is empty");
            lua_pushnumber(L, std::floor(r * u) + 1);
            break;
        }
        case 2: {
            const int l = luaL_checkint(L, 1);
            const int u = luaL_checkint(L, 2);
            luaL_argcheck(L, l <= u, 2, "interval is empty");
            lua_pushnumber(L, std::floor(r * (u - l + 1)) + l);
            break;
        }
        default:
            return luaL_error(L, "wrong number of arguments");
    }
    return 1;
}
int lMathRandomSeed(lua_State* L) {
    luaRandomSeed = uint64_t(unsigned(luaL_checkint(L, 1)) - 1u);
    return 0;
}

// table.remove(t [, pos]) at any position (tableRemoveAnywhere): pos, by default the table's length, is read first;
// an empty table then gives nothing. Otherwise the value at pos is given, each value from pos + 1 up to the length is
// moved down one, and the value at the length is made nil: so a position below the first, 0 among them, moves the
// first value down to it, and a position past the length gives the value there and drops the last.
int lTableRemoveAnywhere(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    const int e = int(lua_objlen(L, 1));
    int pos = luaL_optint(L, 2, e);
    if (e == 0) return 0;
    lua_rawgeti(L, 1, pos);
    for (; pos < e; ++pos) {
        lua_rawgeti(L, 1, pos + 1);
        lua_rawseti(L, 1, pos);
    }
    lua_pushnil(L);
    lua_rawseti(L, 1, e);
    return 1;
}

// A Lua library function whose whole-number arguments are rounded first (wholeArgsRounded): each argument at a place
// Places marks (bit 0 the first) that is a number, or a text of one, and not already a whole number in the 32-bit
// range is replaced by the number rounded to the nearest, halves to the even one, or, past the 32-bit range (or not a
// number), by the least 32-bit number; Count, when not 0, limits this to calls given that many arguments. The library
// function (upvalue 1) is then run in this call's place, so its messages name it as before.
double wholeArgument(double d) {
    const double r = std::nearbyint(d);
    return r >= -2147483648.0 && r <= 2147483647.0 ? r : -2147483648.0;
}
template <unsigned Places, int Count = 0>
int lWholeArgsRounded(lua_State* L) {
    const int n = lua_gettop(L);
    if (Count == 0 || n == Count) {
        for (int i = 1; i <= n && i <= 32; ++i) {
            if (!((Places >> (i - 1)) & 1u) || !lua_isnumber(L, i)) continue;
            const double d = lua_tonumber(L, i);
            const double whole = wholeArgument(d);
            if (whole != d) {
                lua_pushnumber(L, whole);
                lua_replace(L, i);
            }
        }
    }
    return lua_tocfunction(L, lua_upvalueindex(1))(L);
}
void wrapWholeArgs(lua_State* L, const char* library, const char* name, lua_CFunction wrapper) {
    if (library) lua_getglobal(L, library);
    else lua_pushvalue(L, LUA_GLOBALSINDEX);
    lua_getfield(L, -1, name);
    lua_pushcclosure(L, wrapper, 1);
    lua_setfield(L, -2, name);
    lua_pop(L, 1);
}

// The forms of the Lua library a game's features choose (see tableRemoveAnywhere and wholeArgsRounded).
void openLibraryForms(lua_State* L, const Features& features) {
    if (features.has(Feature::tableRemoveAnywhere)) {
        lua_getglobal(L, "table");
        lua_pushcfunction(L, lTableRemoveAnywhere);
        lua_setfield(L, -2, "remove");
        lua_pop(L, 1);
    }
    if (features.has(Feature::wholeArgsRounded)) {
        wrapWholeArgs(L, "string", "sub", lWholeArgsRounded<0b110>);
        wrapWholeArgs(L, "string", "byte", lWholeArgsRounded<0b110>);
        wrapWholeArgs(L, "string", "rep", lWholeArgsRounded<0b10>);
        wrapWholeArgs(L, "string", "char", lWholeArgsRounded<~0u>);
        wrapWholeArgs(L, "string", "find", lWholeArgsRounded<0b100>);
        wrapWholeArgs(L, "string", "match", lWholeArgsRounded<0b100>);
        wrapWholeArgs(L, "string", "gsub", lWholeArgsRounded<0b1000>);
        wrapWholeArgs(L, "table", "insert", lWholeArgsRounded<0b10, 3>);
        wrapWholeArgs(L, "table", "remove", lWholeArgsRounded<0b10>);
        wrapWholeArgs(L, "table", "concat", lWholeArgsRounded<0b1100>);
        wrapWholeArgs(L, "math", "random", lWholeArgsRounded<0b11>);
        wrapWholeArgs(L, "math", "ldexp", lWholeArgsRounded<0b10>);
        wrapWholeArgs(L, nullptr, "unpack", lWholeArgsRounded<0b110>);
        wrapWholeArgs(L, nullptr, "select", lWholeArgsRounded<0b1>);
    }
}
// krol.rand() -> one plain draw from the generator math.random draws on (the C library's rand() in the original, drawn
// on beside Lua's math.random: games 19 to 21's conversation replies pick a sound so).
int lRand(lua_State* L) {
    lua_pushinteger(L, luaRand());
    return 1;
}
// krol.uniform() -> a share from 0 up to (not reaching) 1, from a generator of its own apart from math.random's: games
// 29 to 31 each draw so for their sound records' volume and pitch variances: one 32-bit word of their twister over
// 2^32. The twister is the SIMD-oriented fast Mersenne twister of period 2^19937 - 1 (SFMT19937: 156 blocks of 128
// bits, the words handed out in order, untempered), not the plain MT19937; it is seeded as the plain one is (each word
// from the one before by 1812433253, plus its place), its period then certified, and refilled whole each 624 words.
// Seeded with the seconds at a player's start (seedChanceFromClock); unseeded (a fixed-seed run) it starts from 0.
struct Sfmt19937 {
    uint32_t w[624] = {};
    int next = 624;
    bool seeded = false;
    void seed(uint32_t s) {
        w[0] = s;
        for (uint32_t i = 1; i < 624; ++i) w[i] = 1812433253u * (w[i - 1] ^ (w[i - 1] >> 30)) + i;
        next = 624;
        seeded = true;
        static const uint32_t parity[4] = {0x00000001u, 0x00000000u, 0x00000000u, 0x13c9e684u};
        uint32_t inner = 0;
        for (int i = 0; i < 4; ++i) inner ^= w[i] & parity[i];
        for (int i = 16; i > 0; i >>= 1) inner ^= inner >> i;
        if (inner & 1) return;
        for (int i = 0; i < 4; ++i) {
            for (uint32_t bit = 1; bit != 0; bit <<= 1) {
                if (bit & parity[i]) {
                    w[i] ^= bit;
                    return;
                }
            }
        }
    }
    // One block made from four: a ^ (a << 8 bits) ^ ((b >> 11) & mask) ^ (c >> 8 bits) ^ (d << 18), each 128 bits.
    void recur(int r, int a, int b, int c, int d) {
        static const uint32_t mask[4] = {0xdfffffefu, 0xddfecb7fu, 0xbffaffffu, 0xbffffff6u};
        const uint32_t* A = &w[4 * a];
        const uint32_t* C = &w[4 * c];
        const uint64_t ah = (uint64_t(A[3]) << 32) | A[2], al = (uint64_t(A[1]) << 32) | A[0];
        const uint64_t xh = (ah << 8) | (al >> 56), xl = al << 8;
        const uint64_t ch = (uint64_t(C[3]) << 32) | C[2], cl = (uint64_t(C[1]) << 32) | C[0];
        const uint64_t yh = ch >> 8, yl = (cl >> 8) | (ch << 56);
        const uint32_t x[4] = {uint32_t(xl), uint32_t(xl >> 32), uint32_t(xh), uint32_t(xh >> 32)};
        const uint32_t y[4] = {uint32_t(yl), uint32_t(yl >> 32), uint32_t(yh), uint32_t(yh >> 32)};
        uint32_t out[4];
        for (int k = 0; k < 4; ++k)
            out[k] = A[k] ^ x[k] ^ ((w[4 * b + k] >> 11) & mask[k]) ^ y[k] ^ (w[4 * d + k] << 18);
        for (int k = 0; k < 4; ++k) w[4 * r + k] = out[k];
    }
    void refill() {
        int r1 = 154, r2 = 155;
        for (int i = 0; i < 156; ++i) {
            recur(i, i, i < 34 ? i + 122 : i - 34, r1, r2);
            r1 = r2;
            r2 = i;
        }
    }
    uint32_t draw() {
        if (!seeded) seed(0);
        if (next >= 624) {
            refill();
            next = 0;
        }
        return w[next++];
    }
};
Sfmt19937 twister;
int lUniform(lua_State* L) {
    lua_pushnumber(L, double(twister.draw()) / 4294967296.0);
    return 1;
}

// The game asks to be left.
int lQuit(lua_State* L) {
    self(L).askQuit();
    return 0;
}

// krol.end_program(message, caption): the original's fatal error, shown and then the program exits (see
// LuaGame::endProgramWithMessage).
int lEndProgram(lua_State* L) {
    self(L).endProgramWithMessage(luaL_optstring(L, 1, ""), luaL_optstring(L, 2, ""));
    return 0;
}

// krol.window_mode() -> the window's mode now; krol.window_mode_choose(mode): the player chose one (see LuaGame).
int lWindowMode(lua_State* L) {
    lua_pushinteger(L, self(L).windowMode());
    return 1;
}
// (See krol.window_mode.)
int lWindowModeChoose(lua_State* L) {
    self(L).chooseWindowMode(int(luaL_checkinteger(L, 1)));
    return 0;
}

// A rectangle of one color laid over the screen: left, top, right, bottom, then red, green, blue and opacity (0 to
// 255).
int lFill(lua_State* L) {
    LuaGame& g = self(L);
    const Rect area = Rect{int32_t(luaL_checknumber(L, 1)), int32_t(luaL_checknumber(L, 2)), int32_t(luaL_checknumber(L, 3)), int32_t(luaL_checknumber(L, 4))};
    g.fillRect(area, uint32_t(std::clamp(luaL_optnumber(L, 5, 0), 0.0, 255.0)), uint32_t(std::clamp(luaL_optnumber(L, 6, 0), 0.0, 255.0)),
               uint32_t(std::clamp(luaL_optnumber(L, 7, 0), 0.0, 255.0)), uint32_t(std::clamp(luaL_optnumber(L, 8, 255), 0.0, 255.0)));
    return 0;
}

// krol.image_draw_moved(name, sl, st, sr, sb, l, t, r, b [, a, b, c, d, tx, ty, alpha, red, green, blue]): a part
// of a picture drawn into a rectangle that a transform then moves, tinted (LuaGame::drawImageMoved).
int lImageDrawMoved(lua_State* L) {
    const Rect source{int32_t(luaL_optnumber(L, 2, 0)), int32_t(luaL_optnumber(L, 3, 0)), int32_t(luaL_optnumber(L, 4, 0)), int32_t(luaL_optnumber(L, 5, 0))};
    const Rect on{int32_t(luaL_checknumber(L, 6)), int32_t(luaL_checknumber(L, 7)), int32_t(luaL_checknumber(L, 8)), int32_t(luaL_checknumber(L, 9))};
    double m[6];
    for (int i = 0; i < 6; ++i) m[i] = luaL_optnumber(L, 10 + i, i == 0 || i == 3 ? 1.0 : 0.0);
    uint32_t tint[4];
    for (int i = 0; i < 4; ++i) tint[i] = uint32_t(std::clamp(luaL_optnumber(L, 16 + i, 255), 0.0, 255.0));
    self(L).drawImageMoved(luaL_checkstring(L, 1), source, on, m, tint);
    return 0;
}

// text, kind of typeface, height, the rectangle, alignment across and down (-1, 0, 1), wrapped or not, then opacity,
// red, green, blue.
int lTextDraw(lua_State* L) {
    const Rect in{int32_t(luaL_checknumber(L, 4)), int32_t(luaL_checknumber(L, 5)), int32_t(luaL_checknumber(L, 6)), int32_t(luaL_checknumber(L, 7))};
    uint32_t color[4];
    for (int i = 0; i < 4; ++i) color[i] = uint32_t(std::clamp(luaL_optnumber(L, 11 + i, 255), 0.0, 255.0));
    self(L).drawText(luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_checknumber(L, 3), in, int(luaL_optinteger(L, 8, -1)),
                     int(luaL_optinteger(L, 9, -1)), lua_toboolean(L, 10) != 0, color);
    return 0;
}

// The height a text would take, and the width of its widest line: text, kind of typeface, height of the type, the
// width to wrap at, wrapped or not.
int lTextMeasure(lua_State* L) {
    const Rect in{0, 0, int32_t(luaL_checknumber(L, 4)), 100000};
    const uint32_t color[4] = {255, 255, 255, 255};
    lua_pushnumber(L, self(L).drawText(luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_checknumber(L, 3), in, -1, -1,
                                       lua_toboolean(L, 5) != 0, color, true));
    lua_pushnumber(L, self(L).textWide());
    return 2;
}

// The part of the screen drawing reaches: left, top, right, bottom; with nothing given, the whole screen again.
int lClip(lua_State* L) {
    if (lua_gettop(L) < 4) {
        self(L).clearClip();
    } else {
        self(L).setClip(Rect{int32_t(luaL_checknumber(L, 1)), int32_t(luaL_checknumber(L, 2)), int32_t(luaL_checknumber(L, 3)),
                             int32_t(luaL_checknumber(L, 4))});
    }
    return 0;
}

// krol.sound_volume(channel, volume 0 to 1): how loud the sound on a channel is. (Games 26 to 28, DirectSound's law:
// the value as given, as the originals' Sound:SetVolume keeps it; below 0 is silence there as 0 is, and above 1 is kept
// for its product with the group's.)
int lSoundVolume(lua_State* L) {
    game::Mixer& mixer = self(L).mixer();
    const double volume = luaL_checknumber(L, 2);
    mixer.setExactVolume(int(luaL_checkinteger(L, 1)),
                         (mixer.law() == game::Mixer::kDirectSound ? std::max(volume, 0.0) : std::clamp(volume, 0.0, 1.0)) * 100);
    return 0;
}

// krol.sound_pause(channel, paused): the sound on a channel paused where it is (silent, its place kept) or resumed
// from there; krol.sound_paused(channel) -> whether it is paused.
int lSoundPause(lua_State* L) {
    self(L).mixer().setChannelPaused(int(luaL_checkinteger(L, 1)), lua_toboolean(L, 2) != 0);
    return 0;
}

int lSoundPaused(lua_State* L) {
    lua_pushboolean(L, self(L).mixer().channelPaused(int(luaL_checkinteger(L, 1))));
    return 1;
}

// krol.typed() -> the text typed since the last frame ("\n" Enter, "\b" the key that rubs out).
int lTyped(lua_State* L) {
    lua_pushstring(L, self(L).typed().c_str());
    return 1;
}

// krol.wheel() -> the wheel's whole notches this frame, more than zero turned away from the player (LuaGame::wheel).
int lWheel(lua_State* L) {
    lua_pushinteger(L, self(L).wheelNotches());
    return 1;
}

// krol.wheel_lines() -> the lines a list box scrolls a wheel notch (LuaGame::setWheelLines).
int lWheelLines(lua_State* L) {
    lua_pushinteger(L, self(L).wheelLines());
    return 1;
}

// krol.double_click() -> the double-click time in milliseconds, the box's width and height (LuaGame::setDoubleClick).
int lDoubleClick(lua_State* L) {
    lua_pushinteger(L, self(L).doubleClickMs());
    lua_pushinteger(L, self(L).doubleClickWidth());
    lua_pushinteger(L, self(L).doubleClickHeight());
    return 3;
}

// krol.wheel_messages() -> this frame's wheel messages in order, each its whole notches (possibly 0), more than zero
// turned away from the player, each message's remainder carried to the next (LuaGame::wheel; games 26 to 32).
int lWheelMessages(lua_State* L) {
    const std::vector<int>& list = self(L).wheelMessages();
    lua_createtable(L, int(list.size()), 0);
    for (int i = 0; i < int(list.size()); ++i) {
        lua_pushinteger(L, list[size_t(i)]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

// krol.pointer_left() -> whether the pointer left the game's window since the last frame (LuaGame::pointerLeft).
int lPointerLeft(lua_State* L) {
    lua_pushboolean(L, self(L).pointerLeftNow() ? 1 : 0);
    return 1;
}
// krol.window_active() -> whether the game's window is the active one now (LuaGame::windowActive).
int lWindowActive(lua_State* L) {
    lua_pushboolean(L, self(L).windowActiveNow() ? 1 : 0);
    return 1;
}
// krol.open_link(url) -> whether the platform opened the link (LuaGame::setLinkOpener).
int lOpenLink(lua_State* L) {
    const std::string url = luaL_checkstring(L, 1);
    LuaGame& g = self(L);
    const bool opened = g.openLink(url);
    g.log(std::string("a link ") + (opened ? "opened: " : "not opened: ") + url);
    lua_pushboolean(L, opened ? 1 : 0);
    return 1;
}
// krol.debug_output() -> whether the hidden DebugOutput setting is on (LuaGame::setDebugOutput).
int lDebugOutput(lua_State* L) {
    lua_pushboolean(L, self(L).debugOutput() ? 1 : 0);
    return 1;
}
// krol.shows_boxes() -> whether the platform shows a box that returns to the game; krol.show_box(text, caption) ->
// whether it was shown (LuaGame::setBoxShower).
int lShowsBoxes(lua_State* L) {
    lua_pushboolean(L, self(L).showsBoxes() ? 1 : 0);
    return 1;
}
int lShowBox(lua_State* L) {
    const std::string text = luaL_checkstring(L, 1), caption = luaL_optstring(L, 2, "");
    LuaGame& g = self(L);
    g.log("a box: " + (caption.empty() ? text : caption + ": " + text));
    lua_pushboolean(L, g.showBox(text, caption) ? 1 : 0);
    return 1;
}

// krol.clipboard() -> the clipboard's text as the platform last told it (or as the game last copied);
// krol.clipboard_copy(text): the game copies text to it (LuaGame::setClipboardText, takeCopiedText).
int lClipboard(lua_State* L) {
    lua_pushstring(L, self(L).clipboardText().c_str());
    return 1;
}
int lClipboardCopy(lua_State* L) {
    size_t n = 0;
    const char* text = luaL_checklstring(L, 1, &n);
    self(L).copyText(std::string(text, n));
    return 0;
}

// krol.program_text(group, name) -> a piece of text the original keeps in its program, from the package's
// copy of it (LuaGame::programText); empty if the package does not place it.
int lProgramText(lua_State* L) {
    lua_pushstring(L, self(L).programText(luaL_checkstring(L, 1), luaL_checkstring(L, 2)).c_str());
    return 1;
}

// krol.fill_value_form(form, width, places, value, before, after) -> a form of the original's that writes one value
// (a program text, as C's printf reads it) filled in: its "*"s the width and the places, its number place the value,
// its "%s"s the words before and after (krol::game::fillValueForm).
int lFillValueForm(lua_State* L) {
    size_t n = 0;
    const char* form = luaL_checklstring(L, 1, &n);
    const auto count = [L](int i) { return int(std::max(-999.0, std::min(999.0, double(luaL_checknumber(L, i))))); };
    const std::vector<int> stars{count(2), count(3)};
    const std::vector<std::string> words{luaL_optstring(L, 5, ""), luaL_optstring(L, 6, "")};
    const std::string out = krol::game::fillValueForm(std::string(form, n), stars, luaL_checknumber(L, 4), words);
    lua_pushlstring(L, out.data(), out.size());
    return 1;
}

// The keys pressed and let go since the last frame: each a number, less than zero for a key let go.
int lKeys(lua_State* L) {
    const std::vector<int>& keys = self(L).keys();
    lua_createtable(L, int(keys.size()), 0);
    for (size_t i = 0; i < keys.size(); ++i) {
        lua_pushinteger(L, keys[i]);
        lua_rawseti(L, -2, int(i + 1));
    }
    return 1;
}

// krol.has(name) -> whether there is a picture or other entry of that name (a capture counts).
int lHas(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    lua_pushboolean(L, self(L).captured(name) != nullptr || self(L).resources().has(name));
    return 1;
}

// krol.archive_names(archive, type) -> a list of the names of that archive's entries of that type, as the archive
// spells them, in its order (Resources::archiveNames).
// krol.archive_names() -> the loose files' names in the archives' folder, with their endings (Resources::looseNames).
int lArchiveNames(lua_State* L) {
    const std::vector<std::string> names = lua_isnoneornil(L, 1)
        ? self(L).resources().looseNames()
        : self(L).resources().archiveNames(luaL_checkstring(L, 1), uint32_t(luaL_checkinteger(L, 2)));
    lua_createtable(L, int(names.size()), 0);
    for (size_t i = 0; i < names.size(); ++i) {
        lua_pushstring(L, names[i].c_str());
        lua_rawseti(L, -2, int(i + 1));
    }
    return 1;
}

// krol.capture(left, top, right, bottom [, width, height]) -> name: a part of the screen kept as a picture
// (LuaGame::capture), at the given size if one is given: each of its points is the screen's point at that point's
// middle, so a part of a scene drawn enlarged comes back at the scene's own size.
int lCapture(lua_State* L) {
    const double l = luaL_checknumber(L, 1), t = luaL_checknumber(L, 2), r = luaL_checknumber(L, 3), b = luaL_checknumber(L, 4);
    if (lua_isnumber(L, 5) && lua_isnumber(L, 6)) {
        const int32_t w = int32_t(lua_tonumber(L, 5)), h = int32_t(lua_tonumber(L, 6));
        lua_pushstring(L, self(L).capture(l, t, r, b, w, h).c_str());
        return 1;
    }
    const Rect area{int32_t(std::floor(l)), int32_t(std::floor(t)), int32_t(std::ceil(r)), int32_t(std::ceil(b))};
    lua_pushstring(L, self(L).capture(area).c_str());
    return 1;
}

// krol.scene_begin(width, height): what is drawn next is drawn into a picture of the scene's own size, not the screen
// (LuaGame::beginScene). krol.scene_end(x, y, scale): that picture is laid on the screen, enlarged smoothly.
int lSceneBegin(lua_State* L) {
    self(L).beginScene(int32_t(luaL_checknumber(L, 1)), int32_t(luaL_checknumber(L, 2)));
    return 0;
}
// (See krol.scene_begin.)
int lSceneEnd(lua_State* L) {
    self(L).endScene(luaL_checknumber(L, 1), luaL_checknumber(L, 2), luaL_checknumber(L, 3));
    return 0;
}

// krol.capture_last_scene() -> name: the scene's own picture as the last frame finished it, kept as a picture
// (LuaGame::captureLastScene); nothing when no scene was drawn at its own size yet.
int lCaptureLastScene(lua_State* L) {
    const std::string name = self(L).captureLastScene();
    if (name.empty()) return 0;
    lua_pushstring(L, name.c_str());
    return 1;
}

// krol.capture_drop(name): the picture is let go.
int lCaptureDrop(lua_State* L) {
    self(L).dropCapture(luaL_checkstring(L, 1));
    return 0;
}

// krol.capture_bytes(name) -> width, height, bytes (four to a point, as kept); nothing if there is no such picture.
// krol.capture_put(name, width, height, bytes): the other way, for a saved game read back.
int lCaptureBytes(lua_State* L) {
    const std::shared_ptr<const Surface> picture = self(L).captured(luaL_checkstring(L, 1));
    if (!picture) return 0;
    self(L).bytesGiven(luaL_checkstring(L, 1));
    lua_pushinteger(L, picture->width);
    lua_pushinteger(L, picture->height);
    lua_pushlstring(L, reinterpret_cast<const char*>(picture->pixels.data()), picture->pixels.size() * sizeof(uint32_t));
    return 3;
}

// (See krol.capture_bytes.)
int lCapturePut(lua_State* L) {
    const int32_t w = int32_t(luaL_checkinteger(L, 2)), h = int32_t(luaL_checkinteger(L, 3));
    size_t size = 0;
    const char* bytes = luaL_checklstring(L, 4, &size);
    if (w <= 0 || h <= 0 || size != size_t(w) * size_t(h) * sizeof(uint32_t)) return 0;
    auto picture = std::make_shared<Surface>(w, h);
    std::memcpy(picture->pixels.data(), bytes, size);
    self(L).putCapture(luaL_checkstring(L, 1), std::move(picture));
    return 0;
}

// krol.triangle_scaled(bytes, width, height, toWidth, toHeight) -> bytes: a picture (four bytes to a point, as
// krol.capture_bytes gives it) scaled to the new size by the triangle filter of the graphics library games 26 to 32 use
// for Save:Screenshot (its D3DX 9 library, version 33; see `KrolBoot.shotScaled`). Each way has its own table: each
// source point gives to the new points under a tent two of its points wide, centered on it, each share the tent's mean
// over the new point times the part of the new point it covers; the edges wrap round (the filter asked for has no
// mirror flag); shares not over 0.00001 are dropped. Each source point's four bytes, each over 255, are added in, in
// the order of the source's rows and points, times the product of the two ways' shares; each sum is held to 0 to 1 and
// written as the whole part of it times 255 plus a half (the filter asked for has no dither flag). Every step in single
// precision, as the library works under these games' Direct3D device (made without its FPU_PRESERVE flag). Nothing when
// a size is not above zero or the bytes are short.
namespace {
struct TriangleShare {
    int32_t to;
    float share;
};
std::vector<std::vector<TriangleShare>> triangleTable(int32_t source, int32_t dest) {
    std::vector<std::vector<TriangleShare>> table(static_cast<size_t>(source));
    const float scale = float(dest) / float(source);
    const float scaleInv = 0.5f / scale;
    int32_t accumTo = 0;
    float accum = 0.f;
    for (int32_t u = 0; u < source; ++u) {
        std::vector<TriangleShare>& list = table[size_t(u)];
        for (int32_t side = 0; side < 2; ++side) {
            const float src = float(u + side) - 0.5f;
            const float destMin = src * scale;
            const float destMax = destMin + scale;
            for (int32_t k = int32_t(float(std::floor(double(destMin)))); float(k) < destMax; ++k) {
                float d0 = float(k);
                float d1 = d0 + 1.f;
                const int32_t to = k < 0 ? k + dest : (k >= dest ? k - dest : k);
                if (to != accumTo) {
                    if (accum > 1e-5f) list.push_back({accumTo, accum});
                    accum = 0.f;
                    accumTo = to;
                }
                if (destMin > d0) d0 = destMin;
                if (d1 > destMax) d1 = destMax;
                const float sum = d1 + d0;
                const float scaled = sum * scaleInv;
                float weight = scaled - src;
                if (side) weight = 1.f - weight;
                const float width = d1 - d0;
                const float part = width * weight;
                accum = part + accum;
            }
        }
        if (accum > 1e-5f) list.push_back({accumTo, accum});
        accum = 0.f;
    }
    return table;
}
}  // namespace

int lTriangleScaled(lua_State* L) {
    size_t size = 0;
    const char* bytes = luaL_checklstring(L, 1, &size);
    const int32_t sw = int32_t(luaL_checkinteger(L, 2)), sh = int32_t(luaL_checkinteger(L, 3));
    const int32_t w = int32_t(luaL_checkinteger(L, 4)), h = int32_t(luaL_checkinteger(L, 5));
    if (sw <= 0 || sh <= 0 || w <= 0 || h <= 0 || size < size_t(sw) * size_t(sh) * 4) return 0;
    const auto across = triangleTable(sw, w), down = triangleTable(sh, h);
    std::vector<float> acc(size_t(w) * size_t(h) * 4, 0.f);
    std::vector<float> row(size_t(sw) * 4);
    const float inv255 = float(1.0 / 255.0);
    for (int32_t y = 0; y < sh; ++y) {
        const auto* line = reinterpret_cast<const unsigned char*>(bytes) + size_t(y) * size_t(sw) * 4;
        for (size_t i = 0; i < row.size(); ++i) row[i] = float(line[i]) * inv255;
        for (int32_t x = 0; x < sw; ++x) {
            const float* point = &row[size_t(x) * 4];
            for (const TriangleShare& v : down[size_t(y)]) {
                float* out = &acc[size_t(v.to) * size_t(w) * 4];
                for (const TriangleShare& u : across[size_t(x)]) {
                    const float share = v.share * u.share;
                    float* o = out + size_t(u.to) * 4;
                    for (int c = 0; c < 4; ++c) {
                        const float add = point[c] * share;
                        o[c] = add + o[c];
                    }
                }
            }
        }
    }
    std::string result(acc.size(), '\0');
    for (size_t i = 0; i < acc.size(); ++i) {
        const float c = acc[i] < 0.f ? 0.f : (acc[i] > 1.f ? 1.f : acc[i]);
        const float times = c * 255.f;
        const float biased = times + 0.5f;
        result[i] = char(static_cast<unsigned char>(int32_t(biased)));
    }
    lua_pushlstring(L, result.data(), result.size());
    return 1;
}

// krol.image_combine(rgb, rl, rt, rr, rb, alpha, al, at, ar, ab [, invert]) -> name: a new picture the size of the part
// (rl, rt, rr, rb) of the picture `rgb`, each point that picture's color with alpha floor(A x B / 256), A its own alpha
// and B the alpha of the picture `alpha` at the same place in its part (al, at, ...), or 255 less that with `invert`; a
// point outside a picture counts as see-through. Kept and drawn as a capture is (games 29 to 32's OverlayCombiner, as
// in game 31). Nothing if either picture is missing or the part is empty.
int lImageCombine(lua_State* L) {
    try {
        for (const int at : {1, 6}) {
            if (self(L).takenUndrawn(luaL_checkstring(L, at))) self(L).undrawnUse(luaL_checkstring(L, at), "points combined of");
        }
        const std::shared_ptr<const Surface> rgb = self(L).pictureNamed(luaL_checkstring(L, 1));
        const std::shared_ptr<const Surface> alpha = self(L).pictureNamed(luaL_checkstring(L, 6));
        if (!rgb || !alpha) return 0;
        const int32_t rl = int32_t(luaL_checknumber(L, 2)), rt = int32_t(luaL_checknumber(L, 3));
        const int32_t w = int32_t(luaL_checknumber(L, 4)) - rl, h = int32_t(luaL_checknumber(L, 5)) - rt;
        const int32_t al = int32_t(luaL_checknumber(L, 7)), at = int32_t(luaL_checknumber(L, 8));
        const bool invert = lua_toboolean(L, 11) != 0;
        if (w <= 0 || h <= 0) return 0;
        const auto pixel = [](const Surface& s, int32_t x, int32_t y) -> uint32_t {
            if (x < 0 || y < 0 || x >= s.width || y >= s.height) return 0;
            return s.pixels[size_t(y) * size_t(s.width) + size_t(x)];
        };
        auto out = std::make_shared<Surface>(w, h);
        for (int32_t y = 0; y < h; ++y) {
            for (int32_t x = 0; x < w; ++x) {
                const uint32_t c = pixel(*rgb, rl + x, rt + y);
                uint32_t b = pixel(*alpha, al + x, at + y) >> 24;
                if (invert) b = 255 - b;
                const uint32_t a = (b * (c >> 24)) / 256;
                out->pixels[size_t(y) * size_t(w) + size_t(x)] = (c & 0x00FFFFFFu) | (a << 24);
            }
        }
        lua_pushstring(L, self(L).keepCapture(std::move(out)).c_str());
        return 1;
    } catch (const std::exception&) {
        return 0;
    }
}

// krol.program_file() -> the name of the original's program file as the package keeps it (its "exe/" folder left
// off), or nothing when the package keeps none (games 29 to 32's Game.exeName is built from it).
int lProgramFile(lua_State* L) {
    std::string file = self(L).programFileName();
    if (file.empty()) return 0;
    lua_pushstring(L, file.c_str());
    return 1;
}

// krol.local_time() -> month, day, year, hour, minute: the date and time by this device's clock, for showing when a
// game was saved. (Never for anything that decides play: a recorded run must go the same way at any hour.)
int lLocalTime(lua_State* L) {
    const std::time_t now = std::time(nullptr);
    std::tm t{};
#if defined(_WIN32)
    localtime_s(&t, &now);
#else
    localtime_r(&now, &t);
#endif
    lua_pushinteger(L, t.tm_mon + 1);
    lua_pushinteger(L, t.tm_mday);
    lua_pushinteger(L, t.tm_year + 1900);
    lua_pushinteger(L, t.tm_hour);
    lua_pushinteger(L, t.tm_min);
    return 5;
}

// krol.save_write(name, text) -> whether it was written: a named piece of saved text, written whole.
int lSaveWrite(lua_State* L) {
    size_t size = 0;
    const char* text = luaL_checklstring(L, 2, &size);
    lua_pushboolean(L, self(L).saveWrite(luaL_checkstring(L, 1), std::string(text, size)));
    return 1;
}

// krol.save_read(name) -> the text kept under the name; nothing if there is none.
int lSaveRead(lua_State* L) {
    const std::string text = self(L).saveRead(luaL_checkstring(L, 1));
    if (text.empty()) return 0;
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}

// Which kind a channel's sounds are (0 voices, 1 music, 2 effects), and how loud a kind is (0 to 100).
int lSoundKind(lua_State* L) {
    const int kind = std::clamp(int(luaL_checkinteger(L, 2)), 0, 2);
    self(L).mixer().setKind(int(luaL_checkinteger(L, 1)), kind == 0 ? game::Mixer::kVoice : kind == 1 ? game::Mixer::kMusic : game::Mixer::kEffects);
    return 0;
}

// krol.kind_volume(kind, volume 0 to 100): the loudness of a kind of sound (0 voices, 1 music, 2 effects).
int lKindVolume(lua_State* L) {
    const int kind = std::clamp(int(luaL_checkinteger(L, 1)), 0, 2);
    self(L).mixer().setExactKindVolume(kind == 0 ? game::Mixer::kVoice : kind == 1 ? game::Mixer::kMusic : game::Mixer::kEffects,
                                       std::clamp(luaL_checknumber(L, 2), 0.0, 100.0));
    return 0;
}

// krol.hole_placed(picture, sl, st, sr, sb, l, t, r, b, a, b, c, d, tx, ty): the hole as the part (sl..sb) of a
// picture laid into the rectangle (l..b) through the matrix, until the next krol.hole (LuaGame::setHoleMaskPlaced).
int lHolePlaced(lua_State* L) {
    const Rect part{int32_t(luaL_optnumber(L, 2, 0)), int32_t(luaL_optnumber(L, 3, 0)), int32_t(luaL_optnumber(L, 4, 0)), int32_t(luaL_optnumber(L, 5, 0))};
    const Rect on{int32_t(luaL_checknumber(L, 6)), int32_t(luaL_checknumber(L, 7)), int32_t(luaL_checknumber(L, 8)), int32_t(luaL_checknumber(L, 9))};
    const double m[6] = {luaL_optnumber(L, 10, 1), luaL_optnumber(L, 11, 0), luaL_optnumber(L, 12, 0),
                         luaL_optnumber(L, 13, 1), luaL_optnumber(L, 14, 0), luaL_optnumber(L, 15, 0)};
    self(L).setHoleMaskPlaced(luaL_checkstring(L, 1), part, on, m);
    return 0;
}

// A round hole in what is drawn next: its middle and its radius; with nothing given, no hole.
int lHole(lua_State* L) {
    if (lua_gettop(L) < 3) self(L).setHole(0, 0, 0);
    else if (lua_type(L, 3) == LUA_TSTRING) {
        // (After the picture's name, the part of it that is the mask, if the record names one.)
        const Rect part{int32_t(luaL_optnumber(L, 4, 0)), int32_t(luaL_optnumber(L, 5, 0)), int32_t(luaL_optnumber(L, 6, 0)), int32_t(luaL_optnumber(L, 7, 0))};
        self(L).setHoleMask(luaL_checknumber(L, 1), luaL_checknumber(L, 2), lua_tostring(L, 3), part);
    }
    else self(L).setHole(luaL_checknumber(L, 1), luaL_checknumber(L, 2), luaL_checknumber(L, 3));
    return 0;
}

// krol.pointer_shown() -> whether the game's own pointer is to be drawn.
int lPointerShown(lua_State* L) {
#ifdef KROL_TEST_TOOLS
    self(L).testPointerAsked();
#endif
    lua_pushboolean(L, self(L).pointerShown());
    return 1;
}

// krol.bonus_edition(): whether the player wants the game's Bonus Edition content (LuaGame::setBonusEdition).
int lBonusEdition(lua_State* L) {
    lua_pushboolean(L, self(L).bonusEdition());
    return 1;
}

// krol.award(id, name): an award or achievement the game has given, recorded in the title's book (game/awards.h);
// krol.award_withdraw(id): one the game itself took back. Neither changes anything in the game.
int lAward(lua_State* L) {
    const char* id = luaL_checkstring(L, 1);
    const char* name = luaL_optstring(L, 2, id);
    self(L).awards().record(id, name);
    return 0;
}
int lAwardWithdraw(lua_State* L) {
    self(L).awards().withdraw(luaL_checkstring(L, 1));
    return 0;
}

// krol.sound_stop_all(): every channel of the scripts falls silent. (A film's own sound track is not among them: it
// plays apart from the scripts' channels, as Bink plays it in games 28 and the second Dossier game; it stops with its
// film.)
int lSoundStopAll(lua_State* L) {
    self(L).mixer().stopBelow(kFilmSoundChannel);
    return 0;
}

}  // namespace

uint64_t randomState() { return luaRandomSeed; }

#ifdef KROL_TEST_TOOLS
Bytes chanceState() {
    testaids::ByteWriter w;
    w.u64(luaRandomSeed);
    for (uint32_t word : twister.w) w.u32(word);
    w.u32(uint32_t(twister.next));
    w.u8(twister.seeded);
    return std::move(w.out);
}

void setChanceState(const Bytes& state) {
    testaids::ByteReader r(state);
    luaRandomSeed = r.u64();
    for (uint32_t& word : twister.w) word = r.u32();
    twister.next = int(r.u32());
    twister.seeded = r.u8() != 0;
}
#endif

namespace {

// Gives the table on the top of the stack a metatable that makes reading a name it lacks an error ("feature" or
// "layout" names what the table holds).
void refuseUnknownNames(lua_State* L, const char* what) {
    lua_newtable(L);
    lua_pushstring(L, what);
    lua_pushcclosure(L, [](lua_State* S) -> int {
        return luaL_error(S, "the engine has no %s named %s", lua_tostring(S, lua_upvalueindex(1)), luaL_optstring(S, 2, "?"));
    }, 1);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
}

}  // namespace

bool LuaGame::modernOffered() const {
    if (!package_) return false;
    return has(Feature::modernViewOffered);
}

void LuaGame::seedChanceFromClock() {
    // (As math.randomseed does with the time: the generator of the C library seeded with the seconds now.)
    if (has(Feature::chanceSeededFromClock)) luaRandomSeed = uint64_t(unsigned(std::time(nullptr)) - 1u);
    // (Games 29 to 32: at its start the C library's generator, the one math.random and the sound records' picks share,
    // is seeded with the seconds now and four draws are passed over; the twister the sound variances of 29 to 31 draw
    // on (krol.uniform, their SFMT19937) is seeded with the seconds too.)
    if (has(Feature::chanceSeededFromClockSkipping)) {
        luaRandomSeed = uint64_t(unsigned(std::time(nullptr)) - 1u);
        twister.seed(uint32_t(std::time(nullptr)));
        for (int i = 0; i < 4; ++i) luaRand();
    }
}

// (Games 30 to 32, as in game 31: the original's command line is searched for the harness's switch word, and with it
// the start-up begins only the developer harness's stream (its scene a pair of buttons, one starting the game's own
// program with the game's switch word through a Process record, one leaving), not the four system streams of play.
// Here, by DD-041, a stub: a hidden setting of Krolmeister's own, off unless a player turns it on, read and logged
// only; the harness's stream is not begun.)
void LuaGame::setSidecar(bool on) {
    if (on && has(Feature::developerHarnessSwitch)) log("the developer harness's switch: set (a stub: nothing is done with it)");
}

LuaGame::LuaGame(std::shared_ptr<GamePackage> package) : package_(std::move(package)), resources_(package_), screen_(800, 600), fonts_(std::make_unique<game::Typefaces>()) {
    // (These games draw dozens of pictures in every frame: enough are kept decoded that none is decoded twice in a
    // frame.)
    resources_.setImageBudget(160u * 1024 * 1024);
    // (The number hash of the interpreter's tables, chosen by the game's features before the interpreter is made;
    // the choice there before is put back should the game not be made.)
    for (const std::string& n : gameSwitches(package_->manifest()).features) {
        if (n == Features::name(Feature::numberKeysHashShifted)) numberHashShifted_ = true;
    }
    struct HashChoice {
        int before = krol_lua_number_hash_shifted;
        bool made = false;
        ~HashChoice() {
            if (!made) krol_lua_number_hash_shifted = before;
        }
    } hashChoice;
    krol_lua_number_hash_shifted = numberHashShifted_;
    L_ = luaL_newstate();
    openGameLibraries(L_);
    // (Random numbers the same on every platform: see lMathRandom.)
    lua_getglobal(L_, "math");
    lua_pushcfunction(L_, lMathRandom);
    lua_setfield(L_, -2, "random");
    lua_pushcfunction(L_, lMathRandomSeed);
    lua_setfield(L_, -2, "randomseed");
    // (And the rest of the math that can differ by platform: see lMath1.)
    const luaL_Reg sameMath[] = {{"sin", lMath1<krol_sin>}, {"cos", lMath1<krol_cos>}, {"tan", lMath1<krol_tan>},
                                 {"asin", lMath1<krol_asin>}, {"acos", lMath1<krol_acos>}, {"atan", lMath1<krol_atan>},
                                 {"exp", lMath1<krol_exp>}, {"log", lMath1<krol_log>}, {"log10", lMath1<krol_log10>},
                                 {"sinh", lMath1<krol_sinh>}, {"cosh", lMath1<krol_cosh>}, {"tanh", lMath1<krol_tanh>},
                                 {"atan2", lMath2<krol_atan2>}, {"pow", lMath2<krol_pow>}, {nullptr, nullptr}};
    for (const luaL_Reg* f = sameMath; f->name; ++f) {
        lua_pushcfunction(L_, f->func);
        lua_setfield(L_, -2, f->name);
    }
    lua_pop(L_, 1);
    const luaL_Reg functions[] = {{"log", lLog}, {"include", lInclude}, {"movie_open", lMovieOpen}, {"movie_draw", lMovieDraw}, {"movie_volume", lMovieVolume},
                                  {"movie_track", lMovieTrack}, {"hold_frame", lHoldFrame},
                                  {"movies_close", lMoviesClose}, {"sound_play", lSoundPlay}, {"sound_playing", lSoundPlaying}, {"sound_pitch", lSoundPitch},
                                  {"sound_stop", lSoundStop}, {"sound_length", lSoundLength}, {"sound_pause", lSoundPause}, {"sound_paused", lSoundPaused},{"pointer", lPointer}, {"object", lObject}, {"value_meta", lValueMeta}, {"record_meta", lRecordMeta}, {"backing", lBacking}, {"single", lSingle},
                                  {"image_draw", lImageDraw}, {"image_draw_moved", lImageDrawMoved}, {"sound_volume", lSoundVolume}, {"text_draw", lTextDraw}, {"text_measure", lTextMeasure}, {"clip", lClip}, {"typed", lTyped}, {"keys", lKeys}, {"wheel", lWheel}, {"wheel_messages", lWheelMessages}, {"wheel_lines", lWheelLines}, {"double_click", lDoubleClick},{"clipboard", lClipboard}, {"clipboard_copy", lClipboardCopy}, {"program_text", lProgramText}, {"fill_value_form", lFillValueForm},{"pointer_shown", lPointerShown}, {"bonus_edition", lBonusEdition}, {"award", lAward}, {"award_withdraw", lAwardWithdraw},{"hole", lHole}, {"hole_placed", lHolePlaced},{"sound_kind", lSoundKind}, {"kind_volume", lKindVolume}, {"save_write", lSaveWrite}, {"save_read", lSaveRead}, {"has", lHas}, {"archive_names", lArchiveNames}, {"fill", lFill},{"sound_stop_all", lSoundStopAll}, {"quit", lQuit}, {"end_program", lEndProgram}, {"rand", lRand}, {"uniform", lUniform},{"image_pixel", lImagePixel}, {"image_size", lImageSize}, {"image_default_rects", lImageDefaultRects}, {"film_picture", lFilmPicture}, {"film_place", lFilmPlace}, {"installed_setting", lInstalledSetting}, {"data", lData}, {"script", lScript}, {"capture", lCapture}, {"movie_draw_part", lMovieDrawPart}, {"scene_begin", lSceneBegin}, {"scene_end", lSceneEnd}, {"capture_drop", lCaptureDrop}, {"capture_last_scene", lCaptureLastScene},{"capture_bytes", lCaptureBytes}, {"capture_put", lCapturePut}, {"triangle_scaled", lTriangleScaled}, {"image_combine", lImageCombine}, {"program_file", lProgramFile},{"local_time", lLocalTime}, {"window_mode", lWindowMode}, {"window_mode_choose", lWindowModeChoose}, {"pointer_left", lPointerLeft}, {"window_active", lWindowActive}, {"open_link", lOpenLink}, {"debug_output", lDebugOutput}, {"shows_boxes", lShowsBoxes}, {"show_box", lShowBox}, {nullptr, nullptr}};
    lua_newtable(L_);
    for (const luaL_Reg* f = functions; f->name; ++f) {
        lua_pushlightuserdata(L_, this);
        lua_pushcclosure(L_, f->func, 1);
        lua_setfield(L_, -2, f->name);
    }
#ifdef KROL_TEST_TOOLS
    // krol.test_glyph(): one letter drawn from a picture face by the scripts' text, counted as text drawn
    // (testhooks::glyphsDrawn).
    lua_pushcfunction(L_, [](lua_State*) -> int {
        ++krol::testhooks::glyphsDrawn();
        return 0;
    });
    lua_setfield(L_, -2, "test_glyph");
    // krol.fallback(name, detail): a fallback hit in the engine's own Lua (testhooks::fallback), placed at the scene
    // in play (the global Scene's name, read raw). Builds without the test tools have no such function; the prelude
    // gives one that does nothing.
    lua_pushcfunction(L_, [](lua_State* L) -> int {
        const char* name = luaL_checkstring(L, 1);
        std::string detail;
        if (lua_type(L, 2) == LUA_TSTRING || lua_type(L, 2) == LUA_TNUMBER) detail = lua_tostring(L, 2);
        else if (!lua_isnoneornil(L, 2)) detail = luaL_typename(L, 2);
        std::string& where = krol::testhooks::fallbackWhere();
        where.clear();
        lua_getglobal(L, "Scene");
        if (lua_istable(L, -1)) {
            lua_pushstring(L, "name");
            lua_rawget(L, -2);
            if (lua_type(L, -1) == LUA_TSTRING) where = lua_tostring(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        krol::testhooks::fallback(name, detail);
        return 0;
    });
    lua_setfield(L_, -2, "fallback");
#endif
    // (Every Lua game before game 26 draws at 800 by 600 (games 26 to 32: see the screen's size below). Game 22's
    // boot script describes a window of 640 by 480, but the original draws it at 800 by 600, its scene enlarged and its
    // interface at its own size. See the views in the prelude.)
    {
        // (A package that names another engine, or only the version of one, is refused: one made before the engines
        // were named says to be made again; one whose engine was never identified says why.)
        if (package_->manifest()["engine"]["name"].str() != "christensen") {
            lua_close(L_);
            L_ = nullptr;
            const std::string why = package_->manifest()["engine_note"].str();
            if (!package_->manifest()["engine"].isNull()) {
                throw Error("This package does not name an engine this Krolmeister runs Lua games on. It was probably "
                            "made with an older krolmeister-package: make the package again with the current one.");
            }
            throw Error(why.empty() ? "This package does not say how to run the game. Make the package again with the "
                                      "current krolmeister-package."
                                    : "This game cannot be run yet: " + why + ".");
        }
        // (krol.game: the game's own number as the package names it ("22", "23", "01R", "D01"): where one game does a
        // thing otherwise, a feature says so.)
        {
            const Json& canonical = package_->manifest()["game"]["canonical"];
            const std::string game = canonical.type == Json::Type::Number ? std::to_string(canonical.integer()) : canonical.str();
            lua_pushstring(L_, game.c_str());
            lua_setfield(L_, -2, "game");
            // (The game's features and layouts: the built-in game feature table's, with the package's own laid over
            // it. krol.feature and krol.layout tell the prelude, each by name; a name neither has is an error.)
            try {
                const GameSwitches switches = gameSwitches(package_->manifest());
                features_ = Features::fromNames(switches.features, switches.layouts);
            } catch (...) {
                lua_close(L_);
                L_ = nullptr;
                throw;
            }
            lua_newtable(L_);
            for (size_t i = 0; i < size_t(Feature::count); ++i) {
                lua_pushboolean(L_, features_.has(Feature(i)));
                lua_setfield(L_, -2, Features::name(Feature(i)));
            }
            refuseUnknownNames(L_, "feature");
            lua_setfield(L_, -2, "feature");
            lua_newtable(L_);
            for (size_t i = 0; i < size_t(Layout::count); ++i) {
                if (const char* values = Features::valueNames(Layout(i))) {
                    lua_pushstring(L_, formValueName(values, features_.layout(Layout(i))).c_str());
                } else {
                    lua_pushinteger(L_, features_.layout(Layout(i)));
                }
                lua_setfield(L_, -2, Features::name(Layout(i)));
            }
            refuseUnknownNames(L_, "layout");
            lua_setfield(L_, -2, "layout");
            // (The screen's size, one gate for every engine: games 26 to 32 draw a picture of 1024 by 768, each alike:
            // the window made 1024 by 768 at the INI's place (full screen at ForceWidth and ForceHeight, 1024 and 768
            // when unset), the back buffer that size, the picture laid into the window as a 4:3 column or band; the
            // viewport made Rect(0, 0, 1024, 690). Every other Lua game 800 by 600. krol.screen_width and
            // krol.screen_height tell the prelude.)
            {
                const bool wide = has(Feature::screenWide);
                screen_ = game::Surface(wide ? 1024 : 800, wide ? 768 : 600);
                clip_ = screen_.bounds();
                lua_pushinteger(L_, screen_.width);
                lua_setfield(L_, -2, "screen_width");
                lua_pushinteger(L_, screen_.height);
                lua_setfield(L_, -2, "screen_height");
            }
            if (has(Feature::picturesUnkeyed)) resources_.setKeyed(false);
            // (See Typefaces::d3dxFonts and libraryBreaks: the games whose interface library draws with D3DX fonts.)
            fonts_->d3dxFonts(has(Feature::fontsD3dx));
            fonts_->libraryBreaks(has(Feature::fontsD3dx));
            if (has(Feature::bink2EdgeMotionOwn)) resources_.setBink2Library(Bink2Library::kRevisionFOnly);
            // (A sound's gain, as in the originals: its record's volume times its group's, as given; at layout 2 that
            // product, at 3 that product squared; at 1 the game plays through DirectSound, at its attenuation of the
            // product.)
            if (form<SoundGainLaw>(Layout::soundGainLaw) == SoundGainLaw::directSound) mixer_.setLaw(game::Mixer::kDirectSound);
            if (form<SoundGainLaw>(Layout::soundGainLaw) == SoundGainLaw::linear) mixer_.setLaw(game::Mixer::kLinear);
            if (form<SoundGainLaw>(Layout::soundGainLaw) == SoundGainLaw::squared) mixer_.setLaw(game::Mixer::kSquared);
            filmBinkLaw_ = has(Feature::filmSoundBinkLaw);
            openLibraryForms(L_, features_);
        }
        // (krol.money: where the game keeps its money, as the package says, for the modern view to show it while the
        // game does: the variable of its table holding the amount, the currency, the button that shows it, if any, and
        // the item of the inventory that shows it, if any.)
        const Json& money = package_->manifest()["money"];
        if (!money["var"].str().empty()) {
            lua_newtable(L_);
            for (const char* key : {"var", "currency", "button", "icon", "item"}) {
                lua_pushstring(L_, money[key].str().c_str());
                lua_setfield(L_, -2, key);
            }
            lua_setfield(L_, -2, "money");
        }
        // (krol.pointer_classes: the class the modern view is told for each of the game's pointer names, as the
        // package says (its `pointers` `classes`): name -> "class" or "class:way".)
        const Json& classes = package_->manifest()["pointers"]["classes"];
        if (!classes.object.empty()) {
            lua_newtable(L_);
            for (const auto& [name, value] : classes.object) {
                lua_pushstring(L_, value.str().c_str());
                lua_setfield(L_, -2, name.c_str());
            }
            lua_setfield(L_, -2, "pointer_classes");
        }
    }
    // (The physics worlds' functions: physics.cpp.)
    openPhysics(L_);
    lua_setglobal(L_, "krol");
    if (luaL_loadbuffer(L_, kPrelude, std::strlen(kPrelude), "=prelude") != 0 || lua_pcall(L_, 0, 0, 0) != 0) {
        const std::string why = lua_tostring(L_, -1);
        lua_close(L_);
        L_ = nullptr;
        throw Error("the engine's own Lua could not be run: " + why);
    }
    if (has(Feature::managerFramework)) {
        if (luaL_loadbuffer(L_, kFramework, std::strlen(kFramework), "=framework") != 0 || lua_pcall(L_, 0, 0, 0) != 0) {
            const std::string why = lua_tostring(L_, -1);
            lua_close(L_);
            L_ = nullptr;
            throw Error("the engine's own Lua could not be run: " + why);
        }
    }
    hashChoice.made = true;
}

}  // namespace krol::lua
