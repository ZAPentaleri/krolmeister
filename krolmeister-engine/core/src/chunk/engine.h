// Part of the Krolmeister Project (2019-2026).

// The game itself: scenes, their action records, the player's state, and the
// picture on screen. One Engine runs one game from one package.
//
// The platform drives it: tick() advances time, pointer() reports the mouse
// or finger, screen() is the picture to show, and mixer().mix() fills audio.
#pragma once

// The engine's test and query aids (testaids/engine_query.cpp and the rest of testaids/) are declared only where
// they are built (see testaids/query.h).
#include "../testaids/query.h"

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

#include "engine_types.h"
#include "features.h"
#include "boot_data.h"

namespace krol::game {

// An amount as the games write it: its digits, the last `decimals` of them after a point.
std::string amountText(double amount, uint16_t decimals);

// One of the game's timers. Besides counting, a timer can be given a time at which it sets
// event flags, plays a sound and shows a line of text, once.
struct Timer {
    // The original's numbers: counting; held; counting toward its time, after which it
    // is cleared; counting toward its time, after which it goes on counting.
    enum State : uint8_t { kOff = 0, kRunning = 1, kHeld = 2, kFireAndClear = 5, kFireAndRun = 6 };
    uint8_t state = kOff;
    uint32_t elapsedMs = 0;
    bool fired = false;
    uint32_t targetMs = 0;
    std::string sound, textKey, text;
    uint16_t channel = 0, volume = 100;
    uint32_t loops = 1;
    std::vector<std::pair<int16_t, int16_t>> flags;  // each with the value it is given
    // In the later games a timer can be given any number of times to act at. Each sets its flags and
    // plays its sound once; one that "clears" then puts the timer back to nothing.
    struct Alarm {
        uint32_t atMs = 0;
        bool clears = false, fired = false;
        // (Games 12 to 16: an alarm the makers' cheat sheet made for an empty trigger is of no kind and never acts
        // until the sheet's Stop or Continue gives it one.)
        bool set = true;
        std::array<std::string, 3> sounds;  // one is picked by chance
        uint16_t channel = 0, volume = 100;
        std::vector<std::pair<int16_t, int16_t>> flags;
    };
    std::vector<Alarm> alarms;

    bool counting() const { return state == kRunning || state == kFireAndClear || state == kFireAndRun; }
    bool armed() const { return state == kFireAndClear || state == kFireAndRun; }
};

// (Game V01's lightning: the run its lightning record (40) starts, and the copy its map and
// its storm run with fixed numbers. Defined in
// records_pictures.cpp.) The numbers: the storm's distance, the pulse frequency, the most light (hundredths over the
// color), the first palette entry and the count. `run` is one step of the storm: the first step works out
// the ranges (and waits while thunder channel 25 or 26 plays), then the phases: 0 the entries kept and brightened for
// a drawn time, 1 put back and a gap drawn, 2 the gap, 3 (asked from outside) the kept entries put back each call.
struct LightningRun {
    int16_t distance = 0, frequency = 0, most = 0;
    uint16_t first = 0, count = 0;
    bool started = false;  // (false until the first step has worked out the ranges)
    int phase = 0;
    int32_t brightLow = 0, brightHigh = 0, gapLow = 0, gapHigh = 0, flashLow = 0, flashHigh = 0, thunderLow = 0,
            thunderHigh = 0;
    uint32_t flashEndMs = 0, nextMs = 0;
    Palette kept;
    // The two thunder claps' slots (channels 25 and 26): 0 free, 1 waiting for its time, 2 to play, 3 playing.
    std::array<uint8_t, 2> thunderSlot{};
    std::array<uint32_t, 2> thunderAt{};
    void set(int16_t d, int16_t f, int16_t m, uint16_t from, uint16_t n) {
        distance = d;
        frequency = f;
        most = m;
        first = from;
        count = n;
    }
    // False where the original stops on the numbers (its error box) and nothing more is run.
    bool run(Engine& e, uint32_t nowMs);
};

class Engine : public ProgramState {
public:
    explicit Engine(std::shared_ptr<GamePackage> package);
    ~Engine();

    // Starts a new game at the first scene.
    void start();
    // The game's own screens that stand in front of play. The game stands still behind them.
    enum class Screen { Game, Menu, Help, Credits, Setup, Notebook, Phone, LoadSave, Query };
    // How the game is presented (DD-003). It changes what is drawn and how input arrives, never how the
    // game plays. Classic: the whole frame as the original drew it. Modern: the engine draws the scene
    // picture only (no bar, text box, inventory pop-up or question box); the platform shows what those
    // would have shown, from presentationFacts(), and acts through pressBarButton(), takeItem(),
    // choose() and answerQuestion().
    enum class Presentation { Classic, Modern };
    void setPresentation(Presentation p);
    bool modern() const { return presentation_ == Presentation::Modern; }
    // What the platform needs to show in the modern presentation, as one JSON object:
    //   screen   "game", "menu", "help", ... as screenName()
    //   view     [left, top, right, bottom] of the scene picture within the game's frame
    //   bar      [{id, off, news}] for each of the bar's buttons: switched off here; something new
    //   items    the items carried, in the inventory's order;  held: the item in hand, or -1
    //   text     the line showing, with the game's own marks in it;  kind: "spoken", "conversation", "notice"
    //   replies  the replies on offer, in order
    //   question which question is being asked (0 save before leaving, 1 give up the game in play,
    //            2 load over unsaved play, 3 replace a saved game), or -1
    //   typing   whether the game is taking typed text
    //   ui       the game's interface elements in the shared vocabulary (uiFacts; docs/modern-ui-interface.md)
    std::string presentationFacts() const;
    // The game's static interface elements (its bar's and frame's buttons, its dialogs, its counters), each reported
    // with the same fields whatever the game: role, kind, the action that presses it, shown, enabled, open, page,
    // news, icon, value and currency (DD-036; docs/modern-ui-interface.md). A JSON array's
    // inside, without its brackets.
    std::string uiFacts() const;
    // The words the game shows now (its caption, conversation line, note and the replies on offer), each reported with
    // the same fields whatever the game: kind, text, speaker, ink, shown, gated, until, ms, place and action
    // (DD-036; docs/modern-ui-interface.md, "Captions"). A JSON array's inside, without its
    // brackets.
    std::string captionFacts() const;
    // A caption's sort by its words: 1 a sound's (wholly between double stars), 0 words said, -1 neither (no letters).
    static int captionSortOfWords(const std::string& text);
    // A press of one of the bar's buttons (0 menu, 1 inventory, 2 notebook, 3 phone, 4 help), as a click on it; any
    // other action uiFacts reports for an element of the game's own (the frame's map and clock buttons of games 1 and 2
    // and V01, a panel's button of games 16 to 18) the same way.
    void pressBarButton(uint32_t id);
    // Whether the game's menu can be opened now as the classic view opens it: its bar's or frame's menu button within
    // reach of a click and taking it, or, in games 16 to 18, a save, load, options or quit
    // button of its panels (DD-034).
    // The modern view's menu (pressBarButton's 0) follows it in both views.
    bool gameMenuOpenable() const;
    // As a click on an item in the inventory: it is taken in hand (or its close-up is opened). -1: a click on none,
    // which puts the item in hand back (while games 10 and 11's pop-up is up, as its own click on nothing does).
    void takeItem(int16_t item);
    // The inventory pop-up the game has up (uiFacts' "inventory" dialog, open) closed from the platform, as
    // the pop-up's own close control does.
    void closeInventoryPopup();
    // The answer to the question on screen: 0 yes, 1 no, 2 cancel.
    void answerQuestion(int answer);
    // In the modern presentation the game's own set-up page is not shown: the platform's settings stand in its
    // place. Choosing it in the game's menu sets this, which the platform sees among the facts and takes.
    void takeSettingsAsked() { settingsAsked_ = false; }
    // In the modern presentation the platform shows its own menu and saved games in place of the game's menu,
    // its Load & Save screen and its questions. What the menu can do now is among the facts; this does one of
    // those things, while the menu is up: "continue", "new", "second" (take the second chance), "load" and
    // "save" (the saved game of the name given), "help", "credits", "more", "exit". Asking first, where
    // something would be lost, is the platform's part.
    void menuDo(const std::string& what, const std::string& name);
    // Turns a view that turns by one step, as holding at its left (-1) or right (1) edge does.
    void turnView(int direction);
    // (Game 18's U-turn) Shows another frame of a turning view at once, as a record asks; nothing where the view does
    // not turn.
    void setViewFrame(uint16_t frame);
    // The small picture of an item, for the platform's own inventory; empty if there is none.
    Surface itemPicture(int16_t item) const;
#ifdef KROL_TEST_TOOLS
    // (Test tools) The game's pointer as renderPointer last drew it: its picture, the part of it copied, the place on
    // the screen() picture it went to (drawn false when the last frame drew none of the game's shapes); and, while
    // watched, that picture as it was as renderPointer began.
    struct TestPointerDrawn {
        bool drawn = false;
        std::shared_ptr<const Surface> picture;
        Rect source;
        int32_t x = 0, y = 0;
    };
    const TestPointerDrawn& testPointerDrawn() const { return testPointer_; }
    void testWatchPointer(bool on) { testPointerWatch_ = on; }
    const Surface& testWithoutPointer() const { return testUnder_; }
    // A test aid: the game's pointer shapes on one sheet, ten kinds to a row in cells of the given size, each
    // kind's plain look (its lit look is left out). Kind N is in row N / 10, column N % 10.
    Surface pointerSheet(int32_t cell);
    // For the outline album (a test aid): every person and thing that can be touched now, with the outline
    // found for it, whatever its confidence.
    struct Outlined {
        Rect place;
        bool person = false;
        Outline outline;
    };
    std::vector<Outlined> outlinesNow() const;
#endif
    // An estimated outline is used for the shimmer only from this confidence up; below it the oval is.
    static constexpr float kOutlineSure = 0.5f;
    // Shaped targets (for the modern presentation; off unless asked for): where a thing's outline is trusted, a
    // touch counts on the outline and not on the place's rectangle. least: the smallest a shaped target may be,
    // across and down, in the scene picture's measure; a thing whose shape would be smaller keeps its rectangle.
    void setShapedTargets(bool on, int32_t least) {
        if (on != shapedTargets_ || least != leastTarget_) {
            outlines_.clear();
            outlineTries_.clear();
        }
        shapedTargets_ = on;
        leastTarget_ = least;
    }
    bool shapedTargets() const { return shapedTargets_ && modern(); }
    // The rows of the scene picture that the platform's captions cover now, in the modern presentation (top
    // and the row after the last; none: -1, -1). A rule for every way to move: one whose area lies for more
    // than half its height within those rows is moved clear of them (up from captions along the bottom, down
    // from captions along the top), its mark with it, for as long as they are covered.
    // (Given in the measure the scene picture is shown in, see shownViewport.)
    void setCoveredRows(int32_t top, int32_t bottom) {
        const bool scaled = panels_.loaded() && screen_.height > 0;
        coveredTop_ = top < 0 || !scaled ? top : top * screen_.height / kPanelHeight;
        coveredBottom_ = bottom < 0 || !scaled ? bottom : (bottom * screen_.height + kPanelHeight - 1) / kPanelHeight;
    }
    // Where the scene picture lies on screen() as it is shown, and a point of the game's own picture in that measure:
    // the same as the viewport, but in game 16, whose game is shown stretched to the panels' size under them.
    Rect shownViewport() const;
    int32_t shownX(int32_t x) const;
    int32_t shownY(int32_t y) const;
    void openScreen(Screen screen);
    // Shows the menu as the game does when it is first run. canContinue: there is a game
    // under way (just restored) for "Continue Game" to go back to.
    void openStartMenu(bool canContinue);
    // Which is showing: "game", "menu", "help", "credits", "setup" or "notebook".
    std::string screenName() const;
    // For the test tools: after a state is put back by restore(), any screen left over the game (the menu a lost
    // game opened, say) is closed and the game counts as under way, as when the player loads a game.
    void backToGame() {
        if (screenName() != "game") closeScreen();
        gameUnderWay_ = true;
    }
    // What the player chooses on the game's set-up page. These belong to the player, not to a
    // saved game: the platform keeps them between runs.
    struct Settings {
        std::array<uint32_t, 3> volume{{100, 100, 100}};  // voice, music, effects; 0 to 100
        bool closedCaptions = true;
        bool autoMove = false;  // kept, but nothing reads it yet
        // (Games 17 and 18) the clock in its twenty-four-hour form, as the original's Game.INI ClockFormat of 24 asks;
        // off (the original's default, twelve hours) unless set in the client's settings store (setClockFormat24).
        bool clockFormat24 = false;
        // (Game V01) its set-up screen's other three boxes, as the original's Game.INI has them as installed:
        // InterlacedVideo off, PlayerSpeech and CharacterSpeech on.
        bool interlacedVideo = false;
        bool playerSpeech = true, characterSpeech = true;
        // (Game 18) The text size in thousandths, as its INI's FontScale (1270 as installed; 1000 when none is kept):
        // the options' text-size buttons set it, and it enlarges the fonts its font file marks to scale.
        uint32_t fontScale = 1000;
        // (Games 10 to 13) The brightness, as their INI's GammaAdjustment (a percentage, 100 the screen's own), and
        // whether the set-up page offers it: their INI's EnableGamma, and the game shown full
        // screen (see gammaOffered).
        uint32_t gamma = 100;
        bool enableGamma = false;
    };
    const Settings& settings() const { return settings_; }
    void setSettings(const Settings& settings);
    // Whether what is said aloud is also shown as text.
    bool closedCaptions() const { return settings_.closedCaptions; }
    // Gives the engine somewhere to keep saved games by name. Without one they last only while the
    // program runs.
    void setSaveStore(std::shared_ptr<SaveStore> store);
    // A picture of the screen the player asked for (game 18's cheat-mode P), as a PNG and a name for it, oldest
    // first; false when none waits. The platform keeps it where the player keeps such things.
    // (Games 1 to 16) Whether the makers' developer mode is on, a key is held in it (by its Windows number), and its
    // "End Convo" mark is set (games 1 to 10).
    bool developerMode() const { return cheatMode_; }
    bool developerKeyHeld(int code) const { return cheatMode_ && code >= 0 && code < 256 && keysHeld_[size_t(code)]; }
    // (Game V01: the conversation's end reads the mark alone, developer mode on or not.)
    bool endConvoMark() const { return (cheatMode_ || has(Feature::conversationEndMarkAlways)) && endConvo_; }
    // (Games 17 and 18) Whether the makers' figures are on (cheat mode's D, see cheatModeKey): some puzzles draw
    // figures of their own then, and some controls their debug render.
    bool cheatFigures() const { return cheatFigures_; }
    // Whether Ctrl is held now.
    bool controlKeyHeld() const { return controlHeld_; }
    // (Games 3, 6 and 16 to 18) The C library's rand() the games use, one stream for the whole run: holdrand x
    // 214013 + 2531011, bits 16 to 30 given. The games seed it once at their start with the
    // time (srand(time(NULL))); Krolmeister seeds it so as the engine is made, and with the fixed seed under the test
    // tools (see seed). The raycast maze draws its maze from it; games 16 to 18 draw a run kind 3 record's wait from
    // it (see Engine::runRecordList).
    int cRand() {
        cRandState_ = cRandState_ * 214013u + 2531011u;
        return int((cRandState_ >> 16) & 0x7fff);
    }
    // (Games 3 and 6) What the raycast maze shows this frame outside the view: its map, at the text box's top left over
    // the box cleared black; and its figures' Angle line, while the figures show.
    void drawInTextBox(std::shared_ptr<const Surface> picture) { textBoxPicture_ = std::move(picture); }
    // (Games 3 and 6) The map left in the text box as the maze ends: the game leaves the box up
    // with the map in its surface, so it stays until words are next written there (the writer fills the surface black
    // first), a new game or a load.
    void keepInTextBox(std::shared_ptr<const Surface> picture) { textBoxKept_ = std::move(picture); }
    // (Games 3 and 6) The games' movement setting, which the raycast maze's arrows want:
    // on at a new game's start; the cheat sheet's apply sets it off when flag 1033 is 1 and on otherwise. (The
    // games' records 30 and 31 also set it; neither game's data has one.) (Games 1 and 2: the
    // same setting, which the arrow keys and the turning edges want; the apply sets it off when flag 43 (game 2: 33)
    // is set; records 30 and 31 set it too, and neither game's data has one.)
    bool movementSettingOn() const { return !movementOff_; }
    void mazeFigures(int32_t angle, int32_t degrees, float height, bool ghost) {
        mazeFigures_.shown = true;
        mazeFigures_.angle = angle;
        mazeFigures_.degrees = degrees;
        mazeFigures_.height = height;
        mazeFigures_.ghost = ghost;
    }
    // (Games 1 to 15) The fast conversation mark (developer mode's F): a conversation's reply is taken while its line still
    // plays, and a line with no replies ends on a held left button (games 1 to 12) or a click in the text box (13 to
    // 15). Game 16's mark is its figures' word only. (Game V01:
    // game 1's, its conversation's line with no replies ending on a held left button.)
    bool fastConvoMark() const { return cheatFast_ && has(Feature::fastConversationMark); }
    // (A click let go over the text box since the last asking, as the later conversations' click handler takes it.)
    bool takeTextBoxClick() {
        const bool clicked = textBoxClicked_;
        textBoxClicked_ = false;
        return clicked;
    }
    // (Games 1 to 10) The logic conditions, which are the conversation's 30 reply marks: a
    // reply clicked clears them all and sets its own (game 1 with the game's clock at the setting); a conversation's
    // start clears them; condition kind 3 tests one (game 1 also the time since it was set).
    // (Game 1) The map screen asked for (records 60, 61 and 62, the frame's map button, F8 or M in developer mode), and
    // record 63's access word of a place.
    // (Game V01: its own map, the same records, a MAP chunk of 1018 bytes and seven places.)
    void askMap() {
        if ((has(Feature::mapScenesFromChunk) && boot_.mapChunk.size() >= 494) || (has(Feature::mapFixedScenes) && boot_.mapChunk.size() >= kMapWithLooksSize)) mapAsked_ = true;
    }
    void setMapAccess(uint16_t place, uint16_t value) { if (place < mapAccess_.size()) mapAccess_[place] = value; }
    void clearReplyMarks();
    void markReply(int index);
    int markedReply() const;  // the first mark set, or -1
    bool logicCondition(int16_t index, uint8_t value, int64_t sinceMs) const;
    bool takePicture(std::string& name, std::string& png) {
        if (pictures_.empty()) return false;
        name = std::move(pictures_.front().first);
        png = std::move(pictures_.front().second);
        pictures_.pop_front();
        return true;
    }
    // True once the player has chosen to leave the game from its menu; the platform should close it.
    bool quitAsked() const { return quitAsked_; }
    // Opening a web address (game 15's won game, see openStudioPage): the platform's call, answering whether it opened.
    void setLinkOpener(std::function<bool(const std::string&)> opener) { linkOpener_ = std::move(opener); }
    // (Game 15: the won game's record with its byte set hands the summary's web address, if
    // any, to the system to open and leaves the game; false, with nothing done, when the summary has no address.)
    bool openStudioPage();
    // Ends the game where the original ends with a fatal error: the reason is logged and the platform closes
    // the game as if the player had left it. (Game 16: its error routine shows a message only
    // when the game's settings ask for its makers' output, which the game as shipped does not, and then exits. Games 16
    // and 17 with the hidden DebugOutput setting on: that message is shown in the platform's box (setBoxShower), or
    // left for the platform as the game closes, see programErrorBox; its error and module the original's at that
    // place, from the package, when given, else the reason.)
    void endProgram(const std::string& why, const std::string& error = std::string(),
                    const std::string& module = std::string());
    // (Games 16 and 17) The error routine's warning: the game goes on. With the hidden
    // DebugOutput setting on, its box (see programErrorBox) is logged and shown over the game (see setBoxShower).
    void programWarning(const std::string& error, const std::string& module);
    // (Games 16 and 17) At a record's first run: the warnings its reading kept, given once; true if it must not
    // run (see engine_save.cpp).
    bool firstRunRefused(Record& r);
    // (Games 16 and 17) The error routine's message box, shown only with the makers'
    // DebugOutput setting on: its text (16: the scene's number, the error and the module; 17: the error, the module and
    // every stream's scene) and its caption (a warning's, or a fatal error's), in the original's words from the
    // package; false (nothing made) when the package places none.
    bool programErrorBox(const std::string& error, const std::string& module, bool fatal, std::string& text,
                         std::string& caption);
    // As endProgram, where the original first shows a message box (its text and caption, the original's own, from the
    // package); the platform may show endMessage() and endCaption() before closing the game.
    void endProgramWithMessage(const std::string& message, const std::string& caption) {
        endMessage_ = message;
        endCaption_ = caption;
        endProgram(caption.empty() ? message : caption + ": " + message);
    }
    const std::string& endMessage() const { return endMessage_; }
    const std::string& endCaption() const { return endCaption_; }
    // (Games 10 to 15) The message a record whose conditions cannot be loaded ends the game with, left by loadRecord for the
    // record it last read ("" if none): the scene's loader ends the game with it, as the original does as the scene
    // loads; the tools that read records ahead of time pass over it.
    void noteInvalidRecord(const std::string& message) { invalidRecord_ = message; }
    std::string takeInvalidRecord() {
        std::string message;
        message.swap(invalidRecord_);
        return message;
    }
    // False while the start menu shows and no game has been begun or continued: there is nothing to save.
    bool gameUnderWay() const { return gameUnderWay_; }
    // The arrow and the two pointers that turn the view, in this game's table of shapes (see kPointerPlain).
    // (Game V01: kind 1, the pointer off the view's rows.)
    // (Games 3 to 9: the frame's arrow is set 1's first shape, kept here as the kind just past
    // set 0's looks; see pointerTypeTable.)
    int32_t pointerArrow() const {
        const PointerTable table = form<PointerTable>(Layout::pointerTable);
        return table == PointerTable::arrowKindOne ? 1 : table == PointerTable::renumbered ? 14 : pointerTypeTable() ? int32_t(boot_.pointerLooks) : 4;
    }
    // (Game 13: the summary's second turning word, kept game-wide, of 'M' (77), with the
    // byte before the two times set, gives the edge pointers 21 at the left and 20 at the right. Games 14 and 15:
    // the same, the word being the scene's (see loadScene) unless the boot summary's byte is set.)
    // (Games 6 to 9: 12 at the left and 13 at the right, 15 and 14 in a scene marked
    // 77: the scene's second turning time, its summary's word at 162, as each scene load sets it (see loadScene).)
    // (Games 3 to 5: the edges show the move arrows of set 0, 6 at the left and 7 at the
    // right.)
    int32_t pointerTurnLeft() const {
        const PointerTable table = form<PointerTable>(Layout::pointerTable);
        if (table == PointerTable::moveArrowEdges) return 6;
        if (table == PointerTable::turningEdges) return boot_.fastMoveWord == 77 ? 15 : 12;
        return edgeArrowsSwapped() ? 21 : table == PointerTable::renumbered ? 18 : 14;
    }
    int32_t pointerTurnRight() const {
        const PointerTable table = form<PointerTable>(Layout::pointerTable);
        if (table == PointerTable::moveArrowEdges) return 7;
        if (table == PointerTable::turningEdges) return boot_.fastMoveWord == 77 ? 14 : 13;
        return edgeArrowsSwapped() ? 20 : table == PointerTable::renumbered ? 17 : 15;
    }
    bool edgeArrowsSwapped() const { return has(Feature::edgePointersSwap) && boot_.fastMoveWord == 77; }
    // -1 for an edge pointer that turns left, 1 for one that turns right, 0 otherwise (see choosePointer for 77).
    int turnPointer(int32_t kind) const {
        const bool other = has(Feature::otherEdgePointers) && boot_.fastMoveWord == 77;
        if (kind == (other ? 17 : pointerTurnLeft())) return -1;
        if (kind == (other ? 16 : pointerTurnRight())) return 1;
        return 0;
    }
    // Makes every later random choice repeatable. For tests.
    void seed(uint32_t value) {
        random_.seed(value);
        musicRandom_.seed(value);
        cRandState_ = value;
    }
    // Picks one of the choices on screen, as a tap on it would. For tests.
    void choose(int index) { if (index >= 0 && size_t(index) < choices_.size()) pickedChoice_ = index; }
    // Every flag change since the last call, as (label, value). For tests.
    std::vector<std::pair<int16_t, uint8_t>> takeFlagChanges();
    // Where a running record says a named thing is, in screen pixels. For tests.
#ifdef KROL_ENGINE_QUERY
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const;
#endif
    // Text a running record gives under a name. For tests.
#ifdef KROL_ENGINE_QUERY
    std::string testText(const std::string& name) const;
#endif
    // The value a flag holds, for tests and the debug log.
    uint32_t flagNow(int16_t label) { return flagValue(uint32_t(uint16_t(label))); }
    // The player's progress as bytes the platform can keep, and the way back.
    // Restoring returns to the scene the player was in, from its beginning.
    // restore() throws Error if the bytes are not a saved game this engine reads.
    Bytes save() const;
    void restore(const Bytes& saved);
    // Advances the game by deltaMs of real time and redraws the screen.
    void tick(uint32_t deltaMs);
    // Where the pointer is, in screen pixels, and which of its buttons are down (DD-014).
    // With no button down the pointer is hovering.
    enum : uint32_t { kLeftButton = 1, kRightButton = 2 };
    void pointer(int32_t x, int32_t y, uint32_t buttons);
    void pointer(int32_t x, int32_t y, bool pressed) { pointer(x, y, pressed ? uint32_t(kLeftButton) : 0u); }
    // (Games 12 to 15) The device's own pointer during a conversation, as they hold and move it: whether it is
    // held now, and the points its hot spot may take (in screen pixels, every edge included: left to right, top to
    // bottom); and, asked once a frame after tick, a place the game moves it to (false when none). The platform
    // holds and moves the system's pointer where it can. popupPointerHold: the hold to the
    // conversation's pop-up alone (not the hold below the scene once the pop-up is down). barPopupPlace: (game 12
    // to 15) the place of the bar's pop-up up now (inventory, notebook, phone), and the notebook slider's track while
    // its thumb is held (empty otherwise); false when none is up. pointerHoldArea: the holds before games 13 to 15's
    // check that keeps the pointer's shape within the viewport's columns and below its top (see pointerHold).
    bool pointerHold(Rect& area) const;
    bool pointerHoldArea(Rect& area) const;
    bool screenPointerHold(Rect& area) const;
    bool popupPointerHold(Rect& area) const;
    bool barPopupPlace(Rect& place, Rect& track) const;
    void shownPointerShape(int32_t& w, int32_t& h, int32_t& hotX, int32_t& hotY) const;
    void shownPointerSize(int32_t& w, int32_t& h) const;
    bool takePointerMove(int32_t& x, int32_t& y);
    // A record's one-off move of the pointer to a place on the screen (game 9's memory game), handed to the platform
    // by the next takePointerMove.
    void askPointerJump(int32_t x, int32_t y) {
        pointerJumpX_ = x;
        pointerJumpY_ = y;
    }
    // (Games 1 to 12: the system's pointer stands at the corner of the shape drawn, and the shape's hot spot, that far
    // within it, is the point that hovers and clicks; so the places the game holds or moves the system's pointer to are
    // the shape's corner. Games 13 to 18 hold and move the hot spot itself; game V01 by its own steps.)
    bool pointerAtShapeCorner() const {
        return form<PointerTable>(Layout::pointerTable) != PointerTable::renumbered && !has(Feature::bootSummaryWithPalette);
    }
    // The same to the screen's top-left corner: there the shape's corner, where the shape's corner is the system's
    // pointer (see pointerAtShapeCorner), else the hot spot.
    void askPointerJumpToCorner() {
        int32_t w = 0, h = 0, hotX = 0, hotY = 0;
        if (pointerAtShapeCorner()) shownPointerShape(w, h, hotX, hotY);
        askPointerJump(hotX, hotY);
    }
    // (Game 1) the word that leaves the pointer's step in play out, so that its travel limit
    // is not applied (see takePointerMove): cleared at every scene load, set by a secondary film as it starts unless
    // its pointer word is 1, and put back as it was when the film ends (see Movie::execute).
    bool pointerTravelLimitOff() const { return pointerTravelLimitOff_; }
    void setPointerTravelLimitOff(bool off) { pointerTravelLimitOff_ = off; }
    // (Games 3 to 15) the mark that leaves the pointer's step out in play:
    // set by a film as it starts unless its pointer word is 1 (then cleared), put back as it was when the film ends,
    // and cleared by every scene load. (Games 7 to 15: a scene effect also sets it as it begins and clears it as it
    // ends, and a scene load with one under way sets it again; see beginEffect.) While it is set the step does not run: nothing is under the pointer, a click
    // does nothing, and the pointer is not drawn (see handlePointer, choosePointer and renderPointer).
    bool filmPointerOff() const { return filmPointerOff_; }
    void setFilmPointerOff(bool off) { filmPointerOff_ = off; }
    bool filmPointerOffNow() const {
        return filmPointerOff_ && has(Feature::filmPointerMark) && screen_now_ == Screen::Game;
    }
    // (Games 1 and 2) the mark a secondary film (53) sets as it starts and its end clears,
    // as every scene load does; while it is set the frame's menu and help buttons are off (see frameButtonAt).
    void setSecondaryFilmUp(bool up) { secondaryFilmUp_ = up; }
    // The makers' hidden DebugOutput setting of games 14 to 17 (the game's INI, 0 as shipped): a Krolmeister setting
    // kept off unless a player turns it on in the client's own settings store. See developer word in tickStartup; in
    // games 14 and 15 it shows the film records' warning (see Movie::execute).
    // (Game V01: the same INI word also opens the makers' trace file, into which some 280
    // places of the original write a line of what it is doing (its boot, the logo's steps, each scene and record
    // loaded, the films' and sounds' states, the display's set-up); the file is the makers', never shown to a
    // player. Krolmeister keeps no such file (DD-041): its own log
    // stands in for it and notes the setting. Its condition box: see invalidConditionBox.)
    void setDebugOutput(bool on) {
        debugOutput_ = on;
        if (on && has(Feature::traceFileLog)) log("DebugOutput: set (the game's trace file is kept as Krolmeister's own log)");
    }
    bool debugOutput() const { return debugOutput_; }
    // (Games 17 and 18) The original's Game.INI ClockFormat, set only by hand in that file (24: the clock in its
    // twenty-four-hour form): a Krolmeister setting kept off unless a player turns it on in the client's own settings
    // store, as the other INI switches; the engine writes the clock in the form it asks, the clients only pass it on.
    void setClockFormat24(bool on) { settings_.clockFormat24 = on; }
    // (Games 10 to 13) Whether the game is shown on the whole screen, as the client says: the originals offer their
    // brightness only full screen (see gammaInForce). Off until the client says.
    void setFullScreen(bool on) { fullScreen_ = on; }
    // (Games 10 to 13) The INI's EnableGamma, set by hand in the client's settings store as
    // the original's INI switch is:
    // 1 on, 0 off, anything else as the game's INI has it (each client keeps it as it keeps the clock's switch).
    void setEnableGamma(int value) { enableGammaSet_ = value; }
    // (Games 1, 2 and V01: the per-game settings of DD-032.) Whether a package's game mixes its sound
    // through one of the sound libraries the game ships (Mixer::kSos, kDws), and so offers the two settings below.
    static bool soundLibraryGame(const GamePackage& package);
    bool soundLibraryGame() const;
    // Set-up page drift: on, leaving the set-up page cuts each kind's share times 100 to a whole number, as the games
    // do (a volume may come back one lower at each visit); off (the default), the nearest whole
    // number, so nothing drifts.
    void setSetupDrift(bool on) { setupDrift_ = on; }
    // Audio quality: the libraries' own output, 8 bits at 22,050 samples a second held over the device's (the default),
    // or Krolmeister's cleaner mix at the device's rate (see Mixer::setLibraryOriginal).
    void setLibraryAudio(bool original);
    // The player's text setting (DD-033), for all games or this one: see Typefaces::look. The original look unless set.
    void setTextLook(TextLook look) { typefaces_.look(look); }
    // (Games 10 to 13) Whether the brightness is in force: the INI's EnableGamma, the game
    // shown full screen (the game asks the screen's gamma ramp only then) and the set-up page's brightness part read.
    bool gammaInForce() const {
        const bool enabled = enableGammaSet_ == 1 || (enableGammaSet_ != 0 && settings_.enableGamma);
        return enabled && fullScreen_ && boot_.setup.gamma.read && has(Feature::gammaSetting);
    }
    // (Game V01, with DebugOutput on) an item or event flag condition's stored value neither 1 nor 2: the original's
    // box, then its end (engine_program_end.cpp).
    void invalidConditionBox(const Record& record, bool inventory);
    // (Game V01) The framework's message box the original shows whatever DebugOutput says, OK
    // alone with the exclamation mark and the application's title as its caption, then its end: the text is the
    // original's form placed in the package under group/name ("%c" filled with letter when given, "%s" with words),
    // else Krolmeister's own words (fallback) (engine_program_end.cpp). Games 1 and 2 the same for their text box's errors.
    void messageBoxThenEnd(const std::string& group, const std::string& name, const std::string& fallback, int letter = -1,
                         const std::string& words = std::string());
    // (Game V01) A character its fonts refuse (see Fonts::refuseOthers): the box and the end, once.
    void refusedCharacter(unsigned char c);
    // (Game V01) A conversation writes its text box: its caption (the record's 1500-byte
    // field) and the replies shown (each its words and its sound's name). See engine_frame_text.cpp, "The text box on the frame".
    void writeFrameTextBox(const std::string& caption, const std::vector<std::pair<std::string, std::string>>& replies);
    // (One writing of the box's text on its page, or on game 2's lit page; see writeFrameTextBox.)
    void writeFrameTextPage(const std::string& caption, const std::string& box, bool lit);
    // (Games 1 to 9) The other records' writer on the same box (the text box record, the
    // telephone, game 1's hints, game 2's riddle; in 3 to 9 every caption but a conversation's), in the given font or
    // TBOX 510's. False when the game has no such box
    // (or the modern presentation shows the words): the caller shows them its own way. See engine.cpp.
    bool writeFramePlainText(const std::string& text, int32_t font = -1);
    // (Games 7 to 9) That writer, its words wrapped by the line writer; see engine_frame_text.cpp.
    void writeFramePlainLines(const std::string& text, size_t font);
    // The text box writers' line writer: false when the page's foot is reached (see engine_frame_text.cpp).
    bool writeFrameLine(Surface& target, size_t font, int32_t color, const std::string& whole, int32_t& x, int32_t& y,
                        bool& newline, int32_t limit, int32_t bottomLimit);
    // (Game V01) A conversation's end: the box's words stay, its slider goes back to the top of the whole page.
    void frameTextBoxDone();
    bool frameTextBoxRead() const { return boot_.frameTextBox.read; }
    // (Game V01) A secondary film (51 or 52, its record) puts its palette part in force:
    // applied now and kept, so that the way back from the map puts it in again while that record still runs.
    void putFilmPaletteInForce(const Record* film, const std::string& name, uint16_t first, uint16_t count);
    // The platform's message box over the game (program_box.h), for the boxes the originals show with DebugOutput on:
    // games 16's and 17's error routine (a warning's box while the game goes on, a fatal error's before it ends) and
    // games 14's and 15's film records' warning. With none given a fatal box is left for the platform to show as the
    // game closes (endMessage) and a warning's is only logged.
    void setBoxShower(std::shared_ptr<BoxShower> shower) { boxShower_ = std::move(shower); }
    // Shows the original's box (its text and caption from the package) with DebugOutput on, or `always` for a box the
    // original shows in every case (the sound loader's of games 3 to 9); false if not shown.
    bool showProgramBox(const std::string& text, const std::string& caption, BoxShower::Mark mark, bool always = false) {
        if ((!debugOutput_ && !always) || !boxShower_) return false;
        boxShower_->show(text, caption, mark);
        return true;
    }
    // The makers' hidden TestingModeEnabled setting of games 1 and 2 (the game's INI, 0 as shipped): read and logged,
    // nothing more (a stub; see setTestingMode in engine_makers.cpp).
    void setTestingMode(bool on);
    // A key that is not a typed character. Dropped unless something on screen is waiting for it.
    enum class Key { Left, Right, Up, Down };
    void keyDown(Key key);
    // Every key going down or up, by its Windows number (the keys a game takes besides typing and the arrows: the
    // makers' cheat keys of games 17 and 18).
    void windowsKey(int code, bool down);
    // The mouse wheel turned, in lines (a turn toward the user is more): the interface's lists take it (game 18).
    void wheel(int32_t lines);
    // The mouse wheel as the system gives it (120 a notch, more than zero turned away from the player): game 12 to
    // 15 scroll the text pop-up shown by it, games 16 to 18 the scrolling panel under the pointer. A platform hands
    // it alongside wheel.
    void wheelTurned(int32_t units);
    // Whether something on screen is waiting for the arrow keys; the platform offers them while it is.
    bool wantsArrows() const { return arrowsWanted_; }
    // Whether something on screen is waiting for the space bar (the driving puzzle, to park); a platform with no
    // keyboard offers one while it is.
    bool wantsSpace() const { return spaceWanted_; }
    // A point on the screen for tests: the middle of the first live hotspot, or (over = false)
    // a point in the view that is over none and away from the turning edges. False if there is none.
#ifdef KROL_ENGINE_QUERY
    bool testHotspot(bool over, int32_t& x, int32_t& y) const;
#endif
    // For the self-play tools: whether a place that can be clicked now is open only for a moment of a timer.
    bool timedPlaceLive() const;
    // Which pointer shape is in use now, in words. For tests.
    std::string pointerName() const;
    // Whether the package says this game ever uses a control ("arrows", "keyboard").
    bool gameUses(const std::string& control) const;
    // Whether the game's pointer is drawn. The platform decides, for example hiding it a while after its last use.
    void showPointer(bool shown) { pointerShown_ = shown; }

