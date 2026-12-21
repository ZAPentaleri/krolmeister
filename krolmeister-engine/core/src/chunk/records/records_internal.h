// Part of the Krolmeister Project (2019-2026).

// Pieces shared by the source files that implement records. Not for use outside them.
#pragma once

#include "records.h"

namespace krol::game::detail {

// A record whose own data runs past its end where the original's reader has no bound (games 10 and 11's
// conversation): the loader then finds a leftover that is not whole conditions (see loadRecord).
class RecordOverrun : public Error {
public:
    using Error::Error;
};

// A sound name that means "no sound".
inline bool silentName(const std::string& name) {
    const std::string key = lowerAscii(name);
    return key.empty() || key == "no sound" || key == "no sound play";
}

// A sound picked at random from a list each time it is played, with its words shown, in games 13, 14 and
// 15 (the earlier versions' `SoundBlock`, in zones.h, shows no words): a count, that many names, then the
// channel, the number of plays and the volume (none of these if the count is not above zero).
struct SpokenSoundBlock {
    std::vector<std::string> names;
    uint16_t channel = 0;
    uint32_t loops = 1;
    uint16_t volume = 100;
    // Whether the last play began a sound: false when no name was picked or the one picked is silent.
    mutable bool began = false;

    void read(In& in) {
        const int16_t count = in.s16();
        names.clear();
        if (count <= 0) return;
        for (int16_t i = 0; i < count; ++i) names.push_back(in.name());
        channel = uint16_t(in.s16());
        const int32_t plays = int32_t(in.u32());
        loops = plays > 0 ? uint32_t(plays) : 1;
        volume = uint16_t(in.s16());
    }
    // The same, the channel, plays and volume being there even with no names (as some of game 16's records keep it).
    void readAlways(In& in) {
        const int16_t count = in.s16();
        names.clear();
        for (int16_t i = 0; i < count; ++i) names.push_back(in.name());
        channel = uint16_t(in.s16());
        const int32_t plays = int32_t(in.u32());
        loops = plays > 0 ? uint32_t(plays) : 1;
        volume = uint16_t(in.s16());
    }
    // Plays one of the names (none if it is silent), from its start; its words, where the game has any, are shown
    // (not with `showWords` false: a sound played again whose words were written already).
    void play(Engine& e, bool showWords = true) const {
        began = false;
        if (names.empty()) return;
        const std::string& name = names.size() == 1 ? names[0] : names[size_t(krol::UniformInt<size_t>(0, names.size() - 1)(e.random()))];
        if (silentName(name)) return;
        e.playSound(name, channel, loops, volume);
        began = true;
        if (!showWords) return;
        const std::string words = e.text(name);
        if (!words.empty()) e.showSpoken(words);
    }
    bool playing(const Engine& e) const { return !names.empty() && e.soundPlaying(channel); }
    // The channel a change of scene made after the last play waits on: this block's channel while a sound that play
    // began still sounds; -1 (no wait) when it began none, whatever else plays on the channel.
    int waitChannel(const Engine& e) const { return began && playing(e) ? int(channel) : -1; }
};

// A way out of a puzzle, as the later puzzles (from game 14) list them: its place, the pointer over it (0: the usual
// one), the scene it goes to and a flag it sets.
struct WayOut {
    Rect area;
    uint16_t shape = 0;
    SceneChange change;
    Flag flag;
};

inline std::vector<WayOut> readWaysOut(In& in) {
    std::vector<WayOut> out(size_t(std::max<int16_t>(in.s16(), 0)));
    for (WayOut& w : out) {
        w.area = in.rect();
        w.shape = in.u16();
        w.change.scene = in.u16();
        w.change.continueSound = true;
        w.flag.label = in.s16();
        w.flag.value = in.u8();
    }
    return out;
}


inline SceneChange readSceneChange(In& in) {
    SceneChange c;
    c.scene = in.u16();
    c.frame = in.u16();
    c.verticalOffset = in.u16();
    c.soundWord = in.u16();
    c.continueSound = c.soundWord != 0;
    // (Games 1 and 2: the change is these four words alone, 8 bytes, with no listener
    // vector; the package's `record_units` says so.)
    // (Games 3 to 15: then where the listener faces, three numbers; see Engine::startListener3D.)
    if (in.units.sceneChange >= 20) {
        for (int32_t& v : c.facing) v = int32_t(in.u32());
    }
    return c;
}

// (Game V01, where its digitized sound (150) makes its change: the longer change, 11 bytes:
// the scene, frame and vertical offset, the palette index the scene is entered with, a byte that is 1 when the load
// puts the scene's palette in force, then the sound word. Its secondary videos (51, 52) carry the 10-byte change, the
// same without the byte: their load always puts the palette in force.)
inline SceneChange readPaletteSceneChange(In& in, bool applyByte = true) {
    SceneChange c;
    c.scene = in.u16();
    c.frame = in.u16();
    c.verticalOffset = in.u16();
    c.paletteIndex = in.u16();
    c.appliesPalette = applyByte ? in.u8() == 1 : true;
    c.soundWord = in.u16();
    c.continueSound = c.soundWord != 0;
    return c;
}

struct Hotspot {
    uint16_t frame = 0;
    Rect area;
};

inline std::vector<Hotspot> readHotspots(In& in) {
    std::vector<Hotspot> out(in.u16());
    for (Hotspot& h : out) {
        h.frame = in.u16();
        h.area = in.rect();
    }
    return out;
}

// Caption text: inline, or a key into the game's text tables.
inline std::string readCaption(In& in, Engine& engine) {
    const int16_t size = in.s16();
    if (size == -1) return engine.text(in.name());
    if (size > 0) return in.pieces(size_t(size));
    return "";
}

struct SoundRef {
    std::string name = "NO SOUND";
    uint16_t channel = 0;
    uint32_t loops = 1;
    uint16_t volume = 100;
    // (The 34-byte description's second volume, 0xFFFF where none was read; see readNormal and play.)
    uint16_t volume2 = 0xFFFF;

