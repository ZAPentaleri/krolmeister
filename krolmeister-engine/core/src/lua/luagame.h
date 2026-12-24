// Part of the Krolmeister Project (2019-2026).
// The engine for the games whose logic is in Lua scripts (first: the Dossier games of 2008).
//
// Such a game is a set of compiled Lua scripts, one or more for each scene, which describe the scene as
// records: a movie, a sound, a picture laid over, a place that leads somewhere. Each record has a test,
// "active", that the scripts supply as a function and the engine asks every frame; a record does its
// work while its test holds and says when it is done, and other records' tests look at that.
//
// The engine's side of the scripts' interface is written here partly in C++ (what touches pictures,
// videos and sounds) and partly in Lua of this project's own (the records and their bookkeeping), which
// is run before any of the game's scripts. A name a script reaches for that the engine lacks is noted once
// in the log and answered with a stand-in.
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../game/audio.h"
#include "../game/awards.h"
#include "../game/gfx.h"
#include "../game/program_box.h"
#include "../game/resources.h"
#include "../game/typefaces.h"
#include "../input/keyboard.h"
#include "../archive/package.h"
#include "lua_features.h"

struct lua_State;

namespace krol::lua {

// The state of the scripts' chance (math.random), for tools that compare two runs.
uint64_t randomState();
#ifdef KROL_TEST_TOOLS
// (Test tools) The scripts' chances as they stand (math.random's generator and krol.uniform's twister), for a replay's
// checkpoint, and put back.
Bytes chanceState();
void setChanceState(const Bytes& state);
#endif

class LuaGame {
public:
    explicit LuaGame(std::shared_ptr<GamePackage> package);
    // Whether a package holds a game of this kind: one with a compiled Lua start-up script.
    static bool isLuaGame(GamePackage& package);
    // Clear saved state (DD-035): what in a game's folder of saves takes the game back, as it opens, to where it was
    // last left, for any game a package holds (this kind or the chunk engines').
    struct KeptState {
        // "" nothing (every script game: each begins at its boot scene with nobody playing); "progress" the chunk
        // engines' kept progress (progress.kept), which the game is restored from as it opens.
        std::string kind;
        std::string name;                // empty for both kinds
        std::vector<std::string> files;  // the files to remove, by their names in the folder
    };
    // From the folder's file names, and a reader of one file's contents by its name.
    static KeptState keptState(GamePackage& package, const std::vector<std::string>& files,
                               const std::function<std::string(const std::string&)>& read);
    // The same for a folder on disk; with remove, its files are removed too.
    static KeptState keptState(GamePackage& package, const std::string& folder, bool remove);
    ~LuaGame();
    LuaGame(const LuaGame&) = delete;
    LuaGame& operator=(const LuaGame&) = delete;