    // A typed character: a byte of Latin-1 text, 8 for backspace, 13 for enter.
    // Dropped unless something on screen is waiting for typed text.
    void key(uint8_t character);
    // Whether something on screen is waiting for typed text, and where on the screen
    // that text is shown. The platform shows a keyboard while this holds.
    bool wantsKeyboard() const { return keyboardWanted_; }
    const Rect& typingArea() const { return typingArea_; }
    // The characters the place being typed into will take just now (Enter and backspace are always
    // taken and are not listed); empty when nothing is being typed. A shell with a keyboard of its
    // own offers these and no others. They differ from game to game and from place to place: by
    // what the place's font can write, and by the place's own rule where it has one.
    std::string typingChars() const { return keyboardWanted_ ? typingChars_ : std::string(); }

    // (Game 16: the game drawn at 640 by 480 is stretched to 800 by 600 under its panels; see composePanels.)
    // (Games 10 to 13: with the brightness in force, the picture through the gamma ramp the game sets; see gammaShown.)
    const Surface& screen() const {
        const Surface& base = panels_.loaded() ? panelScreen_ : screen_;
        return gammaInForce() && settings_.gamma != uint32_t(gammaRange_[2]) ? gammaShown(base) : base;
    }
    Mixer& mixer() { return mixer_; }
    const BootData& boot() const { return boot_; }

    // A line per notable event (scene loads, records the engine cannot run
    // yet), for the debug log. Returns and clears what has accumulated.
    std::vector<std::string> takeLog();
    // The clickable areas right now, as text, in screen coordinates. For debugging.
#ifdef KROL_ENGINE_QUERY
    std::vector<std::string> describeHotspots() const;
#endif
    // With drawing off the game runs as usual but makes no picture and decodes no clip frames:
    // for an automatic player, which needs speed and looks at nothing.
    void setDrawing(bool on) {
        drawing_ = on;
        resources_.setSilent(!on);
    }
    bool drawing() const { return drawing_; }
    // With drawing on, whether the next steps of the clock make a picture. For a watched automatic
    // run, which is shown only as often as a screen can show it; pictures and clip frames are still read.
    void setPicturing(bool on) { picturing_ = on; }
#ifdef KROL_ENGINE_QUERY
    // For an automatic player that draws nothing: each frame's fade step is still taken as though the frame were
    // drawn, so that a fade waiting for the next picture does not wait for good (with the clicks it drops meanwhile).
    void setFadesWithoutPictures(bool on) { fadesWithoutPictures_ = on; }
    // For a replay that looks at nothing (the test tools' no-waste replays): the fades' steps are taken as ever, but no
    // picture of a fade is made or kept, nor the last frame copied for one to start from.
    void setFadePicturesLeftOut(bool on) { fadePicturesLeftOut_ = on; }
    // For a replay's checkpoint (the test tools'): every number the mechanics keep outside the saved game (see
    // remembered), and the same put back.
    const std::map<std::string, int32_t>& allRemembered() const { return remembered_; }
    void setAllRemembered(std::map<std::string, int32_t> all) { remembered_ = std::move(all); }
#endif
    // For an automatic player (tests): the live hotspots in screen coordinates, how many replies
    // are on offer, what is carried, a number that tells one state of the game from another
    // (scene, flags, items), and how many flags are set.
#ifdef KROL_ENGINE_QUERY
    std::vector<Rect> hotspotAreas() const;
#endif
    // For tests: the conditions that keep this scene's waiting records from running, one line each
    // ("flag 1234 = 1", "item 5 = 1", "item 5 in hand", ...), with the record they belong to.
#ifdef KROL_ENGINE_QUERY
    std::vector<std::string> describeWaiting() const;
#endif
    // For tests only: a line for every record of every scene, with what it waits for and what it can bring
    // about (see Fact): "scene index type | conditions | facts". Conditions are kind:label:value (with the
    // four time fields after it for a condition on the player's clock), joined by
    // & and |, with brackets as the record has them. A flag's value is given as 1 set and 0 clear in every game (games
    // 1 and 2 hold 2 and 1). Game 1's map screen is described by lines of its own: "map-button SCENE" (a scene whose
    // frame button opens it), "map-call SCENE RECORD" (a record that opens it when clicked), "map-night FLAG FLAG" (both
    // set as it opens: night) and "map-way PLACE day|night SCENE" (where a place open then leads).
#ifdef KROL_ENGINE_QUERY
    std::vector<std::string> describeGame();
#endif
    // For surveys of a game's data: every record of one scene as the package gives it, a line each:
    //   INDEX TYPE MECHANIC LENGTH "DESCRIPTION" HEX   (the bytes after the record's name, type and run type)
#ifdef KROL_ENGINE_QUERY
    std::vector<std::string> describeRawRecords(uint16_t scene);
#endif
    // For surveys: a first line "view WIDTH HEIGHT" (the scene picture's size), then for every touchable
    // place of every record of every scene, whatever its conditions:
    //   SCENE RECORD KIND FRAME LEFT TOP RIGHT BOTTOM POINTER   (FRAME -1: every frame of a turning view)
#ifdef KROL_ENGINE_QUERY
    std::vector<std::string> describePlaces();
#endif
    // For tests only: where on screen the live hotspot of one record of this scene is (see Record::fromIndex);
    // false if that record is not here, not live or has none. And the scenes the replies on offer lead to.
#ifdef KROL_ENGINE_QUERY
    bool recordPlace(uint16_t scene, uint16_t index, Rect& out) const;
#endif
    // For tests only: the point a live record of this scene gives under a name (see Record::testPoint), on screen
    // as recordPlace's; false if that record is not here, not live, or gives none.
#ifdef KROL_ENGINE_QUERY
    bool recordTestPoint(uint16_t scene, uint16_t index, const std::string& name, int32_t& x, int32_t& y) const;
#endif
    // For tests only (game 1): whether the map screen is asked for or open, and the middle of one of its four places
    // (0 to 3) or, for -1, of the frame's map button, on screen; false in a game without that map.
#ifdef KROL_ENGINE_QUERY
    bool mapScreenOpen() const { return mapOpen_ || mapAsked_; }
    bool mapPoint(int place, int32_t& x, int32_t& y) const;
#endif
    // Which record a click at a point of the screen would go to: the first, in the scene's own order, whose place
    // holds the point (as the original finds it). Its number among the scene's records, or -1.
#ifdef KROL_ENGINE_QUERY
    int recordTakingClick(int32_t x, int32_t y) const;
    std::vector<uint16_t> choiceScenes() const;
#endif
    // For tests only: ends the scene's running puzzle as solved (see Record::testSolve).
#ifdef KROL_ENGINE_QUERY
    bool testSolve();
#endif
    bool hasPuzzle() const;
#ifdef KROL_ENGINE_QUERY
    int puzzleRecord() const;  // the running puzzle's number among its scene's records, or -1
#endif
    size_t choiceCount() const { return choices_.size(); }
    // more than one: the view turns
    uint32_t viewFrames() const { return background_ ? background_->frameCount() : 0; }
    const std::string& sceneArtName() const { return sceneArt_; }  // (the scene's own background,
                                                                   // as its summary names it)
    const std::vector<int16_t>& inventory() const { return itemOrder_; }
#ifdef KROL_ENGINE_QUERY
    uint64_t stateNumber() const;
    uint32_t flagsSetCount() const;
#endif
    // The numbers of the flags that are set, counted from the first flag.
#ifdef KROL_ENGINE_QUERY
    std::vector<uint16_t> flagsSet() const;
#endif
    // The items that something waiting in this scene wants in the player's hand.
#ifdef KROL_ENGINE_QUERY
    std::vector<int16_t> wantedInHand() const;
#endif

