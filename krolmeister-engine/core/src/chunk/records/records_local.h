// Part of the Krolmeister Project (2019-2026).
// What the records' own .cpp files share: the condition kinds, the table of stored values, and the functions that
// add each file's records to the table make() builds. Included only by records.cpp and records_*.cpp.
// Some records are games 1 to 9's own: forms those games load, which the later games' classes do not
// (PlaceSceneChange's one-frame form, ConditionSceneChange's outcomes form, SpecialEffectShort, AddItemShort,
// TextBoxInline, TextBoxClear, ListEntryEdit, FullSound, BranchingConversation, HintSystem). Each is laid out as those
// games lay it out; the units of games 1 and 2 (10-byte names, 8-byte scene changes) come with the record (In::units).
#pragma once

#include "records_internal.h"
#include <set>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace krol::game {

using namespace detail;

namespace {


constexpr uint8_t kTrue = 1;
constexpr uint8_t kFalse = 0;
constexpr double kNoValue = 9999;
// The table of stored values. In the earlier games: 30 single values, then 10 combined ones; 99 for "none"
// and 100 for "the number itself". In the games with things to spend, as the original of game 12 does: single
// values 0 to 99, combined values 100 to 109, 120 for "the number itself" and 121 for "none"; a record that
// names any other number does nothing.
struct ValueTable {
    size_t singles, combos;
    uint8_t none, literal;
};
// (The index that means "none" is 121 in game 12 and 255 from game 13 on: an unused slot of a test is 255.)
inline ValueTable valueTable(const Engine& e) {
    return e.hasResources() ? ValueTable{100, 10, uint8_t(e.has(Feature::noneIndex255) ? 255 : 121), 120} : ValueTable{30, 10, 99, 100};
}
constexpr int16_t kTimerDurationBase = 5000;
constexpr int16_t kStandardCursor = 254;  // "nothing in hand" in an item-in-hand dependency

enum DependencyType : uint16_t {
    kDepNone = 0,
    kDepInventory = 1,
    kDepEvent = 2,
    kDepLogic = 3,
    kDepGameTime = 4,
    kDepSceneTime = 5,
    kDepPlayerTime = 6,
    kDepSceneCount = 9,
    kDepPlayerDay = 10,
    kDepCursor = 11,
    kDepTimeOfDay = 12,
    kDepTimerLess = 13,
    kDepTimerGreater = 14,
    kDepDifficulty = 15,
    kDepCaptions = 16,
    kDepSound = 17,
    kDepOpen = 18,
    kDepClose = 19,
    kDepRandom = 20,
    kDepDefault = 21,
    kDepTimerActive = 22,
    kDepTimerEquals = 23,
    kDepTimerBelow = 24,
    kDepTimerAbove = 25,
    kDepPlayer = 26,  // Game 15: which character is being played
};

// (Game 17) A character as its records name it ("Nancy", "Bess"): its number among the characters to play; none
// named, the one being played.
inline uint8_t characterNamed(Engine& e, const std::string& name) {
    if (name.empty()) return Engine::kPlayingCharacter;
    const auto& players = e.boot().players;
    for (size_t i = 0; i < players.size(); ++i) {
        if (lowerAscii(players[i].character) == lowerAscii(name) || lowerAscii(players[i].name) == lowerAscii(name)) return uint8_t(i);
    }
    e.log("no character named " + name + ": taken for the one being played");
    return Engine::kPlayingCharacter;
}

// (Games 12 to 15) Where a sound record's or a waiting text record's words go by its place
// word: 0 is measured in the text box, two lines or fewer becoming 2 and more 1 (the record keeps the result); 1 is
// the tall state over the bar, 2 the text box's strip; any other shows nothing (0 returned). Game 12 has no sound
// record of this kind; its waiting text record routes so. (Games 14's and 15's joined sound:
// the same, its measure taking one line more for each break it put between two parts: extraLines.)
inline uint8_t wordsPlaceByByte(const Engine& e, const std::string& words, int place, size_t extraLines = 0) {
    if (place == 0) return e.captionLineCount(words) + extraLines <= 2 ? 2 : 1;
    return place == 1 || place == 2 ? uint8_t(place) : 0;
}
// The tall state (games 11 to 15): games 11's, 12's and 13's task bar raised, its words in the bar's area
// (game 12's is game 13's, piece for piece, and game 11's takes the same steps); 14's and 15's
// caption pop-up, written in the conversation's layout (see Engine::captionInTalkLayout).
inline void putWordsTall(Engine& e, const std::string& words) {
    e.placeCaption(words, e.has(Feature::captionTallBar) ? Engine::CaptionPlace::TallBar : Engine::CaptionPlace::Box);
    if (e.has(Feature::captionInTalkLayout)) e.captionInTalkLayout(words);
}

// A conversation sheet's second form (the cel sheets of games 3 to 15): its form word at 30, the frame count at 34,
// the pictures used to a frame at 36 (at most four: two people, each a body and a head), from form 2 on the names of
// four picture archives, then the frame time and, from 42 in form 1, frames of 140 bytes, four picture names each.
// (Game 2's XSHEET: form 1 with names of 10 bytes, so frames of 48: nameSize 10.)
// Shared by Conversation::loadSheet and BranchingConversation. Throws Error if the sheet is short.
struct CelSheet {
    uint16_t frameMs = 1;
    std::vector<std::string> archives;
    std::vector<std::array<std::string, 4>> frames;
};
inline CelSheet readCelSheet(const Bytes& bytes, size_t nameSize = 33) {
    CelSheet out;
    In in(bytes);
    in.seek(30);
    const uint16_t form = in.u16();
    in.skip(2);
    const uint16_t count = in.u16();
    const uint16_t perFrame = std::min<uint16_t>(in.u16(), 4);
    if (form >= 2) {  // room for four archives' names, whatever the number used
        for (int k = 0; k < 4; ++k) {
            const std::string name = in.name();
            if (!name.empty()) out.archives.push_back(name);
        }
    }
    out.frameMs = std::max<uint16_t>(in.u16(), 1);
    in.skip(2);
    for (uint16_t i = 0; i < count; ++i) {
        std::array<std::string, 4> names;
        for (uint16_t k = 0; k < 4; ++k) {
            const std::string name = in.name(nameSize);
            if (k < perFrame) names[k] = name;
        }
        in.skip(8);
        out.frames.push_back(std::move(names));
    }
    return out;
}

}  // namespace

void addSceneChangeRecords(std::map<std::string, Maker>& to);
void addFlagRecords(std::map<std::string, Maker>& to);
void addInventoryRecords(std::map<std::string, Maker>& to);
void addSoundRecords(std::map<std::string, Maker>& to);
void addPictureRecords(std::map<std::string, Maker>& to);
void addConversationRecords(std::map<std::string, Maker>& to);
void addMovieRecords(std::map<std::string, Maker>& to);
void addTextRecords(std::map<std::string, Maker>& to);
void addGameRecords(std::map<std::string, Maker>& to);
void addTimerRecords(std::map<std::string, Maker>& to);
void addPhoneRecords(std::map<std::string, Maker>& to);
void addNotebookRecords(std::map<std::string, Maker>& to);
void addMapRecords(std::map<std::string, Maker>& to);

}  // namespace krol::game
