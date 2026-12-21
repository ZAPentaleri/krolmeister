// Part of the Krolmeister Project (2019-2026).

// Action records: the scripted pieces of a scene. Each scene file lists them;
// every tick the engine runs those whose dependencies hold.
#pragma once

#include "../engine.h"

namespace krol::game {

// A condition on a record. Parenthesised groups nest as children.
struct Dependency {
    uint16_t type = 0;
    int16_t label = 0;
    int16_t condition = 0;
    // (Games 1 and 2, game V01: the value byte as stored, which `condition` turns into the later engines' meaning
    // for the inventory kind; game V01's DebugOutput check reads it, see evaluateLeaf.)
    int16_t stored = 0;
    bool orNext = false;
    int16_t hours = 0, minutes = 0, seconds = 0, milliseconds = 0;
    int64_t timeMs = 0;
    bool satisfied = false;
    bool decided = false;  // random and default dependencies are settled once
    bool held = false;     // (game 1) the condition's held mark: once it holds it is not
                           // tested again (reset clears it)
    std::vector<Dependency> children;

    void reset();
    // Whether this or a dependency within it holds only up to a moment of a timer (a timer at, or below, a time):
    // a place so timed is open for a moment only.
    bool timedWindow() const;
};

// A place a record can be touched at, for surveys of a game's scenes: the frame of a turning view it is
// on (-1: every frame), its rectangle in the scene picture, and the pointer shape the game shows over it.
struct Place {
    int32_t frame = -1;
    Rect area;
    uint16_t cursor = 0;
};

// Something a record can bring about, for the report tests plan a play-through from: a change to a scene ('s'),
// an event flag given a value ('f'), an item given or taken ('i'), the game won ('w'), or the replies ('p')
// and the goodbye ('g') that the game's program adds for the character of that number. when: further
// conditions of its own, as text ("f1234=1&i5=1|f1300=0"), empty if none.
struct Fact {
    char what = 's';
    int32_t number = 0;
    int32_t value = 1;
    std::string when;
};

class Record {
public:
    enum class State { Begin, Run, Trigger };
    enum : uint8_t { kOneShot = 1, kRepeating = 2 };