    // ── for action records ──────────────────────────────────────────────
    Resources& resources() { return resources_; }
    std::mt19937& random() override { return random_; }
    void log(const std::string& line) override;
    uint32_t flagValue(uint32_t index) override;
    bool itemHeld(uint32_t index) override { return hasItem(int16_t(index)); }
    uint32_t difficulty() override { return difficulty_; }

    void changeScene(const SceneChange& to);
    // (Game 14) The main-rendering word (the frame is shown only while it is set; see render)
    // is also the one every change of scene writes as its sound word is not 1, and a few puzzles set as they end; while
    // it is 0 the rotating lock's, the ripped letter's, the maze chase's and the grid keypad's sounds are not played.
    bool mainRendering() const { return mainRendering_; }
    // (Games 1 to 12) whether only the records' own words
    // turn the main-rendering word on and off: a record's start (see startsMainRendering), the words a record's change
    // carries (SceneChange::rendering), the conversations, the puzzles' ends and the pops; a record drawing does not.
    // Game V01 and the later engines keep Krolmeister's rule that drawing turns it on (see render).
    bool rendersByRecordWords() const {
        return has(Feature::rendersByRecordWords);
    }
    // (Games 3 to 15) the frame's clock: its wait ended, the clock
    // closing at its next step (a clock puzzle's end, the clock record's mode 3); switched off or on (modes 3 to 6).
    void endClockWait();
    void setClockOff(bool off);
    // (Games 1 to 9 only) The same as rendersByRecordWords.
    bool rendersByRecordWordsKeepScreen() const { return has(Feature::rendersByRecordWordsKeepScreen); }
    // For tests: the main scene goes to the one given, whatever change was under way (a scene that keeps asking for
    // itself, jumped to off its own stream, would otherwise keep a jump out).
    void jumpTo(const SceneChange& to) {
        next_ = to;
        loading_ = true;
    }
    // Scenes on named streams. Games 17 and 18, as they run them (game 17's stream manager is game 18's):
    // every stream runs a scene of its own side by side (see ParallelStream below). Before them, a side stream ran over
    // the main one, one at a time.
    // (blocks: the stream setting that keeps clicks from the streams after it, the main one's included.)
    void beginStream(const std::string& stream, const std::string& scene, uint32_t frame, bool blocks = false);
    // (The begin record's eight setting bytes: games 17 and 18 read them all, see beginParallelStream.)
    void beginStream(const std::string& stream, const std::string& scene, uint32_t frame, const std::array<uint8_t, 8>& settings) {
        if (streamsSideBySide()) beginParallelStream(stream, scene, frame, settings);
        else beginStream(stream, scene, frame, settings[1] != 0);
    }
    // (Games 17 and 18: every stream runs its own scene beside the others, each frame; see ParallelStream.)
    bool streamsSideBySide() const { return has(Feature::streamsSideBySide); }
    // (Game 17, as it ends a puzzle: the change is handed to the stream's scene at once, so that later ones
    // are dropped, and is made only once the channel's sound, begun with it, has played and gone silent; a channel of
    // -1, or one not playing, is a plain change.)
    void changeSceneAfterSound(const SceneChange& to, int channel);
    void endStream(const std::string& stream);
    void changeSceneOn(const std::string& stream, const SceneChange& to);
    void watchMainStream(int16_t flag, uint8_t value) { mainWatches_.push_back({flag, value}); }
    // (Game 18: the scene a stream shows now, by its name ("MainStream" for the main one); kNoScene if none.)
    uint16_t streamScene(const std::string& name);
    // A channel's sound brought down to silence over a time (as the original: a step every 50 ms, from the volume it
    // has when the fade begins; the fade is the channel's, going on from scene to scene).
    void fadeOutChannel(int channel, uint32_t ms);
    // A scene named rather than numbered ("CUR_TrapA_ANIM"; "s3319" is scene 3319): the number it is known by here.
    uint16_t sceneNumberFor(const std::string& name);

    // (Game 17) Named collections, as in the original: global, kept with a saved game. Each holds items of one kind
    // (0 numbers, 1 names, 2 yes-or-nos; numbers kept by their exact bits) and keeps at most so many, the latest.
    struct Collection {
        uint8_t kind = 0;
        uint32_t most = 0x7FFFFFFF;
        std::vector<std::string> items;
    };
    Collection* collection(const std::string& name) {
        const auto found = collections_.find(name);
        return found == collections_.end() ? nullptr : &found->second;
    }
    void makeCollection(const std::string& name, uint8_t kind, uint32_t most, bool replace) {
        if (!replace && collections_.count(name) != 0) return;
        collections_[name] = Collection{kind, most, {}};
    }
    void deleteCollection(const std::string& name) { collections_.erase(name); }
    // (Game 17) The cell phone's book, as the original keeps it: entries in the order added, each a contact, the
    // number shown while its flag is clear, the scene a call to it runs and that flag (65535: none). An entry under a
    // contact already there is not added again; either way the entry's line shows anew. Kept with the saved game.
    struct PhoneBookLine {
        std::string contact, number, scene;
        uint16_t flag = 0xFFFF;
    };
    void addPhoneEntry(const PhoneBookLine& entry);
    std::vector<PhoneBookLine> phoneBook() const;
    // The phone's lines in its dialog, made again from the book (after a saved game is put back).
    void showPhoneBook();
    // (Game 17) The panel the phone's book is shown in, as the engine makes its lines (see showPhoneBook).
    static const char* phoneDialogName() { return "CellPhoneDialog"; }
    // A collection a record of the scene deletes when the record goes, as the scene is left for another.
    void deleteWithScene(const std::string& name) { collectionsOfScene_.insert(name); }
    void pushScene();
    // (For the test tools: the scene a way back would lead to now. An item's close-up comes first.)
    uint16_t pushedSceneNumber() const { return viewedItem_ >= 0 || viewReturn_.scene != kNoScene ? viewReturn_.scene : pushedScene_.scene; }
    // (For tests: the side streams running, bottom first.)
    std::string streamsText() const {
        std::string out;
        // (Games 17 and 18: every stream in the list's order, with its scene and depth.)
        for (const auto& s : parallelStreams_) {
            if (s->ended) continue;
            const SceneChange& at = s->main ? current_ : s->loading ? s->next : s->current;
            out += (out.empty() ? "" : ", ") + s->name + " " + std::to_string(at.scene) + " @" + std::to_string(s->depth);
        }
        for (const SideStream& s : streams_) out += (out.empty() ? "" : ", ") + s.name;
        return out;
    }
    // (Before game 17) While a scene runs on a stream over the main one, the main stream's scene the game goes back
    // to once the streams end; kNoScene on the main stream, and always in games 17 and 18, whose main scene is the
    // working one between frames.
    uint16_t streamReturnScene() const {
        if (streams_.empty()) return kNoScene;
        return streams_.front().main.scene;
    }
    // The scene kept by a push, whatever close-up of an item is open (that close-up keeps its own way back apart).
    uint16_t stackedSceneNumber() const { return pushedScene_.scene; }
    // soundWord: the word the change back carries (game 14 reads it for the main-rendering word; -1 leaves that).
    void popScene(int32_t soundWord = -1);
    // The name of a scene's file in the archive (a name the package gives it, else its number after an S).
    std::string sceneFileName(uint16_t scene) const {
        const auto named = namedScenes_.find(scene);
        return named != namedScenes_.end() ? named->second : "S" + std::to_string(scene);
    }
    // (Games 16 and 17) The scene manager's refusals of a change of scene, each with the
    // error routine's warning: a frame above 20, and a scene whose file is not in the archive. True if refused.
    bool sceneFrameRefused(uint32_t frame, uint16_t scene);
    bool sceneFileMissing(uint16_t scene);
    const SceneChange& currentScene() const { return current_; }
    bool sceneChanging() const { return loading_; }

