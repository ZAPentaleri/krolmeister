// Part of the Krolmeister Project (2019-2026).

// Runs a game without a screen, driven by a script, and saves pictures of what
// the engine draws. For checking the engine on a device or emulator.
//
//   krolrun <package> <output folder> <script file>
//
// Exits with 0 if every "expect" held, 1 otherwise.
//
// Script lines (blank lines and lines starting with # are ignored):
//   wait MS            run the game for MS milliseconds
//   tap X Y            press and release at screen position X, Y
//   tap @NAME          the same, at a place the running puzzle names (see Record::testPoint)
//   point NAME         print where the running puzzle's place NAME lies, without clicking it
//   hold X Y MS        press at X, Y for MS milliseconds
//   follow @NAME MS    press at the place the running puzzle names and keep the button down, moving with the
//                      place as the puzzle goes on naming it, until it names it no more or MS have gone
//   move X Y           move the pointer to X, Y with no button down (hover)
//   move hotspot       the same, to the middle of the first live hotspot; move clear: to a spot over none
//   move @NAME, rclick @NAME   the same, at a place the running puzzle names
//   take N             put inventory item N in hand (-1: put back what is in hand)
//   view N             take item N as from the inventory: one that is looked at opens its own scene
//   settle             while there is nothing to click and nothing to answer, let the game run on (two minutes
//                      of its time at most)
//   startmenu new|saved   show the menu as when the game is first run, without or with a game to continue
//   settings V M E on|off on|off   the player's set-up choices: voice, music, effects, captions, auto move
//   phone              open the phone, as its bar icon does
//   notebook           open the notebook, as its bar icon does (whether or not the icon is on here)
//   pointer on|off     draw the game's pointer in pictures, or not
//   expect screen NAME    fail unless the game shows NAME: game, menu or help
//   expect pointer TEXT   fail unless the pointer shape in use is TEXT ("kind 0", "kind 9 lit", "item 3", ...)
//   rclick X Y         click the right button at X, Y
//   keydown NAME       press an arrow key: left, right, up or down
//   turn -1|1          turn a turning view one step, as holding at its left (-1) or right (1) edge does
//   shot NAME          save the screen as NAME.png in the output folder
//   pointers NAME      save the game's pointer shapes, ten kinds to a row, as NAME.png
//   picture ART L T R B NAME   save a part of one of the game's pictures as NAME.png (L T R B 0 0 0 0: the whole)
//   marks              print what the modern presentation is told now (places by kind among it)
//   targets shaped|plain [LEAST]  whether a thing is touched on its outline where that is trusted
//                                 (modern presentation only)
//   outlines           go through every scene and list and picture the outline found for each thing in it
//   turning [N [FROM]] list the first N scenes (5), numbered FROM or more, whose own view turns, with their frame
//                      counts, entering each by a jump
//   scene N [FRAME]    jump to scene N
//   hotspots           list the clickable areas (screen coordinates)
//   flag N V           set event flag N to V
//   setvalue N V       set value N of the game's table to V
//   item N             put item N in the inventory
//   difficulty N       set the difficulty level
//   clock MINUTES      set the player's clock, in minutes after midnight
//   drag X1 Y1 X2 Y2   press at the first position, move to the second, release
//                      (or drag @FROM @TO: points a record names)
//   type TEXT          type TEXT, one character at a time
//   type @NAME         type the text the running puzzle gives under NAME (see Record::testText)
//   key N              type the character with code N (8 is backspace, 13 is enter)
//   choose N           pick the Nth choice on screen (0 is the first)
//   bar N              press the bar's button N as the modern view numbers it (Engine::pressBarButton)
//   uipress NAME       press the interface control NAME (the rest of the line), as a click on it would
//   uicommand TYPE NAME  send an interface action as a record does (1 show, 2 hide, 8 enable, 9 disable) to NAME
//   character N        play as the game's Nth character (from 0), as its own switching does
//                      (Engine::changePlayerCharacter)
//   menudo WHAT [NAME] one of the modern view's menu's things (Engine::menuDo)
//   seed N             deal random choices from seed N from here on (every script starts from seed 1, so that a
//                      test plays the same way each time it is run)
//   expect visits S N  fail unless scene S has been entered at least N times
//   expect flag L V    fail unless event flag L holds V
//   expect hour H      fail unless the player's clock shows hour H (0 to 23)
//   resource N V       give the player V of the game's resource N (money, fuel and the like, where a game has them)
//   expect item I V    fail unless item I is carried (V 1, in the inventory or in hand) or not (V 0)
//   expect resource N V   fail unless the player has V of resource N, to the nearest whole
//   expect set L V     fail unless event flag L was given the value V at some point in this run
//   expect notset L V  fail if event flag L was given the value V at any point in this run
//   expect frame S F   fail unless the game is in scene S with its view at frame F (prints the frame and the count)
//   while scene N      repeat the lines up to "end" for as long as the game is in scene N (at most 500 times);
//                      the lines stop mid-way if the scene is left
//   end                closes "while"
//   expect log TEXT    fail unless a line of the engine's log contained TEXT
//   expect text NAME TEXT   fail unless the running puzzle gives exactly TEXT under NAME (see Record::testText)
//   expect iff-log L V TEXT   fail unless "flag L was given V" and "the log contained TEXT" are both true or both false
//   save [FILE]        keep the game as it is now (in memory, and in FILE in the output folder if named)
//   restore [FILE]     go back to what "save" kept, or to the state kept in FILE
//   program            run every reply and goodbye routine taken from the game program
//   solve              end the scene's puzzle as if it had just been solved (a test hook; the generated puzzle
//                      scripts are what test the solving itself)
//   places             write places.txt in the output folder: every touchable place of every scene, with its
//                      rectangle and pointer shape (see Engine::describePlaces); for surveys of a game
//   records N          write records-N.txt in the output folder: every record of scene N as the package gives it,
//                      its type, mechanic, length, description and bytes in hex; for surveys of a game's data
//   facts              write facts.txt in the output folder: for every record of every scene, what it waits for
//                      and what it can bring about (see Engine::describeGame); for planning a play-through. What
//                      the engine said while reading them goes in facts-log.txt
//   explore SECONDS [SEED [SCENE...]]   play the game automatically (the scenes: report the hours at which it
//                      stood in them) for SECONDS of real time: click live hotspots, pick
//                      replies, wait, take items in hand, going back to kept states to try other ways. Prints
//                      how far it got and every problem the engine logged, and writes the way to the state
//                      that got furthest as a script (explore-path.txt in the output folder)
//   presentation modern|classic   how the game is presented from here on (DD-003); it must make no difference to play
//   links FILE         run the link tests listed in FILE (made by tests/make_link_tests.py), each in a new
//                      game of its own, writing link-results.txt and link-pictures.bin to the output folder
//   walk CHANGES [SEED [EVERY]]   a long session: the automatic player's steps one after another, never going back,
//                      with a jump to a numbered scene wherever eight steps change no scene, until the scene has
//                      changed CHANGES times; every EVERY changes a measure at the walk's first scene (see walk;
//                      tools/long_session.py reads the lines)
//   puzzles [SCENE...] the puzzle sweep: every numbered scene (or those named) entered from the state reached, and each
//                      puzzle found there played by the points it names for its tests, then left as a player leaves it,
//                      a line each (see puzzleSweep; tools/puzzle_check.py reads the lines)
//   drive SECONDS [SEED]   take the game forward along the plan traced back from the win, for SECONDS of real time
//                      at most; writes drive-lineage.txt (for "relive") and drive-end.sav, and prints where it stopped
//   relive FILE [from LINE]   go again, exactly, a way that "explore" found and wrote as explore-lineage.txt (several
//                      such files joined end to end are one way); prints where the game then stands, and writes the way
//                      again with its "# at" lines as this going found them (relive-lineage.txt); "from LINE": gone on
//                      from the nearest checkpoint at or before that line (see "checkpoints")
//   nowaste on|off     relives after this make nothing nobody looks at (no fade's picture, no sound's samples; the
//                      screen is not drawn in a relive anyway), everything the game can learn the same (KROL_NO_WASTE=1:
//                      on from the start; docs/testing.md)
//   checkpoints FOLDER [EVERY] [scenes]   relives after this keep checkpoints of the whole game in FOLDER, every EVERY
//                      lines (1000) right after a line where the way puts the game back ("ahead", "fresh", "again",
//                      "reload"); with "scenes" only where the scene is another than at the last one. "checkpoints
//                      off": none (testaids/checkpoints.h)
//   explore-tries N    make the next "explore" stop after N tries as well, and write each step it takes to
//                      explore-trace.txt, so that two builds can be compared step for step
//   explore-drawn on|off   have the next "explore" draw the picture as it plays, as a watched run does
//   loadcheck [ends]   the load check (loadcheck.h): every picture, film (every frame; "ends": the first and last),
//                      sound and chunk file of the package decoded; every record of every scene read with the
//                      engine's readers, each scene entered for three frames, and every name in a scene's chunks
//                      that looks like a file's looked for among the package's; written to loadcheck.txt
//   smoke WHAT         the smoke floor's questions (tools/smoke_floor.py), each answered on a line "smoke ...":
//                      heard (frames of sound mixed and not silent since last asked), words NAME (whether the game's
//                      text tables give words for the sound NAME), keys TEXT (each character typed as a keyboard
//                      types it, Shift held for a capital, through input::Keyboard), kinds (every record of every
//                      scene whose mechanic plays a sound, a conversation, a timer or a film); in a build with
//                      KROL_TEST_TOOLS also glyphs [reset] (letters drawn as text), pointer (the game's pointer as
//                      last drawn, measured against its picture's own see-through pixels) and began (each sound a
//                      sound record began since last asked, and whether that record had words for it)
#include <deque>
#include <cmath>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <typeinfo>

#include "testaids/loadcheck.h"
#include "testaids/savepng.h"
#include "chunk/records/records.h"
#include "chunk/engine.h"
#include "testaids/explorer.h"
#include "input/keyboard.h"
#include "game/fonts.h"
#ifdef KROL_TEST_TOOLS
#include "testaids/testhooks.h"
#endif
#include "testaids/checkpoints.h"

using namespace krol;
using namespace krol::game;

