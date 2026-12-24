// Part of the Krolmeister Project (2019-2026).
// The Lua libraries a game's scripts are given. A game reads its files through the engine alone, so the libraries
// that reach files, programs and modules are left out; text a script compiles is source text, never compiled chunks
// (the engine's own loader, LuaGame::include, reads a game's compiled scripts from its package).
#include "lua_libraries.h"

#include <string>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace krol::lua {

namespace {

// The chunk of `text`, or nil and the reason; source text only.
int loadText(lua_State* L, const char* text, size_t size, const char* name) {
    if (size > 0 && text[0] == LUA_SIGNATURE[0]) {
        lua_pushnil(L);
        lua_pushliteral(L, "only source text is loaded");
        return 2;
    }
    if (luaL_loadbuffer(L, text, size, name) == 0) return 1;
    lua_pushnil(L);
    lua_insert(L, -2);
    return 2;
}

// loadstring(text [, name]), as Lua's own.
int textLoadstring(lua_State* L) {
    size_t size = 0;
    const char* text = luaL_checklstring(L, 1, &size);
    return loadText(L, text, size, luaL_optstring(L, 2, text));
}

// load(reader [, name]), as Lua's own: the pieces the reader gives joined, up to an empty piece or none; an error of
// the reader's is the reason given.
int textLoad(lua_State* L) {
    luaL_checktype(L, 1, LUA_TFUNCTION);
    const char* name = luaL_optstring(L, 2, "=(load)");
    std::string text;
    for (;;) {
        lua_pushvalue(L, 1);
        if (lua_pcall(L, 0, 1, 0) != 0) {
            lua_pushnil(L);
            lua_insert(L, -2);
            return 2;
        }
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            break;
        }
        if (!lua_isstring(L, -1)) {
            lua_pop(L, 1);
            lua_pushnil(L);
            lua_pushliteral(L, "reader function must return a string");
            return 2;
        }
        size_t size = 0;
        const char* piece = lua_tolstring(L, -1, &size);
        const bool last = size == 0;
        text.append(piece, size);
        lua_pop(L, 1);
        if (last) break;
    }
    return loadText(L, text.data(), text.size(), name);
}

void open(lua_State* L, lua_CFunction f, const char* name) {
    lua_pushcfunction(L, f);
    lua_pushstring(L, name);
    lua_call(L, 1, 0);
}

}  // namespace

void openGameLibraries(lua_State* L) {
    open(L, luaopen_base, "");
    open(L, luaopen_table, LUA_TABLIBNAME);
    open(L, luaopen_os, LUA_OSLIBNAME);
    open(L, luaopen_string, LUA_STRLIBNAME);
    open(L, luaopen_math, LUA_MATHLIBNAME);
    open(L, luaopen_debug, LUA_DBLIBNAME);
    for (const char* name : {"dofile", "loadfile"}) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    lua_register(L, "loadstring", textLoadstring);
    lua_register(L, "load", textLoad);
    // (Of os: the clock and the calendar.)
    lua_getglobal(L, LUA_OSLIBNAME);
    for (const char* name : {"execute", "exit", "getenv", "remove", "rename", "setlocale", "tmpname"}) {
        lua_pushnil(L);
        lua_setfield(L, -2, name);
    }
    lua_pop(L, 1);
}

}  // namespace krol::lua