    void readTerse(In& in) {
        name = in.name();
        channel = in.u16();
        loops = in.u32();
        volume = in.u16();
        in.skip(2);
    }
    void readNormal(In& in) {
        name = in.name();
        channel = in.u16();
        if (in.units.sound == 34) {
            // (Games 1 and 2: 34 bytes, the name of 10, the channel, two words, the play
            // commands, a word, the loops, a word, the volume, a second volume and four bytes. One game:
            // the same form, the two volumes the left and the right side's.)
            in.skip(8);
            loops = in.u32();
            in.skip(2);
            volume = in.u16();
            volume2 = in.u16();
            in.skip(4);
            return;
        }
        in.skip(6);  // source, playback kind, play commands
        loops = in.u32();
        volume = in.u16();
        in.skip(2);
    }
    void play(Engine& e) const {
        // (Game V01: two volumes that differ are the two sides'; see Engine::playSoundSides.)
        if (e.has(Feature::soundSides) && volume2 != 0xFFFF && volume2 != volume) e.playSoundSides(name, channel, loops, volume, volume2);
        else e.playSound(name, channel, loops, volume);
    }
};

// Shows the hotspot that belongs to the current background frame, if any.
inline void pickHotspot(Record& r, const std::vector<Hotspot>& hotspots, Engine& e) {
    r.hasHotspot = false;
    for (const Hotspot& h : hotspots) {
        if (h.frame == e.currentScene().frame) {
            r.hasHotspot = true;
            r.hotspot = h.area;
        }
    }
}

// A piece of a picture made fainter: a new picture the piece's size (a pixel at least each way), each pixel's alpha
// multiplied by alpha / 255 (cut toward zero), clear where the piece lies off the picture. Given a height (0 or more)
// it is squeezed to that many rows, each the piece's row as far down the piece as it is down the new picture.
inline std::shared_ptr<Surface> fadedPiece(const Surface& from, const Rect& piece, uint32_t alpha, int32_t height = -1) {
    const bool squeezed = height >= 0;
    auto out = std::make_shared<Surface>(std::max(piece.width(), 1), squeezed ? height : std::max(piece.height(), 1), 0u);
    const int32_t rows = squeezed ? height : piece.height();
    for (int32_t row = 0; row < rows; ++row) {
        const int32_t sy = piece.top + (squeezed ? int32_t(int64_t(row) * piece.height() / height) : row);
        if (sy < 0 || sy >= from.height) continue;
        for (int32_t col = 0; col < piece.width(); ++col) {
            const int32_t sx = piece.left + col;
            if (sx < 0 || sx >= from.width) continue;
            const uint32_t p = from.pixels[size_t(sy) * size_t(from.width) + size_t(sx)];
            out->pixels[size_t(row) * size_t(out->width) + size_t(col)] = (p & 0x00FFFFFFu) | ((((p >> 24) * alpha) / 255) << 24);
        }
    }
    return out;
}

// A scene change that also sets a flag, as puzzles store their outcomes.
struct Outcome {
    SceneChange change;
    Flag flag;

