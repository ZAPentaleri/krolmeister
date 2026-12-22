// Part of the Krolmeister Project (2019-2026).
// NEO: the engine for new games made for Krolmeister. A NEO game is a package of a manifest, Lua
// scripts, PNG pictures and Ogg Vorbis or WAVE sounds (docs/spec/neo-package-format.md). Its scenes, items,
// characters, conversations and puzzles are described in Lua through the `neo` table; the runtime that plays them
// (scenes and facings, click places, the inventory, captions and conversations, the journal and tasks, timers and
// the clock, the puzzle kit, the countdown, saves) is Lua of the engine's own (src/neo/runtime/), run before the
// game's scripts. This class holds what the runtime draws with and hears with: the screen, pictures, typefaces,
// the mixer and the babble voice, saves, and the player's input.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../base/json.h"
#include "../game/audio.h"
#include "../game/gfx.h"
#include "../game/typefaces.h"
#include "../input/keyboard.h"
#include "files.h"

struct lua_State;

namespace krol::neo {

class NeoGame {
public:
    // Reads the manifest and readies the Lua state; throws Error when the files hold no NEO game it can play.
    explicit NeoGame(std::shared_ptr<Files> files);
    ~NeoGame();
    NeoGame(const NeoGame&) = delete;
    NeoGame& operator=(const NeoGame&) = delete;

    // The NEO API version this engine plays (a game names the one it was made for; every earlier one keeps playing).
    static constexpr int kApi = 1;

    const Json& manifest() const { return manifest_; }
    std::string title() const { return manifest_["title"].str(); }

    // A typeface for the interface's text, by kind as game/fonts.h lists them ("arial", "arial-bold" and so on).
    void setFont(const std::string& kind, Bytes file);
    // The player's text setting: NEO's text is drawn smoothed unless the original look is asked for.
    void setTextLook(game::TextLook look);
    // The folder the game's saves are kept in; with none, they are kept only while the game runs.
    void setSaveFolder(const std::string& folder) { saveFolder_ = folder; }
    // Whether the game draws its own pointer into the picture.
    void showPointer(bool shown) { pointerShown_ = shown; }
    // Sketch only: every scene, item and puzzle is drawn as if no picture existed (for trying a game's layout).
    void setSketchOnly(bool on);
    // The language of the player's system as the platform knows it (a tag such as "de-DE"; empty when unknown), and
    // one to play in whatever the player chose before (empty: the player's choice). Before start.
    void setLanguage(const std::string& system, const std::string& chosen = "") {
        systemLanguage_ = system;
        chosenLanguage_ = chosen;
    }
    const std::string& systemLanguage() const { return systemLanguage_; }
    const std::string& chosenLanguage() const { return chosenLanguage_; }

    // Runs the runtime and the game's scripts and enters its first scene.
    void start();
    // Advances the game by a time and draws the screen.
    void tick(uint32_t deltaMs);

    // Where the pointer is on the game's screen, and its buttons.
    void pointer(int32_t x, int32_t y, bool down, bool rightDown = false);
    // The wheel turned, in the system's units (120 a notch).
    void wheel(int units) { wheelUnits_ += units; }
    void keyboard(const std::vector<input::KeyAction>& actions);

    const game::Surface& screen() const { return screen_; }
    game::Mixer& mixer() { return mixer_; }
    std::vector<std::string> takeLog();
    void log(const std::string& line);

    // The player closing the window: the game is left (it keeps no progress but its saves).
    void askToLeave() { quitAsked_ = true; }
    bool quitAsked() const { return quitAsked_; }
    const std::string& endMessage() const { return endMessage_; }
    const std::string& endCaption() const { return endCaption_; }

#ifdef KROL_TEST_TOOLS
    // A test aid: calls the runtime's test function (runtime/90_test_aids.lua) with the words given; its answer.
    std::string testCall(const std::vector<std::string>& words);
    // A test aid: the runtime read from folders (";" between them) instead of the one built in, each part from the
    // first folder that holds it, for every game made after this; Lua's messages then name the part and its line.
    static void runtimeFrom(const std::string& folders) { runtimeFolders_ = folders; }
#endif

#ifdef KROL_AUTHORING
    // The authoring link (runtime/50_authoring_debug.lua; docs/spec/neo-package-format.md, "The authoring link"): one
    // command of the editor's protocol as JSON text, and the runtime's answer as JSON text (its events since the last
    // call among them).
    std::string authorCall(const std::string& json);
    // The game's generator's state, read and set (the solver keeps it with each snapshot).
    uint64_t randomState() const { return random_; }
    void setRandomState(uint64_t state) { random_ = state ? state : 1; }
    // A file given by the editor in place of the package's own (a hot reload), its pictures and sounds read again.
    void overlayFile(const std::string& path, Bytes bytes);
    // The lines a Lua breakpoint is on ("SOURCE:LINE", SOURCE as Lua names a chunk, "@game.lua"); none for none.
    void setBreakLines(std::vector<std::string> at);
    bool breakAt(const char* source, int line) const;
    int hookMask() const;
#endif