namespace {

constexpr uint32_t kStepMs = 33;
constexpr uint32_t kAudioRate = 22050;

using krol::tools::savePng;

// The stand-in typefaces, for a game that asks for them (game 16 on, and V01): from the folder KROL_FONTS names, a
// folder "fonts" where this is run, or the source tree's third_party/fonts beside the program's own folder or above it
// (a copy of this program in a scratch folder under the project). With none found, texts measure nothing (a tooltip,
// sized by its text, then never shows), so that is said at the start.
// KROL_TEXT_LOOK=original|smoothed|native (or KROL_SMOOTH_TEXT=1, smoothed): the player's text setting (DD-033).
std::vector<std::string> fontsFolders;
void giveTypefaces(Engine& engine) {
    if (!engine.wantsTypefaces()) return;
    if (const auto look = krol::tools::askedTextLook()) engine.setTextLook(*look);
    size_t given = 0;
    for (const krol::lua::StandInFont& face : krol::lua::kStandInFonts) {
        for (const std::string& folder : fontsFolders) {
            try {
                engine.setFont(face.kind, openFile(folder + "/" + face.file)->readAll());
                ++given;
                break;
            } catch (const std::exception&) {
            }
        }
    }
    if (given == 0) std::printf("  NOTE: no stand-in typefaces found (set KROL_FONTS): texts will measure nothing\n");
}

std::set<std::pair<int16_t, uint8_t>> wasSet;  // every (flag, value) seen being set
std::string logSeen;                           // every log line so far
uint64_t mixedFrames = 0, heardFrames = 0;     // frames of sound mixed by run(), and those not silent ("smoke heard")

// KROL_SOUND_OFF=1: the game run as a client runs it with sound off, its mixer on the game's own clock (see
// Mixer::setGameClock): the mix pulled here then gives silence and moves nothing.
bool soundOff() {
    const char* off = std::getenv("KROL_SOUND_OFF");
    return off && std::strcmp(off, "0") != 0;
}

void run(Engine& engine, uint32_t ms) {
    std::vector<int16_t> audio(size_t(kAudioRate) * kStepMs / 1000 * 2);
    for (uint32_t done = 0; done < ms; done += kStepMs) {
        engine.tick(kStepMs);
        engine.mixer().mix(audio.data(), audio.size() / 2, kAudioRate);
        for (size_t i = 0; i + 1 < audio.size(); i += 2) {
            ++mixedFrames;
            if (audio[i] != 0 || audio[i + 1] != 0) ++heardFrames;
        }
        for (const auto& change : engine.takeFlagChanges()) wasSet.insert(change);
        for (const std::string& line : engine.takeLog()) {
            std::printf("  %s\n", line.c_str());
            logSeen += line + "\n";
        }
    }
}

// ── link tests ──────────────────────────────────────────────────────────
//
// One test: a new game, the settings given, the link's scene entered, the link's action done, and what
// was seen written down (whether the record's conditions were met, whether its outcome came about, and
// after how long). Whether that is right is judged by whoever made the list (tests/run_links.py).
//
// A line of the list:  NAME SCENE RECORD OUTCOMES LIMIT_MS PICTURES [SETTING...]
//   OUTCOMES   one or more of s<scene> f<flag>=<value> i<item>=<1|0> w (the game won), joined by commas.
//              Every flag and item named must come about; of the scenes named, any one.
//   PICTURES   0: nothing is drawn. Otherwise pictures are loaded and drawn, and that many pictures of
//              the screen are kept, equally spaced from the start of the test to its end.
//   SETTING    f<flag>=<value>  i<item> (carried)  x<item> (not carried; nothing is done, it is only
//              checked afterward)  h<item> (in hand)  c<minutes> (the clock)  d<level> (difficulty)
//              n<scene>=<times> (a scene's count of entries)  a (answer on: in a conversation that does
//              not offer the scene wanted, take the first reply and go on)
//
// What is written for each test, after whether the record ran and its outcome came, and the time:
//   changed-before-run=...  settings the game itself had changed by the time the record ran, each as
//                           f<flag>@<scene>.<record> or i<item>@...: the record that changed it (@none: no record)
//   changed-by-end=...      the same, at the end of the test
//   click-went-to=<scene>.<record>   the record that took the test's last click
//   floor-held-by=<scene>.<record>   another conversation of the scene had the floor during the test
//   left-for=<scene>        the first other scene the game went to before the record ran
//   scene-changed-by=<scene>.<record>   the record that asked for the first change of scene of the test
//   touched=...             flags the test set that a record then set otherwise, even if they were set back
//                           (or cleared by a change of scene) afterward: f<flag>@<scene>.<record>
//   entered=N               how many times the test's scene was entered, if more than once
//   turned=N  answered=N  taps=N  solved-by-hook  at-scene=N

constexpr uint32_t kLinkStepMs = 100;
bool linksModern = false;  // set by the script line "presentation modern": the link tests then run
                           // in the modern presentation

struct LinkTest {
    std::string name;
    int scene = 0, record = 0;
    std::vector<std::string> outcomes;
    uint32_t limitMs = 20000;
    int pictures = 0;
    bool render() const { return pictures > 0; }
    std::vector<std::string> settings;
};

struct LinkSeen {
    bool active = false, outcome = false;
    uint32_t ms = 0;
    std::string note;
    std::vector<std::pair<uint32_t, Surface>> pictures;  // when rendering: the screen at the times asked for
};

// Runs one test. With times given (in game milliseconds since the scene was entered), keeps the screen at those.
LinkSeen runLink(Engine& engine, const LinkTest& test, const std::vector<uint32_t>& pictureTimes, uint32_t stopAtMs) {
    LinkSeen seen;
    std::vector<int16_t> audio(size_t(kAudioRate) * kLinkStepMs / 1000 * 2);
    engine.setDrawing(test.render());
    if (linksModern) engine.setPresentation(Engine::Presentation::Modern);
    engine.start();
    engine.seed(20040512u + uint32_t(test.scene) * 131u + uint32_t(test.record));
    // The new game's own first scene is let begin, as the script line "scene" does, before anything is set.
    engine.tick(kStepMs);
    engine.mixer().mix(audio.data(), audio.size() / 2, kAudioRate);
    std::vector<std::pair<int16_t, uint8_t>> local;  // flags of the scene itself: set again once it is entered
    int16_t inHand = -1;
    bool hasInHand = false, answersOn = false;
    for (const std::string& setting : test.settings) {
        const char what = setting[0];
        const int number = std::atoi(setting.c_str() + 1);
        const size_t equals = setting.find('=');
        const int value = equals == std::string::npos ? 1 : std::atoi(setting.c_str() + equals + 1);
        if (what == 'f') {
            engine.setFlag(int16_t(number), uint8_t(value));
            // (The scene's own flags, cleared as it is entered: from game 15, 1010 to 1060.)
            if (number >= 1000 && number < 1000 + engine.sceneFlagFirst() + engine.sceneFlagCount()) local.emplace_back(int16_t(number), uint8_t(value));
        } else if (what == 'i') {
            engine.addItem(int16_t(number), false);
            // (A record may give or take an item of a character it names, who may not be the one played (game 15's
            // three characters, game 17's records naming Nancy while the tutorial's character is played): every
            // character is given it. A game of one character is not changed by this.)
            for (size_t c = 0; c < engine.boot().players.size(); ++c) {
                if (c != engine.playerCharacter()) engine.giveItemTo(uint8_t(c), int16_t(number), false, false);
            }
        } else if (what == 'x') {
            // (An item the test wants lacking is taken from every character, as 'i' gives it to every one: game
            // 18's parts make Nancy the one played on entering, and she may hold it from the start.)
            engine.removeItem(int16_t(number));
            for (size_t c = 0; c < engine.boot().players.size(); ++c) {
                if (c != engine.playerCharacter()) engine.takeItemFrom(uint8_t(c), int16_t(number));
            }
        } else if (what == 'h') {
            inHand = int16_t(number);
            hasInHand = true;
            if (number >= 0) engine.addItem(int16_t(number), false);
        } else if (what == 'c') {
            engine.setPlayerMinutes(uint32_t(number));
        } else if (what == 'd') {
            engine.setDifficulty(uint16_t(number));
        } else if (what == 'n') {
            engine.setSceneCount(uint16_t(number), uint32_t(value));
        } else if (what == 'a') {
            answersOn = true;
        }
    }
    engine.takeFlagChanges();
    engine.takeLog();
    engine.forgetRan();
    std::set<std::pair<int16_t, uint8_t>> flagged;
    std::map<int, uint32_t> countBefore;
    std::map<int, int> holdersBefore;
    // (An item given or taken goes to or from the character a record names, who may not be the one played, as game
    // 17's items for Nancy while the tutorial's character is: an item outcome is judged by how many characters hold
    // it, the one played by the inventory and the hand, the others by their stores.)
    const auto holders = [&](int16_t item) {
        int count = engine.hasItem(item) || engine.heldItem() == item ? 1 : 0;
        for (size_t c = 0; c < engine.boot().players.size(); ++c) {
            if (c != engine.playerCharacter() && engine.characterHasItem(uint8_t(c), item)) ++count;
        }
        return count;
    };
    for (const std::string& o : test.outcomes) {
        const int number = std::atoi(o.c_str() + 1);
        if (o[0] == 's') countBefore[number] = engine.sceneCount(uint16_t(number)) + (number == test.scene ? 1 : 0);
        if (o[0] == 'i') holdersBefore[number] = holders(int16_t(number));
    }
    // (How many characters hold each item the test gave: one taken from any of them is a change of what was set.)
    std::map<int, int> holdersSet;
    for (const std::string& setting : test.settings) {
        if (setting[0] == 'i') holdersSet[std::atoi(setting.c_str() + 1)] = holders(int16_t(std::atoi(setting.c_str() + 1)));
    }
    engine.setEntryFlags(local);
    // (From game 17 the hand is set before the scene is entered too, so that its records see it from their first
    // frame: entering a scene leaves the hand as it is. It is set again after the first step, as in every game.
    // Game 16's tests keep the hand set after the first step.)
    if (hasInHand && (engine.gameCode() == "17" || engine.gameCode() == "18")) {
        engine.setHeldItem(inHand);
        // (In every character's hand, as 'i' gives an item to every one: game 18's parts make Nancy the one played
        // on entering, and her own hand would be taken up before the scene's first records run.)
        for (size_t c = 0; inHand >= 0 && c < engine.boot().players.size(); ++c) {
            if (c != engine.playerCharacter()) engine.giveItemTo(uint8_t(c), inHand, true, true);
        }
    }
    SceneChange to;
    to.scene = uint16_t(test.scene);
    engine.changeScene(to);
    const auto step = [&](uint32_t ms) {
        engine.tick(ms);
        engine.mixer().mix(audio.data(), audio.size() / 2, kAudioRate);
        for (const auto& change : engine.takeFlagChanges()) flagged.insert(change);
        engine.takeLog();
    };
    step(kStepMs);
    for (const auto& pair : local) flagged.erase(pair);  // those were the test's own doing
    if (hasInHand) engine.setHeldItem(inHand);
    // Whether the game itself has changed a flag the test set: then the test no longer tests what it meant to.
    const auto who = [](uint32_t record) {
        return record == Engine::kNoRecord ? std::string("none") : std::to_string(record >> 16) + "." + std::to_string(record & 0xffff);
    };
    const auto changed = [&]() {
        std::string which;
        for (const std::string& setting : test.settings) {
            const int number = std::atoi(setting.c_str() + 1);
            std::string one;
            if (setting[0] == 'f') {
                const int value = std::atoi(setting.c_str() + setting.find('=') + 1);
                if (!engine.flag(int16_t(number), uint8_t(value))) one = "f" + std::to_string(number) + "@" + who(engine.flagSetBy(int16_t(number)));
            } else if (setting[0] == 'i' || setting[0] == 'x') {
                // (Held by any character, as the outcomes are judged: game 18's records may move items between them.)
                const int now = holders(int16_t(number));
                const bool has = setting[0] == 'i' ? now > 0 && now >= holdersSet[number] : now > 0;
                if (has != (setting[0] == 'i')) one = "i" + std::to_string(number) + "@" + who(engine.itemChangedBy(int16_t(number)));
            }
            if (!one.empty()) which += (which.empty() ? "" : ",") + one;
        }
        return which;
    };
    std::string changedWhenRun;
    bool noted = false;
    uint32_t floorHeldBy = Engine::kNoRecord;
    int leftFor = -1;
    const uint32_t enteredAtStart = engine.sceneCount(uint16_t(test.scene));
    const uint32_t self = (uint32_t(test.scene) << 16) | uint32_t(test.record);
    const auto happened = [&]() {
        bool scenes = false, anyScene = false;
        for (const std::string& o : test.outcomes) {
            const int number = std::atoi(o.c_str() + 1);
            const size_t equals = o.find('=');
            const int value = equals == std::string::npos ? 1 : std::atoi(o.c_str() + equals + 1);
            bool yes = false;
            if (o[0] == 's') {
                scenes = true;
                anyScene = anyScene || engine.sceneCount(uint16_t(number)) > countBefore[number] ||
                           (number == 0 && engine.screenName() == "credits");  // the game's end shows as the credits
                continue;
            }
            if (o[0] == 'f') yes = flagged.count({int16_t(number), uint8_t(value)}) != 0;
            else if (o[0] == 'i') {
                const int now = holders(int16_t(number));
                yes = value != 0 ? now > holdersBefore[number] : now < holdersBefore[number];
            }
            // (or won where it is)
            else if (o[0] == 'w') yes = engine.screenName() == "credits" || engine.wonInPlaceSeen();
            if (!yes) return false;
        }
        return !scenes || anyScene;
    };
    std::set<int> wantedScenes;
    for (const std::string& o : test.outcomes) {
        if (o[0] == 's') wantedScenes.insert(std::atoi(o.c_str() + 1));
    }
    // Where the record is clicked: its live hotspot, or else, for a record that takes its clicks itself and names no
    // hotspot (game 17's item-click flags), the point it gives under "hotspot".
    const auto placeOf = [&](Rect& out) {
        if (engine.recordPlace(uint16_t(test.scene), uint16_t(test.record), out)) return true;
        int32_t px = 0, py = 0;
        if (!engine.recordTestPoint(uint16_t(test.scene), uint16_t(test.record), "hotspot", px, py)) return false;
        out = Rect{px, py, px + 1, py + 1};
        return true;
    };
    size_t nextPicture = 0;
    uint32_t taps = 0, lastTapMs = 0, repliesSinceMs = 0, turned = 0, answered = 0;
    bool solved = false, repliesShown = false;
    const uint32_t limit = stopAtMs ? stopAtMs : test.limitMs;
    for (uint32_t now = 0;; now += kLinkStepMs) {
        while (nextPicture < pictureTimes.size() && pictureTimes[nextPicture] <= now) {
            seen.pictures.emplace_back(now, engine.screen());
            ++nextPicture;
        }
        seen.ms = now;
        seen.active = seen.active || engine.recordRan(uint16_t(test.scene), uint16_t(test.record));
        if (seen.active && !noted) {
            noted = true;
            changedWhenRun = changed();
        }
        if (!seen.active && leftFor < 0 && engine.currentScene().scene != test.scene) leftFor = engine.currentScene().scene;
        if (engine.currentScene().scene == test.scene && engine.talker() != Engine::kNoRecord && engine.talker() != self &&
            floorHeldBy == Engine::kNoRecord) {
            floorHeldBy = engine.talker();
        }
        if (happened()) {
            seen.outcome = true;
            break;
        }
        if (now >= limit) break;
        const std::string screen = engine.screenName();
        // (The phone brought up with a call already put through: the call plays out by itself and leads on to its
        // scene, so the test waits for it, nothing clicked.)
        if (screen == "phone") {
            step(kLinkStepMs);
            continue;
        }
        if (screen != "game") {
            seen.note += " ended-on-" + screen;
            break;
        }
        Rect place;
        if (engine.choiceCount() > 0) {
            if (!repliesShown) repliesSinceMs = now;
            repliesShown = true;
            const std::vector<uint16_t> lead = engine.choiceScenes();
            int pick = -1;
            for (size_t i = 0; i < lead.size() && i < engine.choiceCount(); ++i) {
                if (wantedScenes.count(int(lead[i])) != 0) pick = int(i);
            }
            if (pick >= 0) {
                engine.choose(pick);
            } else if (answersOn && answered < 12 && now - repliesSinceMs >= 500) {
                // The scene wanted comes later in the conversation: the first reply is taken, and on it goes.
                engine.choose(0);
                ++answered;
                repliesShown = false;
            } else if (now - repliesSinceMs >= 3000) {
                seen.note += " reply-not-offered";
                break;
            }
        } else if (engine.currentScene().scene == test.scene && taps < 3 && (taps == 0 || now - lastTapMs >= 3000) && placeOf(place)) {
            repliesShown = false;
            // (In a view that turns, the place is clipped to the inside of the turning edges, where a press turns the
            // view before any record is asked; when nothing is left inside, it is taken as it is.)
            if (engine.viewFrames() > 1) {
                const Rect& v = engine.boot().viewport;
                const int32_t edge = int32_t(engine.boot().horizontalEdge);
                Rect inner = place;
                inner.left = std::max(inner.left, v.left + edge);
                inner.right = std::min(inner.right, v.right - edge);
                if (inner.right > inner.left) place = inner;
            }
            // (The pointer is given in the measure the picture is shown in: game 16's is stretched to its panels.)
            const int32_t x = engine.shownX((place.left + place.right) / 2), y = engine.shownY((place.top + place.bottom) / 2);
            engine.pointer(x, y, true);
            step(kLinkStepMs);
            engine.pointer(x, y, false);
            now += kLinkStepMs;
            ++taps;
            lastTapMs = now;
        } else if (taps == 0 && engine.currentScene().scene == test.scene && engine.viewFrames() > 1 && turned < engine.viewFrames() + 2 &&
                   now >= 300 && engine.recordRan(uint16_t(test.scene), uint16_t(test.record)) &&
                   !placeOf(place)) {
            // A view that turns, and the record's place is not on the part showing: the view is turned a
            // step, by holding at its left edge, as a player would.
            repliesShown = false;
            const Rect view = engine.shownViewport();
            const int32_t x = view.left + 3, y = (view.top + view.bottom) / 2;
            engine.pointer(x, y, true);
            step(kLinkStepMs);
            step(kLinkStepMs);
            engine.pointer(x, y, false);
            now += 2 * kLinkStepMs;
            ++turned;
        } else if (!solved && engine.currentScene().scene == test.scene && engine.hasPuzzle() &&
                   engine.recordRan(uint16_t(test.scene), uint16_t(test.record)) &&
                   now >= (engine.gameCode() == "17" || engine.gameCode() == "18" ? kLinkStepMs : 500)) {
            // (From game 17 the hook is tried from the first step after the record ran, as a puzzle may be lost
            // within its first second, game 18's quickest bee puzzle; game 16's tests keep their half second.)
            repliesShown = false;
            solved = engine.testSolve();
        } else {
            repliesShown = false;
        }
        step(kLinkStepMs);
    }
    const std::string changedAtEnd = changed();
    if (!changedWhenRun.empty()) seen.note += " changed-before-run=" + changedWhenRun;
    if (!changedAtEnd.empty()) seen.note += " changed-by-end=" + changedAtEnd;
    if (floorHeldBy != Engine::kNoRecord) seen.note += " floor-held-by=" + who(floorHeldBy);
    if (leftFor >= 0) seen.note += " left-for=" + std::to_string(leftFor);
    // (The first change of scene noted is the test's own jump; the one after it is the game's.)
    if (engine.sceneChangers().size() > 1 && engine.sceneChangers()[1] != Engine::kNoRecord) {
        seen.note += " scene-changed-by=" + who(engine.sceneChangers()[1]);
    }
    {
        std::string touched;
        for (const std::string& setting : test.settings) {
            if (setting[0] != 'f') continue;
            const int number = std::atoi(setting.c_str() + 1), value = std::atoi(setting.c_str() + setting.find('=') + 1);
            for (const Engine::FlagSetting& one : engine.flagSetters()) {
                if (one.index != engine.flagIndex(number) || one.value == value || one.by == self) continue;
                touched += (touched.empty() ? "" : ",") + std::string("f") + std::to_string(number) + "@" + who(one.by);
                break;
            }
        }
        if (!touched.empty()) seen.note += " touched=" + touched;
    }
    if (engine.sceneCount(uint16_t(test.scene)) > enteredAtStart) {
        seen.note += " entered=" + std::to_string(1 + engine.sceneCount(uint16_t(test.scene)) - enteredAtStart);
    }
    if (taps) seen.note += " taps=" + std::to_string(taps);
    if (taps && engine.clickTaker() != Engine::kNoRecord) seen.note += " click-went-to=" + who(engine.clickTaker());
    if (turned) seen.note += " turned=" + std::to_string(turned);
    if (answered) seen.note += " answered=" + std::to_string(answered);
    if (solved) seen.note += " solved-by-hook";
    seen.note += " at-scene=" + std::to_string(engine.currentScene().scene);
    return seen;
}

// Runs every test of a list, writing a line for each to link-results.txt in the output folder (and to the
// screen), and the pictures of rendered tests, one after another, to link-pictures.bin there: for each a
// line "NAME-t<ms> WIDTH HEIGHT", then that many pixels of three bytes (red, green, blue).
void runLinks(const std::shared_ptr<GamePackage>& package, const std::string& listPath, const std::string& out) {
    // A bare file name is looked for in the output folder.
    std::ifstream list(listPath.find_first_of("/\\") == std::string::npos ? out + "/" + listPath : listPath);
    if (!list) throw Error("the list of link tests could not be opened");
    std::ofstream results(out + "/link-results.txt");
    std::ofstream pictures(out + "/link-pictures.bin", std::ios::binary);
    std::string line;
    size_t count = 0;
    while (std::getline(list, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        LinkTest test;
        std::string outcomes;
        in >> test.name >> test.scene >> test.record >> outcomes >> test.limitMs >> test.pictures;
        std::istringstream each(outcomes);
        for (std::string o; std::getline(each, o, ',');) {
            if (!o.empty()) test.outcomes.push_back(o);
        }
        for (std::string setting; in >> setting;) test.settings.push_back(setting);
        std::string text;
        try {
            // A game of its own for every test: nothing is carried from one to the next.
            Engine engine(package);
            if (soundOff()) engine.mixer().setGameClock(true);  // (KROL_SOUND_OFF=1, see soundOff)
            giveTypefaces(engine);
            LinkSeen seen = runLink(engine, test, {}, 0);
            if (test.render()) {
                // Run again, the same in every way, to keep the screen at equal steps from the start to the end.
                std::vector<uint32_t> times;
                for (int i = 0; i < test.pictures; ++i) {
                    const uint64_t at = test.pictures > 1 ? uint64_t(seen.ms) * uint64_t(i) / uint64_t(test.pictures - 1) : 0;
                    times.push_back(uint32_t(at / kLinkStepMs * kLinkStepMs));
                }
                Engine again(package);
                giveTypefaces(again);
                const LinkSeen second = runLink(again, test, times, seen.ms);
                if (second.active != seen.active || second.outcome != seen.outcome) seen.note += " second-run-differed";
                uint32_t lastMs = 0xffffffffu;
                for (const auto& [ms, screen] : second.pictures) {
                    if (ms == lastMs) continue;
                    lastMs = ms;
                    char name[200];
                    std::snprintf(name, sizeof name, "%s-t%06u %d %d\n", test.name.c_str(), unsigned(ms), screen.width, screen.height);
                    pictures << name;
                    std::string rgb(size_t(screen.width) * size_t(screen.height) * 3, '\0');
                    for (size_t i = 0; i < screen.pixels.size(); ++i) {
                        // Pixels are kept as the picture file writer below reads them: red lowest.
                        const uint32_t p = screen.pixels[i];
                        rgb[i * 3] = char(p & 0xff);
                        rgb[i * 3 + 1] = char((p >> 8) & 0xff);
                        rgb[i * 3 + 2] = char((p >> 16) & 0xff);
                    }
                    pictures.write(rgb.data(), std::streamsize(rgb.size()));
                }
                pictures.flush();
            }
            text = test.name + " active=" + (seen.active ? "1" : "0") + " outcome=" + (seen.outcome ? "1" : "0") +
                   " ms=" + std::to_string(seen.ms) + seen.note;
        } catch (const std::exception& ex) {
            text = test.name + " error " + ex.what();
        }
        results << text << "\n";
        results.flush();
        if (++count % 50 == 0) std::printf("  links: %zu done\n", count);
    }
    std::printf("  links: %zu done, finished\n", count);
}


uint32_t exploreTries = 0;  // set by the script line "explore-tries"
bool exploreDrawn = false;  // set by the script line "explore-drawn"
std::set<int> keepFlags;    // set by the script line "keep": flags the automatic player must not clear while driving
bool playOnly = false;      // set by the script line "playonly": drives never end a puzzle by the test's hook
uint32_t quietStep = 0;     // set by the script line "step": the automatic player's step of quiet play (0: its own)

// The automatic player (testaids/explorer.h), run from a script line.
void explore(Engine& engine, unsigned seconds, uint32_t seed, const std::string& out, const std::vector<int>& watched) {
    Explorer explorer(engine, seed);
    if (quietStep) explorer.quietStepMs = quietStep;
    explorer.mostTries = exploreTries;
    explorer.drawn = exploreDrawn;
    explorer.run(seconds);
    if (exploreTries != 0) std::ofstream(out + "/explore-trace.txt") << explorer.trace;
    std::fputs(exploreReport(explorer, engine, out, watched).c_str(), stdout);
    logSeen += "explored\n";
}

// A long session (tools/long_session.py): the automatic player's own steps (a place clicked, a reply chosen, the
// phone used, an item taken in hand, a wait), one after another and never going back to a kept state, until the
// scene has changed CHANGES times. Where eight steps in a row change no scene, or the game is off its own screen,
// a numbered scene of the package is jumped to, picked by the same seed. Every EVERY changes the game is taken back
// to the scene it stood in when the walk began and run there, as a measure that is alike each time: a line
// "walk measure begin N GAME_MS" before three seconds of play there and "walk measure end N ..." after them, so
// that whoever runs the tool can read its memory and work over the same stretch of the same scene.
void walk(Engine& engine, unsigned changes, uint32_t seed, unsigned every) {
    Explorer walker(engine, seed);
    std::mt19937 pick(seed);
    std::vector<uint16_t> scenes;
    for (const std::string& name : engine.resources().names()) {
        if (name.size() < 2 || (name[0] != 's' && name[0] != 'S') || name.find_first_not_of("0123456789", 1) != std::string::npos) continue;
        scenes.push_back(uint16_t(std::atoi(name.c_str() + 1)));
    }
    const SceneChange home = engine.currentScene();
    uint64_t gameMs = 0;
    const auto measure = [&](unsigned n) {
        run(engine, kStepMs);
        engine.jumpTo(home);
        run(engine, 2000);
        std::printf("  walk measure begin %u %llu\n", n, static_cast<unsigned long long>(gameMs));
        run(engine, 3000);
        std::printf("  walk measure end %u scene %u screen %s hotspots %zu items %zu saved %zu\n", n, unsigned(engine.currentScene().scene),
                    engine.screenName().c_str(), engine.hotspotAreas().size(), engine.inventory().size(), engine.save().size());
    };
    unsigned changed = 0, still = 0, jumps = 0, errors = 0, sinceJump = 99, jumpsInRow = 0;
    measure(0);
    uint16_t at = engine.currentScene().scene;
    while (changed < changes) {
        const uint64_t before = walker.playedMs;
        try {
            if (still >= 8 || engine.screenName() != "game") {
                SceneChange to;
                to.scene = scenes.empty() ? home.scene : scenes[krol::UniformInt<size_t>(0, scenes.size() - 1)(pick)];
                std::printf("  walk jump to %u%s\n", unsigned(to.scene), engine.screenName() != "game" ? (" from the " + engine.screenName() + " screen").c_str() : "");
                // (Off the game's own screen, as a lost game's menu: back to the game first, as the menu's Continue.)
                if (engine.screenName() != "game") engine.backToGame();
                run(engine, kStepMs);
                engine.jumpTo(to);
                run(engine, 1000);
                gameMs += 1000 + kStepMs;
                ++jumps;
                ++jumpsInRow;
                still = 0;
            } else {
                std::string done = walker.act();
                std::replace(done.begin(), done.end(), '\n', ';');
                std::printf("  walk step in %u: %s\n", unsigned(engine.currentScene().scene), done.c_str());
            }
        } catch (const std::exception& ex) {
            ++errors;
            std::printf("  walk error in scene %u: %s\n", unsigned(engine.currentScene().scene), ex.what());
            still = 8;
        }
        sinceJump = walker.playedMs == before ? 0 : sinceJump + 1;
        gameMs += walker.playedMs - before;
        if (jumpsInRow > 50) {
            std::printf("  walk ended: fifty jumps in a row changed no scene (scene %u, screen %s)\n", unsigned(engine.currentScene().scene), engine.screenName().c_str());
            break;
        }
        if (engine.quitAsked()) {
            // (A jump lands in a scene with none of the way there behind it: an end soon after one may be the jump's.)
            std::printf("  walk ended: the program ended %s, in scene %u\n", sinceJump <= 1 ? "within a jump's first second or the step after it" : "in play",
                        unsigned(engine.currentScene().scene));
            break;
        }
        const uint16_t now = engine.currentScene().scene;
        if (now != at) {
            at = now;
            jumpsInRow = 0;
            ++changed;
            still = 0;
            if (every != 0 && changed % every == 0) {
                measure(changed);
                at = engine.currentScene().scene;
            }
        } else {
            ++still;
        }
    }
    std::printf("  walk done: %u scene changes, %u jumps, %u errors, %llu ms of play\n", changed, jumps, errors,
                static_cast<unsigned long long>(gameMs));
    for (const std::string& problem : walker.problems) std::printf("  walk problem: %s\n", problem.c_str());
}

// The puzzle sweep (tools/puzzle_check.py): every numbered scene (or those named) entered from the state the script
// has reached, and where a puzzle of the game runs there (Engine::hasPuzzle), it is played by the points it names for
// its own tests and then left as a player leaves it. Where no puzzle runs on entering, the conditions its waiting
// records want (Engine::describeWaiting: flags and items) are given, one record's at a time, and the scene entered
// again. A line for each puzzle found:
//   puzzle SCENE record R: SOLVED (how) | FAILED (why) | NOT COVERED (why); left (how) | NOT LEFT (why)
// The game is put back to the state it had before each try, so no puzzle meets a state an earlier one left.
namespace {

struct SweepTick {
    Engine& engine;
    bool lost = false, won = false;
    std::vector<std::string> errors;
    void operator()(uint32_t ms) {
        std::vector<int16_t> audio(size_t(kAudioRate) * kStepMs / 1000 * 2);
        for (uint32_t done = 0; done < ms; done += kStepMs) {
            engine.tick(kStepMs);
            engine.mixer().mix(audio.data(), audio.size() / 2, kAudioRate);
            engine.takeFlagChanges();
            for (const std::string& line : engine.takeLog()) {
                if (line == "the game is lost") lost = true;
                if (line == "the game is won") won = true;
                if (line.find("program ends") != std::string::npos || line.rfind("error", 0) == 0) errors.push_back(line);
            }
        }
    }
};

void sweepTap(Engine& engine, SweepTick& tick, int32_t x, int32_t y, bool right = false) {
    engine.pointer(x, y, right ? uint32_t(Engine::kRightButton) : uint32_t(Engine::kLeftButton));
    tick(100);
    engine.pointer(x, y, 0u);
    tick(100);
}

// The needs of the scene's waiting records, grouped by record: each group the lines "flag L V" or "item I".
std::vector<std::vector<std::pair<char, std::pair<int, int>>>> waitingNeeds(Engine& engine) {
    std::map<std::string, std::vector<std::pair<char, std::pair<int, int>>>> byRecord;
    for (const std::string& line : engine.describeWaiting()) {
        const size_t forAt = line.find("(for: ");
        const std::string owner = forAt == std::string::npos ? std::string() : line.substr(forAt);
        int label = 0, value = 0;
        if (std::sscanf(line.c_str(), "flag %d = %d", &label, &value) == 2) byRecord[owner].push_back({'f', {label, value}});
        else if (std::sscanf(line.c_str(), "item %d = %d", &label, &value) == 2) byRecord[owner].push_back({'i', {label, value}});
        else if (std::sscanf(line.c_str(), "item %d in hand", &label) == 1) byRecord[owner].push_back({'h', {label, 1}});
    }
    std::vector<std::vector<std::pair<char, std::pair<int, int>>>> out;
    for (auto& [owner, needs] : byRecord) out.push_back(needs);
    return out;
}

void giveNeeds(Engine& engine, const std::vector<std::pair<char, std::pair<int, int>>>& needs) {
    for (const auto& [what, lv] : needs) {
        if (what == 'f') engine.setFlag(int16_t(lv.first), uint8_t(lv.second));
        else if (what == 'i' && lv.second != 0) engine.addItem(int16_t(lv.first));
        else if (what == 'h') {
            engine.addItem(int16_t(lv.first));
            engine.setHeldItem(int16_t(lv.first));
        }
    }
}

// The puzzle played by the points it names: "next" clicked, "unturned" turned by the other button, "steer" and
// "turn" followed, an "answer" typed and given in, waited on while "busy". Ends when the scene changes, the puzzle
// is over, or it names nothing to do eight times running. The number of moves made.
int playByNamedPoints(Engine& engine, SweepTick& tick, uint16_t scene) {
    int moves = 0, nothing = 0, sameNext = 0, answers = 0;
    int32_t lastX = -1, lastY = -1, x = 0, y = 0, tx = 0, ty = 0;
    std::string lastAnswer, lastRight;
    for (int acts = 0; acts < 900 && nothing < 8 && engine.currentScene().scene == scene && engine.screenName() == "game" &&
                       engine.hasPuzzle(); ++acts) {
        if (engine.testPoint("unturned", x, y)) {
            sweepTap(engine, tick, x, y, true);
            tick(200);
            ++moves;
            nothing = 0;
        } else if (engine.testPoint("next", x, y)) {
            sameNext = x == lastX && y == lastY ? sameNext + 1 : 0;
            lastX = x;
            lastY = y;
            if (sameNext >= 3 && engine.testPoint("turn", tx, ty)) {
                sweepTap(engine, tick, tx, ty, true);
                sameNext = 0;
            } else {
                sweepTap(engine, tick, x, y);
            }
            tick(400);
            ++moves;
            nothing = 0;
        } else if (engine.testPoint("steer", x, y) || engine.testPoint("turn", x, y)) {
            const std::string name = engine.testPoint("steer", x, y) ? "steer" : "turn";
            for (uint32_t gone = 0; gone < 60000 && engine.testPoint(name, x, y); gone += kStepMs) {
                engine.pointer(x, y, true);
                tick(kStepMs);
            }
            engine.pointer(x, y, false);
            tick(100);
            ++moves;
            nothing = 0;
        } else if (answers < 64 && !engine.testText("answer").empty() &&
                   (engine.testText("answer") != lastAnswer || engine.testText("right") != lastRight)) {
            lastAnswer = engine.testText("answer");
            lastRight = engine.testText("right");
            tick(800);
            for (size_t n = engine.testText("typed").size(); n > 0 && engine.testText("typed") != lastAnswer; --n) {
                engine.key(8);
                tick(kStepMs * 2);
            }
            if (engine.testText("typed") != lastAnswer) {
                for (char c : lastAnswer) {
                    engine.key(uint8_t(c));
                    tick(kStepMs * 2);
                }
            }
            if (engine.testText("answer") == lastAnswer && engine.testText("typed") == lastAnswer) {
                engine.key(13);
                tick(kStepMs * 2);
            }
            ++answers;
            ++moves;
            nothing = 0;
        } else if (engine.testText("busy") == "1") {
            tick(1000);
            nothing = 0;
        } else {
            tick(1000);
            ++nothing;
        }
    }
    return moves;
}

// The puzzle's scene left as a player leaves it: its own way out where it names one ("exit"), else each place that
// takes a click, one at a time, and a reply where one is asked; "" when the scene is left, else why not.
std::string leaveScene(Engine& engine, SweepTick& tick, uint16_t scene, std::string& how) {
    int32_t x = 0, y = 0;
    if (engine.currentScene().scene != scene) {
        how = "gone on to " + std::to_string(engine.currentScene().scene);
        return "";
    }
    if (engine.testPoint("exit", x, y)) {
        sweepTap(engine, tick, x, y);
        tick(2500);
        if (engine.currentScene().scene != scene) {
            how = "by its way out to " + std::to_string(engine.currentScene().scene);
            return "";
        }
    }
    std::set<std::pair<int32_t, int32_t>> tried;
    for (int clicks = 0; clicks < 12; ++clicks) {
        if (engine.choiceCount() > 0) {
            engine.choose(0);
            tick(2500);
        } else {
            bool clicked = false;
            for (const Rect& r : engine.hotspotAreas()) {
                const std::pair<int32_t, int32_t> at{engine.shownX((r.left + r.right) / 2), engine.shownY((r.top + r.bottom) / 2)};
                if (!tried.insert(at).second) continue;
                sweepTap(engine, tick, at.first, at.second);
                tick(2500);
                clicked = true;
                break;
            }
            if (!clicked) break;
        }
        if (engine.screenName() != "game") engine.backToGame();
        if (engine.currentScene().scene != scene) {
            how = "by a click to " + std::to_string(engine.currentScene().scene) + " after " + std::to_string(clicks + 1) + " tries";
            return "";
        }
    }
    // (A puzzle whose own controls lead out, as a button drawn in its picture, names no place: the view is clicked
    // point by point, 16 apart, until the scene is left.)
    const Rect& view = engine.boot().viewport;
    int grid = 0;
    for (int32_t y = view.top + 8; y < view.bottom; y += 16) {
        for (int32_t x = view.left + 8; x < view.right; x += 16) {
            sweepTap(engine, tick, engine.shownX(x), engine.shownY(y));
            tick(700);
            ++grid;
            if (engine.choiceCount() > 0) {
                engine.choose(0);
                tick(1500);
            }
            if (engine.screenName() != "game") engine.backToGame();
            if (engine.currentScene().scene != scene) {
                how = "by a click at " + std::to_string(x) + "," + std::to_string(y) + " of the view to " + std::to_string(engine.currentScene().scene);
                return "";
            }
        }
    }
    return std::to_string(tried.size()) + " places and " + std::to_string(grid) + " points of the view clicked, none led out";
}

}  // namespace

void puzzleSweep(Engine& engine, const std::vector<uint16_t>& only) {
    std::vector<uint16_t> scenes = only;
    if (scenes.empty()) {
        // (Only the scenes that hold a record of one of the package's puzzle kinds.)
        for (const std::string& name : engine.resources().names()) {
            if (name.size() < 2 || (name[0] != 's' && name[0] != 'S') || name.find_first_not_of("0123456789", 1) != std::string::npos) continue;
            bool puzzle = false;
            try {
                for (const Chunk& chunk : engine.resources().chunksWithIncludes(name)) {
                    if (chunk.tag != "ACT" || puzzle) continue;
                    try {
                        const std::unique_ptr<Record> record = loadRecord(chunk.data, engine);
                        puzzle = record && engine.puzzleInfo(engine.mechanicName(uint8_t(record->type))) != nullptr;
                    } catch (const std::exception&) {
                    }
                }
            } catch (const std::exception&) {
            }
            if (puzzle) scenes.push_back(uint16_t(std::atoi(name.c_str() + 1)));
        }
        engine.takeLog();
    }
    const Bytes start = engine.save();
    SweepTick tick{engine};
    unsigned found = 0, solved = 0, failed = 0, uncovered = 0, unleft = 0;
    const auto enter = [&](uint16_t scene, const std::vector<std::pair<char, std::pair<int, int>>>* needs) {
        engine.restore(start);
        engine.backToGame();
        tick(kStepMs);
        if (needs) giveNeeds(engine, *needs);
        SceneChange to;
        to.scene = scene;
        engine.jumpTo(to);
        tick(1500);
    };
    for (uint16_t scene : scenes) {
        std::vector<std::pair<char, std::pair<int, int>>> used;
        bool have = false;
        try {
            enter(scene, nullptr);
            have = engine.currentScene().scene == scene && engine.hasPuzzle();
            if (!have && engine.currentScene().scene == scene) {
                const auto groups = waitingNeeds(engine);
                for (size_t g = 0; g < groups.size() && g < 12 && !have; ++g) {
                    enter(scene, &groups[g]);
                    have = engine.currentScene().scene == scene && engine.hasPuzzle();
                    if (have) used = groups[g];
                }
            }
        } catch (const std::exception& ex) {
            std::printf("  puzzle %u: FAILED (entering it: %s)\n", unsigned(scene), ex.what());
            ++failed;
            continue;
        }
        if (!have) continue;
        ++found;
        const int record = engine.puzzleRecord();
        std::string verdict, leaving;
        try {
            tick.lost = tick.won = false;
            tick.errors.clear();
            const int moves = playByNamedPoints(engine, tick, scene);
            const uint16_t now = engine.currentScene().scene;
            if (!tick.errors.empty()) {
                verdict = "FAILED (to look into: " + tick.errors.front() + ")";
                ++failed;
            } else if (tick.lost) {
                verdict = "FAILED (to look into: the game was lost while it was played by its named points)";
                ++failed;
            } else if (now != scene || !engine.hasPuzzle()) {
                verdict = "SOLVED (" + std::to_string(moves) + " moves; " + (now != scene ? "went to " + std::to_string(now) : std::string("the puzzle ended in place")) + ")";
                ++solved;
            } else if (moves == 0) {
                verdict = "NOT COVERED (it names no move to make)";
                ++uncovered;
            } else {
                verdict = "FAILED (test gap: " + std::to_string(moves) + " moves by its named points and it still stands)";
                ++failed;
            }
            // (Left where it ended, solved or not; and, played afresh, left before anything is done in it.)
            std::string how;
            const std::string after = leaveScene(engine, tick, scene, how);
            enter(scene, used.empty() ? nullptr : &used);
            std::string howFresh;
            const std::string fresh = engine.hasPuzzle() ? leaveScene(engine, tick, scene, howFresh) : std::string();
            if (after.empty() && fresh.empty()) {
                leaving = "left (" + how + (howFresh.empty() ? "" : "; unplayed " + howFresh) + ")";
            } else {
                leaving = "NOT LEFT (" + (after.empty() ? "played: " + how : "played: " + after) + "; " +
                          (fresh.empty() ? "unplayed: " + howFresh : "unplayed: " + fresh) + ")";
                ++unleft;
            }
        } catch (const std::exception& ex) {
            verdict = std::string("FAILED (to look into: ") + ex.what() + ")";
            ++failed;
        }
        std::string given;
        for (const auto& [what, lv] : used) {
            given += (given.empty() ? "" : ",") + std::string(1, what) + std::to_string(lv.first) + "=" + std::to_string(lv.second);
        }
        std::printf("  puzzle %u record %d%s: %s; %s\n", unsigned(scene), record, given.empty() ? "" : (" given " + given).c_str(),
                    verdict.c_str(), leaving.c_str());
    }
    engine.restore(start);
    engine.backToGame();
    std::printf("  puzzle sweep: %u puzzles; %u solved, %u failed, %u not covered; %u not left\n", found, solved, failed, uncovered, unleft);
}

// A script being run: its lines, the one it has got to, and what its lines keep between them. Each group of
// commands is a handler (below) that takes a line whose command is its own and says whether it did.
struct Script {
    struct Loop {
        size_t start;
        int scene, turns;
    };

    Script(std::shared_ptr<GamePackage> package, Engine& engine, std::string out, std::string scriptPath)
        : package(std::move(package)), engine(engine), out(std::move(out)), scriptPath(std::move(scriptPath)) {}

    bool flowLine(const std::string& command, std::istringstream& in);
    bool inputLine(const std::string& command, std::istringstream& in);
    bool settingsLine(const std::string& command, std::istringstream& in);
    bool stateLine(const std::string& command, std::istringstream& in);
    bool mediaLine(const std::string& command, std::istringstream& in);
    bool interfaceLine(const std::string& command, std::istringstream& in);
    bool surveyLine(const std::string& command, std::istringstream& in);
    bool autoPlayLine(const std::string& command, std::istringstream& in);
    bool expectLine(const std::string& command, std::istringstream& in);
    bool smokeLine(const std::string& command, std::istringstream& in);

    const std::shared_ptr<GamePackage> package;
    Engine& engine;
    const std::string out;
    const std::string scriptPath;  // (a way "relive" names is looked for beside the script too)
    std::vector<std::string> lines;
    size_t at = 0;  // the line being run
    std::string line;
    std::vector<Loop> loops;  // the "while" lines open, innermost last
    Bytes saved;              // what "save" kept
    // (Relives without waste: see the script line "nowaste"; KROL_NO_WASTE=1 sets it from the start.)
    bool noWaste = std::getenv("KROL_NO_WASTE") && std::strcmp(std::getenv("KROL_NO_WASTE"), "0") != 0;
    // (The checkpoints of relives: see the script line "checkpoints".)
    std::string checkpointFolder;
    uint32_t checkpointEvery = 1000;
    bool checkpointScenes = false;
    bool keepReliveCheckpoint(const Explorer& again, std::map<std::string, Bytes>& sections);
    void restoreReliveCheckpoint(Explorer& again, const std::map<std::string, Bytes>& sections);
    int failures = 0;
    int drivesSoFar = 0;  // (drives with a goal add to one lineage)
};

// The lines that steer the script: loops over a scene, waits, the seed, and the game kept and gone back to.
bool Script::flowLine(const std::string& command, std::istringstream& in) {
    if (command == "while") {
        std::string what;
        int scene = 0;
        in >> what >> scene;
        if (engine.currentScene().scene == scene) {
            loops.push_back({at, scene, 0});
        } else {  // skip to the matching end
            int depth = 1;
            while (depth > 0 && ++at < lines.size()) {
                if (lines[at].rfind("while", 0) == 0) ++depth;
                if (lines[at].rfind("end", 0) == 0) --depth;
            }
        }
    } else if (command == "end") {
        if (!loops.empty()) {
            Loop& loop = loops.back();
            if (engine.currentScene().scene == loop.scene && ++loop.turns < 500) at = loop.start;
            else loops.pop_back();
        }
    } else if (command == "wait") {
        uint32_t ms = 0;
        in >> ms;
        run(engine, ms);
    } else if (command == "settle") {
        for (int second = 0; second < 120; ++second) {
            if (engine.screenName() != "game" || engine.choiceCount() > 0 || !engine.hotspotAreas().empty()) break;
            run(engine, 1000);
        }
    } else if (command == "seed") {
        uint32_t value = 0;
        in >> value;
        engine.seed(value);
    } else if (command == "save") {
        saved = engine.save();
        std::string name;
        if (in >> name) {
            std::ofstream(out + "/" + name, std::ios::binary).write(reinterpret_cast<const char*>(saved.data()),
                                                                   std::streamsize(saved.size()));
        }
        std::printf("  saved %zu bytes\n", saved.size());
    } else if (command == "restore") {
        // (With a file's name: a state kept in that file, as "save FILE" or the explorer wrote it.)
        // ("still" after the name: nothing run after it, as the explorer's line "again" puts a game back, so
        // that a stretch begun so and the way relived through that line go alike.)
        std::string name, still;
        if (in >> name) {
            std::ifstream file(name.find_first_of("/\\") == std::string::npos ? out + "/" + name : name, std::ios::binary);
            saved.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            in >> still;
        }
        engine.restore(saved);
        engine.backToGame();
        if (still != "still") run(engine, kStepMs);
    } else {
        return false;
    }
    return true;
}

// The player's hands: clicks, drags, keys, typing, choices, the bar and the interface's controls, items taken or looked
// at, and a running puzzle's named places.
bool Script::inputLine(const std::string& command, std::istringstream& in) {
    if (command == "follow") {
        std::string name;
        uint32_t ms = 1000;
        in >> name >> ms;
        if (!name.empty() && name[0] == '@') name.erase(0, 1);
        int32_t x = 0, y = 0;
        bool down = false;
        for (uint32_t gone = 0; gone < ms && engine.testPoint(name, x, y); gone += kStepMs) {
            engine.pointer(x, y, true);
            down = true;
            run(engine, kStepMs);
        }
        if (down) engine.pointer(x, y, false);
        run(engine, kStepMs * 3);
    } else if (command == "act") {
        // (act TYPE VICTIM [VALUE]: an interface action, as a record or a control sends it.)
        uint32_t type = 0;
        std::string victim;
        double value = 0;
        in >> type >> victim;
        in >> value;
        engine.panelCommand(type, victim, "", value);
        run(engine, kStepMs * 2);
    } else if (command == "click") {
        // (click CONTROL: a press on an interface control, at its middle.)
        std::string name;
        in >> name;
        const krol::game::ndui::Control* c = engine.panels().control(name);
        if (!c || !c->visible) {
            std::printf("  FAILED: no control called %s is shown\n", name.c_str());
            ++failures;
            return true;
        }
        const int32_t x = (c->at.left + c->at.right) / 2, y = (c->at.top + c->at.bottom) / 2;
        engine.pointer(x, y, true);
        run(engine, 100);
        engine.pointer(x, y, false);
        run(engine, 100);
    } else if (command == "wheel") {
        // (wheel X Y UNITS: the pointer moved to X, Y and the wheel turned by UNITS as the system gives
        // them, 120 a notch, more than zero turned away; then the lines it stands for,
        // as a platform hands both.)
        int32_t x = 0, y = 0, units = 0;
        in >> x >> y >> units;
        engine.pointer(x, y, false);
        run(engine, kStepMs);
        engine.wheelTurned(units);
        engine.wheel(-units * 3 / 120);
        run(engine, kStepMs * 2);
    } else if (command == "point") {
        // (point NAME: where the running puzzle's test point NAME lies, without clicking it.)
        std::string name;
        in >> name;
        int32_t x = 0, y = 0;
        if (engine.testPoint(name, x, y)) std::printf("  %s is at %d,%d\n", name.c_str(), int(x), int(y));
        else std::printf("  there is no point called %s\n", name.c_str());
    } else if (command == "tap" || command == "hold") {
        int32_t x = 0, y = 0;
        uint32_t ms = 100;
        std::string first;
        in >> first;
        if (!first.empty() && first[0] == '@') {
            if (!engine.testPoint(first.substr(1), x, y)) {
                // The puzzle may have just ended and the scene be about to change (it may first hear
                // a sound out): give it a moment. Inside a "while" that is all: the loop ends when the
                // scene changes, or gives up after its 500 turns, and what follows the loop tells.
                run(engine, kStepMs * 3);
                if (!loops.empty()) return true;
                std::printf("  FAILED: nothing on screen is called %s\n", first.c_str() + 1);
                ++failures;
                return true;
            }
        } else if (first == "hotspot") {
            if (!engine.testHotspot(true, x, y)) {
                std::printf("  FAILED: there is no such place in this scene\n");
                ++failures;
                return true;
            }
        } else {
            x = std::atoi(first.c_str());
            in >> y;
        }
        if (command == "hold") in >> ms;
        engine.pointer(x, y, true);
        run(engine, ms);
        // A place that moves with a film (its name begins "iv:") is followed while the button is down, as a
        // hand following it would: the click counts where the button comes up.
        if (first.rfind("@iv:", 0) == 0) engine.testPoint(first.substr(1), x, y);
        engine.pointer(x, y, false);
        run(engine, 100);
    } else if (command == "move" || command == "rclick") {
        int32_t x = 0, y = 0;
        std::string where;
        in >> where;
        if (!where.empty() && where[0] == '@') {
            if (!engine.testPoint(where.substr(1), x, y)) {
                // (Inside a "while", as for a tap: the puzzle may have nothing of the kind just now, and the
                // loop's end tells.)
                if (!loops.empty()) {
                    run(engine, kStepMs * 3);
                    return true;
                }
                std::printf("  FAILED: the puzzle has nothing called %s\n", where.c_str() + 1);
                ++failures;
                return true;
            }
        } else if (where == "hotspot" || where == "clear") {
            if (!engine.testHotspot(where == "hotspot", x, y)) {
                std::printf("  FAILED: there is no such place in this scene\n");
                ++failures;
                return true;
            }
        } else {
            x = std::atoi(where.c_str());
            in >> y;
        }
        if (command == "rclick") {
            engine.pointer(x, y, uint32_t(Engine::kRightButton));
            run(engine, 100);
        }
        engine.pointer(x, y, 0u);
        run(engine, 100);
    } else if (command == "winkey") {
        // (winkey CODE down|up: a key by its Windows number going down or up, as a keyboard gives it.)
        int code = 0;
        std::string how;
        in >> code >> how;
        engine.windowsKey(code, how != "up");
        run(engine, kStepMs * 2);
    } else if (command == "keydown") {
        std::string name;
        in >> name;
        engine.keyDown(name == "left" ? Engine::Key::Left : name == "right" ? Engine::Key::Right
                       : name == "up" ? Engine::Key::Up : Engine::Key::Down);
        run(engine, kStepMs * 2);
    } else if (command == "turn") {
        int direction = 0;
        in >> direction;
        engine.turnView(direction);
        run(engine, kStepMs * 2);
    } else if (command == "uicommand") {
        uint32_t type = 0;
        std::string name;
        in >> type;
        std::getline(in >> std::ws, name);
        engine.panelCommand(type, name, "", 0);
        run(engine, kStepMs);
    } else if (command == "uipress") {
        std::string name;
        std::getline(in >> std::ws, name);
        if (!engine.panels().press(name)) {
            std::printf("  FAILED: no interface control %s that takes a press now\n", name.c_str());
            ++failures;
            return true;
        }
        run(engine, kStepMs);
    } else if (command == "drag") {
        // (drag X1 Y1 X2 Y2, or drag @FROM @TO with points a record names.)
        int32_t x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        std::string from;
        in >> from;
        if (!from.empty() && from[0] == '@') {
            std::string to;
            in >> to;
            if (!engine.testPoint(from.substr(1), x1, y1) || to.size() < 2 || !engine.testPoint(to.substr(1), x2, y2)) {
                std::printf("  FAILED: nothing on screen is called %s or %s\n", from.c_str() + 1, to.c_str() + (to.empty() ? 0 : 1));
                ++failures;
                return true;
            }
        } else {
            x1 = std::atoi(from.c_str());
            in >> y1 >> x2 >> y2;
        }
        engine.pointer(x1, y1, true);
        run(engine, 100);
        for (int step = 1; step <= 8; ++step) {
            engine.pointer(x1 + (x2 - x1) * step / 8, y1 + (y2 - y1) * step / 8, true);
            run(engine, kStepMs);
        }
        engine.pointer(x2, y2, false);
        run(engine, 100);
    } else if (command == "type") {
        std::string text;
        std::getline(in >> std::ws, text);
        if (!text.empty() && text[0] == '@') text = engine.testText(text.substr(1));
        for (char c : text) {
            engine.key(uint8_t(c));
            run(engine, kStepMs * 2);
        }
    } else if (command == "key") {
        int code = 0;
        in >> code;
        engine.key(uint8_t(code));
        run(engine, kStepMs * 2);
    } else if (command == "character") {
        int n = 0;
        in >> n;
        engine.changePlayerCharacter(uint8_t(n));
        run(engine, kStepMs);
    } else if (command == "bar") {
        uint32_t id = 0;
        in >> id;
        engine.pressBarButton(id);
        run(engine, kStepMs);
    } else if (command == "menudo") {
        std::string what, name;
        in >> what;
        std::getline(in >> std::ws, name);
        engine.menuDo(what, name);
        run(engine, kStepMs);
    } else if (command == "choose") {
        int index = 0;
        in >> index;
        engine.choose(index);
        run(engine, kStepMs);
    } else if (command == "take") {
        int item = 0;
        in >> item;
        if (item >= 0) engine.addItem(int16_t(item));
        engine.setHeldItem(int16_t(item));
        run(engine, kStepMs);
    } else if (command == "view") {
        int item = 0;
        in >> item;
        engine.addItem(int16_t(item));
        engine.takeItem(int16_t(item));
        run(engine, kStepMs);
    } else {
        return false;
    }
    return true;
}

// The player's settings and the screens a client opens: menus, the phone, the notebook, the pointer drawn or not, the
// presentation.
bool Script::settingsLine(const std::string& command, std::istringstream& in) {
    if (command == "settings") {
        Engine::Settings s;
        std::string captions, autoMove;
        in >> s.volume[0] >> s.volume[1] >> s.volume[2] >> captions >> autoMove;
        s.closedCaptions = captions == "on";
        s.autoMove = autoMove == "on";
        engine.setSettings(s);
    } else if (command == "fullscreen") {
        // "fullscreen on|off": as a client showing the game on the whole screen (games 10 to 13's brightness).
        std::string on;
        in >> on;
        engine.setFullScreen(on == "on");
    } else if (command == "setting") {
        // "setting NAME VALUE": one of the other settings, the rest kept (playerspeech, characterspeech: 0
        // or 1; gamma, fontscale: a number; enablegamma: 1, 0 or -1, the client's switch).
        std::string name;
        int value = 0;
        in >> name >> value;
        Engine::Settings s = engine.settings();
        if (name == "playerspeech") s.playerSpeech = value != 0;
        if (name == "characterspeech") s.characterSpeech = value != 0;
        if (name == "gamma") s.gamma = uint32_t(std::max(value, 0));
        if (name == "fontscale") s.fontScale = uint32_t(std::max(value, 1));
        if (name == "enablegamma") engine.setEnableGamma(value);
        engine.setSettings(s);
    } else if (command == "phone") {
        engine.openPhone();
        run(engine, kStepMs);
    } else if (command == "notebook") {
        engine.openNotebook();
        run(engine, kStepMs);
    } else if (command == "startmenu") {
        std::string which;
        in >> which;
        engine.openStartMenu(which == "saved");
        run(engine, kStepMs);
    } else if (command == "pointer") {
        std::string state;
        in >> state;
        engine.showPointer(state != "off");
        run(engine, kStepMs);
    } else if (command == "drift") {
        // (drift N, games 1, 2 and V01: the set-up page's drift setting, 1 on as the originals, 0 off.)
        int on = 0;
        in >> on;
        engine.setSetupDrift(on != 0);
    } else if (command == "audio") {
        // (audio original|clean, games 1, 2 and V01: the audio quality setting.)
        std::string form;
        in >> form;
        engine.setLibraryAudio(form != "clean");
    } else if (command == "presentation") {
        std::string how;
        in >> how;
        linksModern = how == "modern";
        engine.setPresentation(linksModern ? Engine::Presentation::Modern : Engine::Presentation::Classic);
    } else {
        return false;
    }
    return true;
}

// The game's state set by hand: the scene, the clock, the difficulty, resources, items, flags and values, and a puzzle
// ended as if solved.
bool Script::stateLine(const std::string& command, std::istringstream& in) {
    if (command == "scene") {
        SceneChange to;
        in >> to.scene >> to.frame;
        run(engine, kStepMs);  // let a scene change already under way finish
        engine.jumpTo(to);
        run(engine, kStepMs);
    } else if (command == "solve") {
        if (!engine.testSolve()) std::printf("  there is no running puzzle to end\n");
        run(engine, 300);
    } else if (command == "clock") {
        unsigned minutes = 0;
        in >> minutes;
        engine.setPlayerMinutes(minutes);
    } else if (command == "difficulty") {
        unsigned level = 0;
        in >> level;
        engine.setDifficulty(uint16_t(level));
    } else if (command == "resource") {
        int index = 0;
        double value = 0;
        in >> index >> value;
        engine.setResource(size_t(index), value);
    } else if (command == "item") {
        int item = 0;
        in >> item;
        engine.addItem(int16_t(item));
    } else if (command == "flag") {
        int label = 0, value = 0;
        in >> label >> value;
        engine.setFlag(int16_t(label), uint8_t(value));
    } else if (command == "setvalue") {
        long index = 0;
        double value = 0;
        in >> index >> value;
        engine.setValue(size_t(index), value);
    } else {
        return false;
    }
    return true;
}

// Pictures, films and sound written out: screens, frames, pointers, parts of pictures, the mix, decoder checks and the
// book of awards.
bool Script::mediaLine(const std::string& command, std::istringstream& in) {
    if (command == "frame") {
        // (frame NAME N: frame N of the film NAME, or the picture NAME, saved as NAME-N.png, unkeyed.)
        std::string name;
        uint32_t n = 0;
        in >> name >> n;
        try {
            if (auto video = engine.resources().video(name)) {
                std::printf("  %s has %u frames\n", name.c_str(), unsigned(video->frameCount()));
                savePng(out + "/" + name + "-" + std::to_string(n) + ".png", toSurface(video->frame(n), false));
            } else if (engine.resources().has(name)) {
                savePng(out + "/" + name + ".png", *engine.resources().image(name));
            } else {
                std::printf("  there is no film or picture called %s\n", name.c_str());
            }
        } catch (const std::exception& ex) {
            std::printf("  %s could not be read: %s\n", name.c_str(), ex.what());
        }
    } else if (command == "film") {
        // film NAME @POINT|X Y FRAMES: a click at a place with a picture kept of every frame from the
        // press on (NAME-00.png, NAME-01.png, ...), the button let go after three frames. For looking at
        // what shows for a moment as a click takes the game on.
        std::string name, where;
        int32_t x = 0, y = 0, frames = 0;
        in >> name >> where;
        // ("choose:N" in the place's stead: reply N is picked in the first frame; "wait": nothing is done,
        // the frames are only kept.)
        const bool choosing = where.rfind("choose:", 0) == 0, waiting = where == "wait";
        if (choosing || waiting) {
        } else if (!where.empty() && where[0] == '@') {
            engine.testPoint(where.substr(1), x, y);
        } else {
            x = std::atoi(where.c_str());
            in >> y;
        }
        in >> frames;
        if (!choosing && !waiting) {
            engine.pointer(x, y, false);
            run(engine, kStepMs * 3);
        }
        for (int32_t f = 0; f < frames; ++f) {
            if (f == 0 && choosing) engine.choose(std::atoi(where.c_str() + 7));
            if (f == 0 && !choosing && !waiting) engine.pointer(x, y, true);
            if (f == 3 && !choosing && !waiting) engine.pointer(x, y, false);
            run(engine, kStepMs);
            char number[8];
            std::snprintf(number, sizeof number, "%02d", int(f));
            savePng(out + "/" + name + "-" + number + ".png", engine.screen());
        }
    } else if (command == "shot") {
        std::string name;
        in >> name;
        savePng(out + "/" + name + ".png", engine.screen());
    } else if (command == "awards") {
        // (awards N: the title's book of awards kept in the out folder, its pictures written as N: 0 off, 1
        // JPEG, 2 PNG, 3 PNG made larger (game/awards.h).)
        int kind = 0;
        in >> kind;
        engine.awards().setFolder(out);
        engine.awards().setPictures(krol::game::AwardPictures(std::clamp(kind, 0, 3)));
    } else if (command == "mixdump") {
        // (mixdump NAME MS RATE: the game run MS milliseconds with its sound mixed at RATE a second, written to
        // NAME.wav in the out folder, with a summary: how many frames have a low byte,
        // how long a value is held.)
        std::string name;
        uint32_t ms = 0, rate = 44100;
        in >> name >> ms >> rate;
        if (rate == 0) rate = 44100;
        std::vector<int16_t> all, part(size_t(rate) * kStepMs / 1000 * 2);
        for (uint32_t done = 0; done < ms; done += kStepMs) {
            engine.tick(kStepMs);
            engine.mixer().mix(part.data(), part.size() / 2, rate);
            all.insert(all.end(), part.begin(), part.end());
            for (const std::string& line : engine.takeLog()) std::printf("  %s\n", line.c_str());
        }
        size_t lowBytes = 0, runs = 0, heard = 0;
        std::set<int16_t> levels;
        for (size_t i = 0; i < all.size(); i += 2) {
            if ((all[i] & 0xFF) != 0 || (all[i + 1] & 0xFF) != 0) ++lowBytes;
            if (all[i] != 0) ++heard;
            levels.insert(all[i]);
            if (i == 0 || all[i] != all[i - 2] || all[i + 1] != all[i - 1]) ++runs;
        }
        const size_t frames = all.size() / 2;
        std::printf("  mix %s: %zu frames at %u a second, %zu not silent, %zu with a low byte, %zu levels, a value"
                    " held %.2f frames on average\n", name.c_str(), frames, rate, heard, lowBytes, levels.size(),
                    runs ? double(frames) / double(runs) : 0.0);
        std::printf("  first frames (left):");
        size_t shown = 0;
        for (size_t i = 0; i < all.size() && shown < 24; i += 2) {
            if (shown == 0 && all[i] == 0) continue;
            std::printf(" %d", all[i]);
            ++shown;
        }
        std::printf("\n");
        std::ofstream wav(out + "/" + name + ".wav", std::ios::binary);
        const auto put32 = [&](uint32_t v) { wav.write(reinterpret_cast<const char*>(&v), 4); };
        const auto put16 = [&](uint16_t v) { wav.write(reinterpret_cast<const char*>(&v), 2); };
        const uint32_t bytes = uint32_t(all.size() * 2);
        wav.write("RIFF", 4);
        put32(36 + bytes);
        wav.write("WAVEfmt ", 8);
        put32(16);
        put16(1);
        put16(2);
        put32(rate);
        put32(rate * 4);
        put16(4);
        put16(16);
        wav.write("data", 4);
        put32(bytes);
        wav.write(reinterpret_cast<const char*>(all.data()), std::streamsize(bytes));
    } else if (command == "awardfiles") {
        // (The award pictures waiting, written to the out folder.)
        std::string file, bytes;
        while (engine.awards().takePicture(file, bytes)) {
            std::ofstream(out + "/" + file, std::ios::binary).write(bytes.data(), std::streamsize(bytes.size()));
            std::printf("  award picture %s (%zu bytes)\n", file.c_str(), bytes.size());
        }
    } else if (command == "pointers") {
        std::string name;
        in >> name;
        savePng(out + "/" + name + ".png", engine.pointerSheet(64));
    } else if (command == "picture") {
        std::string art, name;
        krol::game::Rect part;
        in >> art >> part.left >> part.top >> part.right >> part.bottom >> name;
        if (!engine.resources().has(art)) {
            std::printf("  no picture named %s\n", art.c_str());
            return true;
        }
        const std::shared_ptr<const Surface> whole = engine.resources().image(art);
        if (part.empty()) part = whole->bounds();
        part = part.clipped(whole->bounds());
        Surface cut(part.width(), part.height());
        blit(cut, 0, 0, *whole, part, cut.bounds());
        savePng(out + "/" + name + ".png", cut);
    } else if (command == "decode") {
        // decode NAME: decodes every frame of the film NAME and says how far it got (a test of the decoders).
        std::string name;
        in >> name;
        std::unique_ptr<Video> film = engine.resources().video(name);
        if (!film) {
            std::printf("  decode %s: the game has no such film\n", name.c_str());
        } else {
            uint32_t good = 0;
            std::string why;
            for (uint32_t f = 0; f < film->frameCount(); ++f) {
                try {
                    (void)film->frame(f);
                    ++good;
                } catch (const Error& ex) {
                    why = "frame " + std::to_string(f) + ": " + ex.what();
                    break;
                }
            }
            std::printf("  decode %s: %u of %u frames decoded%s%s\n", name.c_str(), good, film->frameCount(),
                        why.empty() ? "" : "; stopped at ", why.c_str());
        }
    } else if (command == "files") {
        // files LIST: for each name in the file LIST (one a line), whether the game has it as a film, a sound
        // or a picture, and whether it decodes whole (a film every frame and its sound), in files.txt.
        std::string listName;
        in >> listName;
        std::ifstream list(listName);
        std::ofstream file(out + "/files.txt");
        for (std::string name; std::getline(list, name);) {
            while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
            if (name.empty()) continue;
            std::string kind = "missing", why;
            try {
                if (engine.resources().hasVideo(name)) {
                    kind = "film";
                    std::unique_ptr<Video> film = engine.resources().video(name);
                    if (!film) throw Error("could not be opened");
                    for (uint32_t f = 0; f < film->frameCount(); ++f) {
                        try {
                            (void)film->frame(f);
                        } catch (const Error& ex) {
                            throw Error("frame " + std::to_string(f) + " of " + std::to_string(film->frameCount()) + ": " + ex.what());
                        }
                    }
                    (void)engine.resources().videoSound(name);
                } else if (!engine.resources().soundHead(name, 4).empty()) {
                    kind = "sound";
                    const std::shared_ptr<const Sound> sound = engine.resources().sound(name);
                    if (!sound || sound->samples.empty()) throw Error("no samples");
                } else if (engine.resources().has(name)) {
                    kind = "picture";
                    (void)engine.resources().image(name);
                }
            } catch (const std::exception& ex) {
                why = ex.what();
            }
            file << name << " " << kind << (why.empty() ? "" : " FAILED: " + why) << "\n";
        }
    } else {
        return false;
    }
    return true;
}

// What the interface and the modern presentation hold: panels and their controls, the places that take a click, marks
// and targets.
bool Script::interfaceLine(const std::string& command, std::istringstream& in) {
    if (command == "hit") {
        // (hit X Y: the interface panels shown that hold a point, last the one that takes it.)
        int32_t x = 0, y = 0;
        in >> x >> y;
        for (const krol::game::ndui::Panel& p : engine.panels().all()) {
            if (p.visible() && p.back.rect.contains(x, y)) {
                std::printf("  %s%s\n", p.name().c_str(), p.input ? "" : " (takes no input)");
            }
        }
    } else if (command == "panel") {
        // (panel NAME: an interface panel's controls, where they are and what they do.)
        std::string name;
        in >> name;
        if (name == "*") {
            // (panel *: every panel's and every control made to be copied's actions, each with its stored
            // flag (Action::context), and the count of each.)
            size_t stored = 0, own = 0;
            const auto tell = [&](const std::string& where, const krol::game::ndui::Control& c) {
                for (const krol::game::ndui::Action& a : c.actions) {
                    ++(a.context ? stored : own);
                    std::printf("  %s / %s on %d: %u to %s (%g, \"%s\") flag %d\n", where.c_str(), c.name.c_str(), int(a.cause),
                                unsigned(a.type), a.victim.c_str(), a.value, a.text.c_str(), a.context ? 1 : 0);
                }
            };
            for (const krol::game::ndui::Panel& q : engine.panels().all()) {
                tell(q.name(), q.back);
                for (const krol::game::ndui::Control& c : q.children) {
                    tell(q.name(), c);
                    for (const krol::game::ndui::Control& b : c.parts) tell(q.name(), b);
                }
            }
            for (const auto& [n, c] : engine.panels().templates()) tell("made " + n, c);
            std::printf("  actions with the flag set %zu, with it clear %zu\n", stored, own);
            return true;
        }
        const krol::game::ndui::Panel* p = engine.panels().panel(name);
        if (!p) {
            // (A control's name lists the panel it is in.)
            krol::game::ndui::Panel* holder = nullptr;
            if (engine.panels().control(name, &holder) && holder) p = holder;
        }
        const auto made = engine.panels().templates().find(name);
        if (!p && made == engine.panels().templates().end()) {
            std::printf("  there is no panel called %s\n", name.c_str());
            return true;
        }
        // (The panel's own picture and actions first, then its controls; or the control made to be copied.)
        std::vector<krol::game::ndui::Control> list;
        if (p) {
            std::printf("  panel %s shown %d at %d,%d,%d,%d, number %d in the order read%s\n", name.c_str(), p->shown,
                        int(p->back.at.left), int(p->back.at.top), int(p->back.at.right), int(p->back.at.bottom),
                        int(p - engine.panels().all().data()), p->input ? "" : ", without input");
            for (const krol::game::ndui::Control& t : p->back.tooltip) {
                // (Game 17: the panel's tooltip, its two numbers, its flag, and its state now.)
                std::printf("    tooltip %s numbers %g %g, flag %d, font %s; now at %d,%d,%d,%d, shown %d, out %d, "
                            "rest %g s, text \"%s\"\n", t.name.c_str(), t.tipNumbers[0], t.tipNumbers[1],
                            int(t.tipWhole), t.element.font.name.c_str(), int(p->tipAt.left), int(p->tipAt.top),
                            int(p->tipAt.right), int(p->tipAt.bottom), int(p->tipShown), int(p->tipOut), p->tipSeconds,
                            p->tipShownText.c_str());
            }
            if (p->objectKind == 11 || p->objectKind == 13) {
                // (A scrolling panel: its kind, flow, scroll, step and bar.)
                std::printf("    scrolls (kind %u, flow %u): scrolled %d, step %u, bar %s\n", unsigned(p->objectKind),
                            unsigned(p->flow), int(p->scrolled), unsigned(p->scrollStep), p->scrollBar.c_str());
            }
            list.push_back(p->back);
            list.insert(list.end(), p->children.begin(), p->children.end());
        } else {
            std::printf("  control made to be copied %s\n", name.c_str());
            list.push_back(made->second);
        }
        for (const krol::game::ndui::Control& c : list) {
            std::printf("    %u %s \"%s\" at %d,%d,%d,%d%s\n", unsigned(c.kind), c.name.c_str(), c.text.c_str(), int(c.at.left),
                        int(c.at.top), int(c.at.right), int(c.at.bottom), c.visible ? "" : " hidden");
            if (!c.tipText.empty()) std::printf("      tooltip text named %s\n", c.tipText.c_str());
            if (c.kind == krol::game::ndui::Kind::ScrollBar) {
                // (A scroll bar of its own: its place, range, page and thumb (from its top).)
                std::printf("      bar place %d of %d..%d, page %u, thumb %d..%d%s, arrow %d\n", int(c.value), int(c.low), int(c.high),
                            unsigned(c.number), int(c.thumbTop), int(c.thumbBottom), c.barLive ? "" : " (none)", c.barHeld);
            }
            if (c.kind == krol::game::ndui::Kind::InvButton) {
                std::printf("      item %d, count %d, kind %u, scene %u\n", int(c.invItem), int(c.invCount), unsigned(c.invKind),
                            unsigned(c.invScene));
            }
            if (!c.element.texture.empty() || !c.texture2.empty()) {
                std::printf("      look %s %d,%d,%d,%d / %s %d,%d,%d,%d, written %d,%d,%d,%d, font %s across %u down %u\n",
                            c.element.texture.c_str(), int(c.element.source.left), int(c.element.source.top),
                            int(c.element.source.right), int(c.element.source.bottom), c.texture2.c_str(), int(c.source2.left),
                            int(c.source2.top), int(c.source2.right), int(c.source2.bottom), int(c.rect.left), int(c.rect.top),
                            int(c.rect.right), int(c.rect.bottom), c.element.font.name.c_str(), unsigned(c.element.font.alignX),
                            unsigned(c.element.font.alignY));
            }
            for (const krol::game::ndui::Action& a : c.actions) {
                std::printf("      on %d: %u to %s (%g, \"%s\")%s\n", int(a.cause), unsigned(a.type), a.victim.c_str(), a.value,
                            a.text.c_str(), a.context ? " stored" : "");
            }
        }
    } else if (command == "targets") {
        std::string how;
        int least = 32;
        in >> how >> least;
        engine.setShapedTargets(how == "shaped", least);
    } else if (command == "marks") {
        std::printf("  %s\n", engine.presentationFacts().c_str());
    } else if (command == "hotspots") {
        for (const std::string& h : engine.describeHotspots()) std::printf("  %s\n", h.c_str());
    } else {
        return false;
    }
    return true;
}

// Surveys of a whole game: turning views, outlines, places, the load check, facts, records and the program's routines.
bool Script::surveyLine(const std::string& command, std::istringstream& in) {
    if (command == "turning") {
        // (turning [N]: the first N scenes (5 if not given), in the package's order, whose view turns, each
        // with its frame count, as entered by a jump; the game is left in the last one entered.)
        // (turning N FROM: only scenes numbered FROM or more. A scene whose summary names no background of its
        // own, "NO_" something, keeps the last one shown and is not counted.)
        size_t most = 5, found = 0;
        int from = 0;
        in >> most >> from;
        for (const std::string& name : engine.resources().names()) {
            if (found >= most) break;
            if (name.size() < 2 || (name[0] != 's' && name[0] != 'S') || name.find_first_not_of("0123456789", 1) != std::string::npos) continue;
            SceneChange to;
            to.scene = uint16_t(std::atoi(name.c_str() + 1));
            if (to.scene < from) continue;
            try {
                run(engine, kStepMs);
                engine.jumpTo(to);
                run(engine, 1000);  // (its records' first second: one may put up a picture of its own)
            } catch (const std::exception&) {
                continue;
            }
            if (engine.currentScene().scene == to.scene && engine.viewFrames() > 1 && engine.sceneArtName().rfind("NO_", 0) != 0) {
                std::printf("  scene %u turns: %u frames (%s)\n", unsigned(to.scene), unsigned(engine.viewFrames()),
                            engine.sceneArtName().c_str());
                std::fflush(stdout);
                ++found;
            }
        }
    } else if (command == "outlines") {
        // Every scene in turn, as a new game finds it: each thing that can be touched there, with the
        // outline found for it, listed in outlines.txt and pictured (ol-SCENE-LEFT-TOP-RIGHT-BOTTOM.png:
        // the thing's surroundings, its place boxed in gray and its outline drawn over them).
        std::vector<uint16_t> scenes;
        for (const std::string& name : engine.resources().names()) {
            if (name.size() < 2 || (name[0] != 's' && name[0] != 'S') || name.find_first_not_of("0123456789", 1) != std::string::npos) continue;
            scenes.push_back(uint16_t(std::atoi(name.c_str() + 1)));
        }
        std::sort(scenes.begin(), scenes.end());
        std::ofstream list(out + "/outlines.txt");
        const Rect view = engine.boot().viewport;
        for (uint16_t scene : scenes) {
            try {
                SceneChange to;
                to.scene = scene;
                engine.changeScene(to);
                for (int step = 0; step < 3; ++step) engine.tick(kStepMs);
                engine.takeLog();
                if (engine.currentScene().scene != scene) continue;
                for (const Engine::Outlined& thing : engine.outlinesNow()) {
                    const Rect& p = thing.place;
                    const char* how = thing.outline.how == Outline::How::Exact ? "exact" : thing.outline.how == Outline::How::Estimated ? "estimate" : "none";
                    list << scene << " " << engine.currentScene().frame << " " << p.left << " " << p.top << " " << p.right << " " << p.bottom << " "
                         << (thing.person ? "person" : "thing") << " " << how << " " << int(thing.outline.confidence * 100 + 0.5f) << " "
                         << thing.outline.points.size() << " " << int(thing.outline.alongEdge * 100 + 0.5f);
                    for (float measure : thing.outline.measures) list << " " << int(measure * 100 + 0.5f);
                    list << "\n";
                    const int32_t pad = 64;  // (as far as an outline can reach past the place)
                    const Rect crop = Rect{p.left - pad, p.top - pad, p.right + pad, p.bottom + pad}.clipped(Rect{0, 0, view.width(), view.height()});
                    if (crop.empty()) continue;
                    Surface shot(crop.width(), crop.height());
                    blit(shot, 0, 0, engine.screen(), crop.moved(view.left, view.top), shot.bounds());
                    const auto dot = [&](int32_t x, int32_t y, uint32_t color) {
                        x -= crop.left;
                        y -= crop.top;
                        if (x >= 0 && y >= 0 && x < shot.width && y < shot.height) shot.pixels[size_t(y) * shot.width + x] = color;
                    };
                    const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color) {
                        const int32_t steps = std::max({std::abs(x1 - x0), std::abs(y1 - y0), 1});
                        for (int32_t i = 0; i <= steps; ++i) dot(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, color);
                    };
                    const uint32_t gray = rgb(150, 150, 150);
                    line(p.left, p.top, p.right - 1, p.top, gray);
                    line(p.right - 1, p.top, p.right - 1, p.bottom - 1, gray);
                    line(p.right - 1, p.bottom - 1, p.left, p.bottom - 1, gray);
                    line(p.left, p.bottom - 1, p.left, p.top, gray);
                    // Yellow: traced exactly. Cyan: an estimate sure enough to use. Red:
                    // an estimate that is not.
                    const uint32_t color = thing.outline.how == Outline::How::Exact ? rgb(255, 230, 0)
                                            : thing.outline.confidence >= Engine::kOutlineSure ? rgb(0, 255, 255) : rgb(255, 60, 60);
                    const auto& pts = thing.outline.points;
                    for (size_t i = 0; i < pts.size(); ++i) {
                        const auto& a = pts[i];
                        const auto& b = pts[(i + 1) % pts.size()];
                        line(a.first, a.second, b.first, b.second, color);
                    }
                    const auto& hit = thing.outline.target;
                    for (size_t i = 0; i < hit.size(); ++i) {
                        const auto& a = hit[i];
                        const auto& b = hit[(i + 1) % hit.size()];
                        if ((i & 1) == 0) line(a.first, a.second, b.first, b.second, rgb(255, 255, 255));
                    }
                    savePng(out + "/ol-" + std::to_string(scene) + "-" + std::to_string(p.left) + "-" + std::to_string(p.top) + "-" +
                            std::to_string(p.right) + "-" + std::to_string(p.bottom) + ".png", shot);
                }
            } catch (const std::exception&) {
                continue;
            }
        }
    } else if (command == "places") {
        std::ofstream file(out + "/places.txt");
        for (const std::string& line : engine.describePlaces()) file << line << "\n";
    } else if (command == "loadcheck") {
        std::string frames;
        in >> frames;
        krol::tools::LoadCheck check;
        Resources& resources = engine.resources();
#ifdef KROL_TEST_TOOLS
        // (The content survey, with KROL_SURVEY set: what the boot asked for is kept; the tool's own reading
        // of every file is not counted, only the engine's while each scene is entered.)
        testhooks::survey().asking = false;
        std::map<std::string, size_t> recordClasses;  // "type mechanic class" -> records
#endif
        krol::tools::checkPackageResources(*package, resources, check, frames != "ends");
        const std::set<std::string> known = krol::tools::packageNames(*package, resources);
        std::vector<uint16_t> scenes;
        for (const std::string& name : resources.names()) {
            if (name.size() < 2 || (name[0] != 's' && name[0] != 'S') || name.find_first_not_of("0123456789", 1) != std::string::npos) continue;
            scenes.push_back(uint16_t(std::atoi(name.c_str() + 1)));
        }
        std::sort(scenes.begin(), scenes.end());
        std::ofstream file(out + "/loadcheck.txt");
        std::vector<std::string> said, unknown;
        std::set<std::string> named;  // (every file-like name the scenes hold, for telling
                                      // a failure that is named)
        engine.takeLog();
        for (uint16_t scene : scenes) {
            const std::string name = "s" + std::to_string(scene);
            ++check.tried["scene"];
            std::vector<Chunk> chunks;
            std::vector<std::pair<std::string, std::string>> unopened;
            try {
                chunks = resources.chunksWithIncludes(name, &unopened);
            } catch (const std::exception& ex) {
                check.fail("scene", name, ex.what());
                continue;
            }
            for (const auto& [include, by] : unopened) check.fail("include", include, "named by " + by + ", not opened");
            int index = 0;
            for (const Chunk& chunk : chunks) {
                const bool record = chunk.tag == "ACT";
                const std::string where = name + " " + chunk.tag + (record ? " " + std::to_string(index) : "");
                // (A scene summary's first name is its description, a record's first 48 bytes its own.)
                const bool summary = chunk.tag == "SSUM" || chunk.tag == "TSUM";
                bool first = true;
                for (const std::string& token : krol::tools::fileLikeNames(chunk.data, record ? 0x30 : 0)) {
                    if (summary && std::exchange(first, false)) continue;
                    named.insert(krol::tools::loadCheckStem(token));
                    if (!known.count(krol::tools::loadCheckStem(token))) unknown.push_back(token + " in " + where);
                }
                if (!record) continue;
                ++index;
                ++check.tried["record"];
                try {
                    const std::unique_ptr<Record> loaded = loadRecord(chunk.data, engine, &chunk);
#ifdef KROL_TEST_TOOLS
                    if (chunk.data.size() > 0x30) {
                        const uint8_t type = chunk.data[0x30];
                        ++recordClasses[std::to_string(type) + "\t" + engine.mechanicName(type) + "\t" +
                                        (loaded ? typeid(*loaded).name() : "(none)")];
                    }
#endif
                    const std::vector<std::string> log = engine.takeLog();
                    for (const std::string& line : log) check.fail("record", where, line);
                    if (!loaded && log.empty()) check.fail("record", where, "not read");
                } catch (const std::exception& ex) {
                    engine.takeLog();
                    check.fail("record", where, ex.what());
                }
            }
            // (Entered, for three frames, as a jump would: what the engine says then is kept beside.)
#ifdef KROL_TEST_TOOLS
            testhooks::survey().asking = true;
#endif
            try {
                // (A screen an earlier scene left up, as the menu a lost game opens, is closed first: else
                // every later scene would be "entered" under it and never loaded.)
                engine.backToGame();
                SceneChange to;
                to.scene = scene;
                // (Jumped to, as the "scene" line does: a change of scene under way, or a fade an earlier
                // scene asked for, would otherwise keep this one out.)
                engine.jumpTo(to);
                for (int step = 0; step < 3; ++step) engine.tick(kStepMs);
                // (A fade an earlier scene began holds the change until it ends: up to five seconds more.)
                for (int step = 0; step < 150 && engine.currentScene().scene != scene; ++step) engine.tick(kStepMs);
                if (engine.currentScene().scene != scene) {
                    said.push_back(name + ": (load check) after three frames scene " +
                                   std::to_string(engine.currentScene().scene) + " is showing");
                }
            } catch (const std::exception& ex) {
                check.fail("scene", name, std::string("entering it: ") + ex.what());
            }
#ifdef KROL_TEST_TOOLS
            testhooks::survey().asking = false;
#endif
            for (const std::string& line : engine.takeLog()) said.push_back(name + ": " + line);
        }
        for (const auto& [kind, count] : check.tried) file << "tried " << kind << " " << count << "\n";
        for (const std::string& line : check.failures) file << "FAILED " << line << "\n";
        for (const std::string& line : unknown) file << "UNKNOWN " << line << "\n";
        for (const std::string& line : said) file << "SAID " << line << "\n";
        for (const std::string& token : named) file << "NAMED " << token << "\n";
#ifdef KROL_TEST_TOOLS
        // (The content survey's lists, survey-*.txt: see testhooks.h.)
        if (testhooks::survey().on) {
            testhooks::Survey& s = testhooks::survey();
            s.on = false;
            std::ofstream asked(out + "/survey-asked.txt");
            for (const auto& [what, times] : s.asked) asked << what << "\t" << times << "\n";
            std::ofstream fields(out + "/survey-fields.txt");
            for (const auto& [text, times] : s.fields) fields << text << "\t" << times << "\n";
            std::ofstream skips(out + "/survey-skips.txt");
            for (const auto& [at, k] : s.skips) {
                skips << at << "\t" << k.times << "\t" << k.bytes << "\t" << k.nonzero << "\t" << k.timesNonzero;
                for (const auto& [context, times] : k.nonzeroByContext) skips << "\t" << context << "=" << times;
                skips << "\n";
            }
            std::ofstream skipValues(out + "/survey-skipvalues.txt");
            for (const auto& [at, k] : s.skips) {
                skipValues << at << "\t" << k.times << "\tother=" << k.otherPatterns;
                for (const auto& [hex, times] : k.patterns) skipValues << "\t" << hex << "=" << times;
                skipValues << "\n";
            }
            std::ofstream namesAt(out + "/survey-namesat.txt");
            for (const auto& [at, f] : s.namesAt) {
                namesAt << at << "\t" << f.times << "\t" << f.filled;
                for (const std::string& sample : f.samples) namesAt << "\t" << sample;
                namesAt << "\n";
            }
            std::ofstream valuesAt(out + "/survey-valuesat.txt");
            for (const auto& [at, f] : s.valuesAt) {
                valuesAt << at << "\t" << f.times << "\t" << f.nonzero;
                for (const uint32_t sample : f.samples) valuesAt << "\t" << sample;
                valuesAt << "\n";
            }
            std::ofstream tags(out + "/survey-tags.txt");
            for (const auto& [tag, times] : s.tagsAsked) tags << tag << "\t" << times << "\n";
            std::ofstream texts(out + "/survey-texts.txt");
            for (const auto& [key, how] : s.textKeys) texts << key << "\t" << how << "\n";
            std::ofstream classes(out + "/survey-records.txt");
            for (const auto& [what, times] : recordClasses) classes << what << "\t" << times << "\n";
            // Every archive entry with its CIF type and size, and every chunk file's chunks: their tags and
            // sizes, and the file-like names each holds.
            std::ofstream entries(out + "/survey-entries.txt");
            std::ofstream chunkFiles(out + "/survey-chunks.txt");
            const auto chunkFile = [&](const std::string& where, const Bytes& data) {
                if (data.size() < 4 || !std::equal(data.begin(), data.begin() + 4, "DATA")) return;
                std::vector<Chunk> parsed;
                try {
                    parsed = parseChunks(data);
                } catch (const std::exception&) {
                    chunkFiles << "BAD\t" << where << "\n";
                    return;
                }
                for (const Chunk& c : parsed) {
                    chunkFiles << "CHUNK\t" << where << "\t" << c.tag << "\t" << c.data.size();
                    if (c.tag == "ACT" && c.data.size() > 0x30) chunkFiles << "\t" << int(c.data[0x30]);
                    chunkFiles << "\n";
                    for (const std::string& token : krol::tools::fileLikeNames(c.data, 0)) {
                        chunkFiles << "NAME\t" << where << "\t" << c.tag << "\t" << token << "\n";
                    }
                }
            };
            for (const std::string& path : package->list("ciftree")) {
                const std::string ext = krol::tools::loadCheckExtension(path);
                try {
                    if (ext == "cif") {
                        const CifFile f = loadCifFile(*package->open(path), krol::tools::loadCheckStem(path));
                        entries << path << "\t" << f.entry.name << "\t" << f.entry.type << "\t" << f.data.size() << "\n";
                        chunkFile(f.entry.name, f.data);
                    } else if (ext == "dat" || ext == "cal") {
                        const std::shared_ptr<const CifTree> tree = package->tree(path);
                        for (const CifEntry& e : tree->entries()) {
                            entries << path << "\t" << e.name << "\t" << e.type << "\t" << e.size << "\n";
                            if (e.size && e.type != uint32_t(CifType::Image) && e.type != uint32_t(CifType::Overlay)) {
                                chunkFile(e.name, tree->load(e));
                            }
                        }
                    }
                } catch (const std::exception& ex) {
                    entries << path << "\tFAILED\t" << ex.what() << "\n";
                }
            }
            for (const std::string& path : package->list("iff")) {
                try {
                    chunkFile(krol::tools::loadCheckStem(path), package->open(path)->readAll());
                } catch (const std::exception&) {
                }
            }
        }
#endif
        std::printf("  loadcheck: %zu failures, %zu names not found, %zu lines said on entering\n", check.failures.size(),
                    unknown.size(), said.size());
    } else if (command == "facts") {
        std::ofstream file(out + "/facts.txt");
        const std::vector<std::string> all = engine.describeGame();
        for (const std::string& fact : all) file << fact << "\n";
        // (What the engine said while reading them, such as a record it could not read, beside them.)
        std::ofstream said(out + "/facts-log.txt");
        for (const std::string& line : engine.takeLog()) said << line << "\n";
        std::printf("  %zu records written to facts.txt\n", all.size());
    } else if (command == "records") {
        // (records N: every record of scene N as the package gives it, raw, in records-N.txt; for surveys.)
        int scene = 0;
        in >> scene;
        std::ofstream file(out + "/records-" + std::to_string(scene) + ".txt");
        for (const std::string& line : engine.describeRawRecords(uint16_t(scene))) file << line << "\n";
    } else if (command == "program") {
        ExeLogic* logic = engine.programLogic();
        if (!logic) {
            std::printf("  the package has no reply logic from the game program\n");
            return true;
        }
        for (size_t c = 0; c < logic->replyCharacters(); ++c) {
            const std::vector<ProgramReply> replies = logic->replies(engine, c);
            std::printf("  character %zu: %zu replies now", c, replies.size());
            for (const ProgramReply& r : replies) std::printf(" %s>%u", r.sound.c_str(), unsigned(r.scene));
            std::printf("\n");
            for (const std::string& line : engine.takeLog()) std::printf("    %s\n", line.c_str());
        }
        for (size_t c = 0; c < logic->goodbyeCharacters(); ++c) {
            const std::optional<ProgramReply> bye = logic->goodbye(engine, c);
            std::printf("  goodbye %zu: %s>%u\n", c, bye ? bye->sound.c_str() : "(none)", bye ? unsigned(bye->scene) : 0u);
            for (const std::string& line : engine.takeLog()) std::printf("    %s\n", line.c_str());
        }
    } else {
        return false;
    }
    return true;
}

// (The saved game's scene, the one being entered when a change is under way, counts its entries as the saved game
// has them once entered; a checkpoint taken while it is still to be entered (just after the way put the game back)
// keeps the count as it stands then, put back after the load.)
uint16_t savedScene(const Bytes& save) {
    return save.size() >= 16 ? uint16_t(save[12] | (save[13] << 8)) : 0;
}

// A relive's checkpoint: the game's saved state, its sounds as they play (each by its name, which a sound the
// resources did not give has not: then none is kept), the numbers its mechanics keep outside the saved game, and the
// automatic player's own settings.
bool Script::keepReliveCheckpoint(const Explorer& again, std::map<std::string, Bytes>& sections) {
    sections["save"] = engine.save();
    if (!engine.mixer().snapshot(sections["mixer"], [this](const Sound* s) { return engine.resources().soundName(s); })) return false;
    krol::testaids::ByteWriter w;
    w.u32(again.quietStepMs);
    w.u8(again.aheadJustDone_);
    w.u8(again.lostSeen);
    w.u8(again.wonSeen);
    w.u32(engine.sceneCount(savedScene(sections["save"])));
    sections["player"] = std::move(w.out);
    krol::testaids::ByteWriter kept;
    kept.u32(uint32_t(engine.allRemembered().size()));
    for (const auto& [name, value] : engine.allRemembered()) {
        kept.text(name);
        kept.i64(value);
    }
    sections["remembered"] = std::move(kept.out);
    return true;
}

void Script::restoreReliveCheckpoint(Explorer& again, const std::map<std::string, Bytes>& sections) {
    const auto at = [&](const char* tag) -> const Bytes& {
        const auto found = sections.find(tag);
        if (found == sections.end()) throw Error(std::string("a checkpoint has no ") + tag);
        return found->second;
    };
    engine.restore(at("save"));
    engine.backToGame();
    engine.mixer().restoreSnapshot(at("mixer"), [this](const std::string& name) { return engine.resources().soundNamed(name); });
    krol::testaids::ByteReader r(at("player"));
    again.quietStepMs = r.u32();
    again.aheadJustDone_ = r.u8() != 0;
    again.lostSeen = r.u8() != 0;
    again.wonSeen = r.u8() != 0;
    engine.setSceneCount(savedScene(at("save")), r.u32());
    krol::testaids::ByteReader kept(at("remembered"));
    std::map<std::string, int32_t> remembered;
    for (uint32_t n = kept.u32(); n > 0; --n) {
        const std::string name = kept.text();
        remembered[name] = int32_t(kept.i64());
    }
    engine.setAllRemembered(std::move(remembered));
}

// The automatic player and the link tests: explore, drive, relive and their settings.
bool Script::autoPlayLine(const std::string& command, std::istringstream& in) {
    if (command == "links") {
        std::string file;
        in >> file;
        runLinks(package, file, out);
    } else if (command == "explore-tries") {
        in >> exploreTries;
    } else if (command == "explore-drawn") {
        std::string how;
        in >> how;
        exploreDrawn = how == "on";
    } else if (command == "explore") {
        unsigned seconds = 60, seedValue = 1;
        in >> seconds >> seedValue;
        std::vector<int> watched;
        for (int scene = 0; in >> scene;) watched.push_back(scene);
        explore(engine, seconds, seedValue, out, watched);
    } else if (command == "walk") {
        unsigned changes = 300, seedValue = 1, every = 25;
        in >> changes >> seedValue >> every;
        walk(engine, changes, seedValue, every);
    } else if (command == "puzzles") {
        std::vector<uint16_t> only;
        for (int scene = 0; in >> scene;) only.push_back(uint16_t(scene));
        puzzleSweep(engine, only);
    } else if (command == "drive") {
        // The game taken forward along the plan traced back from the win (see Explorer::drive).
        // (drive SECONDS SEED [GOAL]: with a goal, a scene, flag or item such as s1500, f2155 or i7 (or c2558,
        // a flag cleared), the drive ends once it is had, and drives after it in the same script
        // add to the same lineage.)
        unsigned seconds = 60, seedValue = 1;
        std::string goalText;
        in >> seconds >> seedValue >> goalText;
        Explorer driver(engine, seedValue);
        if (quietStep) driver.quietStepMs = quietStep;
        driver.keepFlags = keepFlags;
        driver.playOnly = playOnly;
        driver.goal = Explorer::goalFor(goalText);
        driver.frontierPath = out + "/frontier.txt";  // (written if planning finds no way to the win)
        const bool won = driver.drive(seconds);
        driver.writeFrontier(won);
        {
            std::ofstream lineage(out + "/drive-lineage.txt", drivesSoFar > 0 ? std::ios::app : std::ios::trunc);
            for (const std::string& step : driver.driven) lineage << step << "\n";
        }
        {
            std::ofstream trace(out + "/drive-trace.txt", drivesSoFar > 0 ? std::ios::app : std::ios::trunc);
            for (const std::string& step : driver.driveTrace) trace << step << "\n";
        }
        ++drivesSoFar;
        if (!goalText.empty()) {
            std::printf("  goal %s: %s\n", goalText.c_str(), won ? "reached" : "NOT reached");
            if (!won) ++failures;
        }
        for (size_t i = 0; i < driver.stuckStates.size(); ++i) {
            const Bytes& state = driver.stuckStates[i].second;
            std::ofstream(out + "/drive-stuck-" + std::to_string(i) + ".sav", std::ios::binary)
                .write(reinterpret_cast<const char*>(state.data()), std::streamsize(state.size()));
            std::printf("  kept drive-stuck-%zu.sav: about to fail a third time at %s\n", i, driver.stuckStates[i].first.c_str());
        }
        for (const auto& [line, state] : driver.checkpointSaves) {
            std::ofstream(out + "/drive-mark-" + std::to_string(line) + ".sav", std::ios::binary)
                .write(reinterpret_cast<const char*>(state.data()), std::streamsize(state.size()));
        }
        const Bytes end = engine.save();
        std::ofstream(out + "/drive-end.sav", std::ios::binary).write(reinterpret_cast<const char*>(end.data()), std::streamsize(end.size()));
        std::printf("  drove %u steps, %zu lines noted, lost %u times; scene %u, screen %s, %u flags set, %zu items%s\n", driver.driveSteps,
                    driver.driven.size(), driver.driveLosses, unsigned(engine.currentScene().scene), engine.screenName().c_str(),
                    engine.flagsSetCount(), engine.inventory().size(), won ? (driver.goal != 0 ? "; THE GOAL WAS REACHED" : "; THE GAME WAS WON") : "");
        // (The sum of the game's values above zero: progress that sets no flag, as shells gathered one by one.)
        long raised = 0;
        for (size_t v = 0; v < 1000; ++v) {
            const double value = engine.value(v);
            if (value > 0 && value < 9999) raised += long(value);
        }
        std::printf("  values raised: %ld in all\n", raised);
        std::printf("  the plan from here has %zu steps; stopped: %s\n", driver.drivePlanSteps, driver.driveStoppedAt.c_str());
        std::vector<std::pair<int, int>> worst;
        for (const auto& [rule, times] : driver.failedRules) worst.emplace_back(times, rule);
        std::sort(worst.rbegin(), worst.rend());
        for (size_t i = 0; i < worst.size() && i < 12; ++i) {
            std::printf("  did not come about, %d times: %s\n", worst[i].first, driver.ruleText(worst[i].second).c_str());
        }
        for (const std::string& problem : driver.problems) std::printf("  problem: %s\n", problem.c_str());
    } else if (command == "relive") {
        // Goes again, exactly, a way the automatic player found (explore-lineage.txt, or several joined).
        std::string name, word;
        in >> name;
        // ("relive FILE from LINE": gone on from the checkpoint nearest before that line of the way, from the folder the
        // line "checkpoints" named; see there.)
        uint32_t fromLine = 0;
        if (in >> word && word == "from") in >> fromLine;
        std::string wayPath = name.find_first_of("/\\") == std::string::npos ? out + "/" + name : name;
        std::ifstream file(wayPath);
        // (A way kept beside the script that asks for it is found there: a test and its way are kept together.)
        if (!file) {
            const std::string script = scriptPath;
            const size_t slash = script.find_last_of("/\\");
            file.clear();
            wayPath = (slash == std::string::npos ? std::string() : script.substr(0, slash + 1)) + name;
            file.open(wayPath);
        }
        if (!file) {
            std::printf("  FAILED: the way %s could not be read\n", name.c_str());
            ++failures;
            return true;
        }
        Explorer again(engine, 1);
        if (quietStep) again.quietStepMs = quietStep;
        krol::testaids::CheckpointHead head;
        if (!checkpointFolder.empty()) {
            head.program = krol::testaids::programId(nullptr);
            head.package = krol::testaids::packageId(*package);
            head.route = krol::testaids::fileId(wayPath);
        }
        uint32_t resumeAt = 0;  // (the line the way goes on from, 0 from the start)
        if (fromLine > 0) {
            std::string path, why;
            std::map<std::string, Bytes> sections;
            if (checkpointFolder.empty() || !krol::testaids::findCheckpoint(checkpointFolder, head, fromLine, path, why) ||
                !krol::testaids::readCheckpoint(path, head, sections)) {
                std::printf("  FAILED: relive from line %u: %s\n", unsigned(fromLine),
                            checkpointFolder.empty() ? "no \"checkpoints FOLDER\" line before it" : why.c_str());
                ++failures;
                return true;
            }
            restoreReliveCheckpoint(again, sections);
            resumeAt = head.line;
            std::printf("  going on from the checkpoint at line %u (%s)\n", unsigned(resumeAt), path.c_str());
        }
        // (As the drive does: with or without the screen drawn, as the automatic player has it.)
        // (KROL_RELIVE_DRAWN set: with the screen drawn all the same, for looking at
        // a fault that only shows drawn.)
        engine.setDrawing(std::getenv("KROL_RELIVE_DRAWN") ? true : again.drawn);
        // (Without waste: no fade's picture made and no sound's samples, each fade and sound moving on as ever.)
        const bool lean = noWaste && !std::getenv("KROL_RELIVE_DRAWN") && !again.drawn;
        engine.setFadePicturesLeftOut(lean);
        engine.mixer().setSamplesLeftOut(lean);
        size_t done = 0, unknown = 0, astray = 0, unlike = 0;
        std::string lastStep;
        std::ofstream movesOut(out + "/relive-moves.txt");
        // (The way as gone now, with each "# at" line telling where the game stood this time: a way to keep
        // that a later going-again matches line for line.)
        std::ofstream remarked(out + "/relive-lineage.txt");
        uint32_t lastCheckpoint = 0;
        uint16_t checkpointScene = engine.currentScene().scene;
        size_t checkpointsKept = 0, checkpointsMissed = 0;
        for (std::string step; std::getline(file, step);) {
            if (!step.empty() && step.back() == '\r') step.pop_back();
            // (Gone on from a checkpoint: the lines before it were gone already, and are written out as they are.)
            if (done + 1 < resumeAt) {
                remarked << step << '\n';
                ++done;
                continue;
            }
            // (Every change of scene on the way is written to relive-moves.txt: the scene left, the scene
            // entered, and the line that did it. The map of the game is checked against what play does.)
            // (A line "# at" says where the game stood at that point of the way when it was first gone:
            // the scene, the count of flags set, the count of items. The first that does not fit is told.)
            if (step.rfind("# at ", 0) == 0) {
                remarked << "# at " << engine.currentScene().scene << " " << engine.flagsSetCount() << " " << engine.inventory().size() << " "
                         << Explorer::stateMark(engine) << '\n';
                if (std::getenv("KROL_RUNTIME_SAY")) std::fprintf(stderr, "runtime %zu: %s\n", done + 1, Explorer::runtimeText(engine).c_str());
                if (const char* at = std::getenv("KROL_SAVE_AT"); at && std::to_string(done + 1) == at) {
                    const Bytes state = engine.save();
                    std::ofstream("relive-save-at.sav", std::ios::binary).write(reinterpret_cast<const char*>(state.data()), std::streamsize(state.size()));
                }
                unsigned scene = 0, flags = 0, items = 0, mark = 0;
                if (done + 1 <= 260) {
                    const Bytes state = engine.save();
                    std::ofstream(out + "/relive-mark-" + std::to_string(done + 1) + ".sav", std::ios::binary)
                        .write(reinterpret_cast<const char*>(state.data()), std::streamsize(state.size()));
                }
                const int read = std::sscanf(step.c_str() + 5, "%u %u %u %u", &scene, &flags, &items, &mark);
                if (read == 4 && mark != Explorer::stateMark(engine) && ++unlike == 1) {
                    std::printf("  the saved state first differs at line %zu (after '%s'), in scene %u\n", done + 1, lastStep.c_str(), unsigned(engine.currentScene().scene));
                }
                if (read >= 3 &&
                    (scene != unsigned(engine.currentScene().scene) || flags != engine.flagsSetCount() || items != unsigned(engine.inventory().size()))) {
                    if (++astray == 1) {
                        std::printf("  FAILED: astray at line %zu (after '%s'): scene %u with %u flags and %zu items, where the way had scene %u with %u and %u\n",
                                    done + 1, lastStep.c_str(), unsigned(engine.currentScene().scene), engine.flagsSetCount(), engine.inventory().size(), scene, flags, items);
                        ++failures;
                    }
                }
                ++done;
                continue;
            }
            lastStep = step;
            // (KROL_TAP_SAY set: each tap made while a film or a scene effect has left the pointer's step out, where
            // the click does nothing, told with its line.)
            if (std::getenv("KROL_TAP_SAY") && step.rfind("tap ", 0) == 0 && engine.filmPointerOffNow()) {
                std::printf("  tap while the pointer is left out, line %zu: %s\n", done + 1, step.c_str());
            }
            remarked << step << '\n';
            uint16_t from = engine.currentScene().scene;
            again.passedNow.clear();
            if (!again.redo(step)) ++unknown;
            for (uint16_t to : again.passedNow) {
                if (to != from) movesOut << from << " " << to << " " << step << "\n";
                from = to;
            }
            ++done;
            if (engine.screenName() == "credits" || engine.screenName() == "menu") break;
            // (A checkpoint is kept only where the way itself has just put the game back from its saved state ("ahead",
            // "fresh", "again", "reload"), so that what a saved game does not hold is as little as can be: so many lines
            // after the last one, or, with "scenes", in another scene than the last one's.)
            const bool putBack = step == "ahead" || step == "reload" || step.rfind("fresh ", 0) == 0 || step.rfind("again ", 0) == 0;
            // (A relive gone on from a checkpoint keeps none: those of the folder stay as the whole relive made them.)
            if (!checkpointFolder.empty() && resumeAt == 0 && putBack && done + 1 >= lastCheckpoint + checkpointEvery &&
                (!checkpointScenes || engine.currentScene().scene != checkpointScene) && engine.screenName() == "game") {
                std::map<std::string, Bytes> sections;
                if (keepReliveCheckpoint(again, sections)) {
                    head.line = uint32_t(done + 1);
                    krol::testaids::writeCheckpoint(checkpointFolder, head, sections);
                    lastCheckpoint = head.line;
                    checkpointScene = engine.currentScene().scene;
                    ++checkpointsKept;
                } else {
                    ++checkpointsMissed;
                }
            }
        }
        if (!checkpointFolder.empty() && resumeAt == 0) {
            std::printf("  checkpoints kept: %zu in %s%s\n", checkpointsKept, checkpointFolder.c_str(),
                        checkpointsMissed ? (" (" + std::to_string(checkpointsMissed) + " could not be: a sound of no name was playing)").c_str() : "");
        }
        // (Drawn and heard again from here on, for whatever the script does next.)
        engine.setDrawing(true);
        engine.setFadePicturesLeftOut(false);
        engine.mixer().setSamplesLeftOut(false);
        std::printf("  relived %zu lines (%zu not known); scene %u, screen %s, %u flags set, %zu items\n", done, unknown,
                    unsigned(engine.currentScene().scene), engine.screenName().c_str(), engine.flagsSetCount(),
                    engine.inventory().size());
    } else if (command == "playonly") {
        std::string state;
        in >> state;
        playOnly = state != "off";
    } else if (command == "nowaste") {
        std::string state;
        in >> state;
        noWaste = state != "off";
    } else if (command == "checkpoints") {
        // (checkpoints FOLDER [EVERY] [scenes]: relives after this keep checkpoints in the folder (see
        // testaids/checkpoints.h), and "relive FILE from LINE" goes on from the nearest one before that line;
        // "checkpoints off": none kept.)
        std::string folder, more;
        in >> folder;
        checkpointFolder = folder == "off" ? std::string() : folder;
        checkpointScenes = false;
        while (in >> more) {
            if (more == "scenes") checkpointScenes = true;
            else checkpointEvery = uint32_t(std::max(1, std::atoi(more.c_str())));
        }
    } else if (command == "keep") {
        // (keep FLAG: drives after this leave out every step of a record that would clear that flag;
        // keep -FLAG takes it off the list again.)
        int flag = 0;
        in >> flag;
        if (flag < 0) keepFlags.erase(-flag); else keepFlags.insert(flag);
    } else if (command == "step") {
        // (step MS: how long a step of the automatic player's quiet play is, for drives and relives after it.)
        in >> quietStep;
    } else {
        return false;
    }
    return true;
}

// The checks a script makes: "expect" and what follows it.
bool Script::expectLine(const std::string& command, std::istringstream& in) {
    if (command == "expect") {
        std::string what;
        long a = 0, b = 0;
        in >> what;
        if (what == "view") {
            // ("expect view lit": fail if the game's view is all but black, as it is when
            // nothing is drawn in it.)
            const Rect view = engine.boot().viewport;
            const Surface& screen = engine.screen();
            size_t all = 0, dark = 0;
            for (int32_t y = view.top; y < view.bottom && y < screen.height; y += 3) {
                for (int32_t x = view.left; x < view.right && x < screen.width; x += 3) {
                    const uint32_t pixel = screen.pixels[size_t(y) * size_t(screen.width) + size_t(x)];
                    ++all;
                    if ((pixel & 0xFF) < 10 && ((pixel >> 8) & 0xFF) < 10 && ((pixel >> 16) & 0xFF) < 10) ++dark;
                }
            }
            const bool lit = all != 0 && dark * 10 < all * 9;
            std::printf("  %s: %zu of %zu points of the view are black\n", lit ? "ok" : "FAILED", dark, all);
            if (!lit) ++failures;
            return true;
        }
        if (what == "screen") {
            std::string name;
            in >> name;
            const std::string now = engine.screenName();
            std::printf("  %s: the screen is %s, wanted %s\n", now == name ? "ok" : "FAILED", now.c_str(), name.c_str());
            if (now != name) ++failures;
            return true;
        }
        if (what == "playing") {
            // ("expect playing N": fail if nothing is playing on sound channel N.)
            int channel = 0;
            in >> channel;
            const bool playing = engine.soundPlaying(channel);
            std::printf("  %s: sound channel %d is %s\n", playing ? "ok" : "FAILED", channel, playing ? "playing" : "silent");
            if (!playing) ++failures;
            return true;
        }
        if (what == "pointer") {
            std::string text;
            std::getline(in >> std::ws, text);
            const std::string now = engine.pointerName();
            std::printf("  %s: pointer is \"%s\", wanted \"%s\"\n", now == text ? "ok" : "FAILED", now.c_str(), text.c_str());
            if (now != text) ++failures;
            return true;
        }
        if (what == "text") {
            std::string name, text;
            in >> name;
            std::getline(in >> std::ws, text);
            const std::string now = engine.testText(name);
            std::printf("  %s: %s is \"%s\", wanted \"%s\"\n", now == text ? "ok" : "FAILED", name.c_str(), now.c_str(),
                        text.c_str());
            if (now != text) ++failures;
            return true;
        }
        if (what == "log") {
            std::string text;
            std::getline(in >> std::ws, text);
            const bool seen = logSeen.find(text) != std::string::npos;
            std::printf("  %s: log %s \"%s\"\n", seen ? "ok" : "FAILED", seen ? "has" : "lacks", text.c_str());
            if (!seen) ++failures;
            return true;
        }
        in >> a >> b;
        if (what == "iff-log") {
            std::string text;
            std::getline(in >> std::ws, text);
            const bool seen = logSeen.find(text) != std::string::npos, set = wasSet.count({int16_t(a), uint8_t(b)}) != 0;
            std::printf("  %s: flag %ld %s given %ld, log %s \"%s\"\n", seen == set ? "ok" : "FAILED", a,
                        set ? "was" : "was not", b, seen ? "has" : "lacks", text.c_str());
            if (seen != set) ++failures;
            return true;
        }
        bool held = false;
        long got = 0;
        if (what == "visits") {
            got = long(engine.sceneCount(uint16_t(a)));
            held = got >= b;
        } else if (what == "set") {
            held = wasSet.count({int16_t(a), uint8_t(b)}) != 0;
            got = held ? b : -1;
        } else if (what == "hour") {
            got = long(engine.playerMinutes() / 60);
            b = a;
            held = got == a;
        } else if (what == "notset") {
            held = wasSet.count({int16_t(a), uint8_t(b)}) == 0;
            got = held ? -1 : b;
        } else if (what == "flag") {
            got = long(engine.flagNow(int16_t(a)));
            held = got == b;
        } else if (what == "item") {
            // (1 if the item is carried, in the inventory or in hand.)
            got = engine.hasItem(int16_t(a)) || engine.heldItem() == a ? 1 : 0;
            held = got == b;
        } else if (what == "setters") {
            // (setters FLAG ANY: every setting of the flag by a record since the start, printed; how many.)
            got = 0;
            for (const auto& s : engine.flagSetters()) {
                if (s.index != engine.flagIndex(int32_t(a))) continue;
                ++got;
                std::printf("    set to %d by %u.%u\n", int(s.value), s.by >> 16, s.by & 0xffff);
            }
            held = true;
        } else if (what == "setby") {
            // (setby FLAG SCENE: the record that last set the flag, as scene * 1000 + record; -1 for none.)
            const uint32_t by = engine.flagSetBy(int16_t(a));
            got = by == Engine::kNoRecord ? -1 : long(by >> 16) * 1000 + long(by & 0xffff);
            held = by != Engine::kNoRecord && long(by >> 16) == b;
        } else if (what == "ran") {
            // (ran SCENE RECORD: 1 if that record has had its conditions met and been run.)
            got = engine.recordRan(uint16_t(a), uint16_t(b)) ? 1 : 0;
            held = got == 1;
        } else if (what == "resource") {
            got = std::lround(engine.resource(size_t(a)));
            held = got == b;
        } else if (what == "value") {
            // (One of the game's stored values; -1 if it has none.)
            const double v = engine.value(size_t(a));
            got = v == 9999 ? -1 : std::lround(v);  // (9999: the engine's mark for none)
            held = got == b;
        } else if (what == "frame") {
            // (frame SCENE F: the game is in scene SCENE and its view shows frame F; the frames counted too.)
            got = long(engine.currentScene().frame);
            held = long(engine.currentScene().scene) == a && got == b;
            std::printf("    scene %u, frame %ld of %u\n", unsigned(engine.currentScene().scene), got,
                        unsigned(engine.viewFrames()));
        }
        std::printf("  %s: %s %ld is %ld, wanted %s%ld\n", held ? "ok" : "FAILED", what.c_str(), a, got,
                    what == "visits" ? "at least " : "", b);
        if (!held) ++failures;
    } else {
        return false;
    }
    return true;
}

// The smoke floor's questions (tools/smoke_floor.py).
bool Script::smokeLine(const std::string& command, std::istringstream& in) {
    if (command == "smoke") {
        std::string what;
        in >> what;
        if (what == "heard") {
            std::printf("  smoke heard %llu of %llu\n", (unsigned long long)heardFrames, (unsigned long long)mixedFrames);
            heardFrames = mixedFrames = 0;
        } else if (what == "words") {
            std::string name;
            in >> name;
            bool worded = !engine.text(name).empty() || !engine.spokenText(name).empty() ||
                          !engine.conversationText(name).empty();
#ifdef KROL_TEST_TOOLS
            // (A sound a sound record began: the words are that record's own, whatever its name looks up.)
            const auto& began = krol::testhooks::soundWords();
            if (const auto it = began.find(krol::lowerAscii(name)); it != began.end()) worded = it->second;
#endif
            std::printf("  smoke words %s %d\n", name.c_str(), worded ? 1 : 0);
#ifdef KROL_TEST_TOOLS
        } else if (what == "began") {
            // (Each sound a sound record began since last asked, and whether that record had words for it.)
            for (const auto& [name, words] : krol::testhooks::soundWords())
                std::printf("  smoke began %s %d\n", name.c_str(), words ? 1 : 0);
            krol::testhooks::soundWords().clear();
#endif
        } else if (what == "keys") {
            std::string text;
            std::getline(in >> std::ws, text);
            krol::input::Keyboard keyboard;
            for (const char c : text) {
                const bool capital = c >= 'A' && c <= 'Z';
                const int code = c >= 'a' && c <= 'z' ? c - 32 : (unsigned char)c;
                if (capital) keyboard.key(krol::input::kShift, true);
                keyboard.key(code, true, uint32_t((unsigned char)c));
                keyboard.key(code, false);
                if (capital) keyboard.key(krol::input::kShift, false);
                krol::input::deliver(engine, keyboard.take());
                run(engine, kStepMs * 2);
            }
            std::printf("  smoke keys typed \"%s\"; the game takes typing: %d\n", text.c_str(), engine.wantsKeyboard() ? 1 : 0);
        } else if (what == "kinds") {
            for (int scene = 0; scene < 10000; ++scene) {
                for (const std::string& line : engine.describeRawRecords(uint16_t(scene))) {
                    std::istringstream parts(line);
                    std::string index, type, mechanic;
                    if (!(parts >> index >> type >> mechanic) || index == "scene") break;
                    if (mechanic.find("sound") != std::string::npos || mechanic.rfind("conversation", 0) == 0 ||
                        mechanic.rfind("timer", 0) == 0 || mechanic.rfind("movie", 0) == 0 || mechanic == "secondary-video") {
                        std::printf("  smoke kind %d %s %s %s\n", scene, index.c_str(), type.c_str(), mechanic.c_str());
                    }
                }
            }
#ifdef KROL_TEST_TOOLS
        } else if (what == "glyphs") {
            std::string reset;
            in >> reset;
            std::printf("  smoke glyphs %llu\n", (unsigned long long)testhooks::glyphsDrawn());
            if (reset == "reset") testhooks::glyphsDrawn() = 0;
        } else if (what == "pointer") {
            // (Counted in the drawn part: its opaque pixels, those of them not shown as the picture has them,
            // its see-through pixels that changed the picture under them, changed pixels of the key colors
            // (pure green, pure magenta), and edges of the part that are a full line of one opaque color (a
            // grid line of the shapes' picture); and changed pixels outside the part.)
            engine.testWatchPointer(true);
            run(engine, kStepMs);
            engine.testWatchPointer(false);
            const Engine::TestPointerDrawn& d = engine.testPointerDrawn();
            const Surface& now = engine.screen();
            const Surface& before = engine.testWithoutPointer();
            const bool same = before.width == now.width && before.height == now.height;
            size_t changed = 0;
            if (same) {
                for (size_t i = 0; i < now.pixels.size(); ++i) changed += (now.pixels[i] & 0xFFFFFFu) != (before.pixels[i] & 0xFFFFFFu);
            }
            std::printf("  smoke pointer name \"%s\" drawn %d changed %zu", engine.pointerName().c_str(), d.drawn ? 1 : 0, changed);
            if (d.drawn && d.picture && same) {
                const Surface& pic = *d.picture;
                const Rect src = d.source.clipped(pic.bounds());
                size_t opaque = 0, mismatched = 0, through = 0, keyed = 0, inside = 0;
                for (int32_t y = 0; y < src.height(); ++y) {
                    for (int32_t x = 0; x < src.width(); ++x) {
                        const int32_t sx = d.x + (src.left - d.source.left) + x, sy = d.y + (src.top - d.source.top) + y;
                        if (sx < 0 || sy < 0 || sx >= now.width || sy >= now.height) continue;
                        const uint32_t p = pic.pixels[size_t(src.top + y) * size_t(pic.width) + size_t(src.left + x)];
                        const uint32_t shown = now.pixels[size_t(sy) * size_t(now.width) + size_t(sx)] & 0xFFFFFFu;
                        const uint32_t under = before.pixels[size_t(sy) * size_t(now.width) + size_t(sx)] & 0xFFFFFFu;
                        if (shown != under) {
                            ++inside;
                            if (shown == 0x00FF00u || shown == 0xFF00FFu) ++keyed;
                        }
                        if ((p >> 24) == 255) {
                            ++opaque;
                            if (shown != (p & 0xFFFFFFu)) ++mismatched;
                        } else if ((p >> 24) == 0 && shown != under) {
                            ++through;
                        }
                    }
                }
                int edges = 0;
                const auto line = [&](int32_t x0, int32_t y0, int32_t dx, int32_t dy, int32_t n) {
                    if (n < 6) return;
                    const uint32_t first = pic.pixels[size_t(y0) * size_t(pic.width) + size_t(x0)];
                    for (int32_t k = 0; k < n; ++k) {
                        const uint32_t p = pic.pixels[size_t(y0 + dy * k) * size_t(pic.width) + size_t(x0 + dx * k)];
                        if ((p >> 24) != 255 || p != first) return;
                    }
                    ++edges;
                };
                if (!src.empty()) {
                    line(src.left, src.top, 1, 0, src.width());
                    line(src.left, src.bottom - 1, 1, 0, src.width());
                    line(src.left, src.top, 0, 1, src.height());
                    line(src.right - 1, src.top, 0, 1, src.height());
                }
                std::printf(" at %d %d %d %d opaque %zu mismatched %zu through %zu keyed %zu outside %zu edges %d", d.x, d.y,
                            src.width(), src.height(), opaque, mismatched, through, keyed, changed - std::min(changed, inside), edges);
            }
            std::printf("\n");
#endif
        } else {
            std::printf("  smoke %s unavailable in this build\n", what.c_str());
        }
    } else {
        return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (const char* folder = std::getenv("KROL_FONTS")) {
        fontsFolders.push_back(folder);
        fontsFolders.push_back("fonts");
    } else {
        std::string self = argv[0];
        const size_t slash = self.find_last_of("/\\");
        const std::string home = slash == std::string::npos ? std::string(".") : self.substr(0, slash);
        fontsFolders.push_back("fonts");
        fontsFolders.push_back(home + "/../../../../krolmeister-engine/core/third_party/fonts");
        std::string up = home;
        for (int i = 0; i < 6; ++i) {
            up += "/..";
            fontsFolders.push_back(up + "/krolmeister-engine/core/third_party/fonts");
            fontsFolders.push_back(up + "/krolmeister/krolmeister-engine/core/third_party/fonts");
        }
    }
    // (Each line goes out as it is written, so that a long run can be followed in its log as it goes.)
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    bool failed = false;
    if (argc < 4) {
        std::fprintf(stderr, "usage: krolrun <package> <output folder> <script file>\n");
        return 2;
    }
    try {
        const std::shared_ptr<GamePackage> package = std::make_shared<GamePackage>(openFile(argv[1]));
        Engine engine(package);
        if (soundOff()) engine.mixer().setGameClock(true);  // (KROL_SOUND_OFF=1, see soundOff)
        giveTypefaces(engine);
        engine.seed(1);  // (a test's outcome never left to chance; "seed N" deals another run of draws)
        const std::string out = argv[2];
        std::ifstream script(argv[3]);
        if (!script) throw Error("the script file could not be opened");
        engine.start();
        Script s(package, engine, out, argv[3]);
        while (std::getline(script, s.line)) s.lines.push_back(s.line);
        for (s.at = 0; s.at < s.lines.size(); ++s.at) {
            s.line = s.lines[s.at];
            std::istringstream in(s.line);
            std::string command;
            in >> command;
            if (command.empty() || command[0] == '#') continue;
            std::printf("> %s\n", s.line.c_str());
            // Inside a loop, the rest of its lines are skipped once the scene has been left.
            if (!s.loops.empty() && command != "end" && engine.currentScene().scene != s.loops.back().scene) continue;
            if (!(s.flowLine(command, in) || s.inputLine(command, in) || s.settingsLine(command, in) ||
                  s.stateLine(command, in) || s.mediaLine(command, in) || s.interfaceLine(command, in) ||
                  s.surveyLine(command, in) || s.autoPlayLine(command, in) || s.expectLine(command, in) ||
                  s.smokeLine(command, in))) {
                std::printf("  unknown command\n");
            }
        }
        failed = s.failures != 0;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "error: %s\n", ex.what());
        return 1;
    }
    return failed ? 1 : 0;
}