    virtual ~Record() = default;
    virtual void read(In& in) = 0;
    // The same, for records that need the game's tables while reading. By default just read().
    virtual void readWith(In& in, Engine& engine) {
        (void)engine;
        read(in);
    }
    virtual void execute(Engine& engine) = 0;
    // The video this record plays, if that is what it does. Lets the clip of the scene
    // that follows be made ready ahead of time.
    virtual std::string videoName() const { return ""; }
    // For a record that is playing a clip: its name, the frame showing, and where in the
    // viewport it is drawn. False for every other record, and when nothing shows.
    virtual bool clipShowing(std::string& name, uint32_t& frame, Rect& area) const {
        (void)name, (void)frame, (void)area;
        return false;
    }
    // A command for a random movie, from a control record: 0 stop, 1 hold and hide, 2 go on.
    virtual void randomMovieControl(Engine& engine, int command) { (void)engine, (void)command; }
    // A film of this record's named by a control record (game 15): 0 stop, 1 hold, 2 go on, 3 stop
    // once the play under way ends. True if the record plays that film.
    virtual bool namedMovieControl(Engine& engine, const std::string& name, int command) {
        (void)engine, (void)name, (void)command;
        return false;
    }
    // A film record playing the film of this name takes this volume (game 14's film volume record).
    virtual void filmVolume(Engine& engine, const std::string& name, uint8_t volume) { (void)engine, (void)name, (void)volume; }
    // Whether the record stays when the next scene has no artwork of its own.
    virtual bool survivesNoArtScene() const { return false; }
    // Games 15, 17 and 18: the record is going with the scene it belongs to (the original's record being torn down).
    virtual void droppedWithScene(Engine& engine) { (void)engine; }
    // A tap in the viewport, offered to every running record before hotspots are
    // tried. Returns true if the record used it.
    virtual bool tap(Engine& engine, int32_t x, int32_t y) {
        (void)engine, (void)x, (void)y;
        return false;
    }
    // (Game 9) Places of the record's picture that lead to a scene when clicked (a list page's entries); a record that
    // takes them keeps them, any other ignores them.
    virtual void takeSceneLinks(const std::vector<std::pair<Rect, uint16_t>>& links) { (void)links; }
    // A click of the right button in the viewport, offered to every running record.
    virtual bool rightTap(Engine& engine, int32_t x, int32_t y) {
        (void)engine, (void)x, (void)y;
        return false;
    }
    // A press in the viewport, offered to every running record. A record that returns
    // true has taken hold of the pointer: it gets moved() while the press lasts and
    // released() when it ends, and the press is not also a tap.
    virtual bool pressed(Engine& engine, int32_t x, int32_t y) {
        (void)engine, (void)x, (void)y;
        return false;
    }
    virtual void moved(Engine& engine, int32_t x, int32_t y) { (void)engine, (void)x, (void)y; }
    virtual void released(Engine& engine, int32_t x, int32_t y) { (void)engine, (void)x, (void)y; }
    // A key of the keyboard going down or up (by its Windows number), offered to every running record, as a game's
    // key handler hands it to the puzzle in play (games 3's and 6's raycast maze). True if the record took it.
    virtual bool windowsKey(Engine& engine, int code, bool down) {
        (void)engine, (void)code, (void)down;
        return false;
    }
    // Whether the view's turning step is left out while this record runs (games 3 to 11:
    // the main loop's step, the edges' and the arrow keys' alike, asks first whether the raycast maze runs).
    virtual bool holdsView() const { return false; }
    // The test aids (testPoint, testText, facts, namedScenes, places, choiceScenes, testSolve) are overridden only in a
    // build with them (KROL_ENGINE_QUERY, see chunk/engine.h); in a client's build every record keeps these defaults.
    // For tests of puzzles that are laid out at random: where on the viewport a named
    // thing is right now (for example the two cards of a pair). False if the record
    // has nothing by that name.
    virtual bool testPoint(const std::string& name, int32_t& x, int32_t& y) const {
        (void)name, (void)x, (void)y;
        return false;
    }
    // For tests: text the record gives under a name (for example a letter that can be typed now).
    virtual std::string testText(const std::string& name) const {
        (void)name;
        return "";
    }
    // True for records whose item-in-hand dependencies apply at the click, not before.
    virtual bool clickable() const { return false; }
    // For tests only: what the record can bring about (see Fact). Not every kind of record says.
    virtual void facts(std::vector<Fact>& out) const { (void)out; }
    // For tests only: the scenes the record runs by name on a stream beside the main one (game 17's films and
    // scripts, which no number names), so that what their records bring about can be told with the record's own;
    // each with what it is run under, as a fact's "when" (empty: whenever the record acts).
    virtual std::vector<std::pair<std::string, std::string>> namedScenes() const { return {}; }
    // For surveys only: every place the record can be touched at, whatever its conditions (see Place).
    virtual void places(std::vector<Place>& out) const {
        if (!hotspot.empty()) out.push_back({-1, hotspot, cursor});
    }
    // For a record that shows a character who can be clicked (an idle clip of a person): the clip's name.
    // Empty for every other record. The modern presentation marks such a place as someone to speak to.
    virtual std::string character() const { return ""; }
    // Whether this is a conversation (its line and replies), for the text pop-up that stays up through one.
    virtual bool isConversation() const { return false; }
    // For a record that is one possible reply to a character (or that character's goodbye): the reply's
    // sound, which is also the key of its words, and the scenes it can lead to. False for every other record.
    virtual bool reply(std::string& sound, std::vector<uint16_t>& scenes) const {
        (void)sound, (void)scenes;
        return false;
    }
    // For a puzzle: the area that leaves it, in the scene picture. The pointer shows the back arrow over it, as
    // the original's does. Empty for every other record.
    virtual Rect exitArea() const { return {}; }
    // The pointer shape over that area: the back arrow, unless the puzzle's record names another.
    virtual int32_t exitShape() const { return 9; }
    // Whether the record keeps the pointer hidden and the mouse from doing anything (game 16's hide-pointer record).
    virtual bool holdsPointer() const { return false; }
    // (Games 16 to 18) Whether the record has raised the pointer's hide count (a film of
    // pointer mode 2 once started): the pointer stays hidden and the mouse does nothing until the record is torn down
    // with its scene, finished or not.
    virtual bool keepsPointerHidden() const { return false; }
    // Whether the record draws the pointer itself, the ordinary one not shown (game 16's goose carried).
    virtual bool drawsPointer() const { return false; }
    // Whether that shape is shown lit there (as most of the original's puzzles set it).
    virtual bool exitLit() const { return true; }
    // For a puzzle: the pointer shape over one of its parts that can be worked, at a point of the scene picture
    // (the shapes the original sets for it). -1 where there is none.
    virtual int32_t partShape(int32_t x, int32_t y) const {
        (void)x, (void)y;
        return -1;
    }
    // Whether that shape is already a number of the later games' table of pointers (game 13 on), not to be
    // translated from the earlier games' (see choosePointer).
    virtual bool partShapeUntranslated() const { return false; }
    // Whether that shape is a number from the record's own data. In games 13 to 15 such a number is already of that
    // game's table and is not translated either (see choosePointer).
    virtual bool partShapeFromData() const { return false; }
    // Whether the game asks the puzzle for its own pointer before its way out's, so that where the puzzle names one
    // the way out's is not shown (game 15's paint; every puzzle of game 14 but the one that says otherwise
    // below, see choosePointerKind).
    virtual bool partBeforeExit() const { return false; }
    // (Game 14) Whether the game asks the way out before the puzzle's own pointer (its grid keypad).
    virtual bool exitBeforePart() const { return false; }
    // Whether that shape is shown lit there. Lit unless the puzzle says otherwise.
    virtual bool partLit(int32_t x, int32_t y) const {
        (void)x, (void)y;
        return true;
    }
    // Whether a part only lights the pointer, its shape (or the held item's pointer) kept as the frame began.
    virtual bool partLightsOnly() const { return false; }
    // For tests only: for a conversation showing replies, the scene each one leads to, in the order shown.
    virtual std::vector<uint16_t> choiceScenes() const { return {}; }
    // Where the record came from: its scene, and its place among that scene's records (as the facts report
    // counts them).
    uint16_t fromScene = 0, fromIndex = 0;
    // For tests only: ends a puzzle as if it had just been solved, without playing it. False for a
    // record that is not a puzzle, or not running.
    virtual bool testSolve(Engine& engine) {
        (void)engine;
        return false;
    }
    // Mid-play puzzle state beyond flags and values (board positions, etc.); empty for most records.
    virtual Bytes saveState() const { return {}; }
    // Called on each running record as the player saves the game, before it is written (game 12's torn letter).
    virtual void beforeSave(Engine& engine) { (void)engine; }
    virtual void restoreState(const Bytes&) {}