    bool flag(int16_t label, uint8_t value) const;
    void setFlag(int16_t label, uint8_t value);
    void setFlag(const Flag& f) { setFlag(f.label, f.value); }
    bool hasItem(int16_t item) const;
    // An item into the inventory. news: lights the inventory's icon; heard: plays the boot data's sound for it even
    // when it is no news (games 10 and 11; see addItem).
    void addItem(int16_t item, bool news = true, bool heard = false);
    // Game 15: the character being played (an index into the boot file's list) and what each of
    // the others carries. A record naming character 9 means whoever is being played.
    static constexpr uint8_t kPlayingCharacter = 9;
    uint8_t playerCharacter() const { return player_; }
    // Makes another character the one played: what the one played now carries is put away and the other's is
    // taken up; a brother played for the first time takes over the other's money. Each character's flag says
    // whether they are the one being played.
    void changePlayerCharacter(uint8_t character);
    void setPlayedFlags(uint8_t character);
    // (Games 17 and 18) The player switch's look scenes, each on a stream of its own (see engine_state.cpp).
    void switchLookScenes(uint8_t from, uint8_t to);
    // Gives an item to a character (into their hand if asked, the held one going back if the record insists), or
    // takes it from them; the character being played is the game's own inventory.
    void giveItemTo(uint8_t character, int16_t item, bool toHand, bool swaps);
    void takeItemFrom(uint8_t character, int16_t item);
    // A character's amount of a resource, and setting it.
    double characterResource(uint8_t character, size_t index) const;
    // The phone a character carries (the one played: the phone in use).
    const Phone& characterPhone(uint8_t character) const {
        return character == player_ || character >= phones_.size() ? phone_ : phones_[character];
    }
    uint8_t playingCharacterIndex() const { return player_; }
    // The game's canonical number as the package names it ("12", "V01"), for the test aids.
    const std::string& gameCode() const { return gameCode_; }
    // Whether this game has the feature (see features.h).
    bool has(Feature f) const { return features_.has(f); }
    // This game's number for the layout selector (see features.h).
    int layout(Layout l) const { return features_.layout(l); }
    // This game's value for a form layout, of its form type F (see features.h).
    template <class F>
    F form(Layout l) const { return features_.form<F>(l); }
    // The font the text box writes in as it begins (game V01: the TBOX chunk's word; the
    // others the font their text box settings name).
    size_t textFont() const;
    // (Game V01 and game 1: a scene's places and drawings are given in the scene's space,
    // the film's picture at the size it is drawn (a film the summary marks half-size drawn doubled), of which the view
    // shows a window; this is the window's top in that space, 0 for every other engine. Game 1's map, drawn over the
    // view from its own places, takes none.)
    bool filmWindow() const { return has(Feature::filmWindow); }
    // (Game V01 and games 1 and 3 to 5: the pointer turns the view by the strips around it, see turnWay.)
    bool turnsByStrips() const { return filmWindow() || has(Feature::turningStripsByShape); }
    int32_t sceneScroll() const { return filmWindow() && !mapOpen_ ? filmWindow_.top : 0; }
    // (Games 1 and 2, game V01, whose originals move the view by the arrow keys: the ways it can move now, as bits
    // (1 left, 2 right, 4 up, 8 down; 0 for every other engine), and one step that way (1 left, 2 right, 3 up, 4 down),
    // for a touch client's own controls (DD-045; see Engine::scrollWays).)
    int scrollWays() const;
    void scrollView(int way);
    // (Game V01) the time of day the clock's step keeps: 0 day, 1 night, 2 between (see engine_state.cpp).
    int timeOfDay() const;
    // (Game V01's palette records, 20 and 21.) Puts entries [first, first + count) of the
    // current scene's palette of that index (its summary's list) into the palette in force.
    void applyScenePalette(uint16_t index, uint16_t first, uint16_t count);
    // The palette index of the scene: the current one, and the one the next scene load takes.
    void setPaletteIndex(uint16_t index, bool now) {
        if (now) paletteIndex_ = index;
        nextPaletteIndex_ = index;
    }
    // (Game V01.) Puts a whole palette in force (the lightning's flash and its end) and has
    // the scene's picture drawn again through it.
    void setPaletteInForce(const Palette& palette);
    // (Game V01: a palette change of way 1.) The next frame shows the whole screen in the
    // boot summary's color entry (its word at 442) as the palette in force has it now, and nothing else.
    void blankScreen();
    // (Game V01's 152.) The sound on a channel is panned by the view's frame against an anchor frame, at once and at
    // each frame change after (see stepAnchoredPans); a sound started there later is centered.
    void anchorSoundPan(int channel, uint16_t anchorFrame);
    // (Games 3 to 15; see engine_state.cpp, "positional sound".) The sound just started on
    // a channel is placed in space as its play mode and block say (3: at the position; 0x300: turning round the axis),
    // or played flat (every other mode).
    void placeSound3D(int channel, const SoundPlace3D& place);
    // (Games 3 to 7) A channel's sound unloaded (-1: every channel's): it no longer counts as
    // a 3-D channel for the listener's turn. Loading another sound there does the same.
    void unloadSound3D(int channel);
    // (Game V01, as its sound library plays it.) Plays a sound whose description's two volumes
    // differ: the first is the left side's and the second the right side's (see engine_state.cpp).
    void playSoundSides(const std::string& name, int channel, uint32_t loops, uint16_t left, uint16_t right);
    // Whether a character carries an item, in the inventory or in hand.
    bool characterHasItem(uint8_t character, int16_t item) const;
    void setCharacterResource(uint8_t character, size_t index, double value);
    void removeItem(int16_t item);
    int16_t heldItem() const { return heldItem_; }
    int16_t viewedItem() const { return viewedItem_; }  // the item whose close-up is up, or -1
    // Puts an item in the player's hand; whatever was held goes back to the inventory.
    // (heard: whatever was held is heard going back, as addItem's.)
    void setHeldItem(int16_t item, bool heard = false);
    double value(size_t index) const;
    // How much the player has of one of the game's resources (0 if the game has no such resource).
    double resource(size_t index) const { return index < resourceValues_.size() ? resourceValues_[index] : 0.0; }
    void setResource(size_t index, double v) { if (index < resourceValues_.size()) resourceValues_[index] = v; }
    bool hasResources() const { return !resourceValues_.empty(); }
    // Gives an item one remark of its own in place of those the boot data lists for it.
    // (Game 13) The marks its random films' control leaves for every random film (stop, hold, go on), cleared at
    // every scene load.
    uint8_t& randomFilmMarks() { return randomFilmMarks_; }
    void setPhoneSceneUp(bool up) { phoneSceneUp_ = up; }  // see phoneSceneUp_
    void setItemRemark(int16_t item, const std::string& sound) { itemRemarks_[item] = sound; }
    void clearItemRemark(int16_t item) { itemRemarks_.erase(item); }
    // (Game 15) The rest of an override's sound description beside its name: the channel it is loaded into, its loop
    // count, volume and pan (see RemarkSound). From the record's own sound (command 2) or the PUIV chunk's (3).
    void setRemarkSound(int16_t key, uint16_t channel, uint32_t loops, uint16_t volume, int16_t pan) {
        remarkSounds_[key] = RemarkSound{channel, loops, volume, pan};
    }
    void setRemarkSoundFromItemSounds(int16_t key) {
        if (size_t(player_) >= itemSounds_.size()) return;
        const ItemSounds& own = itemSounds_[size_t(player_)];
        // (Game 15, as it copies the chunk's whole sound description: its channel, loop count and volume, and
        // for the pan the number that follows in the copy, which is the volume (unheard: the mixer has no pan). An item
        // remark's command 3 is in none of the game's records.)
        remarkSounds_[key] = RemarkSound{own.channel, own.loops, own.volume, int16_t(own.volume)};
    }
    // (Games 10 and 11) An item's enabling, as the item-enable record sets it: whether it is
    // disabled, and the word that makes a disabled item speak when clicked (1). Both nothing when a game begins. Kept
    // among the kept texts, so with the saved game, as game 10's saved game keeps both arrays.
    void setItemEnable(int16_t item, bool disabled, int16_t speaks) {
        keptText("item enable " + std::to_string(item)) = std::string(disabled ? "1 " : "0 ") + std::to_string(speaks);
    }
    bool itemDisabled(int16_t item) const { return keptTextOf("item enable " + std::to_string(item)).rfind("1 ", 0) == 0; }
    int16_t itemSpeaks(int16_t item) const {
        const std::string kept = keptTextOf("item enable " + std::to_string(item));
        int32_t n = 0;
        const bool minus = kept.size() > 2 && kept[2] == '-';
        for (size_t i = minus ? 3 : 2; i < kept.size() && kept[i] >= '0' && kept[i] <= '9'; ++i) n = n * 10 + (kept[i] - '0');
        return int16_t(minus ? -n : n);
    }
    // (Game 15) An item remark is kept per character and item, under this key among the item remarks.
    static int16_t itemRemarkKey(uint8_t character, uint16_t item) { return int16_t(int32_t(character) * 256 + (item & 0xFF)); }
    // The sound named in the summary of the scene last entered. (Game 15's item remark command 3 does not take it:
    // it takes the PUIV chunk of the character played; see playedItemSoundsName.)
    const std::string& currentSceneSound() const { return sceneSoundName_; }
    // (Game 15) The name the PUIV chunk of the character played gives (the chunk last read, at the last switch).
    std::string playedItemSoundsName() const {
        return size_t(player_) < itemSounds_.size() ? itemSounds_[size_t(player_)].name : std::string();
    }
    // Goes to an item's close-up scene, to come back from after. (Game 10's record 126 with its word 0: the item is
    // not kept as the one being viewed, so nothing gives it back.)
    void viewItem(int16_t item, bool keep = true);
    // (Games 17 and 18) An item opened by its entry's keep word, from the inventory or a view-item record; see
    // Engine::openItemByKeep. Returns false when the item is not opened so.
    bool openItemByKeep(int16_t item);
    // (Games 17 and 18) A stream let go: an item looked at on it comes back; see Engine::openItemByKeep.
    void itemStreamEnded(const std::string& stream);
    // (Games 17 and 18) Where the stream an item was opened on is kept, among the kept texts (so in a saved game).
    static std::string itemStreamKey(int16_t item) { return "item stream " + std::to_string(item); }
    void setValue(size_t index, double v);
    // (Game 16) the values of the table written so far, by number.
    const std::set<size_t>& writtenValues() const { return writtenValues_; }
    // (Game 16) the values bound to the panels' controls entered in the table, as the table's binding re-send does
    // after a saved game's load and at a look's change (see value).
    void enterBoundValues();
    // (Game 14) the matching game's five-row table of the player's own scores, kept for the whole game and in the
    // saved game, cleared at a new game: each row a name and a score, best first, 0 for an empty row.
    using ScoreRow = std::pair<std::string, int32_t>;
    std::array<ScoreRow, 5>& matchScores() { return matchScores_; }
    uint16_t difficultyLevel() const { return difficulty_; }
    void setDifficulty(uint16_t d) { difficulty_ = d; }
    // (Games 2 to 5: one timer, whatever timer a record or a condition names.)
    Timer& timer(size_t index) { return timers_[has(Feature::oneTimer) ? 0 : index % timers_.size()]; }
    // Asks for a fade of part of the picture (the whole view if the area is empty). Kind 1 fades to black
    // at once. Kinds 2 and 3 play at the next change of scene: 2 from the scene being left to the one
    // entered, 3 from it to black and then on to the scene entered. One already asked for, or under way,
    // is left alone.
    // steps > 0 (games 2 to 9): the fade drawn in that many whole steps, fadeMs / steps apart, not as a glide.
    void startEffect(uint8_t kind, uint32_t fadeMs, uint32_t holdMs, const Rect& area, uint8_t steps = 0);
    // (Game 16) Arms the game's one fade with an opaque color (red, green, blue) and a time to rest on it, for the
    // next change of scene; false, and nothing done, while a fade is armed or under way.
    bool armColorFade(uint8_t red, uint8_t green, uint8_t blue, uint32_t holdMs);
    void tickTimers(uint32_t deltaMs);
    // Where the pointer is in the viewport, if it is there.
    bool pointerInView(int32_t& x, int32_t& y) const { return pointerInViewport(x, y); }
    // The pointer's picture as it is drawn now (the current shape's, placed by its hot spot), in the view's
    // coordinates; false when there is no shape to draw.
    bool pointerPictureInView(Rect& at) const;
    // The middle of that picture (its left plus half its width less one, halves cut, likewise down), as game 10's
    // puzzles center what they hold on it; the pointer's point when there is no shape.
    void pointerPictureMiddle(int32_t& x, int32_t& y) const;
    // Passes a control record's command to the scene's random movie, if it has one.
    void controlRandomMovies(int command);
    // Shows the scene through another film of the same place (from its first frame, the vertical offset kept).
    void changeSceneVideo(const std::string& video);
    // Stops, holds or lets go on the film of that name; false if no record of the scene plays it.
    bool controlMovieByName(const std::string& name, int command);
    // Whether a film record of this name has begun and is not done.
    bool filmRecordRunning(const std::string& name) const;
    // (Game 15) The film a control record's 2 makes when no film of that name runs: kept by the films' manager, not
    // the record, so it outlives the record and its scene (see LooseFilm). False if the film could not be made.
    bool startLooseFilm(const std::string& name);
    // (Game 15) A film record of play style 2 torn down with its scene leaves its film with the films' manager, on the
    // frame it was on (held or playing, its sound going on as it was), with the volume and track word of the record.
    void keepLooseFilm(const std::string& name, std::unique_ptr<Video> video, std::shared_ptr<const Sound> sound,
                         uint32_t frame, bool held, int atEnd, uint32_t volume, int32_t word);
    // (Game 15) The films' manager drops its films: at a change of the character played and at the game's reset.
    void dropLooseFilms();
    // (Game 15) The frame the films' manager's film of this name is on, playing or held (paused says which); -1 when it
    // holds none of the name (a film record beginning then plays from its own start frame).
    int64_t looseFrame(const std::string& name, bool& paused) const;
    void setFilmVolume(const std::string& name, uint8_t volume);
    // The camera's viewfinder (game 14): opened from its album with the camera item; a click in the view
    // takes a picture of what is inside it and goes back to the album. The roll is the phone's pictures.
    void openCamera(int16_t item);
    bool cameraOpen() const { return cameraOpen_; }
    void deleteCameraPicture(size_t index);
    // A part of the screen the game keeps as a picture of its own name (games 9 to 15's screen files, which the
    // originals write beside the game for the player to keep). Kept here, the latest under each name, and made a
    // file under the player's choice of pictures (AwardBook). A record of this kind named "Award" (the award screens)
    // also records the award (recordAwardScene). False when the area is refused and the record tries again (games 9
    // to 12: an area past the screen's right or bottom edge).
    bool keepScreenPicture(const std::string& name, const Rect& area);
    // The form of those files, as keepScreenPicture writes the original's: "JPEG" (games 13 to 15), "BMP" (games 6 to
    // 12, of which games 9 to 12 write them), "" for the games that write none.
    std::string awardOriginalFormName() const;
    // (Games 9 to 16) The scene shown is an award screen, its screen-picture record named "Award": the award is
    // recorded in the title's book under the scene's number, named by the scene's picture, with the picture taken
    // where the original writes one (games 9 to 15).
    void recordAwardScene(const Surface* picture = nullptr, const std::string& pictureName = "",
                          AwardOriginalForm form = AwardOriginalForm::Jpeg);
    // The title's book of awards (awards.h): its folder is the save store's (setSaveStore); the platform sets the
    // player's choice of pictures and keeps the pictures it hands over.
    AwardBook& awards() { return awards_; }
    const AwardBook& awards() const { return awards_; }
    // How many frames have been drawn (render) since the engine was made: a record that waits for a frame drawn
    // (game 14's screen file) compares it.
    uint64_t framesDrawn() const { return framesDrawn_; }
    std::shared_ptr<const Surface> keptScreenPicture(const std::string& name) const {
        auto it = keptPictures_.find(lowerAscii(name));
        return it == keptPictures_.end() ? nullptr : it->second;
    }
    // The clip a record of this scene is showing now, if any.
    bool clipShowing(std::string& name, uint32_t& frame, Rect& area) const;
    uint32_t sceneCount(uint16_t scene) const;
    // For tests only: makes a scene count as entered that many times.
    void setSceneCount(uint16_t scene, uint32_t times) { sceneCounts_[scene] = times; }
    // For tests only: whether a record (by its scene and its place among that scene's records) has had
    // its conditions met, and so been run, since forgetRan() was last called.
    // For tests only: flags to set as the next scene is entered, after its own flags are cleared and
    // before any of its records runs.
    void setEntryFlags(std::vector<std::pair<int16_t, uint8_t>> flags) { entryFlags_ = std::move(flags); }
    bool recordRan(uint16_t scene, uint16_t index) const { return ran_.count((uint32_t(scene) << 16) | index) != 0; }
    void forgetRan() {
        ran_.clear();
        flagSetBy_.clear();
        itemChangedBy_.clear();
        clickTaker_ = kNoRecord;
        sceneChangers_.clear();
        flagSetters_.clear();
    }
    // For tests only: which record last set a flag, last gave or took an item, or took the last click,
    // as its scene times 65536 plus its place among the scene's records; kNoRecord if it was no record
    // (or nothing has, since forgetRan()).
    static constexpr uint32_t kNoRecord = 0xffffffffu;
    uint32_t flagSetBy(int16_t label) const {
        const auto found = flagSetBy_.find(flagIndex(label));
        return found == flagSetBy_.end() ? kNoRecord : found->second;
    }
    uint32_t itemChangedBy(int16_t item) const {
        const auto found = itemChangedBy_.find(item);
        return found == itemChangedBy_.end() ? kNoRecord : found->second;
    }
    uint32_t clickTaker() const { return clickTaker_; }
    // For tests only: the records that asked for each change of scene, in order (kNoRecord: not a record);
    // and every setting of a flag by a record, as (flag's number from 0, value, record).
    const std::vector<uint32_t>& sceneChangers() const { return sceneChangers_; }
    struct FlagSetting {
        int32_t index;
        uint8_t value;
        uint32_t by;
    };
    const std::vector<FlagSetting>& flagSetters() const { return flagSetters_; }
    // Where a flag's number is kept in the store: the index flagSetters gives.
    int32_t flagIndex(int32_t label) const;
    size_t ownFlagCount() const;
    // (Games 1 to 18: a flag numbered 0 to 999 is a word of its own, never the one 1000
    // higher. Games 17 and 18 send it to the game's whole table; games 3 to 16 index the flag table from the number,
    // flag 1000 its first word, so a lower number falls on memory before the table, which no flag shares; games 1 and 2
    // number theirs from 0 and their data holds none of 1000 or more. Games V01, 1 and 2 (whose flags are its
    // table of 120 at their own numbers) keep them from the store's start as they always did, so
    // their saved games stand.)
    bool lowFlagsApart() const { return has(Feature::lowFlagsApart); }
    // For tests only: the conversation that has the floor now, numbered the same way; kNoRecord if none.
#ifdef KROL_ENGINE_QUERY
    uint32_t talker() const;
#endif
    uint32_t sceneTimeMs() const { return sceneTimeMs_; }
    uint32_t totalTimeMs() const { return totalTimeMs_; }
    // Whether a record's step is handed no ticks now, its tick mark left where it is (see engine.cpp).
    bool recordTicksHeld() const;
    // (A game with days, as game 14, does not wrap its clock at midnight: staying up late counts on.)
    uint32_t playerMinutes() const { return boot_.endOfDayFlag != kNoFlag ? playerMinutes_ : playerMinutes_ % (24 * 60); }
    // The whole days the player clock has run past midnight since the new game.
    uint32_t playerDays() const { return playerMinutes_ / (24 * 60); }
    // A game with days: the player is sent to bed (a record wrote the day's value); see tickDay.
    void askSleep() { sleepAsked_ = true; }
    // The first of the 31 flags cleared on every change of scene: 0 (labels 1000 to 1030), or 10 (1010 to 1040) from
    // game 12 on and in the games with days.
    // (From game 15 on, always the tenth: game 15 has no days, yet its scenes' own flags begin there.)
    // (Game 11 clears 1000 to 1030, games 12, 13 and 14 1010 to 1040.)
    int16_t sceneFlagFirst() const { return has(Feature::sceneFlagsFromTenth) || boot_.endOfDayFlag != kNoFlag ? 10 : 0; }
    // How many flags from there each scene has of its own, cleared on every change of scene: 51 from game 15 on
    // (game 15's puzzles keep marks as high as the scene's sixtieth flag), 31 before.
    // (Game 18 keeps 1010 to 1059 with the scene and 1060 with the whole game: 50 there.)
    int16_t sceneFlagCount() const { return int16_t(layout(Layout::sceneFlagCount)); }
    // The labels of the flags a scene has of its own, reset as it is entered (games 1 and 2 their own sets, the later
    // engines the range above).
    std::vector<int16_t> sceneOwnFlags() const;
    void setPlayerMinutes(uint32_t minutes) { playerMinutes_ = minutes; }
    // The player's clock with its days: minutes since the first midnight.
    uint32_t playerMinutesInAll() const { return playerMinutes_; }
    bool isDaytime() const;
    // The name of the mechanic that runs a record type in this game, from the
    // package (DD-013). Empty if the package does not name it.
    std::string mechanicName(uint8_t type) const;
    // The sizes this game's records are read in (the package's `record_units`; the later engines' when absent).
    const RecordUnits& recordUnits() const { return recordUnits_; }
    // The value every event flag holds as a game begins, which is its clear value: 1 in the games whose records are
    // read in the small sizes (their flags hold 1 clear and 2 set), 0 in the rest.
    uint8_t flagClearValue() const { return recordUnits_.smallSizes() ? 1 : 0; }
    // (Games 1 to 9) The pointer a record type's place shows, by the package's `record_pointers`: a shape of the
    // game's pointer table, or -1 when the package names none for the type.
    int32_t recordPointer(uint8_t type) const { return recordPointers_[type]; }
    // Whether the package calls a mechanic a puzzle, and where its record keeps
    // the outcomes for solving it and for leaving it (-1 where the package does not say).
    struct PuzzleInfo {
        int32_t solvedAt = -1, exitAt = -1;
    };
    const PuzzleInfo* puzzleInfo(const std::string& mechanic) const;
    // The scene the player was in before this one.
    const SceneChange& previousScene() const { return previous_; }
    // The package's reply logic, or nullptr if it has none.
    ExeLogic* programLogic() { return programLogic_.get(); }
    // Game 16's interface panels (game 16 on), and the typefaces their text is set in, which
    // the platform hands over as for the Lua games (wantsTypefaces says whether this game asks for them). Game V01
    // asks for them too: its launcher's dialog is drawn in them (renderLauncher).
    bool wantsTypefaces() const { return has(Feature::wantsTypefaces); }
    // The panels' typefaces (games 16 to 18), for a Typefaces::Narrow scope.
    const Typefaces& panelTypefaces() const { return typefaces_; }
    void setFont(const std::string& kind, Bytes file);
    ndui::Panels& panels() { return panels_; }
    // An action on the panels as a record sends it: show (1), hide (2), enable (8), disable (9) and the rest.
    void panelCommand(uint32_t type, const std::string& victim, const std::string& text, double value);
    // A record that answers actions the panels send to a name of the engine's ("Engine_WolfCommand"), as the
    // original's records register themselves; and what is to be done when the scene is left (the record's
    // undoing of what it did to the panels). Both go with the scene.
    using PanelHandler = std::function<void(const ndui::Action&, const std::string& sender)>;
    void handlePanelActions(const std::string& name, PanelHandler handler) { panelHandlers_[name] = std::move(handler); }
    void onSceneLeft(std::function<void()> undo) { sceneUndos_.push_back(std::move(undo)); }
    // A point of the panels' screen as a record's test point gives it (in the game's picture): for tests that tap a
    // control a record made.
    void panelPointToGame(int32_t& x, int32_t& y) const;
    // Lists of film names kept by name between records (game 16's wolf commands, handed to the
    // film of the wolf, or to the maze): one record leaves a list, another takes it, which removes it.
    void leaveList(const std::string& name, std::vector<std::string> list) { filmLists_[name] = std::move(list); }
    // (Clips added to the list left under a name, after any not yet taken.)
    void addToList(const std::string& name, const std::vector<std::string>& list) {
        std::vector<std::string>& to = filmLists_[name];
        to.insert(to.end(), list.begin(), list.end());
    }
    // (Games 17 and 18) Whether a name is the key of one of the saved game's parts, under which the movie command
    // record keeps no command. (The five savable parts' keys, the same five in both, matched case for case.)
    static bool savedPartKey(const std::string& name) {
        return name == "SceneStack" || name == "Timers" || name == "PlayerChar" || name == "VarTable" || name == "UIManager";
    }
    // (Games 17 and 18) The list left under a name thrown away, if there is one.
    void dropList(const std::string& name) { filmLists_.erase(name); }
    bool takeList(const std::string& name, std::vector<std::string>& out) {
        const auto found = filmLists_.find(name);
        if (found == filmLists_.end()) return false;
        out = std::move(found->second);
        filmLists_.erase(found);
        return true;
    }
    // A text set in one of the game's typefaces by number (game 16), in white, broken to a width, as a picture
    // with see-through ground.
    // (alignX: -1 left, 0 centered, 1 right.)
    // (heavier: the font's weight with 300 more, as the interface library's second entry of each font has it; color:
    // the game's text color of that number, -1 for white.)
    Surface typesetText(const std::string& text, uint32_t font, int32_t width, int alignX = 0, bool heavier = false, int32_t color = -1);
    // A text set in one of the interface's fonts by name (game 16), in a color (0xAARRGGBB), centered down in a box
    // of the given size and aligned across (-1 left, 0 middle, 1 right), as a picture with see-through ground.
    Surface typesetNamed(const std::string& text, const std::string& font, int32_t width, int32_t height, int alignX, uint32_t argb);
    // Text a mechanic shows that the original keeps in its program, read from the package's
    // copy of that program. "" if the package has no program or does not place the text.
    std::string programText(const std::string& mechanic, const std::string& name) const {
        return programLogic_ ? programLogic_->text(mechanic, name) : "";
    }
    // Text the original keeps in a program whose code is scrambled, placed by the packager by its place in the
    // program's data (the manifest's "program_texts"). "" if the package does not place it.
    std::string placedText(const std::string& group, const std::string& name);
    // (Game 6) The game-wide autotext surface a picture's name stands for (the original's names, from the package), as
    // the autotext panels last wrote it (kept texts "autotext surface N"); null for any other name or a surface not
    // yet made. See TextPanel.
    std::shared_ptr<const Surface> autotextPicture(const std::string& name);
    // (Game 7) Where the last line written on the autotext surface a picture's name stands for
    // begins, down from the surface's top: the writer's line position after its latest writing; -1 for a surface not
    // yet written or a name that is none.
    int32_t autotextTextHeight(const std::string& name);
    // (Game 9) Where each of the texts given (a list page's entries, in the page's order) lies on autotext surface
    // index as the writer sets them down: from the x and line where the entry begins (its top 0 on the first line), to
    // the furthest x its lines reach and the line where the writer stands as it ends. See TextScroll.
    std::vector<Rect> autotextEntryRects(int index, const std::vector<std::string>& texts);
    // (Games 8 and 9) A list page's lines as its writer sets them down with entry marks: each line's words, the mark
    // drawn at its head (-1 none) and where in the words the run of lines it belongs to begins. Empty when the words
    // hold no mark the game has.
    struct MarkedLine {
        std::string words;
        int mark = -1;
        size_t from = 0;
    };
    std::vector<MarkedLine> markedLines(size_t font, const std::string& words, int32_t width) const;
    // A form of the original's (as its own formatting writes it) filled in: each number place ("%d", or with a width,
    // "%02d") takes the next number, each "%s" the next text, "%%" is a percent sign; anything else stays as it is.
    static std::string fillForm(const std::string& form, std::initializer_list<uint32_t> numbers,
                                std::initializer_list<std::string> words);
    // The same with the numbers and texts in lists, a number written signed (as the original's "%d" writes an int).
    static std::string fillFormList(const std::string& form, const std::vector<int64_t>& numbers,
                                    const std::vector<std::string>& words);
    // A line from the game's text tables, or "" if the key is unknown: the autotext, as every reader other
    // than the conversations asks it. (Games 8 to 14: the autotext and the conversation
    // texts are two tables, and this asks the autotext alone. Games 15 to 18: one table, the conversation texts
    // added first, so a key in both gives the conversation's form. The other games: one table, the autotext first.)
    std::string text(const std::string& key) const;
    // (Games 8 to 14) The line a conversation shows, its line, its replies and the original's
    // reply lists: the conversation texts alone (game 14: then the autotext); in the other games as text().
    std::string conversationText(const std::string& key) const;
    // (Games 12 to 14) The words of the sound record with several names and of the timers' alarm
    // sounds (game 14 also the joined sounds' parts and the hangman's word): the autotext, then the conversation
    // texts; in the other games as text().
    std::string spokenText(const std::string& key) const;
    // Whether the game's text tables hold the key, its case aside (games 8 to 14: the autotext).
    bool hasText(const std::string& key) const;
    // Adds a text file's texts to the autotext (to the conversation texts with `conversation`), a key there kept.
    void addTexts(const std::string& file, bool conversation = false);
    // (Games 8 to 14) Whether the autotext and the conversation texts are kept apart, as the originals keep them.
    bool textTablesApart() const { return has(Feature::textTablesApart); }
    // (Games 16 and 17) The count of pointer kinds the pointer setter takes, before the items'.
    static constexpr int32_t kPointerKindsBeforeItems = 45;
    bool previousRecordRan() const { return previousRecordRan_; }
    bool typeRanThisScene(uint8_t type) const { return typesRun_[type]; }

    // Sounds. A name of "NO SOUND" is ignored.
    void playSound(const std::string& name, int channel, uint32_t loops, uint32_t volume);
    // (Games 3 to 18) The loops a sound layer's play keeps (see engine_state.cpp).
    uint32_t bufferLoops(uint32_t loops) const;
    // (Games 3 to 18) Sets the mixer's law to the engine family's sound layer volume; false for other engines.
    bool setBufferLaw();
    // (Games 3 to 18) A film's own sound track's Bink volume word (see engine_state.cpp): for a film record as it is
    // read, from its volume byte when it has one (`given`); for the film volume record's byte (filmVolumeWord). -1 for
    // other engines (the track keeps the channel's volume).
    int32_t filmTrackWord(uint8_t volume, bool given) const;
    int32_t filmVolumeWord(uint8_t volume) const;
    // Plays a film's track on its channel at the volume (other engines) or the word, and logs its volume.
    void playFilmTrack(int channel, std::shared_ptr<const Sound> sound, uint32_t volume, int32_t word);
    // Sets a playing film track's volume (other engines) or word again.
    void setFilmTrack(int channel, uint32_t volume, int32_t word);
    // (Games 13 and 14) A puzzle's own film's track, played as the puzzle plays the film (see engine_state.cpp);
    // leaving the scene stops it.
    void playPuzzleFilmTrack(const std::string& film);
    void stopSound(int channel) { mixer_.stop(channel); }
    // (Game 15) A stop-sound record naming channel 17 lets go of its loaded sound.
    void releaseRemark() { lastRemark_.clear(); }
    bool soundPlaying(int channel) const { return mixer_.playing(channel); }
    // Plays again on a channel the sound last begun there, at its volume, loading nothing; none begun there: nothing.
    void replayChannel(int channel) {
        const auto last = channelSound_.find(channel);
        if (last == channelSound_.end()) return;
        const auto volume = channelVolume_.find(channel);
        playSound(last->second, channel, 1, volume == channelVolume_.end() ? 100 : volume->second);
    }

