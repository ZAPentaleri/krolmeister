// Part of the Krolmeister Project (2019-2026).
// Constants and helpers private to the engine's translation units; included by the engine's own .cpp files.
#pragma once

#include "../engine.h"

#include <string>
#include <vector>

namespace krol::game {

inline constexpr size_t kFlagCount = 2500;  // (numbers 1000 to 3499: game 14 uses flags past 3000)
inline constexpr size_t kLowFlagCount = 1000;  // (games 17 and 18: numbers 0 to 999, kept after those, see flagIndex)
inline constexpr size_t kItemCount = 128;
inline constexpr size_t kLossValue = 0xFFFE;  // (games 16 to 18) value -2, the count of games lost
inline constexpr size_t kValueCount = 110;  // (the later games' table: 100 single values and 10 combined;
                                            // the earlier use its first 40)
inline constexpr double kNoValue = 9999;
inline constexpr int kSceneSoundChannels = 14;       // channels that end with the scene
inline constexpr uint32_t kCaptionMs = 6000;
inline constexpr uint32_t kHeldPictureMs = 1000;  // the longest a film's last frame waits for the next film's first
inline constexpr size_t kTitleStringsSummarySize = 404;  // games 3 to 5 (nd03-05): title strings
                                                     // in bytes 0-89; different layout
inline constexpr size_t kSummaryWithFilesSize = 468;    // the boot summary with the two further file names
inline constexpr size_t kNoLateNightSummarySize = 398;  // the boot summary without the late-night hour and its flag
inline constexpr size_t kCreditsTextSize = 149;     // the credits whose names are a text, not a picture
inline constexpr size_t kDaySummarySize = 491;      // with the day's fields in their place, and room for twenty timers
inline constexpr size_t kStudioSummarySize = 701;   // the same with the studio's web address, and three places fewer
inline constexpr size_t kBarButtonSize = 354;       // one button on the bar, in the boot file
inline constexpr size_t kItemSize = 365;            // one inventory item, in the boot file
inline constexpr size_t kShortItemSize = 70;           // the same in game 15, cut down
inline constexpr size_t kInventoryHead = 177;       // what comes before the items, in the earlier form of their chunk
inline constexpr size_t kNotebookSize = 1547;       // the notebook's description, in its earlier form
inline constexpr size_t kPopupHeaderSize = 752;     // what every pop-up's description starts with
inline const char* const kSecondChanceName = "\x01second chance";  // a name the player cannot type or see
inline const char* const kWonMarkName = "\x01won the game";        // (games 1 to 15: for
                                                                   // the original's settings-file line)
inline const char* const kNamedSavePrefix = "\x01named ";          // (game 18's saves under names of its own; so too)
inline const char* const kCheatSave = "\x01" "cheat menu";         // (games 17 and 18: the game
                                                                   // the makers' cheat menu keeps)
inline constexpr int kScreenChannel = 101;  // for a screen's own sound; the game's are all below it
inline constexpr int kPuzzleFilmChannel = 98;  // (games 13, 14 and 17) a puzzle's own film's track,
                                               // beside the films' 99 and 100
inline constexpr uint32_t kMenuBarButton = 0, kInventoryButton = 1, kNotebookButton = 2, kPhoneButton = 3;
// (The modern view's actions for the frame's own buttons of games V01, 1 and 2, which have no bar: its Help, its map
// and its clock; see Engine::uiFacts.)
inline constexpr uint32_t kUiFrameHelp = 4, kUiMap = 32, kUiClock = 33;
// (The modern view's action closing the inventory pop-up the game has up, as its own close control does: the
// "inventory" dialog's action; see Engine::closeInventoryPopup.)
inline constexpr uint32_t kUiCloseInventory = 34;
inline constexpr size_t kResourceSize = 257;        // one resource, in the boot file
inline constexpr size_t kReplyCharacters = 10;      // how many characters' reply scenes the boot file names
inline constexpr int kCannotChannel = 17;           // a sound-effect channel for "that does not work"
inline constexpr size_t kTextFont = 9;               // the fonts the game's text box settings name
inline constexpr size_t kChoiceFont = 8;

inline const Chunk* findChunk(const std::vector<Chunk>& chunks, const std::string& tag) {
#ifdef KROL_TEST_TOOLS
    testhooks::tag(tag);
#endif
    for (const Chunk& c : chunks) {
        if (c.tag == tag) return &c;
    }
    return nullptr;
}

// (Games 1 and 2) Plays a boot chunk's sound description (see engine_scene.cpp).
void playChunkSound(Engine& e, const Bytes& d, size_t loopsAt = 20, size_t volumeAt = 26, int channel = -1);
// (Games 1 and 2) The channel the help page's and the slot screen's button sounds play on: a screen channel, since
// the game's channels wait while a screen is up.
inline constexpr int kPressChannel = kScreenChannel + 4;

// The menu's buttons, in the order the boot data lists them.
// What a question is asked for, and which of the three dialogs asks it.
enum QueryReason { kAskExit, kAskNewGame, kAskLoad, kAskReplace };
inline size_t queryDialog(int why) { return why == kAskExit ? 0 : why == kAskReplace ? 1 : 2; }

enum MenuButton { kMenuCredits, kMenuNewGame, kMenuLoadSave, kMenuContinue, kMenuSecondChance, kMenuSetup, kMenuExit, kMenuHelp, kMenuMore };

}  // namespace krol::game
