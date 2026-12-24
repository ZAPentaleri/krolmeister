// Part of the Krolmeister Project (2019-2026).
// The engine's side of the browser shell (DD-019): a handful of plain functions the page's worker calls. One
// game at a time. The package is read in place from a file the worker has mounted (the player's own file, never
// copied into memory whole); saved games go to a folder the worker keeps in the browser's own storage.
//
// Both kinds of game are opened: the Lua games (the Dossier games and after) and the games whose logic is in their
// data chunks; and NEO games, in a build with NEO (DD-049). A game of the second kind is shown with the game's own interface (the classic view), and where it has
// got to is kept in a file of its folder as the page is left, so that its own menu can offer to continue next time,
// as the app does.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <emscripten/emscripten.h>

#include "client/opening.h"
#include "input/keyboard.h"
#include "game/fonts.h"
#include "game/native_text.h"
#include "archive/package.h"
#if KROL_EMULATION
#include "chunk/engine.h"
#include "lua/luagame.h"
#endif
#if KROL_NEO
#include "neo/babble.h"
#include "neo/neogame.h"
#endif

namespace {

#if KROL_EMULATION
std::unique_ptr<krol::lua::LuaGame> game;     // a Lua-engine game, or
std::unique_ptr<krol::game::Engine> classic;  // a game whose logic is in its data chunks, or
#endif
#if KROL_NEO
std::unique_ptr<krol::neo::NeoGame> neo;      // a NEO game
#endif
std::string keptAt;                           // where such a game's progress is kept between sittings
krol::input::Keyboard keyboard;               // the keys, the same for every platform

// What the keyboard has, handed to the game open.
void keysToGame() {
    const std::vector<krol::input::KeyAction> actions = keyboard.take();
#if KROL_NEO
    if (neo) neo->keyboard(actions);
#endif
#if KROL_EMULATION
    if (game) game->keyboard(actions);
    if (classic) krol::input::deliver(*classic, actions);
#endif
}

// The screen of the game open, or none.
const krol::game::Surface* screenNow() {
#if KROL_NEO
    if (neo) return &neo->screen();
#endif
#if KROL_EMULATION
    if (game) return &game->screen();
    if (classic) return &classic->screen();
#endif
    return nullptr;
}

// Every game closed.
void closeAll() {
#if KROL_EMULATION
    game.reset();
    classic.reset();
#endif
#if KROL_NEO
    neo.reset();
#endif
}

std::string said;       // what the last call has to say: an error, or the log's lines

// A stand-in typeface, from the data file the page's engine carries (under /fonts); with KROL_WEB_FONTS_FETCHED, from
// the faces the worker fetched there, a face it did not fetch left out without a word.
std::optional<krol::Bytes> readTypeface(const krol::lua::StandInFont& face, std::string& said) {
#if KROL_WEB_FONTS_FETCHED
    if (!std::ifstream(std::string("/fonts/") + face.file)) return std::nullopt;
#endif
    try {
        return krol::openFile(std::string("/fonts/") + face.file)->readAll();
    } catch (const std::exception& ex) {
        said += std::string("typeface ") + face.kind + " not found: " + ex.what() + "\n";
        return std::nullopt;
    }
}
std::vector<int16_t> sound;

}  // namespace

// Whether the next game opened shows its Bonus Edition Content (DD-025); the page says before each open.
bool bonusEdition = true;
// How the next game opened draws its text (DD-033); the page says before each open.
krol::game::TextLook textLook = krol::game::TextLook::original;
// With native-resolution text, the frame last asked for at the page's size (krolweb_native).
krol::game::NativeText nativeShown;
// The next game's award pictures (DD-037), and the one being handed to the page.
int awardPictures = 0;
std::string awardFile, awardBytes;
// The makers' hidden switches for the next game opened; the page says.
bool debugOutput = false, testingMode = false, sidecar = false;
// The games' own INI switch for their clock (24: the twenty-four-hour clock of games 17 and 18) for the next game
// opened; the page says.
bool clockFormat24 = false;
// Games 1, 2 and V01: the next game's own set-up page drift and audio quality (DD-032); the page says.
bool setupDrift = false, libraryOriginal = true;
std::string linkAsked;  // a web link the game asked to open since the page last asked (see krolweb_link)
// The programs' boxes over the game with DebugOutput on (game/program_box.h), both families: the worker cannot wait
// inside a frame, so they are kept; the page shows each in turn (krolweb_box) and no frame is ticked until its OK
// (krolweb_box_closed).
auto boxes = std::make_shared<krol::game::QueuedBoxes>();