    // For the runtime's side (called from Lua): see neogame.cpp.
    std::shared_ptr<const game::Surface> picture(const std::string& name);
    std::shared_ptr<const game::Surface> pictureSized(const std::string& name, int32_t w, int32_t h);
    std::shared_ptr<const Sound> sound(const std::string& name, bool quiet = false);
    // A recording heard through a filter (babble.h), made once and kept; null when there is no such sound.
    std::shared_ptr<const Sound> filteredSound(const std::string& name, const std::string& filter);
    // Pictures read from other files in their place (a language's own): by name, then the prefix before the name
    // when such a file is there. Pictures already read are read again.
    void swapPictures(std::map<std::string, std::string> swaps, const std::string& prefix);
    std::optional<Bytes> readFile(const std::string& path) const { return files_->read(path); }
    bool saveWrite(const std::string& name, const std::string& text);
    std::optional<std::string> saveRead(const std::string& name);
    // What is drawn on now: the screen, or the topmost layer begun and not yet ended.
    game::Surface& canvas() { return depth_ ? *layers_[depth_ - 1] : screen_; }
    bool onLayer() const { return depth_ > 0; }
    // A layer: drawing goes to a clear surface of its own until it is ended and laid onto what is under it.
    void beginLayer();
    // Ends the topmost layer: its surface (kept for the next layer begun) and the area it was cleared over.
    const game::Surface& endLayer(game::Rect* area);
    const game::Rect& clip() const { return clip_; }
    void setClip(const game::Rect& area) { clip_ = area.clipped(screen_.bounds()); }
    game::Typefaces& typefaces() { return *fonts_; }
    void quit() { quitAsked_ = true; }
    uint32_t nextRandom();

private:
    std::shared_ptr<Files> files_;
    Json manifest_;
    lua_State* L_ = nullptr;
    game::Surface screen_;
    game::Rect clip_{0, 0, 0, 0};
    game::Mixer mixer_;
    std::unique_ptr<game::Typefaces> fonts_;
    std::vector<std::unique_ptr<game::Surface>> layers_;
    std::vector<game::Rect> layerAreas_;
    size_t depth_ = 0;
    std::map<std::string, std::shared_ptr<const game::Surface>> pictures_;
    std::map<std::string, std::shared_ptr<const Sound>> sounds_;
    std::map<std::string, std::shared_ptr<const Sound>> filtered_;
    std::map<std::string, std::string> pictureSwaps_;
    std::string swapPrefix_;
    std::string systemLanguage_, chosenLanguage_;
    std::map<std::string, std::string> memorySaves_;
    std::string saveFolder_;
    std::vector<std::string> log_;
    std::vector<std::string> said_;  // pictures and sounds already reported missing
    bool pointerShown_ = false;
    int32_t pointerX_ = -1, pointerY_ = -1;
    bool down_ = false, rightDown_ = false;
    bool pressQueued_ = false, releaseQueued_ = false, rightPressQueued_ = false, rightReleaseQueued_ = false;
    int wheelUnits_ = 0;
    std::vector<int> keys_;
    std::vector<int> keysUp_;  // keys let go since the last frame
    std::vector<int> held_;    // keys down now, in the order pressed
    std::vector<int> repeats_; // keys pressed again while held (the system's repeat) since the last frame
    std::string typed_;
    bool started_ = false;
    bool quitAsked_ = false;
    std::string endMessage_, endCaption_;
    uint64_t random_ = 1;
#ifdef KROL_AUTHORING
    class OverlayFiles* overlay_ = nullptr;  // (owned by files_)
    std::vector<std::string> breakAt_;       // sorted
    std::vector<int> breakLines_;            // the lines alone, sorted, for a quick first test
#endif
#ifdef KROL_TEST_TOOLS
    inline static std::string runtimeFolders_;
    // Where each part read from a folder begins in the joined runtime (its first line there, its file).
    std::vector<std::pair<int, std::string>> runtimeParts_;
    std::string runtimeFromFolders();
    // A message with each place in the joined runtime ("neo:LINE:") given as the part's file and line instead.
    std::string placed(const std::string& text) const;
#endif
};

}  // namespace krol::neo
