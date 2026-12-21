// Part of the Krolmeister Project (2019-2026).

// The chunk engine's shared constants and small types: the screen's and the panels' sizes, scene and flag
// numbers, a scene change, a sound's place, a flag, the pointer kinds, the saves' store.
#pragma once

#include <array>
#include <bitset>
#include <ctime>
#include <deque>
#include <initializer_list>
#include <map>
#include <set>
#include <random>

#include "../game/audio.h"
#include "ndui.h"
#include "outline.h"
#include "exelogic.h"
#include "../game/resources.h"
#include "phone.h"
#include "../game/program_box.h"
#include "text.h"
#include "../game/typefaces.h"
#include "../game/awards.h"

namespace krol::game {

constexpr int32_t kScreenWidth = 640;
constexpr int32_t kScreenHeight = 480;
// Game 16's panels are laid out for a screen of this size, over the game's own picture.
constexpr int32_t kPanelWidth = 800;
constexpr int32_t kPanelHeight = 600;
constexpr uint16_t kNoScene = 9999;
constexpr int16_t kNoFlag = -1;
// Pointer kinds the engine itself picks, by the numbers the games' data uses for them.
// The engine's own pointers in the games' table of shapes: the plain one (the eyeglass), the arrow, and the two
// that turn the view. From game 13 on the table is laid out anew, the arrow 14 and the turns 18 and 17 (in
// games 13 to 18).
constexpr int32_t kPointerPlain = 0;

struct SceneChange {
    uint16_t scene = kNoScene;
    uint16_t frame = 0;
    uint16_t verticalOffset = 0;
    bool continueSound = false;
    // (Game 14) The change's sound word as its record gives it, which the change writes into the main-rendering word
    // (see Engine::mainRendering); -1 where its record carries none.
    int32_t soundWord = -1;
    // (Games 1 to 12) the main-rendering word the record carries with this change (1 off, anything else
    // on), written as the change names a scene (see Engine::rendersByRecordWords); -1 where the record carries none.
    int32_t rendering = -1;
    // (Game V01) the palette index the scene is entered with and whether its load puts the scene's palette in force
    // (the longer change some of its records carry); -1 where the change carries none.
    int32_t paletteIndex = -1;
    bool appliesPalette = true;
    // (Games 3 to 15) where the listener faces in the scene, the change's three numbers (x, y, z) that the scene
    // load gives the positional sound (see Engine::startListener3D); all 0 where the change carries none.
    std::array<int32_t, 3> facing{};
};

// (Games 3 to 9) a full sound's place in space, as its 97-byte block holds it (see Engine::placeSound3D): the play
// mode and the loops from the description, the shortest and longest wait before a repeat in milliseconds (block's 0,
// 4), the box a place is drawn in (8 to 28: x from, x to, y from, y to, z from, z to), the position (32, 36, 40), the
// step time in milliseconds (44) and steps of a move or a full turn (48), the line's two ends (52 to 72: x from, x to,
// y from, y to, z from, z to), the turning start point (76, 80, 84) and its axis (88: 0 x, 1 y, 2 z), and the near and
// far distances (89, 93); then the frame and distance of play mode 7's anchor, which only games 3 to 5's frame-anchored
// sound sets (record type 152, `play-sound:frame-anchor/title-strings`; no record of that type in any game's data).
struct SoundPlace3D {
    uint16_t playMode = 1;
    uint32_t loops = 0;
    int32_t waitFrom = 0, waitTo = 0;
    std::array<int32_t, 6> box{};
    std::array<int32_t, 3> position{};
    int32_t stepMs = 0, steps = 0;
    std::array<int32_t, 6> line{};
    std::array<int32_t, 3> turnStart{};
    uint8_t turnAxis = 0;
    int32_t minDistance = 0, maxDistance = 0;
    int16_t anchorFrame = 0;
    float anchorDistance = 0;  // (as the anchor record gives it: a single-precision number)
};

struct Flag {
    int16_t label = kNoFlag;
    uint8_t value = 0;
};

// Mouse pointer shapes the scripts ask for, by the game's own numbering.
enum Cursor : uint16_t {
    kCursorNormal = 0,
    kCursorHotspot = 0,  // the plain kind; it is drawn lit when over something
};

// Where saved games are kept by name. The platform supplies one (files on a phone, a folder on a
// computer); the engine never touches storage itself.
class SaveStore {
public:
    virtual ~SaveStore() = default;
    // The names of the saved games, newest first.
    virtual std::vector<std::string> names() = 0;
    virtual bool read(const std::string& name, Bytes& out) = 0;
    // False when the saved game was not written.
    virtual bool write(const std::string& name, const Bytes& data) = 0;
    // The longest name, in UTF-8 bytes, the store can keep a saved game under (Krolmeister's own limit, not the
    // original's); 0 for no limit.
    virtual size_t longestName() const { return 0; }
    // When the saved game of that name was last written, in seconds since 1970 (UTC); false if the store cannot say.
    virtual bool writtenAt(const std::string& name, int64_t& seconds) {
        (void)name, (void)seconds;
        return false;
    }
    // (Games 16 to 18) The picture kept beside the saved game of that name, a stored item of its own beside the save
    // (Krolmeister's own form: see Engine::savePictureBytes); empty data removes it. False when not written or read.
    virtual bool writePicture(const std::string& name, const Bytes& data) {
        (void)name, (void)data;
        return false;
    }
    virtual bool readPicture(const std::string& name, Bytes& out) {
        (void)name, (void)out;
        return false;
    }
    // The folder the saves are files in, where the store is one (the title's book of awards is kept there too);
    // empty otherwise.
    virtual std::string folder() const { return {}; }
};

class Engine;
class Record;

}  // namespace krol::game
