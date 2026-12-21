// Part of the Krolmeister Project (2019-2026).
// NEO's media parts (runtime/43_kit_media.lua): the runtime keeps a recording's time and starts its sound with
// host.sound; these move that sound to the time, set its loudness and its speed as the part's values change, and
// give a sound's length.
//   host.media_seek(channel, ms)        the sound on the channel moved to ms from its start
//   host.media_volume(channel, volume)  its loudness, 0 to 100
//   host.media_rate(channel, factor)    played at factor times its own speed (1: its own)
//   host.media_position(channel)        how far it has played, in ms; nil when nothing plays there
//   host.media_length(name)             a sound's length in ms; nil when there is no such sound
#include "mediaparts.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "neogame.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
}

namespace krol::neo {
namespace {

NeoGame* game(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "neo_game");
    auto* g = static_cast<NeoGame*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return g;
}

int channelArg(lua_State* L) { return int(luaL_checknumber(L, 1)); }

int hSeek(lua_State* L) {
    const double ms = luaL_checknumber(L, 2);
    game(L)->mixer().seekMs(channelArg(L), int64_t(std::max(0.0, std::floor(ms))));
    return 0;
}

int hVolume(lua_State* L) {
    const double v = luaL_checknumber(L, 2);
    game(L)->mixer().setVolume(channelArg(L), uint32_t(std::clamp(std::lround(v), 0L, 100L)));
    return 0;
}

int hRate(lua_State* L) {
    const int channel = channelArg(L);
    const double factor = luaL_checknumber(L, 2);
    game::Mixer& mixer = game(L)->mixer();
    const uint32_t own = mixer.soundRate(channel);
    if (own == 0) return 0;
    if (!(factor > 0) || std::fabs(factor - 1) < 1e-9) {
        mixer.setRate(channel, 0);
        return 0;
    }
    mixer.setRate(channel, uint32_t(std::clamp(std::lround(own * factor), 100L, 400000L)));
    return 0;
}

int hPosition(lua_State* L) {
    const int64_t ms = game(L)->mixer().positionMs(channelArg(L));
    if (ms < 0) return 0;
    lua_pushnumber(L, double(ms));
    return 1;
}

int hLength(lua_State* L) {
    const auto sound = game(L)->sound(luaL_checkstring(L, 1));
    if (!sound || sound->sampleRate == 0 || sound->channels == 0) return 0;
    lua_pushnumber(L, double(sound->samples.size() / sound->channels) * 1000.0 / sound->sampleRate);
    return 1;
}

}  // namespace

void openMedia(lua_State* L) {
    static const luaL_Reg kMedia[] = {{"media_seek", hSeek},         {"media_volume", hVolume}, {"media_rate", hRate},
                                      {"media_position", hPosition}, {"media_length", hLength}, {nullptr, nullptr}};
    luaL_register(L, nullptr, kMedia);
}

}  // namespace krol::neo