    void setMainRendering(bool on) { mainRendering_ = on; }
    // What a piece of text is, told apart in one way for every game and mechanic (DD-016):
    // the words of something said aloud (closed captioning; the player may turn it off), a
    // line of a conversation the player takes part in, or a notice that is only ever text.
    enum class TextKind { Spoken, Conversation, Notice };
    // Text in the text area. Lasting text stays until replaced. Spoken text is dropped when
    // the player has closed captioning off.
    // (uncaptioned: spoken words the game writes whatever the captioning setting, as games 13 to 15 write a sound
    // record's words in the tall bar.)
    void showText(TextKind kind, const std::string& text, bool lasting = false, bool uncaptioned = false);
    void showSpoken(const std::string& text) { showText(TextKind::Spoken, text); }
    // Where words are written: by their length (two lines or fewer in the bar's strip, more in the pop-up box), or
    // always in the one or the other. (Game 14's joined sounds name it; showText goes back to by length.)
    // (TallBar: games 12's and 13's task bar raised, its words in the bar's own area; see renderText.)
    // (Framed: game 10's framed text box, its words on a surface of their own at the bar's caption place.)
    enum class CaptionPlace { ByLength, Box, Strip, TallBar, Framed };
    // Moves the words now up to a given place (a text record's own choice of place).
    void placeCaption(const std::string& text, CaptionPlace place) {
        if (!caption_.empty() && caption_ == text) captionPlace_ = place;
    }
    // (Game 10) Whether the framed text box's words are up: the bar is then in its raised state, its buttons showing
    // only their resting look and taking no hover or click.
    bool framedBoxUp() const {
        return captionPlace_ == CaptionPlace::Framed && !caption_.empty() && boot_.framedWidth > 0 && boot_.framedHeight > 0;
    }
    void showSpokenIn(const std::string& text, CaptionPlace place) {
        showText(TextKind::Spoken, text);
        captionPlace_ = place;
    }
    // Words said by the sound on a channel: they stay up while it plays, then for their usual time.
    void showSpokenOn(const std::string& text, int channel) {
        showText(TextKind::Spoken, text);
        if (!caption_.empty() && caption_ == text) captionChannel_ = channel;
    }
    // The same, in a given place, and (uncaptioned) whatever the captioning setting.
    void showSpokenOn(const std::string& text, int channel, CaptionPlace place, bool uncaptioned) {
        showText(TextKind::Spoken, text, false, uncaptioned);
        if (caption_.empty() || caption_ != text) return;
        captionChannel_ = channel;
        captionPlace_ = place;
    }
    // (Games 14 and 15) The words now up are written in the conversation's layout though no conversation runs (as the
    // original writes a sound record's route 1 with the speaker code -2).
    void captionInTalkLayout(const std::string& text) {
        if (!caption_.empty() && caption_ == text) captionTalkLayout_ = true;
    }
    // How many lines words take in the bar's two-line strip (as the original measures them in its text box).
    size_t captionLineCount(const std::string& text) const;
    void showCaption(const std::string& text, bool lasting = false) { showText(TextKind::Notice, text, lasting); }
    // Takes a text down again, if it is still the one showing (a record that put it up has run its time).
    void takeDownText(const std::string& text);
    // Whether the words showing are written in the pop-up text box over the bar, not in the bar's own strip (as
    // renderText lays them out).
    bool captionInTextBox() const;
    // The kind of the text showing now.
    TextKind textKind() const { return textKind_; }
    // Replies the player can pick, shown under the caption.
    void setChoices(std::vector<std::string> choices);
    // (Game 17) Every reply in the conversation box but this one disabled, as a reply is picked.
    void disableChoicesBut(int keep);
    // (Game 17) The count of open conversation records (see openConversations_).
    std::shared_ptr<int> openConversations() { return openConversations_; }
    // (Game 16) What the conversation records ask of the conversation box (see convoBoxAsks_).
    std::shared_ptr<std::vector<bool>> convoBoxAsks() { return convoBoxAsks_; }
    // The reply picked since the choices were set, or -1.
    int pickedChoice() const { return pickedChoice_; }
    // True once per tap that nothing else used; for skipping speech.
    bool takeTap();
    void draw(Drawable d) {
        // (Games 16 and 17: every puzzle's drawing is at layer 10, one entry of the render
        // list; the puzzle's own parts keep their order within it. Game 17's puzzle classes all
        // give 10 as their layer.)
        if (inPuzzleRecord_) {
            d.sub = d.z;
            d.z = 10;
        }
        d.z += drawDepth_;  // (game 18: the depth of the stream whose scene draws it)
        d.group = drawGroup_;
        drawables_.push_back(std::move(d));
    }
    // As draw, but first of its layer, before every record's drawing there (games 11's and 12's views draw their idle
    // clip so).
    void drawFirstInLayer(Drawable d) {
        draw(std::move(d));
        drawables_.back().group = 0;
    }
    // A picture that stays on screen after the record that drew it has ended: a film's last frame.
    // As on the original's screen, it stays until the scene changes; then it lasts a moment longer,
    // until the new scene's own film has a frame to show, so that films which follow one another
    // join without the still picture behind showing between them.
    void holdPicture(Drawable d) { held_.push_back(std::move(d)); heldUntilMs_ = 0; }
    void releaseHeld() { if (heldUntilMs_ != 0) held_.clear(); }
    // What a "control the interface" record asks of one of the bar's icons (1 toolbox, 2 notebook,
    // 3 phone): to open its pop-up, or to be switched off or on, everywhere or over a range of scenes.
    void controlBarIcon(uint16_t icon, uint8_t command, bool add, uint16_t first, uint16_t last, uint8_t character = kPlayingCharacter);
    void openBarIcon(uint16_t icon, uint16_t first);
    void openAskedBarIcon();
    // (Games 10 to 15) an opening a record asked, made at the next step's start (see controlBarIcon).
    struct BarOpenAsked {
        bool asked = false;
        uint16_t icon = 0;
        uint16_t first = 0;
    };
    BarOpenAsked barOpenAsked_;
    // Whether a bar icon is switched off in the scene showing.
    bool barIconOff(uint32_t icon) const;
    // Adds an entry to one of the notebook's lists (3 tasks, 4 journal): the key of its text, the
    // mark it carries, and for a task the flag that says it is done (or none).
    void addListEntry(uint16_t list, const std::string& key, uint16_t mark, int16_t flag);
    // (Game 8) Takes the first entry with the key out of a list, the ones after it moving up;
    // and gives every entry with the key the mark. A key not listed changes nothing.
    void deleteListEntry(uint16_t list, const std::string& key);
    void markListEntries(uint16_t list, const std::string& key, uint16_t mark);
    // A list's entries in the order added: each one's key and mark.
    std::vector<std::pair<std::string, uint16_t>> listEntries(uint16_t list) const;
    // The word each of a list's entries carries after its mark (the order of listEntries).
    std::vector<int16_t> listEntryWords(uint16_t list) const;
    // (game 16) An entry of the journal (under a page, whose title the journal lists) or of the task list (with
    // the flag that lets it be ticked off), as the look's prep files add them.
    void addJournalEntry(const std::string& page, const std::string& entry);
    void addTaskEntry(const std::string& key, int16_t flag);
    // The last record of the notebook's scenes: the lists are complete.
    void listsReady() { listsReady_ = true; }
    // The cell phone, and showing it.
    Phone& phone() { return phone_; }
    void openPhone() { phone_.open(*this); }
    // Builds the notebook's lists from the story so far and shows the pop-up.
    void openNotebook();
    void closeNotebook();
    // Only one conversation has the floor at a time. A conversation record asks before it starts or
    // carries on: true if another has it. It takes the floor when it begins, and gives it up when
    // it ends without leading anywhere (so that the next in the scene can follow it).
    bool conversationBusy(const Record* asking) const { return talking_ != nullptr && talking_ != asking; }
    // (Games 10 to 12) whether a conversation record has begun and not yet ended: its pop-up is up.
    bool conversationRecordRunning() const;
    void setTalking(const Record* record);
    // Keeps the game as it is now, for "Second Chance" to come back to after a fatal mistake.
    void keepSecondChance();
    // (Game 18) The game kept under a name of the game's own ("Start_Game"), and put back by that name at the next tick
    // (its second chances); kept as the second chance is, to outlast the run. Putting back a name never kept does
    // nothing.
    void saveNamed(const std::string& name);
    void loadNamed(const std::string& name);
    // The game is over: lost (the menu shows, with Second Chance) or won (the credits, then the menu).
    void gameOver(bool won);
    // The game won where it is, its own credits rolling in the scene. Game 16: nothing more to save. Game 17 (the
    // credits scroll only sets its flag at its end, the game goes on as before): only the mark
    // for the self-play tools is kept (endsGame false).
    void wonInPlace(bool endsGame = true);
    // For tests: whether the game has been won in place since it was started.
    bool wonInPlaceSeen() const { return wonInPlace_; }
    // Starts making ready the first video clip a scene plays, if it plays one.
    void prepareSceneVideo(uint16_t scene);
    // Pointer position in viewport coordinates, and whether it is inside.
    bool pointerInViewport(int32_t& x, int32_t& y) const;
    bool pointerPressed() const { return pointerDown_; }
    bool rightPressed() const { return rightDown_; }
    // Called every tick by a record that takes typed text; area is where it shows the
    // text, in viewport coordinates.
    // A record asks for the keyboard each tick it wants typing, saying where and what it takes.
    void requestKeyboard(const Rect& area, const std::string& takes);
    // A number a mechanic keeps from one use to the next while the game runs, as the
    // original engines keep such things outside the saved game. Starts at 0.
    int32_t& remembered(const std::string& what) { return remembered_[what]; }
    // Forgets every such number whose name begins so.
    void forgetRemembered(const std::string& prefix) {
        for (auto it = remembered_.begin(); it != remembered_.end();) {
            if (it->first.rfind(prefix, 0) == 0) it = remembered_.erase(it); else ++it;
        }
    }
    // Text a mechanic keeps with the saved game (game 15's answers typed into a quiz).
    std::string& keptText(const std::string& what) { return keptText_[what]; }
    // The same, only looked at: empty if none is kept under the name (none is made).
    std::string keptTextOf(const std::string& what) const {
        const auto found = keptText_.find(what);
        return found == keptText_.end() ? std::string() : found->second;
    }
    const std::map<std::string, std::string>& keptTexts() const { return keptText_; }
    void forgetText(const std::string& what) { keptText_.erase(what); }
    // (Game 6) The boot's puzzle table (TABL) the table-index records work on: whether there is one, its count N,
    // index i's current value (1 to 20; kept with the saved game) and right value, value v's source rect and
    // caption, the base sound name; and whether every index 1 to N holds its right value. See engine_state.cpp.
    bool hasPuzzleTable() const { return boot_.puzzleTable.size() >= kPuzzleTableSize; }
    int32_t puzzleTableCount() const;
    int32_t puzzleTableValue(int32_t index) const;
    void setPuzzleTableValue(int32_t index, int32_t value);
    int32_t puzzleTableRight(int32_t index) const;
    Rect puzzleTableSource(int32_t value) const;
    std::string puzzleTableCaption(int32_t value) const;
    std::string puzzleTableSoundBase() const;
    bool puzzleTableAllRight() const;
    static constexpr size_t kPuzzleTableSize = 0x4fd3;
    // Called every tick by a record that reads the arrow keys.
    void requestArrows() { arrowsRequested_ = true; }
    // Asks for typed keys without asking for a keyboard to be shown: for a record that takes a key or two
    // from a real keyboard where there is one (the space bar, the horn) and has another way without.
    void requestPlainKeys() { plainKeysRequested_ = true; }
    // Called every tick by a record whose key handler takes these codes (game 17): a typed character among them goes
    // to the record (takeKey) ahead of the cheat keys, any other goes on to them; see Engine::key.
    void requestKeyCodes(std::initializer_list<uint8_t> codes) {
        for (uint8_t c : codes) keyCodesRequested_.set(c);
    }
    // Called every tick by a record that reads the space bar.
    void requestSpace() { spaceRequested_ = true; }
    // The next arrow key pressed, if any.
    bool takeArrow(Key& key);
    // Whether an arrow key is held down now (as a game reading the keyboard's state each tick sees it).
    bool arrowHeld(Key key) const {
        switch (key) {
            case Key::Left: return arrowHeld_[0];
            case Key::Up: return arrowHeld_[1];
            case Key::Right: return arrowHeld_[2];
            case Key::Down: return arrowHeld_[3];
            default: return false;
        }
    }
    // The next typed character, or -1 if there is none.
    int takeKey();
    const Fonts& fonts() const { return fonts_; }
    // (Game 14) The rollover overlays' one pending click, shared by all of them: set by a
    // click on any rollover, cleared only when that click's scene change is made. While set, no rollover overlay of
    // any scene gives its pointer, answers the pointer coming onto it, or takes a click; nothing else clears it.
    bool rolloverClickHeld() const { return rolloverClickHeld_; }
    void holdRolloverClick(bool held) { rolloverClickHeld_ = held; }
    // Whether a record of the scene keeps the pointer hidden and the mouse still (see Record::holdsPointer).
    bool pointerHeldByRecord() const;
    bool pointerDrawnByRecord() const;  // (see Record::drawsPointer)
    bool viewHeldByRecord() const;  // (see Record::holdsView)

private:
    void loadBoot();
    // loadBoot's parts, in the order it calls them (engine_boot.cpp).
    void readFeaturesAndRecordTypes();
    void addCharacterLookChunks(std::vector<Chunk>& chunks);
    void readEffectHintsMapAndTables(const std::vector<Chunk>& chunks, const Chunk* summary);
    void readStartupScreensAndVersionBox(const std::vector<Chunk>& chunks, const Chunk* summary);
    void readPanelSummary(const Chunk* summary);
    void readSummaryStartFields(const Chunk* summary);
    void readSummaryFileNames(const Chunk* summary);
    void readViewBarAndPointerPicture(const std::vector<Chunk>& chunks, const Chunk* view);
    void readInventoryChunk(const std::vector<Chunk>& chunks, const Chunk* summary);
    void readItemSound(const std::vector<Chunk>& chunks);
    void readFrameButtonsAndClock(const std::vector<Chunk>& chunks, const Chunk* summary);
    void readPutBackSound(const std::vector<Chunk>& chunks);
    void readCalList(const std::vector<Chunk>& chunks);
    void readMusicPlaces(const std::vector<Chunk>& chunks);
    void readTaskListLook(const std::vector<Chunk>& chunks);
    void readTextBoxes(const std::vector<Chunk>& chunks, const Chunk* summary);
    void readPhoneAndCamera(const std::vector<Chunk>& chunks);
    void readSoundKindsPointersAndIcons();
    void loadFrameAndObjectPictures(const std::vector<Chunk>& chunks, const Chunk* summary);
    void loadFontsAndReplyLogic(const std::vector<Chunk>& chunks, const Chunk* summary);
    void addBootTexts();
    void loadScene();
    void runRecords();
    void handlePointer(uint32_t deltaMs);
    void render();
    void renderText();
    void renderTextBox();  // the text in the boot data's pop-up, over the bar (see renderText)
    void renderTallCaption();
    void renderConversationPage(const BootData::TextBox& box, const Surface& picture);  // (games 10 to 15)
    void renderTextSlider(const BootData::TextBox& box, const Surface& picture);         // (games 10 to 15)
    void renderInterface();
    bool handleInterface(bool released);
    // A bar button pressed, by a click on it or by the platform once pressBarButton has let the press through.
    void pressBarButtonNow(uint32_t id);
    // The items the open inventory pop-up shows, slot by slot (games 10 and 11: the chosen tab's and the slider's
    // page).
    std::vector<int16_t> inventoryShown() const;
    // (Games 1 to 9) the inventory box on the frame: engine_frame_inventory.cpp, "The early inventory box".
    struct FrameInventoryRun {
        int shutter = 2;      // the curtains: 0 opening, 1 closing, 2 at rest
        int16_t frame = 0;    // the curtains' frame, 0 shut to 6, 7 open
        uint64_t nextStepMs = 0;
        float position = 0;   // the slider's place, 0 to below 1
        float pageStep = 0;   // one page's share of it, set as the box last held anything
        int32_t sliderTop = 0;
        int drag = 0;         // 0 none, 1 pressed, 2 dragging
        int32_t dragY = 0, pressY = 0;
        int16_t hovered = -1; // the item under the pointer
        // The originals' marks that the pointer's moved place was taken this frame (its old picture to be put back on
        // the frame or in the view), and the place last taken.
        bool pointerTaken = false;
        int32_t takenX = -1, takenY = -1;
        std::array<int16_t, 4> slots{-1, -1, -1, -1};
    } frameInventoryRun_;
    bool frameInventoryShown() const;
    // (Game V01) the text box on the frame: engine_frame_text.cpp, "The text box on the frame". Its page, whether words are on it (else
    // the frame shows there), the page's row at the window's top, how far that row may go (the page's rows written,
    // less the window's), the thumb's top, its drag (0 none, 1 pressed, 2 dragging) and the row it was last taken at,
    // the mark that keeps a page step or slide from repeating for four frames, the replies' and the page marks' areas
    // (in the page, edges in) with how many of each the last writing made, the thumb's share of its travel.
    struct FrameTextRun {
        Surface page;
        Surface litPage;  // (game 2: the page in its lit font, see FrameTextBox::litFont)
        bool written = false;
        int32_t scroll = 0, range = 1, thumbTop = 0;
        int drag = 0;
        int32_t dragY = 0;
        int16_t latch = -1;
        struct Area { int32_t left = 0, top = 0, right = 0, bottom = 0; };
        std::array<Area, 40> replies{};
        std::array<Area, 10> marks{};
        int16_t replyCount = 0, markCount = 0;
        float share = 0;
        // (Game 2) whether the last frame's hover asked the page drawn again (the pointer, then or the frame before,
        // over the box), and the pointer's place at the last frame: see renderFrameTextBox.
        bool redrawAsked = false;
        int32_t lastX = -1, lastY = -1;
    } frameText_;
    // (Game V01) the scene's time as a load restored it, which the scene load that follows
    // keeps (-1: none; see engine_save.cpp).
    int64_t restoredSceneTime_ = -1;
    void resetFrameText();
    void blankFrameText();
    int32_t frameTextFullRange() const;
    void slideFrameText(int32_t hundredths);
    void pageFrameText(int way);
    bool overFrameTextThumb() const;
    // The reply (0) or page mark (1) under the pointer in the box, -1 if none; false when
    // the box does not answer there.
    bool frameTextHit(int16_t& reply, int16_t& mark) const;
    void tickFrameText();
    bool hoverFrameText(bool& over);
    bool handleFrameText(bool released, bool rightClicked);
    void renderFrameTextBox();
    // The curtains' frame they start shutting from and rest at once open (game V01: 9;
    // games 1 to 9: shutting from 6, resting open past it).
    int16_t curtainShutFrame() const { return has(Feature::inventoryBoxKeyedPicture) ? 9 : 6; }
    std::array<Rect, 4> frameInventorySlots() const;
    Rect frameInventorySlider() const;
    // The stored rectangle's far edge less its near one (right - left or bottom - top) for an early box rectangle as
    // loadBoot keeps it: games 1 to 9's rectangles have In::rect's added column and row taken back off; game V01's
    // stand as stored.
    int32_t storedSpan(int32_t from, int32_t to) const { return to - from - (has(Feature::inventoryBoxKeyedPicture) || to <= from ? 0 : 1); }
    void resetFrameInventory();
    void refreshFrameInventory(bool curtains = true);
    void frameInventoryCurtains(bool open);
    void frameInventoryItemIn();
    void frameInventoryItemOut();
    void frameInventoryLoaded();
    void scrollFrameInventory(int direction);
    bool takeArrowKey(int code, bool down, bool repeat);
    void stepArrowKeys();
    // (Games 1 to 15, game V01) Whether the game takes the arrow keys in play (see takeArrowKey); and (games 1
    // to 9, game V01) whether a key going down also sets the keys' own word, which holds the way it asked.
    bool arrowKeysInPlay() const { return has(Feature::arrowKeysInPlay); }
    // (Game 18) Whether the scene's background takes the Left and Right keys in play and
    // turns the view by them (see takeArrowKey); games 16 and 17 take no arrow key in play.
    bool arrowKeysTurnBackground() const { return has(Feature::arrowKeysTurnBackground); }
    // (Games 16, 17 and 18) Whether the scene's background turns the view by a way its own
    // events set, at the game's own times (see stepBackgroundTurn); and that turn's step.
    bool backgroundTurns() const { return has(Feature::backgroundTurns); }
    void stepBackgroundTurn();
    bool arrowKeyWord() const { return has(Feature::arrowKeyWord); }
    // (Games 2 to 9) The pointer held where its step last left it while the keys' word is
    // set, or while the edges ask a way with a button held (see takePointerMove).
    bool pointerHeldByArrowKeys() const { return has(Feature::pointerHeldByArrowKeys); }
    bool arrowKeyWordSet() const { return arrowKeyWord() && arrowKeys_.on; }
    void turnViewFrame(bool left);
    bool edgeTurns(bool left) const;
    void tickFrameInventory();
    bool hoverFrameInventory(bool& over);
    bool handleFrameInventory(bool released, bool rightClicked);
    void renderFrameInventory();
    void useHeldItemOn(Record& record);
    void choosePointer();
    void choosePointerKind();
    void lightInventorySlots();
    void choosePointerByViewRows();
    bool framePress(uint32_t deltaMs, bool released);
    void startFramePress(int which);
    int framePressChannel() const;
    // (Game V01, games 1 and 2) the frame button the pointer is over, as each game's hover tests it: 0 menu, 1
    // help, -1 none (or a conversation runs); and games 1's and 2's looks of them and of game 2's clock button.
    int frameButtonAt() const;
    void renderFrameButtonLooks();
    int framePressed_ = -1;           // (game V01, games 1 to 9) the frame button pressed: 0 menu, 1 help; -1 none
    // (Game V01 and games 1 to 9: the frame has its own menu and help buttons, see framePress.)
    bool hasFrameButtons() const { return has(Feature::frameButtons); }
    uint32_t framePressMs_ = 0;
    // (Games 1 and 2: their pointer table's sets of looks, see loadPointers and choosePointerSet.)
    bool pointerTableInSets() const { return has(Feature::pointerTableInSets); }
    // (Games 3 to 9: the table is in sets of one shape per pointer type (8 in game 3, 12 in
    // games 4 and 5, 16 in game 6, 20 in games 7 to 9), set 0 over the view, 1 the frame's arrow, 2 the menus', then
    // one set per item (its number + 3); a kind is a type of set 0, the lit glass type 1. Told by the table's form at
    // the load, see loadPointers.)
    bool pointerTypeTable() const { return pointerTypeTable_; }
    bool pointerTypeTable_ = false;
    // The place in the pointer table of the shape shown now (its kind's or its item's, lit or not).
    size_t pointerSlot() const;
    // (Every engine: the side the edge the pointer is over turns the view to, -1 left, 1 right, 0 none; set as the
    // pointer is chosen, for the modern view's class.)
    int8_t pointerEdgeWay_ = 0;
    // (Games 3 to 5: the shape last chosen, as the rectangle it covers about the pointer's point (its hot spot at 0, 0);
    // the turning strips are asked while that rectangle at the pointer lies over the view, see turnWay.)
    Rect pointerShapeAround_{0, 0, 1, 1};
    // What each pointer kind is for, as the package's `pointers` "classes" names it: "kind" or "kind.look" -> "class"
    // or "class:way" (see pointerNow).
    std::map<std::string, std::string> pointerClasses_;
    void choosePointerSet();
    // The look of the shape shown now within its kind: plain 0, lit 1 (game V01 and games 1 and 2 also 2 and 3
    // in play, see choosePointerByViewRows and choosePointerSet).
    size_t pointerLook() const {
        return boot_.pointerLooks > 2 && pointerPlayLook_ >= 0 && screen_now_ == Screen::Game ? size_t(pointerPlayLook_)
                                                                                           : (pointerOver_ ? 1 : 0);
    }
    int32_t pointerPlayLook_ = -1;  // (game V01, games 1 and 2) the look beyond plain and lit (2
                                  // turning, 3 moving on), or -1
    bool itemOverExit_ = false;  // (games 1 to 9) the last frame's mark: an item in hand over a place that moves on
    // (Games 4 to 9: the mark leaves the edges and the side strips as they are, so they show the turning pointer and
    // turn the view with an item in hand as ever; games 1 to 3: while it stands they ask no way, see choosePointerKind.)
    bool itemMarkKeepsEdges() const { return pointerTypeTable() && !exitsShowKind3_; }
    bool itemMarkTakesEdges() const { return itemOverExit_ && !itemMarkKeepsEdges(); }
    void loadPointers(const Bytes& table);
    void loadScreens(const std::vector<Chunk>& chunks);
    void loadNotebook(const std::vector<Chunk>& chunks);
    void loadLoadSave(const std::vector<Chunk>& chunks);
    void tickLoadSave(uint32_t deltaMs, bool released);
    void openLoadSave();
    // (Games 1 and 2) The screen of seven fixed slots (see BootData::LoadSaveScreen::slots): one frame, the slots'
    // names read from the store, and a key (Home, End, Left, Right) for the name being typed.
    void tickSlotSave(uint32_t deltaMs, bool released);
    bool slotAct(int pressed);
    void readSlotNames();
    bool slotTypingKey(int code);
    // (Games 1 and 2) Plays the boot's sound description loaded on that channel (22, 23 or 24), if there is one.
    void playSlotSound(int channel);
    // (Games 1 and 2) A button pressed on the help page or the slot screen: shown pressed, its sound playing, until
    // the press time is over and the sound has ended; true on the frame it is over (the button then acts).
    bool buttonPressOver(uint32_t deltaMs);
    // True when Krolmeister's save store can keep a saved game under the name; else says so (a notice and the log)
    // and returns false.
    bool saveNameKept(const std::string& name);
    // Writes the game under the name; false (said as saveNameKept says) when it was not written.
    bool writeSave(const std::string& name);
    void saveNamed();
    void loadNamed();
    void startNewGame();
    // The menu's "more" button: the game under way kept aside, and the pages begun at their scene (engine_menu.cpp).
    void openMorePages();
    void askQuery(int why);
    void answerQuery(int answer);
    void tickQuery(bool released);
    std::vector<std::string> savedNames() const;
    // (Games 16 to 18) A saved game's local date and time as their load box writes it, in the original's forms (read
    // from the package); "" if the store cannot say or the package places no forms.
    std::string savedWhen(const std::string& name);
    // (Games 16 to 18) The picture of the game taken for a save: the game's picture
    // scaled to fit 256 by 256, kept until dropped (savePicture_); written beside each save made while held.
    void takeSavePicture();
    // (Games 16 to 18) Their Engine_LoadSave asked for its picture (the interface's texture of that name): with no
    // saved game chosen in the load box, the picture taken for a save; else the chosen game's, when it is 256 by 154,
    // else the texture is left as it was.
    void askLoadSavePicture();
    // A picture as Krolmeister keeps it beside a save (an uncompressed 24-bit bitmap file), and read back (null when
    // the data is not one).
    static Bytes savePictureBytes(const Surface& picture);
    static std::shared_ptr<Surface> savePictureFrom(const Bytes& data);
    void buildLists(uint16_t scene);
    bool tasksReplaced() const;
    void layOutNotebook();
    void tickNotebook(uint32_t deltaMs);
    void loadDefaultSettings();
    void closeScreen();
    void leaveSetupShares();  // (games 1, 2, V01: the set-up page left, its shares re-set; see tickScreen)
    void tickScreen(uint32_t deltaMs);
    void playScreenSound(const BootData::ScreenSound& sound);
    bool menuButtonWorks(size_t button) const;
#ifdef KROL_ENGINE_QUERY
    bool screenPoint(const std::string& name, int32_t& x, int32_t& y) const;
    bool testPointInGame(const std::string& name, int32_t& x, int32_t& y) const;
    bool testHotspotInGame(bool over, int32_t& x, int32_t& y) const;
    bool toPointerSpace(bool found, int32_t& x, int32_t& y) const;
#endif
    void renderPointer();
    // Whether the screen shown stands for a window of the system's, over which the original shows the system's own
    // arrow and no pointer of the game's: game V01's launcher (its dialog and its clip's window). renderPointer draws
    // Krolmeister's arrow there (renderSystemArrow), so that every client shows a pointer as the original does.
    bool systemPointerScreen() const { return launcherOpen_; }
    void renderSystemArrow(Surface& out, int32_t x, int32_t y);

