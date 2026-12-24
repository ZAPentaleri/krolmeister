// Part of the Krolmeister Project (2019-2026).
// What the desktop clients (Windows and Linux; DD-022: the classic view, keyboard and mouse) share apart from their
// windows, dialogs and sound: the file of saved games, the client's settings and the games played with it, and a
// game being played (its package opened, its saves unpacked into a working folder and packed back into their file).
// Each client hands over what is its own (its typefaces, the system's language, how a web link is opened, where the
// programs' boxes are shown) through Session::Platform.
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "archive/package.h"
#include "base/bytes.h"
#include "game/awards.h"
#include "game/fonts.h"
#include "game/gfx.h"
#include "game/program_box.h"
#include "game/typefaces.h"
#include "input/keyboard.h"
#if KROL_EMULATION
#include "chunk/engine.h"
#include "lua/luagame.h"
#endif
#if KROL_NEO
#include "neo/neogame.h"
#endif

namespace krol::desktop {

namespace fs = std::filesystem;

// ── text and files ──────────────────────────────────────────────────────────
// A path as UTF-8 text, and UTF-8 text as a path.
std::string pathText(const fs::path& p);
fs::path textPath(const std::string& utf8);

std::string toBase64(const Bytes& in);
Bytes fromBase64(const std::string& in);
// A text as a JSON string, quotes and all.
std::string jsonText(const std::string& s);
// A file of saved games as text (the browser client's own format, so a game saved in one goes on in another): the
// package's name, then each file's name and its contents in base64, in order.
std::string savesText(const std::string& packageName, const std::vector<std::pair<std::string, std::string>>& files);

bool readFile(const fs::path& p, Bytes& out);
// Written beside its place first, then put in its place: a failed write never loses the file it replaces.
bool writeFile(const fs::path& p, const std::string& data);

// ── the client's settings ───────────────────────────────────────────────────
// Kept as plain text, a setting to a line.
struct Game {
    fs::path package;   // the package's file
    std::string title;  // its title, as the package gives it
    fs::path saveFile;  // where its saved games go, if chosen for it; empty for the default
    int bonus = 0;      // its Bonus Edition Content (DD-025): 0 as for all games, 1 on, 2 off
    // Its award pictures (krol::game::AwardPictures; DD-037): 0 off, 1 as the original (its own form, a JPEG or a BMP),
    // 2 PNG, 3 PNG made larger. A setting of this game's own, kept with it.
    int awardPictures = 0;
    // Games 1, 2 and V01 (DD-032), each a setting of this game's own: its set-up page's volume drift, 0 off or 1 on as
    // the original; its audio quality, 0 as the original (the sound library's own 8 bits at 22,050 a second) or 1
    // cleaner.
    int setupDrift = 0;
    int audioQuality = 0;
    int textLook = 0;  // its text (DD-033): 0 as for all games, 1 smoothed, 2 the original look, 3 native resolution
};
struct Settings {
    bool fullScreen = false;
    int size = 0;  // 0: fitted to the screen; 1, 2, 3: that many times the game's own size
    bool smooth = true;
    bool sound = true;
    bool gamePointer = true;  // the game's own pointer, or the system's
    bool savesBeside = true;  // saved games beside the package, or in savesFolder
    fs::path savesFolder;
    bool bonusEdition = true;  // the games' Bonus Edition Content (DD-025), unless a game is set otherwise
    int textLook = 0;  // the text (DD-033), unless a game is set otherwise: 0 the original look, 1 smoothed, 2 native resolution
    // When the window loses the focus or is made small: 0 the game stops entirely (time, scenes and sound), 1 only its
    // sound stops, 2 nothing stops. The same choice in every client, for every game.
    int background = 0;
    // The makers' hidden switches, each a stub: shown in no dialog, off unless a line of the settings file turns them
    // on ("debugoutput=1": games 16, 17 and 26 to 32; "testingmode=1": games 1 and 2; "sidecar=1": games 30 to 32), and
    // written back only while on.
    bool debugOutput = false, testingMode = false, sidecar = false;
    // The games' own INI switch for their clock, set by hand as in the original ("clockformat=24": the twenty-four-hour
    // clock of games 17 and 18), written back only while on.
    bool clockFormat24 = false;
    // The games' own INI switch for their brightness, set by hand as in the original ("enablegamma=1" or "=0": games 10
    // to 13's EnableGamma; unset, as each game's INI has it), written back only while set.
    int enableGamma = -1;
    // The keys of the packages' unrecognized content the player chose to open anyway (client::unrecognizedContent).
    std::vector<std::string> openAnyway;
    std::vector<Game> games;
};
extern Settings settings;
extern fs::path homeFolder;  // given with --home (or a game's own app's folder): everything the client keeps goes here

void loadSettings(const fs::path& file);
// Written with the first line given (a comment naming the client).
void saveSettings(const fs::path& file, const std::string& firstLine);

// The game kept for a package (paths compared as the system compares them: without regard to case on Windows).
Game* gameFor(const fs::path& package);
// Whether a game is played with its Bonus Edition Content (DD-025): its own choice if it has one, else the choice for
// all games.
bool bonusFor(const fs::path& package);
// How a game's text is drawn (DD-033): its own choice if it has one, else the choice for all games.
krol::game::TextLook textLookFor(const fs::path& package);
// The choices of a game's own text in the order shown: as for all games, the original look, smoothed, native
// resolution; each kept as Game::textLook numbers it. The same table turns a kept number into its place in the list.
inline constexpr int kTextLookShown[4] = {0, 2, 1, 3};
// How a game's award pictures are written (DD-037): its own choice, off unless chosen.
krol::game::AwardPictures awardPicturesFor(const fs::path& package);
// Games 1, 2 and V01 (DD-032): whether a game's set-up page drifts as the original's (off unless chosen), and whether
// its sound is its library's own output (unless the cleaner mix is chosen).
bool setupDriftFor(const fs::path& package);
bool libraryOriginalFor(const fs::path& package);
// Whether a package's game mixes its sound through its own sound library (games 1, 2 and V01), so has the two settings
// above: read from the package once and remembered while the program runs.
bool soundLibraryFor(const fs::path& package);
// Where a game's saved games go: its own choice, or the default place, under the package's name.
fs::path saveFileFor(const fs::path& package);

// ── Clear saved state (DD-035) ──────────────────────────────────────────────
#if KROL_EMULATION
using KeptState = krol::lua::LuaGame::KeptState;
#else
// (A build with NEO alone: a NEO game keeps nothing between sittings but the games saved in it, so nothing is cleared.)
struct KeptState {
    std::string kind, name;
    std::vector<std::string> files;
};
#endif
// What takes a game back to where it was last left, found in its file of saved games (LuaGame::keptState). Throws when
// the file or the package cannot be read.
struct SavedState {
    fs::path file;
    std::string packageName;
    std::vector<std::pair<std::string, std::string>> files;  // every file in it, by name, its contents in base64
    KeptState kept;
};
SavedState readSavedState(const Game& g);
// The question Clear saved state asks, naming what goes, for what was found; empty for nothing.
std::string clearQuestion(const std::string& title, const KeptState& state);
// The file written again without what was found; every other file in it is written back as it was.
bool clearSavedState(const SavedState& state);

// ── a game being played ─────────────────────────────────────────────────────
class Session {
public:
    // What the client gives a game of its own.
    struct Platform {
        // The bytes of a stand-in typeface's file (game/fonts.h), by its file under third_party/fonts; empty when the
        // client has none.
        std::function<Bytes(const std::string& file)> typeface;
        std::optional<std::string> language;  // the system's language as a tag ("de-DE"), for a NEO game's first choice
        std::function<bool(const std::string& url)> openLink;  // a web or mail address handed to the system
        std::shared_ptr<krol::game::BoxShower> boxes;           // the DebugOutput boxes, both families
        // Asks the player whether to open a package with unrecognized content (the dialog "Unrecognized content");
        // true to open it. Unset, such a package is not opened.
        std::function<bool()> askUnrecognized;
    };
    // Thrown by open when the player chose not to open a package with unrecognized content.
    class Declined : public std::runtime_error {
    public:
        Declined() : std::runtime_error("the package was not opened") {}
    };