    // Runs the game's start-up scripts and enters its first scene.
    void start();
    // Advances the game by a time and draws the screen.
    void tick(uint32_t deltaMs);
    // A typeface for the game's text, from a TrueType file's bytes. These games ask Windows for typefaces by name
    // and have none of their own, so the platform gives the stand-ins listed in fonts.h, each under its kind
    // ("verdana", "tahoma-bold" and so on). Text of a kind not given is drawn in that family's plain face, or
    // failing that in "verdana"; with none given, no text is drawn.
    void setFont(const std::string& kind, Bytes file);
    // The folder the game's players and their saved games are kept in. With none given, nothing is kept.
    // The title's book of awards is kept there too (game/awards.h).
    void setSaveFolder(const std::string& folder) {
        saveFolder_ = folder;
        awards_.setFolder(folder);
    }
    // The title's book of awards (game/awards.h): the scripts' award and achievement paths record in it (krol.award,
    // krol.award_withdraw); the platform sets the player's choice of pictures and keeps those it hands over.
    game::AwardBook& awards() { return awards_; }
    // A named piece of saved text: written whole (false if it could not be), and read back (empty if there is none).
    bool saveWrite(const std::string& name, const std::string& text);
    std::string saveRead(const std::string& name);
    // Whether the game's own pointer is drawn into the picture (a platform with its own pointer, or none, has it off).
    void showPointer(bool shown) { pointerShown_ = shown; }
#ifdef KROL_TEST_TOOLS
    // A test aid: where to click next in a room of things to be paired (false if nowhere), and a line about it.
    bool debugAuto(int32_t& x, int32_t& y, std::string& what);
#endif
    bool pointerShown() const { return pointerShown_; }
#ifdef KROL_TEST_TOOLS
    // (Test tools) The game's pointer as the frame last drew it: the picture named, the part of it copied and the place
    // on screen() it went to (drawn false when the frame drew none); and the screen as it was before the pointer went
    // on it. The prelude asks krol.pointer_shown() just before it draws the pointer: that question marks the next
    // picture drawn as the pointer's.
    struct TestPointerDrawn {
        bool drawn = false;
        std::string picture;
        game::Rect source;
        int32_t x = 0, y = 0;
    };
    const TestPointerDrawn& testPointerDrawn() const { return testPointer_; }
    const game::Surface& testWithoutPointer() const { return testWithoutPointer_; }
    void testPointerAsked() {
        if (!testInTick_ || !pointerShown_) return;
        testWithoutPointer_ = screen_;
        testPointerNext_ = true;
    }
    // (Test tools) With drawing off the game runs as ever but makes no picture, for replays that look at nothing: no
    // film frame is decoded and nothing is drawn or enlarged, while everything the scripts can learn stays as drawn
    // play gives it (text measures, films' lengths and rates, pictures and their own points, missing pictures told).
    // A picture taken of the screen meanwhile is marked as taken undrawn; the first reading of its points (or of a
    // picture made from its bytes) is kept as undrawnRead, for the tool to tell: from there on the run may differ.
    void setDrawing(bool on) { drawing_ = on; }
    // (Test tools) The whole game as it stands between two frames, for a replay's checkpoint (testaids/checkpoints.h),
    // in tagged parts: the interpreter (lua_snapshot.h), the scripts' chances, the mixer, and the engine's own part (the
    // films open, the pictures taken, the screens kept, the input as told, what was said once). False, with why, when
    // it cannot be kept now. restoreSnapshot puts it back into a game started from the same package by the same
    // program.
    bool snapshot(std::map<std::string, Bytes>& parts, std::string& why);
    bool restoreSnapshot(const std::map<std::string, Bytes>& parts, std::string& why);
#endif
    bool drawing() const { return drawing_; }
    // Whether the picture of that name was taken of the screen while nothing was drawn (see setDrawing), and the first
    // use of such a picture's points, kept: what was read and when ("" if none was).
    bool takenUndrawn(const std::string& name) const { return !undrawnCaptures_.empty() && undrawnCaptures_.count(name) != 0; }
    void undrawnUse(const std::string& picture, const char* how);
    const std::string& undrawnRead() const { return undrawnRead_; }
    // The modern presentation (DD-003; "the modern view" in prelude/82_modern_view.lua): on, the platform draws its own controls,
    // captions, replies, inventory, pointer and menu, and the game's own for those are not drawn.
    void setModern(bool on);
    bool modern() const { return modern_; }
    // Whether this game has the modern view: every mainline title (games 19 to 32 and 01R, told apart from
    // the Dossier titles by the package's game number, so that of games 20 and D02 only game 20 has it); the Dossier titles,
    // numbered "D01" and "D02", keep the classic view only (DD-039).
    bool modernOffered() const;
    // What the modern view shows, in the chunk engine's form (see Engine::presentationFacts), as JSON in plain ASCII.
    std::string modernFacts();
    // Something done with the modern view's controls (as Engine's: 0 a bar button, 1 an item taken, 2 a reply).
    void modernAct(int what, int number);
    // One of the modern view's menu's things: "continue", "new", "load" or "save" (a game by name), "exit".
    void modernMenu(const std::string& what, const std::string& name);
    // An item's small picture, as the game's inventory shows it; empty if it has none.
    game::Surface modernItemPicture(int item);
    // Whether only the scene's part of the screen is to be shown now, and that part.
    bool modernSceneOnly(game::Rect& view);
    // Whether the game's Special or Bonus Edition content is shown (DD-025): the player's "Bonus Edition Content"
    // setting, for all games or this one. On unless the platform says otherwise; set before start().
    void setBonusEdition(bool on) { bonusEdition_ = on; }
    // The player's text setting (DD-033), for all games or this one: see game::Typefaces::look. The original look
    // unless the platform says otherwise.
    void setTextLook(game::TextLook look);
    // Seeds the scripts' chance from the clock, as the first Dossier game does once as it starts (the C library seeded
    // with the time, so its picks differ from sitting to sitting). The platforms call it, before start(), for a game a
    // player plays; the test tools never do, so their runs keep their fixed seed. Only for the games that do so (D01);
    // others keep the fixed start.
    void seedChanceFromClock();
    bool bonusEdition() const { return bonusEdition_; }
    // Where the pointer is on the game's screen, and whether its button is down.
    void pointer(int32_t x, int32_t y, bool down, bool rightDown = false);
    // Whether the game is, just now, one that follows the pointer from side to side (a platform without a
    // mouse shows a slider for it), and the slider's news: how far across the picture, 0 to 1.
    // (The slider stands for the part of the picture's width the game says the movement matters over.)
    bool wantsSlider();
    void slide(double share);
    // Where the pointer is along that part, 0 to 1, for the slider's knob.
    double sliderShare();
    // The wheel turned, in the system's units (120 a notch, more than zero turned away from the player): the scripts
    // are told whole notches each frame (krol.wheel), what is left over kept for the next. Each call is also kept
    // apart, as games 26 to 32 queue one count per wheel message (possibly 0), its own remainder carried to the next
    // message: krol.wheel_messages answers the frame's list in order.
    void wheel(int units) {
        wheelUnits_ += units;
        messageUnits_ += units;
        const int n = messageUnits_ / 120;
        messageUnits_ -= n * 120;
        wheelQueue_.push_back(n);
    }
    const std::vector<int>& wheelMessages() const { return wheelMessages_; }
    // The lines a list box scrolls a wheel notch (krol.wheel_lines): the player's own system setting where the
    // platform has one (Windows' wheel scroll lines, as the originals take it at each notch, given as it comes: its
    // "a page" mark is -1), told before each turn; otherwise the platform's choice, 3.
    void setWheelLines(int lines) { wheelLines_ = lines; }
    int wheelLines() const { return wheelLines_; }
    // The double click (krol.double_click): the time in milliseconds within which a second press of the same button
    // is a double click, and the width and height of the box round the first press it must fall in. The player's own
    // system settings where the platform has them (Windows' double-click time and box, as the window's double-click
    // message is made from them), told before each press; otherwise the platform's choice, Windows' settings as
    // shipped: 500 ms and 4 by 4.
    void setDoubleClick(int ms, int width, int height) {
        doubleClickMs_ = ms;
        doubleClickWidth_ = width;
        doubleClickHeight_ = height;
    }
    int doubleClickMs() const { return doubleClickMs_; }
    int doubleClickWidth() const { return doubleClickWidth_; }
    int doubleClickHeight() const { return doubleClickHeight_; }
    // The pointer left the game's window (games 26 to 32's MouseLeave): the platform tells it as it happens, and the
    // next frame's scripts are told (krol.pointer_left).
    void pointerLeft() { pointerLeftQueued_ = true; }
    bool pointerLeftNow() const { return pointerLeftNow_; }
    // Whether the game's window is the active one (game 32's "window just activated", krol.window_active): the platform
    // tells each change; active unless told otherwise.
    void windowActive(bool on) { windowActive_ = on; }
    bool windowActiveNow() const { return windowActive_; }
    // Opening a web link (games 26 to 32's Game:ShowLink, krol.open_link): the platform's call, answering whether the
    // link was opened (or, where the platform cannot know, handed on to be opened). With none given no link opens.
    void setLinkOpener(std::function<bool(const std::string&)> opener) { linkOpener_ = std::move(opener); }
    bool openLink(const std::string& url) { return linkOpener_ ? linkOpener_(url) : false; }
    // A message box shown over the game that returns to it once the player has closed it (games 26 to 32's DebugOutput
    // box, krol.show_box): the platform's box (game/program_box.h, the same for both engine families), its text and
    // caption the original's own, its mark the warning's (the original's box has the warning icon and OK), the game's
    // frames paused until OK. With none given the prelude keeps the stub (the boxes holding an error line shown as the
    // game ends; see KrolBoot.errorLine in framework/03_error_lines.lua).
    void setBoxShower(std::shared_ptr<game::BoxShower> shower) { boxShower_ = std::move(shower); }
    bool showsBoxes() const { return bool(boxShower_); }
    bool showBox(const std::string& text, const std::string& caption) {
        if (!boxShower_) return false;
        boxShower_->show(text, caption, game::BoxShower::Mark::Warning);
        return true;
    }
    // The makers' hidden DebugOutput setting (games 26 to 32: the game's INI, 0 as shipped): a Krolmeister setting kept
    // off unless a player turns it on in the client's settings store; on, the original's error and warning lines are
    // shown in its box (krol.debug_output; see KrolBoot.errorLine in framework/03_error_lines.lua). Set before start().
    void setDebugOutput(bool on) { debugOutput_ = on; }
    bool debugOutput() const { return debugOutput_; }
    // The makers' developer harness of games 30 to 32 (the original's command-line switch for it): a Krolmeister
    // setting kept off unless a player turns it on; read and logged only (a stub). Set before start().
    void setSidecar(bool on);
    // Whether compiled scripts not among the released games' (script_check.h) are run: off, such a script is passed
    // over with a line in the log. On once the player has chosen to open the package anyway.
    void setOpenUnrecognized(bool on) { openUnrecognized_ = on; }
    bool openUnrecognized() const { return openUnrecognized_; }
    // The system's clipboard, for a text box's copying, cutting and pasting: the platform tells what it holds before
    // a paste may be asked (Ctrl+V, Shift+Insert), and takes what the game copied after each frame. With none, the
    // game's own copy stands in for it.
    void setClipboardText(const std::string& utf8) { clipboard_ = utf8; }
    bool takeCopiedText(std::string& utf8) {
        if (!copied_) return false;
        copied_ = false;
        utf8 = clipboard_;
        return true;
    }
    const std::string& clipboardText() const { return clipboard_; }
    void copyText(const std::string& utf8) { clipboard_ = utf8; copied_ = true; }
    int wheelNotches() const { return wheelNotches_; }
    // What was typed since the last frame: letters as they are, "\n" for Enter and "\b" for the key that rubs out.
    void type(const std::string& keys) { typed_ += keys; }
    const std::string& typed() const { return typed_; }
    // A key of the keyboard pressed or let go since the last frame, by the number Windows gives it (as the original
    // knows keys): the hidden cheat keys are told this way, since they are not typed text.
    void key(int code, bool down) { keys_.push_back(down ? code : -code); }
    // What came in from the keyboard (input/keyboard.h): keys by their numbers, and typed text.
    void keyboard(const std::vector<input::KeyAction>& actions) {
        for (const input::KeyAction& a : actions) {
            if (a.kind == input::KeyAction::Key && a.code > 0 && a.code < 256) key(a.code, a.down);
            if (a.kind == input::KeyAction::Text) type(a.text);
        }
    }
    const std::vector<int>& keys() const { return keys_; }
    // A piece of text the original keeps in its program and not in the game's data (the makers' hidden cheat
    // dialog words a few things so). The package says where in the packaged program each piece lies; the text
    // itself is written nowhere in the engine. Empty if the package has no such piece.
    std::string programText(const std::string& group, const std::string& name);
    // The packaged program's own file name (without the package's "exe/" folder), or empty if it keeps none.
    std::string programFileName();