    std::shared_ptr<GamePackage> package_;
    Resources resources_;
    Mixer mixer_;
    BootData boot_;
    std::mt19937 random_;
    std::mt19937 musicRandom_;  // the music's own draws, so that how long a piece plays changes nothing in the game
    std::vector<std::string> log_;
    std::map<std::string, std::string> texts_;  // lower-case key -> line
    std::map<std::string, std::string> conversationTexts_;  // (games 8 to 14) the conversation texts, apart

    // Player state
    std::vector<uint8_t> flags_;
    std::vector<bool> items_;
    std::vector<int16_t> itemOrder_;  // items in the inventory, oldest first (games 1 to 9: newest first)
    bool inventoryOpen_ = false;
    // (Games 10 to 14) Each pop-up slot's lit word: which slots draw the highlighted icon.
    std::array<bool, 16> inventoryLit_{};
    std::shared_ptr<const Surface> itemIcons_, inventoryPicture_;
    int16_t heldItem_ = -1;
    std::vector<double> values_;
    // (game 16) the values of the table ever written or read (see ValueTest's kind 1); entered by a read too
    mutable std::set<size_t> writtenValues_;
    // (game 16) the controls bound to a value of the table by a kind-4 inventory button's click, by name (see
    // enterBoundValues)
    std::map<std::string, size_t> clickBinds_;
    // (game 17) the items whose buttons the inventory has made from its InvButton template, in the order made, and
    // whether they are to be made anew at the next step (see syncInventoryButtons)
    std::vector<int16_t> invButtons_;
    bool invRebuild_ = true;
    bool runningRecords_ = false;  // the scene's records are being run (Engine::runRecordList)
    std::vector<double> resourceValues_;
    // (What each character not being played carries, by the boot file's list; "kept" once they have been played or
    // given something.)
    struct CharacterStore {
        bool kept = false;
        // (Game 15: whether the character has been played since the new game began, the
        // original's own mark, cleared for all at a new game and set at a switch to the character; a store is kept as
        // well for one only given or asked things.)
        bool played = false;
        std::vector<bool> items;
        std::vector<int16_t> order;
        int16_t held = -1;
        std::vector<double> resources;
    };
    std::vector<CharacterStore> characters_;
    uint8_t player_ = 0;
    // (Games 17 and 18) The look last taken on since the game began (0xFF: none), which a new game's switch leaves:
    // the original keeps its name through a new game, a load clearing it before its own switch.
    uint8_t lookTaken_ = 0xFF;
    // (Game 17) A switch of character has marked the one taken on: its "one played" flags are written as the next
    // scene begins on any stream (see Engine::switchLookScenes).
    bool playedMarkDue_ = false;
    std::string gameCode_;   // the game's canonical number (see gameCode())
    Features features_;      // this game's features (see has())
    // (Game V01) the scene's part of the palette and its palette list, from its summary; the palette index in use and
    // the one the next scene load takes.
    struct ScenePalette {
        uint16_t first = 0, count = 0;
        std::array<std::string, 3> names;
    };
    ScenePalette scenePalette_;
    uint16_t paletteIndex_ = 0, nextPaletteIndex_ = 0;
    bool appliesPalette_ = true;
    bool blankScreen_ = false;  // (see blankScreen)
    uint32_t blankRgb_ = 0;
    // (Game V01, see anchorSoundPan) the scene summary's frame count (140), pan step (142) and the view's turn in
    // degrees (144); the channels panned to an anchor frame, and the frame their pan was last set for.
    int16_t panFrameCount_ = 0, panStep_ = 0, panDegrees_ = 0;
    std::map<int, uint16_t> panAnchors_;
    int64_t panLastFrame_ = -1;
    void stepAnchoredPans();
    void setAnchoredPan(int channel, uint16_t anchor);
    // (Games 3 to 15, see engine_state.cpp "positional sound") the listener as the scene load set it: the frame it
    // faces its base direction at, the degrees a frame turns it, the base direction as the change gave it, and the
    // frame last turned to; the model's listener; and the channels whose sound is placed in space, with what was last
    // logged for each (kept until the channel's sound is unloaded, as the games' count of 3-D channels is, played to
    // its end or not).
    // A placed sound keeps its block (place), the step (a move's step vector, or a turn's degrees), the steps taken
    // (a move's count, a turn's angle), the time of the next step, and a repeat's due time while one waits.
    struct Placed3DSound {
        Mixer::Source3D source;
        SoundPlace3D place;
        std::array<float, 3> at{}, step{};
        float stepDegrees = 0, angle = 0, count = 0, length = 0;
        uint64_t nextStepMs = 0;
        bool waiting = false;
        uint64_t dueMs = 0;
        std::shared_ptr<const Sound> waitSound;
        bool flat = false;  // (a flat sound kept only for its wait between plays: not placed, not counted as 3-D)
        Mixer::Placed3D logged{-1, -1, -1, 0, 0, 0, 0, -1};
    };
    int16_t listenerFrontFrame3D_ = 0, listenerDegrees3D_ = 18;
    std::array<int32_t, 3> listenerBase3D_{0, 0, 1};
    int64_t listenerFrame3D_ = -1;
    Mixer::Listener3D listener3D_;
    std::map<int, Placed3DSound> placed3D_;
    // (Each channel's turning matrix, kept from its last turn of play mode 0x300, row by row; none: all 0.)
    std::map<int, std::array<float, 16>> turnMatrix3D_;
    // (The volume of the channels in no kind's list: the voice volume as the game starts; -1 until the first tick.)
    int32_t noKindVolume3D_ = -1;
    bool positionalSound() const;
    std::array<float, 3> randomPlace3D(const SoundPlace3D& place);
    void startMove3D(Placed3DSound& p, bool fresh);
    void sendPlace3D(Placed3DSound& p);
    void startListener3D(const std::vector<uint8_t>* ssum);
    void turnListener3D(int32_t frame);
    void stepSound3D();
    // (Game V01 and game 1, see filmWindow) the scene's film window, from its summary as each reads it:
    // whether the film is drawn doubled (the word at 62 is 1), the window's top and the film's height in the scene's
    // space, the rows a step up or down moves it (V01: the word at 148, game 1: 114; halved to the film's rows for a
    // doubled film), and the widths of the turning strips beside and above the view (V01: 150, 152; game 1: 116, 118;
    // 0: no turning that way). (Their wrap and step words are kept as viewWrap_, viewStep_.) Game 1: also the
    // top the scene was entered at (the change's), which a pushed scene keeps, and one a restored game brings back.
    struct FilmWindow {
        bool doubled = false;
        int32_t top = 0, height = 0, step = 0;
        int16_t sideStrip = 0, upDownStrip = 0;
        int32_t startTop = 0, restoredStartTop = -1;
    };
    FilmWindow filmWindow_;
    void placeFilmWindow(uint16_t verticalOffset);
    // The turning way the pointer asks for over the view and the strips around it (0 none; 1 the next frames, 2 the
    // ones before, 3 up, 4 down, 5 to 8 a frame turn and a step up or down at once).
    int turnWay() const;
    void stepFilmWindow(int way);
    CharacterStore& storeOf(uint8_t character);
    // Each character's phone and bar, from their own boot file: the phones as the game starts them, the phones of
    // those not being played as they now are (the one played is phone_), and the bars.
    std::vector<Phone> startPhones_, phones_;
    std::vector<std::vector<BarButton>> bars_;
    std::vector<std::string> barFrames_;
    // each character's (conversation, caption)
    std::vector<std::pair<BootData::TextBox, BootData::TextBox>> textBoxes_;
    // (Game 15) Each character's inventory pop-up, camera, notebook layout and things held, from their own boot file
    // (see applyCharacterLook).
    struct CharacterLook {
        std::string inventoryImage;
        Rect inventorySource, inventoryArea;
        std::vector<Rect> inventorySlots;
        BootData::Camera camera;
        BootData::Notebook notebook;
        std::vector<BootData::Resource> resources;
        bool inventoryAddLast = false;
    };
    std::vector<CharacterLook> characterLooks_;
    void applyCharacterLook(uint8_t character);
    void readResources(const Chunk* res);
    void readCamera(const Chunk* cam);
    void readInventoryPopup(const Chunk* popup);
    // (Game 15) Each character's PUIV boot chunk: the sounds said for an item, played on the chunk's channel at its
    // volume, once; by item number.
    struct ItemSounds {
        std::string name;
        uint16_t channel = 0, volume = 100;
        uint32_t loops = 1;      // (the description's loop count, carried to a remark set from it)
        std::map<uint8_t, std::vector<std::string>> sounds;
    };
    std::vector<ItemSounds> itemSounds_;
    void loadCharacterLooks();
    // Reads a bar's buttons and the picture it lies on from the boot data's chunk; how many it lists.
    size_t readBar(const Bytes& data, std::string& frame, Rect& caption, std::vector<BarButton>& buttons, Rect* place = nullptr) const;
    // Reads a text pop-up's description (UICO or SCTB); false if it is not of the known form.
    bool readTextBox(const Chunk* chunk, BootData::TextBox& box) const;
    bool phoneBuilt_ = true;
    std::string musicPlace_;  // the part of the world whose music is playing
    std::string environment_;  // (game 18) the part of the world of the main stream's scene, by its code
    void changeEnvironment(const std::string& to);

    int musicChannel_ = 0;    // its channel, loops and volume, for the next piece when one ends
    uint32_t musicLoops_ = 1, musicVolume_ = 100;
    // heard as an item comes into the inventory
    struct { std::string name; int channel = 0; uint32_t volume = 100; } itemSound_;
    // (Games 10 and 11) The boot data's GLOB sound, heard as the open inventory takes back the item in hand.
    struct { std::string name; int channel = 0; uint32_t volume = 100; } putBackSound_;
    // (Games 10 and 11) the inventory pop-up's own controls at work (engine_frame_inventory.cpp, "The inventory pop-up's own
    // controls"): the chosen tab's value, each tab's and the close button's press time left (-1 none), the slider's
    // thumb offset and press, its hover area as last drawn, and whether the pop-up was up the frame before.
    int32_t inventoryTab_ = -1;
    std::vector<int32_t> inventoryTabPressMs_;
    int32_t inventoryClosePressMs_ = -1;
    int32_t inventoryThumbAt_ = 0, inventoryThumbPressY_ = -1;
    Rect inventoryThumbHover_;
    bool inventoryWasOpen_ = false;
    void readInventoryControls(const Chunk* popup);
    // (Games 10 to 15) A pop-up button (the inventory's and the notebook's): its
    // description at `at` in a pop-up chunk; a click on it (its click sound played and its press time started, -1 none,
    // unless already started); and whether its press is over this step (its time gone and its sound's channel quiet).
    BootData::PopupButton readPopupButton(const Bytes& data, size_t at) const;
    void pressPopupButton(const BootData::PopupButton& b, int32_t& ms);
    bool popupPressOver(const BootData::PopupButton& b, int32_t& ms, uint32_t deltaMs);
    void stepInventoryControls(uint32_t deltaMs, bool pressedNow);
    bool clickInventoryControls();
    void clickPopupItem(int16_t over);
    // takeItem's own work, whatever the view (the modern view's taps go through takeItem).
    void takeItemNow(int16_t item);
    void renderInventoryControls();
    std::map<int16_t, std::string> itemRemarks_;
    // (Game 15) Each override is a sound description the record copies: its name (in
    // itemRemarks_), the channel it is loaded into, its loop count, volume and pan (each over 100). A "NO SOUND"
    // override (command 0) changes only the name, the rest as it was.
    struct RemarkSound {
        uint16_t channel = 0;
        uint32_t loops = 1;
        uint16_t volume = 100;
        int16_t pan = 0;
    };
    std::map<int16_t, RemarkSound> remarkSounds_;
    std::string sceneSoundName_;  // see currentSceneSound
    std::array<Timer, 16> timers_{};
    struct Effect {
        enum Phase { kNone, kWaiting, kFading, kHolding } phase = kNone;
        uint8_t kind = 0;
        uint8_t steps = 0;  // (games 2 to 9) the fade's whole steps; 0 for the glide
        uint32_t fadeMs = 0, holdMs = 0, atMs = 0;
        Rect area;
        Surface from, to;  // the area as it was, and as it is to become
    } effect_;
    Surface shown_;  // the last frame drawn, without the pointer: what a fade starts from
    // A fade asked for by a record of the scene now showing, kept for when that scene is left.
    struct AskedEffect {
        uint8_t kind = 0;
        uint8_t steps = 0;
        uint32_t fadeMs = 0, holdMs = 0;
        Rect area;
        bool taken = false;  // whether the picture it fades from has been taken
        Surface from;
    } askedEffect_;
    // (Game 16) The game's one fade, a veil of a color blended over the live scene: idle, armed for the next change
    // of scene, going to the color, resting on it, coming back to clear over the new scene (as the original has it).
    struct ColorFade {
        enum State { kBack = 0, kToColor = 1, kIdle = 2, kArmed = 3, kResting = 5 } state = kIdle;
        double now[4] = {0, 0, 0, 0};  // the veil's red, green, blue and alpha as it is, 0 to 1
        uint8_t color[3] = {0, 0, 0};
        uint32_t holdMs = 0, restFromMs = 0;
        bool blind = false;  // the pointer hidden and the mouse off
    } colorFade_;
    void tickColorFade(uint32_t deltaMs);
    void drawColorFade();
    void beginEffect();
    void applyEffect();
    void tickEffect(uint32_t deltaMs);
    void drawEffect(double oldWeight);
    void drawEffectStep(uint32_t step);
    std::map<int, std::pair<std::string, std::shared_ptr<const Surface>>> autotextMade_;  // (see autotextPicture)
    std::map<int, int32_t> autotextLastLine_;  // per surface, as each was last made (see autotextTextHeight)
    int autotextIndex(const std::string& name);
    uint16_t difficulty_ = 0;
    std::map<uint16_t, uint32_t> sceneCounts_;
    uint32_t playerMinutes_ = 0;
    bool sleepAsked_ = false;
    int32_t dayCount_ = 0;  // (game 14) the engine's own count of days, which a new day writes into the day value
    std::array<ScoreRow, 5> matchScores_{};  // (see matchScores)
    void tickDay();
    uint32_t minuteProgressMs_ = 0;
    uint32_t totalTimeMs_ = 0;
    uint32_t sceneTimeMs_ = 0;