    std::shared_ptr<krol::GamePackage> package;
#if KROL_EMULATION
    std::unique_ptr<krol::lua::LuaGame> lua;
    std::unique_ptr<krol::game::Engine> classic;
#endif
#if KROL_NEO
    std::unique_ptr<krol::neo::NeoGame> neo;  // a NEO game (DD-049)
#endif
    krol::input::Keyboard keyboard;
    fs::path work;            // the working folder of saves
    fs::path saveFile;        // the file they are packed into
    std::string packageName;  // the package's file name, as the save file names it
    std::string title;
    std::string said;  // what the game has had to say
    krol::game::AwardPictures awardPictures = krol::game::AwardPictures::Off;  // (the game's own setting)
    bool setupDrift = false, libraryOriginal = true;  // (games 1, 2 and V01: the game's own settings, DD-032)
    krol::game::TextLook textLook = krol::game::TextLook::original;  // (the player's text setting, DD-033)

    // Opens a package and starts its game, its saved games unpacked from their file first. A package with
    // unrecognized content is opened only once the player has said to (Platform::askUnrecognized), and the choice is
    // remembered in the settings (the client saves them); else Declined is thrown.
    void open(const fs::path& packagePath, const fs::path& workFolder, const fs::path& saves, const Platform& platform);

    // (Whether a package holds a NEO game: none does in a build without NEO.)
    static bool neoPackage(const krol::GamePackage& p);

    const krol::game::Surface& screen() const;
    krol::game::Mixer& mixer();
    bool quitAsked() const;
    void tick(uint32_t ms);
    void pointer(int x, int y, bool left, bool right);
    void wheel(int lines);
    // (A scripted game, and games 12 to 15's text pop-ups, take the wheel as the system gives it, 120 a notch, more
    // than zero turned away. A scripted game's list boxes scroll the system's wheel lines a notch, as the originals
    // read it at each turn, given as it comes, its "a page" mark as -1.)
    void wheelTurned(int units, int systemLines);
    // The message the game's program showed as it ended, and its caption; empty when none.
    const std::string& endMessage() const;
    const std::string& endCaption() const;
    void keysToGame();
    // Where a game whose logic is in its data chunks has got to, kept for next time (a Lua game keeps its players
    // itself, and a NEO game its saves).
    void keep();
    // A mark of what the working folder holds: it changes whenever a file there is written.
    std::string workMark() const;
    // The working folder's files packed into the save file. Gives false if it could not be written.
    bool pack();

private:
    // The working folder emptied of what an earlier sitting left, then given the save file's files.
    void prepareWork();
};

// The system's language as a tag ("en-US") from a POSIX locale name ("en_US.UTF-8"); empty for "C" or "POSIX".
std::string languageTag(const std::string& locale);

}  // namespace krol::desktop