    // Where on the screen the game is taking typed text just now; false if it is not.
    bool typingArea(game::Rect& area);
#ifdef KROL_TEST_TOOLS
    // A test aid: sends the game's own stream to a scene by name, and sets the flags named (parted by commas).
    void debugScene(const std::string& scene, const std::string& flags);
#endif
    const game::Surface& screen() const { return screen_; }
    game::Mixer& mixer() { return mixer_; }
    game::Resources& resources() { return resources_; }
    // What happened since this was last asked, a line each.
    std::vector<std::string> takeLog();
    // (For test tools that measure the scripts: the Lua state itself.)
    lua_State* state() { return L_; }
    void log(const std::string& line);
    // (Said once for each picture, however often it is asked for.)
    void missingPicture(const std::string& name, const std::string& why);

    // For the scripts' side (called from Lua): see luagame.cpp.
    // (A script is taken from the archive named, if one is and has it; the interface's scripts share names with the
    // game's. Several archives may be named, parted by ";", and are searched in that order.)
    // (If a table of globals is at that place on the Lua stack, the script is run with it as its own.)
    bool include(const std::string& name, const std::string& archive = "", int environment = 0);
    // (With a volume of 0 to 1, a film's own sound track plays at it, on an effects channel, from the film's first
    // drawing until it is closed; with none, the film is silent.)
    int openMovie(const std::string& name, uint32_t& frames, uint32_t& frameMs, double volume = -1);
    // (With a transform and a tint it is drawn as drawImageMoved draws a picture.)
    void drawMovie(int id, uint32_t frame, const game::Rect& onScreen, const double* m = nullptr, const uint32_t* tint = nullptr,
                   const game::Rect* source = nullptr);
    void closeMovie(int id);
    void setMovieVolume(int id, double volume);  // (0 to 1: its own sound track's, from then on)
    // A film's own sound track follows the film: started when it first plays, paused while it does not, and, with a
    // point (milliseconds from the film's start, 0 or more), moved there as the film is sought, rewound or looped.
    void movieTrack(int id, bool playing, double fromMs);
    void filmCurve(int channel, double exactLoudness);  // (game 28's track gain: see there)
    // The frame now shown kept on the screen as it was last shown (the original draws nothing while its frames are
    // stopped), or black when none was shown yet.
    void holdFrame();
    std::shared_ptr<const game::Surface> pictureNamed(const std::string& name);
    // A part of the screen as it is drawn so far, kept as a picture of its own under a new name, which is given back
    // (the later games' screenshots: the phone's camera, the calligraphy brush's strokes). Drawn and read by that
    // name as any picture is. A name may also be given a picture (a saved game's screenshots, read back).
    std::string capture(const game::Rect& area);
    // The same, taken to a given size: each point the screen's at that point's middle.
    std::string capture(double left, double top, double right, double bottom, int32_t width, int32_t height);
    std::string keepCapture(std::shared_ptr<game::Surface> picture);
    // What is drawn between these is drawn into a picture of the scene's own size, which is then laid on the screen
    // at (x, y), enlarged smoothly by the scale. The screen is the whole frame again after the end.
    void beginScene(int32_t width, int32_t height);
    void endScene(double x, double y, double scale);
    // The scene's part of the last frame, with whatever the interface drew over it, at the scene's own size, kept as a
    // picture under a new name (games 22 to 25 and 01R's facade summary: what the scene showed before it); empty when
    // no scene was drawn at its own size yet.
    std::string captureLastScene();
    static uint32_t enlargedPoint(const game::Surface& scene, double x, double y, double scale, int32_t sx, int32_t sy);
    static uint32_t blendedPoint(uint32_t a, uint32_t b, uint32_t c, uint32_t d, double wx, double wy);
    // (A picture put from bytes given out of one taken undrawn is marked so too; see setDrawing.)
    void putCapture(const std::string& name, std::shared_ptr<const game::Surface> picture) {
        captures_[name] = std::move(picture);
        if (bytesUndrawn_) undrawnCaptures_.insert(name);
        else if (!undrawnCaptures_.empty()) undrawnCaptures_.erase(name);
        bytesUndrawn_ = false;
    }
    // (Bytes given out of a picture: see putCapture.)
    void bytesGiven(const std::string& name) { bytesUndrawn_ = takenUndrawn(name); }
    std::shared_ptr<const game::Surface> captured(const std::string& name) const {
        const auto found = captures_.find(name);
        return found == captures_.end() ? nullptr : found->second;
    }
    // A film's first frame as a picture, kept under a name given back ("film|" and the film's name, as no picture of a
    // game's archives is named), drawn by that name as any picture is; "" if there is no such film.
    std::string filmPicture(const std::string& film);
    void dropCapture(const std::string& name) {
        captures_.erase(name);
        if (!undrawnCaptures_.empty()) undrawnCaptures_.erase(name);
    }
    uint32_t movieWidth(int id) const {
        const auto found = movies_.find(id);
        return found == movies_.end() ? 0 : found->second.video->width();
    }
    uint32_t movieHeight(int id) const {
        const auto found = movies_.find(id);
        return found == movies_.end() ? 0 : found->second.video->height();
    }
    bool movieRate(int id, uint32_t& num, uint32_t& den) const {
        const auto found = movies_.find(id);
        return found != movies_.end() && found->second.video->rate(num, den);
    }
    void drawImage(const std::string& name, const game::Rect& source, int32_t x, int32_t y);
    void fillRect(const game::Rect& area, uint32_t r, uint32_t g, uint32_t b, uint32_t a);
    // A picture's part drawn into a rectangle of the screen that is then moved by a transform (a point x, y goes
    // to x*m[0] + y*m[2] + m[4], x*m[1] + y*m[3] + m[5]) and tinted (opacity, red, green, blue; 255 leaves it be).
    void drawImageMoved(const std::string& name, const game::Rect& source, const game::Rect& onScreen, const double m[6], const uint32_t tint[4]);
    void drawMoved(const game::Surface& picture, const game::Rect& source, const game::Rect& onScreen, const double m[6], const uint32_t tint[4]);
    // Text in a rectangle, wrapped at its width: lines are parted by "\n"; align is -1, 0 or 1 for each direction.
    // (Gives the height the text takes. With measureOnly nothing is drawn.)
    double drawText(const std::string& text, const std::string& kind, double height, const game::Rect& in, int alignX, int alignY,
                    bool wrap, const uint32_t color[4], bool measureOnly = false);
    double textWide() const { return textWide_; }  // the widest line of the text last measured
    void askQuit() { quitAsked_ = true; }
    bool quitAsked() const { return quitAsked_; }  // the game has asked to be left
    // Ends the game where the original shows a fatal error and exits: the message (its text and caption, the original's
    // own, from the package) is kept for the platform to show, logged, and the game is left as if the player had left
    // it (as game::Engine::endProgramWithMessage).
    void endProgramWithMessage(const std::string& message, const std::string& caption) {
        endMessage_ = message;
        endCaption_ = caption;
        log("the program ends: " + (caption.empty() ? message : caption + ": " + message));
        quitAsked_ = true;
    }
    const std::string& endMessage() const { return endMessage_; }
    const std::string& endCaption() const { return endCaption_; }
    // The player closing the platform's window: the game is asked to be left as its own quit button asks (game 23
    // first asks whether to save). If the game cannot be asked, it is left at once.
    void askToLeave();
    // The window's mode, as the games' options name it: 0 or 1 full screen, 2 a window. The platform says which it
    // has; a mode the player chooses in the game is kept for the platform to take (-1 when none is waiting).
    void setWindowMode(int mode) { windowMode_ = mode; }
    int windowMode() const { return windowMode_; }
    void chooseWindowMode(int mode) { windowMode_ = mode; windowModeChosen_ = mode; }
    int takeWindowModeChosen() { const int m = windowModeChosen_; windowModeChosen_ = -1; return m; }
    // The part of the screen that drawing reaches; the whole of it unless set.
    void setClip(const game::Rect& clip) { clip_ = clip.clipped(screen_.bounds()); }
    void clearClip() { clip_ = screen_.bounds(); }
    // A round hole in what is drawn next (the flashlight's beam through a room's darkness); none with a radius of 0.
    // With a radius below zero, only what is inside the round is drawn (what the beam alone shows).
    void setHole(double x, double y, double radius) {
        holeX_ = x, holeY_ = y, holeRadius_ = radius;
        holeMask_.reset();
        holePlaced_ = false;
    }
    // The hole as a picture's own shape (every point of it that is not see-through), its middle at a place.
    void setHoleMask(double x, double y, const std::string& picture, const game::Rect& part = game::Rect{0, 0, 0, 0});
    // The hole as a part of a picture laid into a rectangle of the screen and carried by a matrix (a, b, c, d, tx,
    // ty), as a picture is drawn (drawMoved): a flashlight that stays where it is.
    void setHoleMaskPlaced(const std::string& picture, const game::Rect& part, const game::Rect& onScreen, const double m[6]);
    int32_t pointerX() const { return pointerX_; }
    int32_t pointerY() const { return pointerY_; }
    bool clicked() const { return clicked_; }
    bool pressedNow() const { return pressedNow_; }
    bool pointerDown() const { return pointerDown_; }
    bool rightClicked() const { return rightClicked_; }
    bool clickEvent() const { return clickEvent_; }
    bool rightClickEvent() const { return rightClickEvent_; }
    bool rightDown() const { return rightDown_; }

private:
    std::unique_ptr<game::Typefaces> fonts_;
    struct Movie {
        std::unique_ptr<Video> video;
        game::Surface shown;
        uint32_t shownFrame = ~0u;
        std::string name;
        double volume = -1;          // (its own sound track's, 0 to 1; below 0 none is played)
        uint32_t loudness = 0;       // (the track's, 0 to 100: the volume times the effects loudness when it was set)
        double exactLoudness = 0;    // (the same, not rounded: game 28's Bink curve takes it)
        bool soundStarted = false;
        std::shared_ptr<const Sound> track;
    };

