// Part of the Krolmeister Project (2019-2026).
// Opening a game, the same in every client: the engine made for the package's kind of game (the games whose logic is
// in their data chunks, the Lua games, or a NEO game), given the player's settings, the progress kept from last time put back
// where there is some, and the game started. Each client reads its package, its kept progress and its typefaces its
// own way and hands them here; what it does around the game (its window, its sound output, its controls) stays its
// own.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "../archive/package.h"
#include "../base/bytes.h"
#include "../game/awards.h"
#include "../game/fonts.h"
#include "../game/program_box.h"
#include "../game/typefaces.h"
#if KROL_EMULATION
#include "../chunk/engine.h"
#include "../lua/luagame.h"
#endif
#if KROL_NEO
#include "../neo/neogame.h"
#endif

namespace krol::client {

// What a client gives a game as it is opened. A setting left unset is not given at all: the engine keeps its own
// default, or the client gives it later itself.
struct OpeningSettings {
    // ── both kinds of game ──
    // The folder the game's saved games are kept in (a Lua game's players too); unset, none is given.
    std::optional<std::string> saveFolder;
    game::AwardPictures awardPictures = game::AwardPictures::Off;  // (DD-037)
    game::TextLook textLook = game::TextLook::original;            // (DD-033)
    std::optional<bool> showPointer;  // whether the game draws its own pointer
    std::optional<std::string> language;  // the system's language as a tag ("de-DE"), for a NEO game's first choice
    bool debugOutput = false;         // the makers' hidden DebugOutput
    std::shared_ptr<game::BoxShower> boxes;  // where the programs' boxes are shown with DebugOutput on
    // The stand-in typefaces (game/fonts.h), each read by the client: its bytes, or nothing when it cannot be read
    // (the client then adds its own line to `said`). Unset, no typefaces are given while the game opens.
    std::function<std::optional<Bytes>(const lua::StandInFont& face, std::string& said)> typeface;

    // ── the games whose logic is in their data chunks ──
    bool testingMode = false;    // the makers' hidden TestingModeEnabled (games 1 and 2)
    bool clockFormat24 = false;  // the INI's ClockFormat 24 (games 17 and 18)
    bool setupDrift = false;     // games 1, 2 and V01 (DD-032)
    bool libraryOriginal = true; // games 1, 2 and V01 (DD-032)
    std::optional<bool> fullScreen;  // games 10 to 13 offer their brightness only full screen
    std::optional<int> enableGamma;  // the INI's EnableGamma: 1 on, 0 off, anything else as the game's INI has it

    // ── the Lua games ──
    bool bonusEdition = true;          // "Bonus Edition Content" (DD-025)
    bool seedChanceFromClock = true;   // a player's game: chance as the original's, from the clock
    bool sidecar = false;              // the makers' hidden developer harness switch
    std::optional<int> windowMode;     // LuaGame::setWindowMode
    std::function<bool(const std::string& url)> linkOpener;  // a game's web link (Game:ShowLink)
    // The key of the package's unrecognized content (unrecognizedContent) the player chose to open anyway; empty for
    // none.
    std::string openAnyway;
};

// Compiled scripts are checked against the fingerprints of the released games' scripts (lua/script_check.h); others
// need the player's go-ahead. The key of a package's unrecognized content, by which a client remembers the player's
// choice for it; empty when there is none (always for a game whose logic is in its data chunks and a NEO game).
std::string unrecognizedContent(const std::shared_ptr<GamePackage>& package);

// Thrown by openGame for a package with unrecognized content whose key the settings' openAnyway is not.
class UnrecognizedContent : public Error {
public:
    explicit UnrecognizedContent(std::string contentKey)
        : Error("This package contains content Krolmeister does not recognize."), key(std::move(contentKey)) {}
    std::string key;
};

// A game opened: one of the engines the flavor has (DD-049), and how it began.
struct OpenedGame {
#if KROL_EMULATION
    std::unique_ptr<lua::LuaGame> lua;
    std::unique_ptr<game::Engine> classic;
#endif
#if KROL_NEO
    std::unique_ptr<neo::NeoGame> neo;  // a NEO game (a package of the format "krolmeister-neo")
#endif
    bool restored = false;    // the kept progress was put back (the game's own menu offers to continue)
    std::string keptTrouble;  // why kept progress given could not be put back (the game then starts new); else empty
};

// Opens the package's game with the settings and starts it. Kept progress (for a game whose logic is in its data
// chunks; a Lua game keeps its players itself) is put back when given; when it cannot be, the game is made afresh
// and started new, and `said` gets a line saying so. Typefaces that cannot be read add the client's lines to `said`.
// Throws when the game cannot be opened at all, and UnrecognizedContent for unrecognized content not allowed.
OpenedGame openGame(const std::shared_ptr<GamePackage>& package, const OpeningSettings& settings,
                    const std::optional<Bytes>& kept, std::string& said);

}  // namespace krol::client