    // Scene state
    SceneChange current_;
    SceneChange next_;
    SceneChange pushedScene_;
    // (Game 16) The scenes pushed before the one kept above, oldest first: the stack of pushed scenes.
    std::vector<SceneChange> pushedBelow_;
    struct SideStream {
        std::string name;
        SceneChange main;  // the main stream's scene when it began
        bool blocks = false;  // (no click goes on to the streams under it)
        uint32_t launcher = kNoRecord;  // (written in saved games of version 18 on for the layout; not used)
    };
    std::vector<SideStream> streams_;  // (before game 17: see beginStream)
    void swapSceneFlags(std::vector<uint8_t>& kept);
    // (Game 17) A change of scene handed to the working scene to be made once a channel has gone silent (see
    // changeSceneAfterSound); -1: none waits. Each stream keeps its own (see swapInStream).
    SceneChange waitingChange_;
    int waitingChannel_ = -1;
    // (Game 17) A change of scene asked on any stream and not yet taken over (see
    // choosePointer).
    bool changePending() const;
    // (Game 15) The film made by a control record's 2 naming a film not running, with no place
    // to draw it, or left by a film record of play style 2 torn down with its scene (see keepLooseFilm): the films'
    // manager keeps each, playing whole over and over (its count of plays 0), until a control's 0 or 3 ends it or a
    // film record of its name takes it over. The manager clears all its films at the scene load that
    // follows a saved game's load (see loadScene), and at a change of the character played and at the game's reset
    // (see dropLooseFilms).
    struct LooseFilm {
        std::string name;
        std::unique_ptr<Video> video;
        std::shared_ptr<const Sound> sound;
        bool held = false;
        int atEnd = 0;
        uint32_t startMs = 0, heldAtMs = 0;
        uint32_t volume = 100;  // (a control's film: no volume set, Bink's own, full; a record's left film: its own)
        int32_t word = -1;      // (a record's left film: its track word; see Engine::setFilmTrack)
    };
    std::vector<std::unique_ptr<LooseFilm>> looseFilms_;
    LooseFilm* looseFilm(const std::string& name) const;
    // (Game 15) The sound loaded into channel 17 (the item remarks' channel) and not let go: empty when none.
    std::string lastRemark_;
    bool controlLooseFilm(const std::string& name, int command);
    void stepLooseFilms();
    void takeWaitingChange();
    void switchAfterSound();
    // (Game 17) The stream's step taking the change it keeps: the scene manager's refusals made there.
    void refuseKeptChange();
    // (Games 17 and 18, as they run them) Every scene stream runs a scene of its own, each frame, in the
    // list's order; the list's order is also the order clicks are offered in, and a stream's depth is added to the
    // layers of what its scene draws. The main stream's scene is the engine's working scene; each other stream's scene
    // is kept in its entry and swapped in to be run and clicked. The main stream's entry holds no scene.
    struct ParallelStream {
        std::string name, parent;
        int32_t depth = 0;
        bool blocks = false, main = false, ended = false;
        uint8_t mode = 0;  // 1: ended as its parent's scene changes
        bool reloadsParent = false;  // its end asks its parent stream to enter its own scene again (settings' fourth byte)
        std::unique_ptr<SceneChange> asked;  // a change asked for it by another stream's record (the first kept)
        uint32_t askedBy = 0xFFFFFFFFu;     // (for tests: the record that asked it)
        SceneChange current, next;
        bool loading = false;
        std::vector<std::unique_ptr<Record>> records;
        std::array<bool, 256> typesRun{};
        bool previousRecordRan = false;
        std::unique_ptr<Video> background;
        Surface backgroundFrame;
        int64_t backgroundFrameShown = -1;
        std::shared_ptr<const Surface> art;
        std::string description, artName;
        uint32_t sceneTimeMs = 0;
        std::vector<uint8_t> sceneFlags;
        std::set<std::string> collectionsOfScene;
        std::vector<std::function<void()>> sceneUndos;
        std::map<std::string, PanelHandler> panelHandlers;
        const Record* talking = nullptr;
        SceneChange waiting;      // (game 17) see waitingChange_
        int waitingChannel = -1;
    };
    void takeAskedChange(ParallelStream& s);
    std::vector<std::unique_ptr<ParallelStream>> parallelStreams_;
    bool windowDisabled_ = false;  // (games 17, 18) the game's window disabled by its ModalDialog: the game waits
    // (Game 18) The window mode a VidMode button last asked for (the INI's
    // WindowMode: 0 standard full screen, 1 windowed, 2 wide full screen); -1 none this sitting. See windowMode.
    int32_t chosenWindowMode_ = -1;
    int32_t windowMode() const {
        if (!fullScreen_) return 1;
        return chosenWindowMode_ == 2 ? 2 : 0;
    }
    ParallelStream* streamIn_ = nullptr;  // the stream whose scene is swapped in now (none: the main stream's)
    int32_t drawDepth_ = 0;     // added to the layer of whatever is drawn now
    bool exitsShowKind3_ = false;  // (game 3, the one of games 3 to 5 without a partner logo) a puzzle's
                                   // way out shows kind 3 (see choosePointer)
    uint32_t drawGroup_ = 0;    // counts the records run, for the order of their drawing (see Drawable::group)
    bool inPuzzleRecord_ = false;  // (game 16) a puzzle's record is running: what it draws is at layer 10
    ParallelStream* dragStream_ = nullptr;  // the stream whose record holds the pointer now (none: the main one's)
    std::shared_ptr<const Surface> workingArt_;  // the working scene's art as last decoded, for drawing at a depth
    void swapInStream(ParallelStream& s);
    ParallelStream* parallelStream(const std::string& name);
    ParallelStream* mainStreamEntry();
    void beginParallelStream(const std::string& stream, const std::string& scene, uint32_t frame, const std::array<uint8_t, 8>& settings,
                       bool ofCaller = true);
    void endParallelStream(const std::string& stream);
    void runParallelStreams(uint32_t deltaMs);
    void dropEndedStreams();
    void resetParallelStreams();
    bool clickRecords(std::vector<std::unique_ptr<Record>>& records, int32_t vx, int32_t vy, bool underneath);
    void runRecordList(std::vector<std::unique_ptr<Record>>& list);
    struct ChannelFade {
        double volume = 0, step = 0;
        uint32_t untilNextMs = 0;
    };
    std::map<int, ChannelFade> fades_;
    bool returningFromStream_ = false;
    bool wonInPlace_ = false;  // see wonInPlaceSeen
    std::vector<std::pair<int16_t, uint8_t>> mainWatches_;  // (before game 17) flags set at
                                                            // the main stream's next change
    std::map<uint16_t, std::string> namedScenes_;           // (game 17) scenes known by name,
                                                            // by the number given them
    std::map<std::string, Collection> collections_;          // (game 17) see collection()
    std::set<std::string> collectionsOfScene_;               // (game 17) see deleteWithScene()
    int16_t viewedItem_ = -1;     // the item whose close-up is up (see viewItem), or -1
    SceneChange viewReturn_;      // the scene that close-up is come back from (its scene is kNoScene when none is kept)
    bool loading_ = false;
    std::string sceneDescription_;
    std::vector<std::unique_ptr<Record>> records_;
    std::array<bool, 256> typesRun_{};
    std::set<uint32_t> ran_;  // for tests: see recordRan
    uint32_t running_ = kNoRecord, clickTaker_ = kNoRecord;  // for tests: the record being run; see clickTaker
    std::map<int32_t, uint32_t> flagSetBy_, itemChangedBy_;  // for tests: see flagSetBy
    std::vector<uint32_t> sceneChangers_;                    // for tests: see sceneChangers
    std::vector<FlagSetting> flagSetters_;                   // for tests: see flagSetters
    std::vector<std::pair<int16_t, uint8_t>> entryFlags_;  // for tests: see setEntryFlags
    bool previousRecordRan_ = false;
    std::unique_ptr<Video> background_;
    Surface backgroundFrame_;
    Surface viewKept_;  // the view as last drawn with main rendering on
    Surface screenKept_;  // (games 10 to 12) the whole screen as last shown with main rendering on, the pointer aside;
                          // (games 1 to 9) the same with the pointer, as it stays frozen
    int64_t backgroundFrameShown_ = -1;
    uint32_t moveCooldownMs_ = 0;
    bool mainRendering_ = true;
    Presentation presentation_ = Presentation::Classic;
    std::string caption_;
    bool captionLasting_ = false;
    CaptionPlace captionPlace_ = CaptionPlace::ByLength;
    bool captionTalkLayout_ = false;  // (games 14 and 15) see captionInTalkLayout
    bool captionUngated_ = false;     // (the words now up are written whatever the captioning setting; see showText)
    std::vector<std::string> choices_;
    std::vector<Rect> choiceAreas_;  // on screen, set while drawing
    // The text pop-up: whether it is up (set while drawing), where, its slider's track, and how far it is scrolled.
    bool textBoxUp_ = false;
    bool tallCaptionUp_ = false;  // (game 13) the text box up is the tall caption pop-up (see renderTallCaption)
    Rect textBoxPlace_, textBoxTrack_;
    int32_t textScroll_ = 0, textScrollMost_ = 0, textThumbHeight_ = 0;
    // (Game 13's tall caption) the thumb's offset down its travel, and where the pointer was when the thumb was taken
    // (-1: not held), for its pressed and dragged pictures.
    int32_t tallThumbAt_ = 0, tallThumbPressY_ = -1;
    // (Games 10 to 15) where a press takes the thumb (its hover area), set while drawing; empty with no thumb drawn.
    Rect textThumbHover_;
    // (Games 12 to 15) what the wheel moves, set while drawing: whether the pop-up shown is the conversation's page,
    // its slider's step a notch (0: the wheel moves nothing) and the thumb's travel (see wheelTurned).
    bool textWheelPage_ = false;
    int32_t textWheelStep_ = 0, textWheelTravel_ = 0;
    // (Games 12 to 15) the pop-up's hold as last asked (see takePointerMove), and game 12's move still to come as its
    // pop-up finishes opening (-1: none).
    bool pointerHeldWas_ = false, barPopupWas_ = false;  // (barPopupWas_: a bar pop-up's hold, likewise)
    // (Games 1 and 12) the farthest the pointer goes across and down in a frame (the settings file's, else the game's
    // defaults), and where it stood the frame before (-1: nowhere yet).
    int32_t pointerTravelX_ = 133, pointerTravelY_ = 100;
    bool pointerTravelLimitOff_ = false;  // (game 1: see pointerTravelLimitOff)
    bool filmPointerOff_ = false;   // (games 3 to 15: see filmPointerOff)
    bool secondaryFilmUp_ = false;  // (games 1 and 2: see setSecondaryFilmUp)
    int32_t travelFromX_ = -1, travelFromY_ = -1;
    int32_t pointerPendingX_ = -1, pointerPendingY_ = -1;
    int32_t pointerJumpX_ = -1, pointerJumpY_ = -1;  // a record's move still to hand over (see askPointerJump)
    bool debugOutput_ = false;  // (see setDebugOutput)
    std::shared_ptr<BoxShower> boxShower_;  // (see setBoxShower)
    std::map<std::string, std::shared_ptr<const Surface>> textBoxPictures_;
    int pickedChoice_ = -1;
    bool tapPending_ = false;
    Fonts fonts_;
    std::unique_ptr<ExeLogic> programLogic_;
    // (Game 16's panels; see ndui.h.)
    class PanelHost;
    friend class PanelHost;
    std::unique_ptr<PanelHost> panelHost_;
    std::map<std::string, PanelHandler> panelHandlers_;
    std::vector<std::function<void()>> sceneUndos_;
    std::map<std::string, std::vector<std::string>> filmLists_;
    // (game 16) The journal and task list as last built: the controls made for them, the pages by title, the page
    // shown, each task's flag, and whether each list was up at the last look.
    void rebuildList(bool journal);
    // (Game 16: the two lists' prep records are run after every flag set and on every
    // scene entered, each entry added once, appended, and kept; a new game or a load starts them empty.)
    void runLists();
    void clearLists();
    std::vector<std::unique_ptr<Record>> prepRecords_[2];
    bool prepLoaded_[2] = {false, false};
    bool runningLists_ = false;
    std::vector<std::pair<std::string, std::string>> journalOrder_;  // (page, entry), in the order added
    void showJournalPage(const std::string& title);
    void tickTask(const std::string& key, bool on);
    void playPicked(const BootData::PickedSound& sound);
    std::vector<std::string> madeEntries_[2];
    std::map<std::string, std::string> journalPages_;
    std::string journalPage_;
    std::map<std::string, int16_t> taskFlags_;
    bool listShown_[2] = {false, false};
    ndui::Panels panels_;
    std::vector<ndui::Panel> panelsAsRead_;  // (game 17: the panels as they stood once read, put back on a restore)
    Typefaces typefaces_;
    struct PanelFont {
        std::string kind;
        double height = 0;
        // (Game 18: the FONT chunk's last byte marks a font the text size scales; its
        // height is then the written height times the text size, cut to a whole number. See applyTextScale.)
        bool scales = false;
        double written = 0;
    };
    // (Game 18) Gives the fonts marked to scale their height for the text size now chosen (Settings::textScale).
    void applyTextScale();
    std::map<std::string, PanelFont> panelFonts_;
    std::map<uint32_t, std::array<uint32_t, 4>> panelColors_;  // the game's text colors by number (<cN> in text)
    std::map<uint32_t, PanelFont> numberedFonts_;              // the game's typefaces by number
    std::map<uint32_t, uint32_t> numberedFontWeights_;          // and their weights
    std::vector<std::string> panelChoices_;  // the replies the conversation box was last given
    // (Game 17) how many conversation records are open, across every stream: each adds one as it opens and takes it
    // away as it goes (shared, so that a record outliving the engine's other parts can still count down).
    std::shared_ptr<int> openConversations_ = std::make_shared<int>(0);
    // (Game 16) what the conversation records asked of the conversation box, in order: true shown as a line starts,
    // false hidden as a started line's record goes (shared for the same reason).
    std::shared_ptr<std::vector<bool>> convoBoxAsks_ = std::make_shared<std::vector<bool>>();
    std::string panelArchive_;              // the archive of the interface's look
    // (Games 10 to 13) The brightness: the INI's MinGammaAdjustment, MaxGammaAdjustment and
    // CenterGammaAdjustment (50, 150 and 100 unless each lies on its side of the others), whether the game is shown
    // full screen, the client's EnableGamma switch (-1 as installed), the picture through the ramp, and the set-up
    // page's button and slider as their control classes keep them (the button's state: 0 resting, 1 lit, 2 pressed; its
    // press time left; the slider's place from 0 to 100, its knob's left, whether it is held and where it was taken).
    std::array<int32_t, 3> gammaRange_{{50, 150, 100}};
    bool fullScreen_ = false;
    int enableGammaSet_ = -1;
    mutable Surface gammaScreen_;
    const Surface& gammaShown(const Surface& base) const;
    void checkGammaRange();
    int gammaButtonState_ = 0;
    uint32_t gammaButtonLeftMs_ = 0;
    int32_t gammaPlace_ = 50;
    bool gammaHeld_ = false;
    int32_t gammaKnobLeft_ = 0, gammaGrabX_ = 0, gammaGrabLeft_ = 0;
    int32_t gammaPlaceOf(uint32_t gamma) const;
    void openGamma();
    void tickGamma(bool pressedNow, bool released, uint32_t deltaMs);
    // (Game 15) The look page, open over the set-up page: the looks listed (each its file, its
    // title and its swatch, from its boot file's PUIH), the row chosen, each button's state (0 resting, 1 pressed, 2
    // lit), the button pressed and its press time left; and each character's look now (empty: its default). The page
    // always lists and sets the first character's looks.
    struct LookRow {
        std::string file, title, swatch;
    };
    bool lookPageOpen_ = false;
    std::vector<LookRow> lookRows_;
    int lookRowChosen_ = -1;
    std::array<int, 2> lookButtons_{{0, 0}};
    int lookPressed_ = -1;
    uint32_t lookPressLeftMs_ = 0;
    std::vector<std::string> chosenLooks_;
    // (Game 15) The page's background, taken when the page opens and let go when it closes:
    // the rows' titles are written into it, each frame after it is put on the screen.
    Surface lookBack_;
    void openLookPage();
    void tickLookPage(uint32_t deltaMs, bool pressedNow);
    // (Game 15) Takes the look of that file for the character: its boot file's bar, text boxes, inventory, camera,
    // notebook, money and item remarks, put in force now if the character is the one played.
    void takeLook(uint8_t character, const std::string& look);
    Surface panelScreen_;                                          // the whole picture, at the panels' size
    int32_t panelX_ = -1, panelY_ = -1;                         // the pointer there
    void composePanels();
    void takePanelKeys();
    std::string loadChoice_;  // what the load box has chosen (a saved game, or "_StartNewGame_")
    // (Games 16 to 18) The save box's two names: the one last saved under, given to the
    // box as it shows, and the one being typed or chosen.
    std::string lastSaved_, typedSave_;
    // (Games 16 to 18) The picture taken for a save (null when none or dropped), and what the interface's
    // Engine_LoadSave texture shows (see askLoadSavePicture).
    std::shared_ptr<Surface> savePicture_;
    std::shared_ptr<const Surface> loadSavePicture_;
    void loadPanels();
    void syncPanels();
    // (Game 17) the inventory's item buttons kept to the items carried, and its handler's actions (see
    // engine_panels.cpp).
    void syncInventoryButtons();
    void inventoryAction(const ndui::Action& a, const std::string& sender);
    std::array<std::string, 256> mechanics_;
    RecordUnits recordUnits_;
    std::array<int32_t, 256> recordPointers_ = [] {
        std::array<int32_t, 256> none{};
        none.fill(-1);
        return none;
    }();
    std::map<std::string, PuzzleInfo> puzzles_;
    std::vector<std::pair<int16_t, uint8_t>> flagChanges_;
    SceneChange previous_;
    uint32_t captionMs_ = 0;
    int captionChannel_ = -1;  // the channel whose sound says the caption's words, or -1