    std::shared_ptr<GamePackage> package_;
    game::Resources resources_;
    bool openUnrecognized_ = false;
    game::Mixer mixer_;
    bool filmBinkLaw_ = false;  // (game 28: a film's track at Bink's DirectSound volume curve)
    game::Surface screen_;
    game::Surface frameKept_;  // (the whole frame, while the scene is drawn at its own size)
    game::Surface lastScene_;  // (the scene's own picture as the last frame laid it: see captureLastScene)
    double lastSceneX_ = 0, lastSceneY_ = 0, lastSceneScale_ = 0;  // (where and how large it was laid)
    game::Surface shown_;      // (the last frame shown, games 26 to 32: see holdFrame)
    bool hasShown_ = false;
    bool inScene_ = false;
    game::Rect clip_{0, 0, 800, 600};
    double holeX_ = 0, holeY_ = 0, holeRadius_ = 0;
    game::Rect holePart_{0, 0, 0, 0};
    std::shared_ptr<const game::Surface> holeMask_;
    bool holePlaced_ = false;  // (the mask laid into holeOn_ through holeM_, not centered at a point)
    game::Rect holeOn_{0, 0, 0, 0};
    double holeM_[6] = {1, 0, 0, 1, 0, 0};
    lua_State* L_ = nullptr;
    bool numberHashShifted_ = false;  // the number hash L_'s tables are made with (ltable_numbers.h)
    std::map<int, Movie> movies_;
    std::map<std::string, std::shared_ptr<const game::Surface>> captures_;
    int nextCapture_ = 1;
    int nextMovie_ = 1;
    std::vector<std::string> log_;
    int32_t pointerX_ = -1, pointerY_ = -1;
    std::string typed_;
    std::vector<int> keys_;
    int wheelUnits_ = 0, wheelNotches_ = 0;
    int messageUnits_ = 0;                          // the per-message count's remainder (see wheel)
    int wheelLines_ = 3;                            // a list box's lines a notch (see setWheelLines)
    int doubleClickMs_ = 500, doubleClickWidth_ = 4, doubleClickHeight_ = 4;  // (see setDoubleClick)
    std::vector<int> wheelQueue_, wheelMessages_;  // the counts since the last frame; this frame's
    bool pointerLeftQueued_ = false, pointerLeftNow_ = false;  // (see pointerLeft)
    bool windowActive_ = true;
    std::function<bool(const std::string&)> linkOpener_;
    std::shared_ptr<game::BoxShower> boxShower_;  // (see setBoxShower)
    bool debugOutput_ = false;
    std::string clipboard_;
    bool copied_ = false;
    // The packaged programs by file (the game's, and any library of its whose words are placed: "group_files"), each
    // read once when a piece of its text is first asked for.
    std::map<std::string, std::string> programFiles_;
    bool pointerShown_ = false;
#ifdef KROL_TEST_TOOLS
    TestPointerDrawn testPointer_;
    game::Surface testWithoutPointer_;
    bool testPointerNext_ = false, testInTick_ = false;
#endif
    bool modern_ = false;
    bool drawing_ = true;                         // (see setDrawing)
    std::set<std::string> undrawnCaptures_;       // the pictures of the screen taken while it was not drawn
    bool bytesUndrawn_ = false;                   // the last bytes given out were of such a picture (see capture_put)
    std::string undrawnRead_;                     // (see undrawnUse)
    // The game's features (see features.h).
    Features features_;
    bool has(Feature f) const { return features_.has(f); }
    int layout(Layout l) const { return features_.layout(l); }
    template <class F>
    F form(Layout l) const { return features_.form<F>(l); }
    bool bonusEdition_ = true;
    std::vector<std::string> saidMissing_;  // pictures already reported as not drawable
    std::string saveFolder_;
    game::AwardBook awards_;
    bool pointerDown_ = false, pointerWasDown_ = false, clicked_ = false, pressedNow_ = false;
    void sliderRange(double& left, double& right);
    bool rightDown_ = false, rightWasDown_ = false, rightClicked_ = false;
    // (Each button's click as told by its going down and up, however quick: 1 once pressed, 2 once let go after;
    // a press of the other button forgets it. See LuaGame::pointer.)
    int leftState_ = 0, rightState_ = 0;
    bool clickEvent_ = false, rightClickEvent_ = false;
    double textWide_ = 0;
    bool quitAsked_ = false;
    std::string endMessage_, endCaption_;  // (see endProgramWithMessage)
    int windowMode_ = 0, windowModeChosen_ = -1;
};

}  // namespace krol::lua