    void read(In& in) {
        change = readSceneChange(in);
        // (Game 14, for the rotating lock and the ripped letter: the word after the change is
        // the one the change writes the main-rendering word from (see Engine::mainRendering). Every puzzle change of
        // game 14 writes it. Games 1 to 12 the
        // same word: see SceneChange::rendering.)
        change.soundWord = in.u16();
        change.rendering = change.soundWord;
        flag.label = in.s16();
        flag.value = in.u8();
    }
    void apply(Engine& e) const {
        // (Games 1 to 9, at their puzzles' ends: the end writes 1 into the main-rendering word first, then the
        // outcome's change its own word.)
        if (e.rendersByRecordWordsKeepScreen()) e.setMainRendering(true);
        e.changeScene(change);
        e.setFlag(flag);
    }
};

// The ways out of a game 13 puzzle: a count, then for each an area, its pointer, the scene it leads to and a flag
// it sets (23 bytes). The first is the puzzle's way out.
struct ExitZone {
    Rect area;
    int32_t shape = 9;
    Outcome outcome;
};
inline std::vector<ExitZone> readExitZones(In& in) {
    const int16_t count = in.s16();
    std::vector<ExitZone> out;
    for (int16_t i = 0; i < count; ++i) {
        ExitZone z;
        z.area = in.rect();
        z.shape = in.u16();
        z.outcome.change.scene = in.u16();
        z.outcome.flag.label = in.s16();
        z.outcome.flag.value = in.u8();
        out.push_back(z);
    }
    return out;
}
// A game 13 outcome as these puzzles keep it: a scene and a flag, without the scene's frame or its other fields.
inline Outcome readShortOutcome(In& in) {
    Outcome o;
    o.change.scene = in.u16();
    o.flag.label = in.s16();
    o.flag.value = in.u8();
    return o;
}

// A mechanic's maker: the record a package's name for the mechanic asks for (DD-013).
using Maker = std::unique_ptr<Record> (*)();
// The maker of a T built with the given arguments.
template <class T, auto... args>
std::unique_ptr<Record> made() {
    return std::unique_ptr<Record>(new T(args...));
}

// The record a package's name for a mechanic asks for, or nullptr for a name the engine has no mechanic for.
std::unique_ptr<Record> makeMechanic(const std::string& name);
// The puzzle mechanics' makers by the names packages use for them, added to a table: one function for each kind of
// puzzle's source file (build.cpp, turning.cpp and the others in chunk/puzzles). A mechanic has one class for every
// game that uses it; ":form" picks a layout or feature set of it.
void addBuildPuzzles(std::map<std::string, Maker>& to);
void addTurningPuzzles(std::map<std::string, Maker>& to);
void addTelephonePuzzles(std::map<std::string, Maker>& to);
void addLockPuzzles(std::map<std::string, Maker>& to);
void addWordPuzzles(std::map<std::string, Maker>& to);
void addSortingPuzzles(std::map<std::string, Maker>& to);
void addPiecePuzzles(std::map<std::string, Maker>& to);
void addDrawingPuzzles(std::map<std::string, Maker>& to);
void addBoardGamePuzzles(std::map<std::string, Maker>& to);
void addMazePuzzles(std::map<std::string, Maker>& to);
void addSkillGamePuzzles(std::map<std::string, Maker>& to);
void addCoursePuzzles(std::map<std::string, Maker>& to);
void addDevicePuzzles(std::map<std::string, Maker>& to);
void addSceneAreaPuzzles(std::map<std::string, Maker>& to);
// Games 3's and 6's raycast maze, `raycast` (raycast_maze.cpp).
std::unique_ptr<Record> makeRaycastPuzzle();
// Stands in for a puzzle whose mechanic the engine lacks: offers to skip it.
std::unique_ptr<Record> makeUnbuiltPuzzle(const std::string& mechanic, const Engine::PuzzleInfo& info);

}  // namespace krol::game::detail

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/record_aids.h"
#endif