    // Input
    int32_t pointerX_ = -1, pointerY_ = -1;
    bool drawing_ = true, picturing_ = true;
    bool fadesWithoutPictures_ = false;  // (test tools only: see setFadesWithoutPictures)
    bool fadePicturesLeftOut_ = false;   // (test tools only: see setFadePicturesLeftOut)
    bool hovering_ = false;  // the pointer has been moved with no button held since a button was last down
    // (Games 1 to 9) while main rendering is off in play the pointer's step
    // does not run: the place a click acts on stays where that step last left it (see Engine::pointer); the device's
    // place is kept here and taken again once the word is set.
    int32_t pointerDeviceX_ = -1, pointerDeviceY_ = -1;
    bool devicePointerKept_ = false;
    bool pointerStepOffUnrendered() const;
    bool pointerDown_ = false;
    bool pointerWasDown_ = false;
    bool releasedNow_ = false;  // the button was let go in this frame (handlePointer)
    // (Games 2 to 9) a let-go made while a cross-fade ran, kept for the first frame after it.
    bool fadeClickKept_ = false;
    bool pressConsumed_ = false;
    Record* dragging_ = nullptr;  // the record that took the current press
    std::deque<uint8_t> keys_;
    std::string typingChars_, typingRequestedChars_;
    std::deque<Key> arrows_;
    std::array<bool, 4> arrowHeld_{};  // (left, up, right, down, by the keys' Windows numbers 37 to 40)
    // (Games 1 to 15, game V01) The arrow keys in play (see takeArrowKey): the way the last one pressed asks (1
    // left, 2 right, 3 up, 4 down, 0 none), whether its word is set (games 1 to 9: the pointer's step and the edges
    // left out until it is let go), each key down plain or with Ctrl (by left, up, right, down), and where games 2 to
    // 9 hold the pointer. Also (games 1 to 9) the way the edges asked at the pointer's last step (0 none), and
    // (game 1) the place in the scene's space that step found the pointer at, which a click takes while the step is
    // left out.
    struct ArrowKeyState {
        int way = 0;
        bool on = false;
        std::array<bool, 4> plain{}, fast{};
        int32_t holdX = -1, holdY = -1;
        int edgeWay = 0;
        bool keptInside = false;
        int32_t keptX = 0, keptY = 0;
    };
    ArrowKeyState arrowKeys_;
    // (Games 16 to 18) The way the scene's background turns the view (1 the next frame, as its left edge asks, 2 the
    // one before, 0 none), and where the pointer was at the last step, which tells whether it has moved since (see
    // stepBackgroundTurn).
    int backgroundWay_ = 0;
    int32_t backgroundLastX_ = -1, backgroundLastY_ = -1;
    // (Games 1 and 2) the scene summary's wrap and step words for turning the view (see turnViewFrame).
    int16_t viewWrap_ = 1, viewStep_ = 1;
    // (Games 17 and 18) The makers' cheat menu: Shift and Ctrl held, whether cheat mode is on, whether the menu is
    // up, the stream chosen in it, and the scene typed for each stream (see Engine::windowsKey).
    bool shiftHeld_ = false, controlHeld_ = false;
    bool cheatMode_ = false, cheatOpen_ = false;
    std::string cheatStream_;
    std::string cheatNewStream_, cheatSceneText_;
    // (Game 17's and 18's other cheat-mode keys: D the makers' figures over the screen,
    // F a mark of its own in them, M the films playing, S (game 18 only) the sounds playing, T which timer's figure
    // shows; P a picture of the screen, kept for the platform to save.)
    bool cheatFigures_ = false, cheatFast_ = false, cheatFilms_ = false, cheatSounds_ = false;
    int cheatTimer_ = 0;
    uint32_t figuresFrames_ = 0, figuresSince_ = 0;
    double figuresRate_ = 0;
    // (Games 3 and 6) the C library's rand() state (see cRand), the raycast maze's map for the text box and its
    // figures line, each as given this frame.
    uint32_t cRandState_ = uint32_t(std::time(nullptr));
    std::shared_ptr<const Surface> textBoxPicture_;
    std::shared_ptr<const Surface> textBoxKept_;  // (games 3, 6) the maze's map left
                                                  // in the text box (see keepInTextBox)
    bool movementOff_ = false;                    // (games 1 to 3, 6) the movement setting off (see movementSettingOn)
    struct MazeFigures {
        bool shown = false, ghost = false;
        int32_t angle = 0, degrees = 0;
        float height = 0;
    } mazeFigures_;
    std::map<int, std::string> channelSound_;  // (the sound last begun on each channel, for the figures)
    std::map<int, uint32_t> channelVolume_;    // (and its volume: games 12 to 15 play channel 23 again, see addItem)
    std::deque<std::pair<std::string, std::string>> pictures_;  // (name, PNG) waiting for the platform
    uint32_t picturesTaken_ = 0;
    bool cheatModeKey(uint8_t character);
    void renderFigures();
    // (Games 17 and 18: the Flags, Variables and Timers sheet of Krolmeister's own; engine_cheat.cpp.)
    std::vector<std::pair<int16_t, std::string>> flagNames_;
    bool sheetOpen_ = false;
    int sheetTab_ = 0, sheetTop_ = 0, sheetSelected_ = -1;
    std::string sheetTyped_;
    std::map<int16_t, int> sheetFlags_;
    std::map<int, double> sheetValues_;
    std::map<int, uint32_t> sheetTimers_;
    void readFlagNames();
    void openFlagSheet();
    void closeFlagSheet();
    void applyFlagSheet();
    int flagSheetRows() const;
    std::string flagSheetLine(int row) const;
    void tickFlagSheet();
    void renderFlagSheet();
    std::vector<bool> cheatInvHas_;  // (games 17 and 18: the cheat menu's inventory page, an entry per item: held)
    int cheatInvItem_ = -1;
    void fillCheatInventory();
    std::string cheatInvLine(size_t item) const;
    void showCheatStream(const std::string& name);  // (games 17 and 18: the chosen stream's details)
    std::map<std::string, std::string> cheatScenes_;
    bool hasCheatMenu() const { return has(Feature::cheatMenu); }
    // (Games 1 to 16: the makers' developer mode, one with game 17's and 18's cheat mode (cheatMode_), its keys
    // (engine_input.cpp), its start-up screens and keys (engine_menu.cpp) and its cheat sheet over a buffer of its own
    // (engine_cheat.cpp), each gated by the game's features and layouts.)
    std::bitset<256> keysHeld_;        // the keys down now, by their Windows numbers
    bool endConvo_ = false;            // (games 1 to 10) "End Convo": a conversation's end goes
                                       // back to the scene pushed
    // (Games 1 to 10) The reply marks, in the game's own values (games 1 and 2: 1 not set, 2 set; else 0 and 1), and
    // when each was set (the game's clock, game 1), kept in the saved game.
    std::array<uint8_t, 30> replyMarks_{};
    std::array<uint32_t, 30> replyMarkMs_{};
    uint8_t replyMarkOff() const { return has(Feature::replyMarksOneTwo) ? 1 : 0; }
    // (Games 1 to 15) Ctrl+V's box asked for, begun (its end on the run's clock), and whether it
    // is a quote; the quote last shown (counted up before each, from 0 at the start); the game won once (the original's
    // settings-file line, Krolmeister's store standing in for it).
    bool buildLine_ = false, buildLineBegun_ = false, buildLineQuote_ = false, wonMark_ = false;
    uint32_t buildLineUntil_ = 0;
    int quoteNumber_ = 0;
    void renderVersionBox();
    void wonMarkAtSceneLoad();
    bool textBoxClicked_ = false;  // see takeTextBoxClick
    // (Game 1) Its map screen (engine_map_clock.cpp, "game 1's map").
    bool mapAsked_ = false, mapOpen_ = false, mapNight_ = false, mapSoundBegun_ = false, mapOverButton_ = false;
    bool mapSoundOn_ = false;  // set as the map's day or night sound starts, cleared by a scene entry's stop
    std::array<uint16_t, 7> mapAccess_{1, 1, 1, 1, 1, 1, 1};  // (game 1 uses the first four; game V01 all seven)
    int mapHover_ = -1;
    uint32_t mapMs_ = 0;
    std::unique_ptr<Video> mapFilm_;
    Surface mapFrame_;
    void openMap();
    void tickMap(uint32_t deltaMs);
    void leaveMap(int place);
    void renderMap();
    bool mapButtonLive() const;
    Rect mapRect(size_t at) const;
    Rect mapButtonRect() const;  // the frame's map button (game 1 its MAP chunk's, game V01 its summary's)
    // (Game 1) The map's night: both these event flags set as it opens; and each place's access word as it opens, by
    // day and by night.
    static constexpr std::array<int16_t, 2> kMapNightFlags{40, 95};
    static std::array<uint16_t, 4> mapAccessAtOpening(bool night) {
        return night ? std::array<uint16_t, 4>{1, 0, 1, 0} : std::array<uint16_t, 4>{1, 1, 1, 1};
    }
    // (Game V01) Its map's look (0 day, 1 night, 2 between, 3 storm), the map button's opening picture (0 to 7) and
    // which way it runs, the map shown (the opening done), the place chosen, and the next step's time on mapMs_; the
    // film's frame shown and the time of its next step on mapMs_.
    static constexpr size_t kMapWithLooksSize = 1018;
    int mapLook_ = 0, mapButtonFrame_ = 0, mapChosenPlace_ = -1, mapFilmFrame_ = 0;
    bool mapOpening_ = true, mapShown_ = false;
    uint32_t mapButtonStepAt_ = 0, mapFilmStepAt_ = 0;
    void openMapWithLooks();
    void tickMapWithLooks(bool released);
    void startMapClosing(int place);
    void leaveMapWithLooks();
    void renderMapWithLooks();
    // (Game V01) The lightning its map's storm look and its storm in play run (engine_palette.cpp, "the storm (
    // game V01)"): the run, whether it is on (the original's word for it), and its steps.
    LightningRun storm_;
    bool stormOn_ = false;
    void setStormForScene();
    void runStorm();
    void putStormBack();
    void returnToPlay();
    // (Game V01) The palette part of the secondary film (51 or 52) last put in force, and the film's record, which
    // the way back from the map puts in again while that film still runs (see leaveMapWithLooks).
    struct SecondaryFilmPalette {
        const Record* film = nullptr;
        std::string name;
        uint16_t first = 0, count = 0;
    };
    SecondaryFilmPalette secondaryFilmPalette_;
    // (Game V01) Whether the whole pointer picture shown lies inside a rectangle of the frame, both edges in, as its
    // play's hover tests the frame's map and clock buttons.
    bool pointerPictureWithin(const Rect& area) const;
    // (Game V01) Its clock (engine_map_clock.cpp, "the clock (game V01)"): the clock shown, its step (1 the pictures
    // running, 2 open and waiting), the way they run, the picture (0 to 7), the hands shown, and the next step's and
    // the closing's times on frameClockMs_, which runs while the game or the map runs.
    struct FrameClock {
        bool shown = false, opening = true, hands = false;
        int step = 0, frame = 0;
        uint32_t nextMs = 0, closeMs = 0;
    };
    FrameClock frameClock_;
    uint32_t frameClockMs_ = 0;
    // (Games 5 to 15) the clock switched off: CLOK's byte at 774 as the
    // game starts, then the clock records' modes 3 and 4 (see BumpPlayerClock); not reset by a new game, not saved.
    bool clockOff_ = false;
    // (Games 3 to 9) whether the frame's clock is game 2's (see clickClock).
    bool frameClockSwitchable() const { return has(Feature::frameClockSwitchable) && boot_.clockChunk.size() >= 774; }
    // (Games 3 to 9) a clock puzzle (170) under way, which keeps the frame's clock button cold (see clockButtonLive).
    bool clockPuzzleRunning() const;
    Surface objectsPicture_;  // (game V01) the objects' picture (OB0), its see-through index left out
    bool overClockButton() const;
    bool clockButtonLive() const;
    void clickClock();
    void tickClock(uint32_t deltaMs);
    void tickClockDoor();  // (game 2: its clock's own run; see overClockButton)
    void clockSound();  // (games 2 to 9: the clock's click; see clockSound)
    void renderClock();
    void drawObjects(const Rect& source, int32_t x, int32_t y);
    std::string buildLineText();
    bool hasDeveloperMode() const { return has(Feature::developerMode); }
    void developerKeyScreens(int code);  // (game V01: its own keys; see developerKey)
    void developerKey(int code);
    void takeScreenPicture();
    void renderDeveloperFigures();
    // The start-up screens: each a picture (and a film over it) shown for 4 s or until the left button is held;
    // the keys N with D or C read at the end of the one marked.
    struct StartupStep {
        std::string picture, film;
        bool keys = false, company = false;
        // (The chunk's point for its picture and film (PLGO's, games 3 to 15; LG's, 16 and 17), not centered; a click
        // ends it in 16 and 17, the left button held in 1 to 15.)
        bool placed = false, click = false;
        int32_t x = 0, y = 0;
        // (The chunk's sound, begun with the film's first frame when there is a film; in games 3 to 15 the logo also
        // waits for it to end.)
        std::string sound;
        uint16_t soundChannel = 0, soundVolume = 100;
        uint32_t soundLoops = 1;
        bool waitsForSound = false, soundBegun = false;
    };
    std::vector<StartupStep> startupSteps_;
    size_t startupAt_ = 0;
    bool startupActive_ = false, startupCanContinue_ = false;
    uint32_t startupMs_ = 0;
    std::shared_ptr<const Surface> startupPicture_;
    std::unique_ptr<Video> startupFilm_;
    Surface startupFrame_;
    void beginStartupStep();
    void tickStartup(uint32_t deltaMs);
    void endStartup(int keys);  // 0 none (the menu), 1 N with D, 2 N with C
    void renderStartup();
    // The cheat buffer: the game's state as the sheet edits it, applied as a whole (Krolmeister's own form,
    // kept as the cheat file under the package's name for it).
    struct CheatBuffer {
        bool restart = true;
        uint16_t scene = 0, frame = 0, top = 0, difficulty = 0;
        uint16_t paletteIndex = 0;  // (game V01) the palette index the scene is entered with (its General page's box)
        uint32_t minutes = 0;
        uint8_t character = 0;
        std::vector<uint8_t> flags;
        std::vector<bool> items;
        int16_t hand = -1;
        std::array<uint8_t, 30> logic{};
        std::array<uint32_t, 30> logicMs{};  // (game 1: when each was set)
        std::array<Timer, 16> timers{};
        std::array<int32_t, 3> hints{};
        std::string slider;
        std::vector<double> values;
        std::map<uint16_t, uint32_t> sceneCounts;
        std::vector<double> resources;  // (games 12 to 16: the resource amounts the Values page's last boxes edit)
        // (Game 16: the amounts of the characters not played, by character, as the original's table keeps them.)
        std::map<uint8_t, std::vector<double>> otherResources;
    };
    CheatBuffer cheatBuffer_;
    std::string cheatFile_;  // the cheat file's name (games 1 to 15: from the boot's LOAD chunk; 16: the original's)
    CheatSheetForm cheatForm() const;  // the cheatForm layout's value, liveEditsTitledBySet when the game has none
    void resetCheatBuffer();
    void reloadCheatBuffer();
    bool applyCheatBuffer();
    Bytes cheatBufferBytes() const;
    bool readCheatBuffer(const Bytes& bytes);
    bool loadCheatFile();
    void saveCheatFile();
    // The sheet: its pages are the original's dialogs (from the package), drawn and run here.
    struct DialogControl {
        uint16_t id = 0;
        uint8_t kind = 0;  // see engine_cheat.cpp
        uint32_t style = 0;
        std::string text;
        Rect at;  // in the dialog's own units
    };
    struct DialogPage {
        uint16_t resource = 0;
        std::string title;
        int32_t width = 0, height = 0;
        std::vector<DialogControl> controls;
    };
    std::vector<DialogPage> devPages_;
    bool devSheetOpen_ = false;
    int devPage_ = 0, devSet_ = 0, devBox_ = -1;  // the page shown, the sheet asked (games 1
                                                  // to 3), the events box's page
    uint16_t devFocus_ = 0;                       // the edit box being typed into
    std::string devTyped_, devSearch_;
    int devListTop_ = 0, devTimer_ = 0, devTrigger_ = 0;
    std::string devTitle_, devMessage_;  // the sheet's title; a message box's words over it (OK shuts it)
    std::map<uint16_t, int> devListTops_;  // each list's top line, by its control
    std::map<uint16_t, int> devChoices_;   // each choice's line (games 12 to 16's Events
                                           // filters: 0 All, 1 False, 2 True)
    uint16_t devOpenChoice_ = 0;           // the choice whose drop-down list is open (0: none)
    int devValuesFirst_ = 0, devFloatsFirst_ = 0;  // (games 12 to 16) the Values windows' first indexes
    uint16_t devSpinHeld_ = 0;   // the spin held down, stepping again every 300 ms
    int devSpinStep_ = 0;
    uint32_t devClockMs_ = 0, devSpinNextMs_ = 0, devLastClickMs_ = 0;
    uint16_t devLastClickId_ = 0;
    static bool parseDialog(const std::string& bytes, DialogPage& page);
    // A dialog's keyboard state as the system's dialog manager keeps it: the control with the focus, and the button
    // the space bar holds down (see dialogKey, engine_dialogs.cpp).
    struct DialogFocus {
        uint16_t focus = 0, spaceHeld = 0;
    };
    static void dialogFocusFirst(const DialogPage& page, DialogFocus& f);
    static uint16_t dialogKey(const DialogPage& page, DialogFocus& f, int code, bool down, bool shift);
    static uint16_t dialogDefaultButton(const DialogPage& page, const DialogFocus& f);
    // (Game V01) The title's launcher, a program apart from the game's that the player starts first: its dialog (from
    // the package), drawn and run here before the start-up screens (engine_launcher.cpp, "the launcher").
    bool launcherOpen_ = false, launcherSeen_ = false, launcherCanContinue_ = false;
    DialogPage launcherPage_;
    uint16_t launcherPressed_ = 0;      // the button pressed, acted on as it is let go over it
    std::unique_ptr<Video> launcherClip_;  // the opening clip while it plays (the dialog hidden)
    Surface launcherFrame_;
    uint32_t launcherClipMs_ = 0;
    DialogFocus launcherFocus_;        // the dialog's keyboard focus (see dialogKey)
    uint16_t launcherCommand_ = 0;     // a command the dialog's keys gave, acted on at the next tick (2: Escape's)
    bool openLauncher(bool canContinue);
    void tickLauncher(uint32_t deltaMs);
    void renderLauncher();
    void stopLauncherClip();
    void openDevSheet(int set);
    void closeDevSheet(bool apply);
    void devSpin(uint16_t id, int step);
    std::vector<std::pair<int16_t, std::string>> devClassLines(uint16_t id) const;
    std::vector<std::string> devListLines(const DialogPage& page, uint16_t id) const;
    std::vector<std::string> devChoiceLines(uint16_t id);
    int devItemOf(const DialogPage& page, uint16_t id) const;
    double* devValueSlot(const DialogPage& page, const DialogControl& c, bool storing = false);
    void tickDevSheet(uint32_t deltaMs);
    void renderDevSheet();
    void devControlClicked(const DialogPage& page, const DialogControl& c, int32_t x, int32_t y, const Rect& place);
    void devStore(const DialogPage& page, uint16_t id, const std::string& typed);
    std::string devShown(const DialogPage& page, const DialogControl& c) const;
    bool devChecked(const DialogPage& page, const DialogControl& c) const;
    std::vector<std::pair<int16_t, std::string>> devFlagLines() const;
    void openCheat();
    void closeCheat();
    void commitCheat();
    void tickCheat();
    void cheatAction(const ndui::Action& a, const std::string& sender);
    bool arrowsRequested_ = false, arrowsWanted_ = false;
    bool spaceRequested_ = false, spaceWanted_ = false;
    bool rightDown_ = false, rightWasDown_ = false;
    bool pointerShown_ = false;
    // The shape chosen this tick: a kind (or an item, if item is not -1) and whether it is
    // the "over something" picture.
    int32_t pointerKind_ = 0;
    Screen screen_now_ = Screen::Game, helpCameFrom_ = Screen::Game, creditsCameFrom_ = Screen::Menu;
    std::shared_ptr<const Surface> screenPicture_;
    // (Game V01) the load and save screen's picture keyed by the summary's see-through index, which its pressed looks
    // are copied from; empty otherwise.
    std::shared_ptr<const Surface> pressSheet_;
    bool quitAsked_ = false;
    std::function<bool(const std::string&)> linkOpener_;
    std::shared_ptr<SaveStore> saves_;
    std::string saveName_;       // the name typed or picked on the Load & Save screen
    size_t savePage_ = 0;        // which page of saved games the list shows
    // The menu's "more" pages are showing: scenes of the game, shown in place of the game under way,
    // which is kept aside meanwhile and brought back when the menu next comes up.
    bool morePages_ = false;
    Bytes keptForMore_;
    uint32_t saveBlinkMs_ = 0;  // runs while a name is typed, for the typing mark
    std::vector<Drawable> held_;
    uint32_t heldUntilMs_ = 0;  // 0 while the scene that held the pictures is showing; else when they go at the latest
    bool unsaved_ = false;       // a scene has been entered since the game was last saved or loaded
    bool justRestored_ = false;  // the next scene entered is the one a saved game opens on
    uint8_t randomFilmMarks_ = 0;  // (game 13) see randomFilmMarks
    // (Games 12 to 15) the cell phone's word: set when the phone puts up its scene,
    // cleared when that scene is popped and at a new game; a scene with no art drops records 75, 76 and 81 while set.
    // It is not kept in saved games, nor touched by a load, as in the originals.
    bool phoneSceneUp_ = false;
    std::string endMessage_, endCaption_;  // see endProgramWithMessage
    std::string invalidRecord_;            // see noteInvalidRecord
    std::map<std::string, std::string> placedPrograms_;  // the packaged programs placedText reads, each read once
    int32_t interfacePointer_ = -1;  // (game 17) the pointer the panels set through Engine_Cursor; -1 the scene's
    bool interfacePointerLit_ = false;        // (game 17) the pointer lit through Engine_CursorHot
    bool sceneNoArt_ = false;         // the scene now is one with no art of its own (its video word NO_ART_SCENE)
    bool inNoArtScene_ = false;          // (game 16) the scene now is one with no art of its own
    uint16_t noArtEnteredFrom_ = kNoScene;  // (game 16) the scene that no-art scene was entered from
    uint16_t figuresFrame_ = 0;      // (game 16) the frame the figures' scene line shows
    bool startKeepsSounds_ = false;  // (games 10 and 11) a load stops no sound itself: start() leaves the channels be
    std::vector<Bytes> pendingRecordStates_;  // applied in loadScene after fresh records are created
    std::vector<uint32_t> pendingRecordKeys_;  // each state's record: its scene and place in it (none from an older save)
    int queryFor_ = 0;           // what the question on screen was asked for
    bool saveTyping_ = false;    // the name field has been clicked: keys go to it
    // (Games 1 and 2) The button pressed (-1 none; on the slot screen 0 to 21, or 22 for Cancel), the piece of the
    // picture it shows and where, the time left and the channel of its sound; the slot whose name is typed (-1 none),
    // where in it the typing goes, and the slots' names.
    struct ButtonPress {
        int button = -1;
        Rect look, place;
        uint32_t leftMs = 0;
        int channel = -1;
    } buttonPress_;
    int slotTyping_ = -1;
    size_t slotCursor_ = 0;
    std::array<std::string, 7> slotNames_;
    std::array<bool, 7> slotUsed_{};
    // (Games 6 and 7) The slot button waiting on a question's answer, whether the save and load questions have been
    // asked, and the name the replace question goes by (the slot's name as its typing began, or as last asked about).
    int slotPending_ = -1;
    bool slotAskedSave_ = false, slotAskedLoad_ = false;
    std::string slotKnownName_;
    uint32_t savedNoticeMs_ = 0; // how much longer "game saved" shows
    std::vector<std::string> namesAtSave_;  // (game 12-15) the list as it was read before
                                            // the save, shown under the notice
    const Record* talking_ = nullptr;  // the conversation that has the floor
    friend class Phone;
    Phone phone_;
    struct ListEntry {
        std::string key;
        uint16_t mark = 0;
        int16_t flag = kNoFlag;
    };
    std::map<uint16_t, std::vector<ListEntry>> lists_;  // made afresh each time the notebook opens (kept in game 15)
    std::set<std::string> tickedTasks_;                 // the tasks the player has ticked; kept in saved games
    // (Game 15: each character's notebook is its own and kept: its lists, which the notebook's
    // making only adds to, the tasks ticked, and the entries listed so far, by which a new one lights the bar's icon.
    // The one played keeps them in lists_, tickedTasks_ and knownEntries_; these are the others', by the boot file's
    // list. A brother played for the first time takes over the other's; a new game clears only the first played's.)
    struct CharacterNotebook {
        std::map<uint16_t, std::vector<ListEntry>> lists;
        std::set<std::string> ticked;
        std::vector<std::string> known;
    };
    std::vector<CharacterNotebook> characterNotebooks_;
    // (Game 15) The real task list while the notebook shows the text that stands in for it above the junior level.
    std::optional<std::vector<ListEntry>> tasksAside_;
    void restoreTasks();
    bool prepping_ = false, listsReady_ = false;
    uint16_t prepNext_ = kNoScene;
    struct NotebookLine {
        size_t entry = 0;
        int32_t top = 0, height = 0, indent = 0;
        std::shared_ptr<const Surface> text;
    };
    std::vector<NotebookLine> notebookLines_;
    int notebookTab_ = 0;
    // (Games 10 to 15) the notebook's buttons at work: the close button's and each tab's press time left (-1 none);
    // a task ticked: its stage (1: its click heard, its line to come; 0 none) and the time left before the line.
    int32_t notebookClosePressMs_ = -1;
    std::array<int32_t, 2> notebookTabPressMs_{-1, -1};
    int notebookTickStage_ = 0;
    int32_t notebookTickMs_ = 0;
    void sayNotebookLine(const std::array<std::string, 3>& lines);
    int32_t notebookScroll_ = 0, notebookHeight_ = 0;
    int32_t notebookMargin_ = 0;  // the notebook's text from its area's left edge
    Surface behind_;  // the game's picture under a pop-up
    Surface withoutPointer_;
#ifdef KROL_TEST_TOOLS
    TestPointerDrawn testPointer_;
    bool testPointerWatch_ = false;
    Surface testUnder_;
#endif
    // A bar icon's standing: by its scene ranges, off everywhere, or on everywhere.
    enum class IconRule : uint32_t { ByRanges, Off, On };
    struct IconState {
        IconRule rule = IconRule::ByRanges;
        std::vector<std::pair<uint16_t, uint16_t>> offIn;  // ranges of scenes, both ends included
        std::vector<uint8_t> remark;  // for each range, which remark a click gets there (see clickOffIcon)
    };
    std::array<IconState, 6> icons_;
    // Something new behind an icon: up to three reasons each (the inventory: an item; the notebook: a
    // journal entry, a task; the phone: a number, a message, a link). The icon is lit while any holds.
    std::array<uint8_t, 5> iconNews_{};
    std::vector<std::string> knownEntries_;  // the notebook's entries seen so far, to tell a new one
    bool knownEntriesFresh_ = false;         // false until the lists have been built once since
                                             // a game began or was loaded
    void clickOffIcon(const BarButton& button);
    TextKind textKind_ = TextKind::Notice;
    Bytes secondChance_;  // kept while the program runs
    Settings settings_;
    int sliderHeld_ = -1;  // the set-up slider being dragged
    // (Games 1, 2 and V01: the set-up sliders' shares as the games keep them, and the pointer's last place along the
    // one held; see tickScreen and leaveSetupShares.)
    std::array<float, 3> setupShares_{};
    int32_t setupLastX_ = 0;
    bool setupDrift_ = false;  // (see setSetupDrift)
    std::shared_ptr<const Surface> creditsText_;
    size_t creditsPage_ = 0;  // (game V01) which of the names' pictures passes now
    uint32_t creditsMs_ = 0;
    // (Game V01) the names' pass as the original keeps it: the part of the picture shown and where (rectangles taking
    // in their right column and bottom row), the phase (0 coming in at the foot, 1 passing, 2 going out at the top),
    // and when the next step is due (creditsMs_'s count).
    struct CreditsPass {
        Rect source, place;
        int phase = 0;
        uint32_t nextMs = 0;
    } creditsPass_;
    void beginCreditsPage();
    void stepCreditsPass();
    std::string screenSoundPlaying_;
    bool gameUnderWay_ = true;  // whether "Continue Game" has a game to go back to
    int16_t pointerItem_ = -1;
    bool pointerOver_ = false;
    std::shared_ptr<const Surface> pointerPicture_, itemPointerPicture_;
    std::map<std::string, int32_t> remembered_;
    std::map<std::string, std::string> keptText_;
    bool keyboardRequested_ = false, keyboardWanted_ = false;
    bool plainKeysRequested_ = false, plainKeysWanted_ = false;
    std::bitset<256> keyCodesRequested_, keyCodesWanted_;
    Rect typingArea_;
    // Which pointer shapes are ways to move, and which way (from the package); and, kept as they are
    // found, which scenes hold a conversation. Both are for the modern presentation's marks.
    std::map<int32_t, std::string> pointerMoves_;
    mutable std::map<uint16_t, bool> sceneTalks_;
    bool sceneTalks(uint16_t scene) const;
    std::string placesNow() const;
    int32_t placeShape(const Record& record, bool held, bool& overItem) const;
    bool settingsAsked_ = false;
    // (Game 16, whose menu is in its panels: the modern view's own menu is up, and the game stands still.)
    bool panelMenu_ = false;
    bool lostToSecondChance_ = false;  // (game 16: a game just lost, to go back to its second
                                       // chance at the next tick)
    std::string loadNamed_;            // (game 18: a named save to put back at the next tick)
    std::string viewStream_;           // (game 17: the stream of the item last looked at, "INVSTR_" and its name)
    // (Which resource is money, and its currency, as the package says; -1 where it says none.)
    int32_t moneyResource_ = -1;
    std::string moneyCurrency_, moneyIcon_;
    std::vector<std::string> iconVariants_;
    std::vector<std::string> iconThemes_;  // (each character's look of the modern view's controls,
                                           // as the package names them)
    // Game 16: the buttons of its bar (the panel holding the inventory's), as the modern view numbers them, with
    // each control's name; see panelBar in engine.cpp.
    std::vector<std::pair<uint32_t, std::string>> panelBar() const;
    // Games 16 to 18: every "Show"/"Hide" button of every panel, for the modern view's elements: the bar's by
    // panelBar's numbers, any other from kPanelButtonFirst in the panels' order, a "Show" button and its "Hide" twin
    // under one number; each with its control's name and what it shows (the name less its "Show" or "Hide").
    struct PanelButton {
        uint32_t id = 0;
        std::string name, what;
        bool inBar = false;
    };
    std::vector<PanelButton> panelButtons() const;
    std::string panelShownText(const ndui::Control& c) const;  // (games 16 to 18) what a read-out shows now
    bool moneyShown() const;  // whether the game shows the player's money now (see uiFacts)
    // Whether the classic view's text pop-up is up now, and its place, in either view (see renderText).
    bool classicTextPopup(Rect& place) const;
    static constexpr uint32_t kPanelButtonFirst = 40;
    std::string pointerNow() const;
    Outline outlineOf(const Rect& place) const;
    Outline shapeOf(const Record& record) const;
    bool isItsOwnTarget(const Record& record) const;
    // Whether the scene is the face of a device (a computer's screen, a telephone): what can be touched there
    // is plain already, so nothing in it is outlined or made to shimmer. The package names such scenes' art.
    bool onDevice() const;
    std::vector<std::string> deviceArt_;
    std::string sceneArt_;
    bool touches(const Record& record, int32_t vx, int32_t vy) const;
    Rect placeArea(const Record& record) const;
    int32_t coveredTop_ = -1, coveredBottom_ = -1;
    bool shapedTargets_ = false;
    int32_t leastTarget_ = 32;
    mutable int outlineWork_ = 1;  // how many more outlines may be worked out before the next tick
    mutable std::map<std::string, Outline> outlines_;  // kept as they are worked out
    // For each place of a scene: how many different sets of pictures an outline has been worked out for there.
    // A place where the pictures keep changing (a clip playing over it) is given up on: see outlineOf.
    mutable std::map<std::string, int> outlineTries_;

    // Output
    Surface screen_;
    std::map<std::string, std::shared_ptr<const Surface>> keptPictures_;
    // (Game 14) the count in the names of the award pictures, from 0 at the game's start
    // (here the engine's making), one up a picture, not saved.
    uint32_t keptPictureCount_ = 0;
    AwardBook awards_;  // the title's book of awards (awards.h)
    uint64_t framesDrawn_ = 0;  // see framesDrawn
    bool cameraOpen_ = false;
    bool rolloverClickHeld_ = false;   // see rolloverClickHeld
    int16_t cameraItem_ = -1;
    int32_t cameraX_ = 0, cameraY_ = 0;
    Rect cameraBox() const;
    void takeCameraPicture();
    std::shared_ptr<const Surface> cameraPicture_;
    std::shared_ptr<const Surface> frame_;
    std::vector<Drawable> drawables_;
};

}  // namespace krol::game