extern "C" {

// The player's "Bonus Edition Content" choice for the next game opened: 1 on, 0 off.
EMSCRIPTEN_KEEPALIVE void krolweb_bonus(int on) { bonusEdition = on != 0; }

// The player's text choice for the next game opened: 0 the original look, 1 smoothed, 2 native resolution.
EMSCRIPTEN_KEEPALIVE void krolweb_text_look(int look) {
    textLook = look == 1 ? krol::game::TextLook::smoothed : look == 2 ? krol::game::TextLook::native : krol::game::TextLook::original;
}

// The next game's own award pictures setting (krol::game::AwardPictures): 0 off, 1 as the original, 2 PNG, 3 PNG made
// larger.
EMSCRIPTEN_KEEPALIVE void krolweb_award_pictures(int kind) { awardPictures = std::clamp(kind, 0, 3); }

// The next award picture waiting: its file's name, empty when none; its bytes then at krolweb_award_data, so many.
EMSCRIPTEN_KEEPALIVE const char* krolweb_award_take() {
    awardFile.clear();
    awardBytes.clear();
#if KROL_EMULATION
    if (game) game->awards().takePicture(awardFile, awardBytes);
    else if (classic) classic->awards().takePicture(awardFile, awardBytes);
#endif
    return awardFile.c_str();
}
EMSCRIPTEN_KEEPALIVE int krolweb_award_data() { return int(reinterpret_cast<intptr_t>(awardBytes.data())); }
EMSCRIPTEN_KEEPALIVE int krolweb_award_size() { return int(awardBytes.size()); }

// The makers' hidden switches for the next game opened (DebugOutput, TestingModeEnabled, the developer harness): 1 on.
EMSCRIPTEN_KEEPALIVE void krolweb_hidden(int debug, int testing, int harness) {
    debugOutput = debug != 0;
    testingMode = testing != 0;
    sidecar = harness != 0;
}

// The games' clock switch for the next game opened: the INI's ClockFormat, 24 or 12.
EMSCRIPTEN_KEEPALIVE void krolweb_clock(int format) { clockFormat24 = format == 24; }

// Games 1, 2 and V01 (DD-032): the next game's own set-up page drift (1 on, as the original) and audio quality (1 the
// sound library's own output, 0 the cleaner mix).
EMSCRIPTEN_KEEPALIVE void krolweb_library_settings(int drift, int original) {
    setupDrift = drift != 0;
    libraryOriginal = original != 0;
}

// Whether the game opened mixes its sound through its own sound library (games 1, 2 and V01): 1 if it does.
EMSCRIPTEN_KEEPALIVE int krolweb_sound_library() {
#if KROL_EMULATION
    return classic && classic->soundLibraryGame() ? 1 : 0;
#else
    return 0;
#endif
}

// Whether a package holds a NEO game (none does in a build without NEO).
static bool isNeo(const krol::GamePackage& package) {
#if KROL_NEO
    return krol::neo::isNeoPackage(package);
#else
    (void)package;
    return false;
#endif
}

// The key of the next package's unrecognized content the player chose to open anyway (client::unrecognizedContent);
// empty for none.
static std::string openAnyway;
EMSCRIPTEN_KEEPALIVE void krolweb_open_anyway(const char* key) { openAnyway = key ? key : ""; }

// Opens a package and starts its game (language: the browser's, as a tag; may be empty). Gives 1 if it did; 2 if the
// package has unrecognized content the player has not chosen to open, krolweb_said() giving its key; else 0, and
// krolweb_said() says why.
EMSCRIPTEN_KEEPALIVE int krolweb_open(const char* packagePath, const char* savesFolder, const char* language) {
    said.clear();
    closeAll();
    boxes = std::make_shared<krol::game::QueuedBoxes>();  // (none left from a game before)
    try {
        auto package = std::make_shared<krol::GamePackage>(krol::openFile(packagePath));
        krol::client::OpeningSettings settings;
        settings.saveFolder = savesFolder;
        settings.awardPictures = krol::game::AwardPictures(awardPictures);
        settings.textLook = textLook;
        settings.showPointer = true;
        // (The browser's language, for a NEO game's first choice of its languages.)
        if (language && *language) settings.language = std::string(language);
        settings.debugOutput = debugOutput;
        settings.boxes = boxes;
        settings.typeface = readTypeface;
        settings.testingMode = testingMode;
        settings.clockFormat24 = clockFormat24;
        settings.setupDrift = setupDrift;
        settings.libraryOriginal = libraryOriginal;
        settings.bonusEdition = bonusEdition;
        settings.sidecar = sidecar;
        settings.openAnyway = openAnyway;
        // (A game's web link, Game:ShowLink: kept for the page, which opens it in a new tab as far as the browser lets
        // it. The worker cannot wait for the page's answer, so a link handed on counts as opened.)
        settings.linkOpener = [](const std::string& url) {
            linkAsked = url;
            return true;
        };
        // (A game whose logic is in its data chunks: where it had got to, kept in a file of its folder of saves.)
        std::optional<krol::Bytes> kept;
#if KROL_EMULATION
        if (!isNeo(*package) && !krol::lua::LuaGame::isLuaGame(*package)) {
            keptAt = std::string(savesFolder) + "/progress.kept";
            krol::Bytes bytes;
            {
                std::ifstream in(keptAt, std::ios::binary);
                if (in) bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            }
            if (!bytes.empty()) kept = std::move(bytes);
        }
#endif
        krol::client::OpenedGame opened = krol::client::openGame(package, settings, kept, said);
#if KROL_EMULATION
        game = std::move(opened.lua);
        classic = std::move(opened.classic);
#endif
#if KROL_NEO
        neo = std::move(opened.neo);
#endif
        return 1;
    } catch (const krol::client::UnrecognizedContent& unrecognized) {
        closeAll();
        said = unrecognized.key;
        return 2;
    } catch (const std::exception& ex) {
        closeAll();
        said = ex.what();
        return 0;
    }
}

// Keeps where a game whose logic is in its data chunks has got to, for next time (nothing to do for a Lua-engine game, which keeps its
// players itself). Called before the saves are written to the browser's storage.
EMSCRIPTEN_KEEPALIVE void krolweb_keep() {
#if KROL_EMULATION
    if (!classic || !classic->gameUnderWay()) return;
    try {
        const krol::Bytes bytes = classic->save();
        const std::string part = keptAt + ".part";
        {
            std::ofstream out(part, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
            if (!out) return;
        }
        std::remove(keptAt.c_str());
        std::rename(part.c_str(), keptAt.c_str());
    } catch (const std::exception& ex) {
        said += std::string("the game could not be kept: ") + ex.what() + "\n";
    }
#endif
}

// What the last opening had to say, or since then the game's log, line by line (taken as it is read).
EMSCRIPTEN_KEEPALIVE const char* krolweb_said() {
#if KROL_NEO
    if (neo) {
        for (const std::string& line : neo->takeLog()) said += line + "\n";
    }
#endif
#if KROL_EMULATION
    if (game) {
        for (const std::string& line : game->takeLog()) said += line + "\n";
    }
    if (classic) {
        for (const std::string& line : classic->takeLog()) said += line + "\n";
    }
#endif
    static std::string given;
    given.swap(said);
    said.clear();
    return given.c_str();
}

// One frame: so many thousandths of a second have gone by. (None while a program's box waits for its OK.)
EMSCRIPTEN_KEEPALIVE void krolweb_tick(int ms) {
    if (!screenNow()) return;
    if (boxes->waiting()) return;
    try {
#if KROL_NEO
        if (neo) neo->tick(uint32_t(ms));
#endif
#if KROL_EMULATION
        if (game) game->tick(uint32_t(ms));
        if (classic) classic->tick(uint32_t(ms));
#endif
    } catch (const std::exception& ex) {
        said += std::string("the game stopped: ") + ex.what() + "\n";
    }
}

EMSCRIPTEN_KEEPALIVE void krolweb_pointer(int x, int y, int down, int rightDown) {
#if KROL_NEO
    if (neo) neo->pointer(x, y, down != 0, rightDown != 0);
#endif
#if KROL_EMULATION
    if (game) game->pointer(x, y, down != 0, rightDown != 0);
    if (classic) {
        using Engine = krol::game::Engine;
        classic->pointer(x, y, (down ? uint32_t(Engine::kLeftButton) : 0u) | (rightDown ? uint32_t(Engine::kRightButton) : 0u));
    }
#endif
}

// The wheel turned, 120 a notch, more than zero turned away from the player: a scripted game's (LuaGame::wheel), and
// games 12 to 15's text pop-ups and games 16 to 18's scrolling panels (Engine::wheelTurned); and game 18's list boxes,
// in lines (Engine::wheel): the turn's whole notches, toward the player more, times 3 lines a notch, as the Android
// client gives them (a browser tells no wheel-lines setting).
EMSCRIPTEN_KEEPALIVE void krolweb_wheel(int units) {
#if KROL_NEO
    if (neo) neo->wheel(units);
#endif
#if KROL_EMULATION
    if (game) game->wheel(units);
    if (classic) {
        constexpr int kWheelLines = 3;
        const int lines = (-units / 120) * kWheelLines;
        if (lines != 0) classic->wheel(lines);
        classic->wheelTurned(units);
    }
#endif
}

// The pointer left the game's picture (a scripted game's MouseLeave), and the page gaining or losing the focus (game
// 32's "window just activated").
EMSCRIPTEN_KEEPALIVE void krolweb_pointer_left() {
#if KROL_EMULATION
    if (game) game->pointerLeft();
#endif
}
EMSCRIPTEN_KEEPALIVE void krolweb_window_active(int active) {
    // (Losing it lets go every key still down: the page never hears their release.)
    if (!active) {
        keyboard.releaseAll();
        keysToGame();
    }
#if KROL_EMULATION
    if (game) game->windowActive(active != 0);
#endif
}

// Games 12 to 15 hold the pointer to a conversation's pop-up (Engine::pointerHold): five numbers, whether it is held
// now and the points it may take (left, top, right, bottom, every edge included). A browser cannot move the system's
// pointer: the page passes on no press outside that part, and keeps the game's pointer inside it.
EMSCRIPTEN_KEEPALIVE const int* krolweb_hold() {
    static int held[5];
    krol::game::Rect area;
#if KROL_EMULATION
    held[0] = classic && classic->pointerHold(area) ? 1 : 0;
#else
    held[0] = 0;
#endif
    held[1] = area.left, held[2] = area.top, held[3] = area.right, held[4] = area.bottom;
#if KROL_EMULATION
    // (A move the game makes is made to the game's own pointer only: the page's is the system's.)
    int32_t x = 0, y = 0;
    if (classic && classic->takePointerMove(x, y)) classic->pointer(x, y, 0u);
#endif
    return held;
}

// A web link the game asked to open since last asked (taken as it is read), or nothing.
EMSCRIPTEN_KEEPALIVE const char* krolweb_link() {
    static std::string given;
    if (linkAsked.empty()) return nullptr;
    given.swap(linkAsked);
    linkAsked.clear();
    return given.c_str();
}

// The message the game's program showed as it ended: its caption, a line break, its text; nothing when none.
// Clear saved state (DD-035): what in the game's folder of saves takes it back to where it was last left, as
// "kind\nname" (see LuaGame::KeptState; kind "" when nothing does); with remove 1, those files are removed too.
EMSCRIPTEN_KEEPALIVE const char* krolweb_kept_state(const char* packagePath, const char* savesFolder, int remove) {
    static std::string given;
    try {
#if KROL_EMULATION
        krol::GamePackage package(krol::openFile(packagePath));
        const krol::lua::LuaGame::KeptState state = krol::lua::LuaGame::keptState(package, savesFolder, remove != 0);
        given = state.kind + "\n" + state.name;
#else
        // (A NEO game keeps nothing between sittings but the games saved in it: nothing to clear.)
        (void)packagePath, (void)savesFolder, (void)remove;
        given = "\n";
#endif
    } catch (const std::exception&) {
        given = "\n";
    }
    return given.c_str();
}

EMSCRIPTEN_KEEPALIVE const char* krolweb_end_message() {
    static std::string given;
#if KROL_NEO
    if (neo) {
        if (neo->endMessage().empty()) return nullptr;
        given = neo->endCaption() + "\n" + neo->endMessage();
        return given.c_str();
    }
#endif
#if KROL_EMULATION
    if (!game && !classic) return nullptr;
    const std::string message = game ? game->endMessage() : classic->endMessage();
    if (message.empty()) return nullptr;
    given = (game ? game->endCaption() : classic->endCaption()) + "\n" + message;
    return given.c_str();
#else
    return nullptr;
#endif
}

// A program's box to show over the game (game/program_box.h), taken as it is read: its mark ("stop" or "warning"), a
// line break, its caption, a line break, its text; nothing when none waits or one is up. Closed with OK by
// krolweb_box_closed; krolweb_box_waiting says whether one is up or waits (the game paused meanwhile).
EMSCRIPTEN_KEEPALIVE const char* krolweb_box() {
    static std::string given;
    krol::game::QueuedBoxes::Box box;
    if (!boxes->takeToShow(box)) return nullptr;
    given = std::string(box.mark == krol::game::BoxShower::Mark::Stop ? "stop" : "warning") + "\n" + box.caption + "\n" + box.text;
    return given.c_str();
}
EMSCRIPTEN_KEEPALIVE void krolweb_box_closed() { boxes->closed(); }
EMSCRIPTEN_KEEPALIVE int krolweb_box_waiting() { return boxes->waiting() ? 1 : 0; }

// The clipboard, for a scripted game's text boxes: the page tells what it holds as a paste is asked, and takes what
// the game copied after each frame (nothing if it copied nothing).
EMSCRIPTEN_KEEPALIVE void krolweb_clipboard(const char* text) {
#if KROL_EMULATION
    if (game) game->setClipboardText(text ? text : "");
#else
    (void)text;
#endif
}
EMSCRIPTEN_KEEPALIVE const char* krolweb_copied() {
#if KROL_EMULATION
    static std::string copied;
    if (!game || !game->takeCopiedText(copied)) return nullptr;
    return copied.c_str();
#else
    return nullptr;
#endif
}

// A key by the number Windows gives it, going down or coming up, and the character it types (0 if none).
EMSCRIPTEN_KEEPALIVE void krolweb_key(int code, int down, int character) {
    keyboard.key(code, down != 0, uint32_t(character > 0 ? character : 0));
    keysToGame();
}

// Text typed by other means than keys (an input method), in UTF-8.
EMSCRIPTEN_KEEPALIVE void krolweb_type(const char* text) {
    keyboard.text(text);
    keysToGame();
}

// The screen: its points as red, green, blue and opacity, a byte each, row after row.
EMSCRIPTEN_KEEPALIVE const uint32_t* krolweb_screen() {
    const krol::game::Surface* s = screenNow();
    return s ? s->pixels.data() : nullptr;
}
EMSCRIPTEN_KEEPALIVE int krolweb_width() { return screenNow() ? screenNow()->width : 0; }
EMSCRIPTEN_KEEPALIVE int krolweb_height() { return screenNow() ? screenNow()->height : 0; }

// Native-resolution text (DD-033): the screen to be shown at width by height pixels, made ready; gives how many patches
// of letters go over it, or -1 when the game's text is not drawn so (the screen is then shown as krolweb_screen gives
// it). The screen without its letters is then at krolweb_native_base (the game's own size), and each patch at
// krolweb_native_patch.
EMSCRIPTEN_KEEPALIVE int krolweb_native(int width, int height) {
    const krol::game::Surface* s = screenNow();
    if (!s || textLook != krol::game::TextLook::native || width <= 0 || height <= 0) return -1;
    nativeShown = krol::game::nativeText(*s, s->bounds(), width, height);
    return int(nativeShown.patches.size());
}
EMSCRIPTEN_KEEPALIVE const uint32_t* krolweb_native_base() { return nativeShown.base.pixels.data(); }
// A patch: its left, top, width and height on the page's picture, and where its points lie (red, green, blue and
// opacity, a byte each, opacity not multiplied in).
EMSCRIPTEN_KEEPALIVE const int32_t* krolweb_native_patch(int i) {
    static int32_t facts[5];
    if (i < 0 || size_t(i) >= nativeShown.patches.size()) return nullptr;
    const krol::game::TextPatch& p = nativeShown.patches[size_t(i)];
    facts[0] = p.left;
    facts[1] = p.top;
    facts[2] = p.pixels.width;
    facts[3] = p.pixels.height;
    facts[4] = int32_t(reinterpret_cast<intptr_t>(p.pixels.pixels.data()));
    return facts;
}

// So many frames of sound at a rate, two channels of 16 bits; gives where they lie.
EMSCRIPTEN_KEEPALIVE const int16_t* krolweb_sound(int frames, int rate) {
    sound.assign(size_t(frames) * 2, 0);
#if KROL_NEO
    if (neo && frames > 0) neo->mixer().mix(sound.data(), size_t(frames), uint32_t(rate));
#endif
#if KROL_EMULATION
    if (game && frames > 0) game->mixer().mix(sound.data(), size_t(frames), uint32_t(rate));
    if (classic && frames > 0) classic->mixer().mix(sound.data(), size_t(frames), uint32_t(rate));
#endif
    return sound.data();
}

// Whether the game has asked to be left, and whether it wants typing just now.
EMSCRIPTEN_KEEPALIVE int krolweb_quit_asked() {
#if KROL_NEO
    if (neo && neo->quitAsked()) return 1;
#endif
#if KROL_EMULATION
    return (game && game->quitAsked()) || (classic && classic->quitAsked()) ? 1 : 0;
#else
    return 0;
#endif
}
EMSCRIPTEN_KEEPALIVE int krolweb_wants_typing() {
#if KROL_EMULATION
    krol::game::Rect area{0, 0, 0, 0};
    return (game && game->typingArea(area)) || (classic && classic->wantsKeyboard()) ? 1 : 0;
#else
    return 0;
#endif
}

EMSCRIPTEN_KEEPALIVE void krolweb_close() {
    krolweb_keep();
    closeAll();
}

#if KROL_NEO && defined(KROL_AUTHORING)
// The authoring link (only in the authoring build the NEO editor opens): a command of the editor's protocol, as
// JSON text, and the answer, as JSON text.
EMSCRIPTEN_KEEPALIVE const char* krolweb_author(const char* json) {
    static std::string answer;
    answer = neo ? neo->authorCall(json ? json : "") : "{\"ok\":false,\"error\":\"no NEO game is open\"}";
    return answer.c_str();
}
// A line's babble for the editor's Play beside a voice (the same engine's voice, with or without a game open): the
// request and the answer as JSON (src/neo/babble.h, babbleJson).
EMSCRIPTEN_KEEPALIVE const char* krolweb_babble(const char* json) {
    static std::string answer;
    answer = krol::neo::babbleJson(json ? json : "");
    return answer.c_str();
}
#endif

}  // extern "C"

int main() { return 0; }