    // Ends this run: a one-shot record is done; a repeating one waits for its
    // dependencies to hold again.
    void finish();

    std::string description;
    uint8_t type = 0;
    uint8_t execType = kOneShot;
    // Whether it is set to run again once it ends (set by loadRecord from its run kind: games 1 to 15 kind 2,
    // games 16 to 18 every kind but 1), and whether its kind can (games 16 to 18: see loadRecord); one that is set
    // to but cannot runs once, finish marking it refusedAgain for the runner's warning.
    bool repeats = false, runsAgain = true, refusedAgain = false;
    // (Games 16 and 17: a record is read as it would first run) the warnings its reading gives, given at its
    // first run (Engine::firstRunRefused), and whether its reading did not take its own data exactly: game 17 then
    // never runs it, game 16 runs it that once.
    std::vector<ReadWarning> readWarnings;
    bool wrongSize = false, sizeDropped = false;
    // (Game 16) the warnings given again each time a record of the wrong size that runs again reads its data anew.
    std::vector<ReadWarning> rereadWarnings;
    // (Games 16 to 18, run kind 3) the range of the random wait before each later run, in milliseconds; finish marks
    // waitAgain, and the runner draws the wait and keeps the time before which it does not run in againAtMs.
    uint32_t againFromMs = 0, againToMs = 0;
    bool waitAgain = false;
    uint32_t againAtMs = 0;
    bool puzzle = false;      // made for one of the package's puzzle mechanics
    Dependency dependencies;  // the root group
    bool active = false;
    bool done = false;
    State state = State::Begin;
    bool hasHotspot = false;
    Rect hotspot;             // viewport coordinates
    uint16_t cursor = kCursorHotspot;
    int16_t cursorItem = -1;  // when not -1, the pointer over the place is this item's own, lit (see InteractiveVideo)
    bool cursorPlain = false;  // the place sets no shape: the view's own pointer (arrow or held item) shows, unlit
    bool cursorUnlit = false;  // the place's shape is shown unlit (game 11's jigsaw and arranging handles)
    int16_t itemWanted = -1;  // set while checking a click: the item a failed dependency asked for
    int16_t itemUsed = -1;    // set while checking a click: the held item a dependency accepted
    int32_t onceADayDay = -1;  // (game 1) the day a once-a-day condition last held; -1 as the scene loads
};

// Builds a record from an ACT chunk. Returns nullptr, after logging why, for
// record types the engine cannot run yet. The chunk itself, when given, lets game 16's reading go on past the record's
// end into its file (see In::readOn).
std::unique_ptr<Record> loadRecord(const Bytes& chunk, Engine& engine, const Chunk* whole = nullptr);

// Works out record.dependencies.satisfied. With atClick false, item-in-hand
// dependencies of clickable records count as met.
void evaluate(Record& record, Engine& engine, bool atClick);

}  // namespace krol::game
