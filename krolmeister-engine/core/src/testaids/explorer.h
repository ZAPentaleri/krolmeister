// Part of the Krolmeister Project (2019-2026).

// The automatic player: plays a game by itself, for the test tool and for a watched run in the app.
// A test aid; nothing in a game the player starts uses it.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <unordered_map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "chunk/engine.h"

namespace krol::game {

constexpr uint32_t kExplorerFrameMs = 33;
constexpr uint32_t kExplorerAudioRate = 22050;

// ── the automatic player ────────────────────────────────────────────────
//
// Keeps every new state of the game it reaches (scene, flags, items) with the way there. Over and
// over it goes back to one of them, favoring those that have got furthest and been tried least,
// and does a few things at random from there. It knows nothing of the game: it finds what the
// engine cannot yet do, and how far a player can get without solving the puzzles.

constexpr uint32_t kQuietStepMs = 100;  // coarser than a frame: nothing is drawn

struct Explorer {
    struct Cell {
        Bytes state;
        int parent = -1;
        std::string action;  // the script line that led here from the parent
        // How the action was begun: 0 straight on from the parent as it stood; 1 after the parent's state was
        // put back and the game let settle (a new try); 2 after it was put back and no more. With the seed the
        // game's own chance was then given, the way to a kept state can be gone again exactly (see lineage).
        uint8_t fresh = 0;
        uint32_t seed = 0;
        uint32_t progress = 0, picks = 0, lost = 0;
        uint16_t scene = 0, hour = 0;
        std::vector<uint32_t> has;  // its scene, its set flags and its items, as numbers in one list
    };

    Engine& engine;
    std::mt19937 random;
    std::vector<Cell> cells;
    std::map<uint64_t, int> known;
    std::map<uint64_t, uint32_t> tried;    // for each thing to do in a scene, how often it has been done
    std::map<uint32_t, uint32_t> howMany;  // for each thing a state can have, how many kept states have it
    uint8_t pendingFresh = 0;   // how the step now being taken was begun (see Cell::fresh)
    uint32_t pendingSeed = 0;
    std::set<uint16_t> scenes;
    std::vector<uint16_t> passedNow;  // the scenes entered since the step now being taken began
    std::set<std::string> problems;
    std::map<std::string, uint32_t> deadAt;  // where tries ended outside the game, and how often
    std::map<std::string, std::set<uint16_t>> wants;  // what waiting records need, and in which scenes
    std::vector<int16_t> audio = std::vector<int16_t>(size_t(kExplorerAudioRate) * kQuietStepMs / 1000 * 2);
    int won = -1;
    uint32_t dead = 0, rollouts = 0, walks = 0, arrivals = 0, stepsTaken = 0;
    uint32_t mostTries = 0;  // stop after this many tries (0: no limit), so that two runs can be compared
    // For a run that is watched: the picture is drawn, and after every step of the game's clock
    // whoever is showing it is told. Neither changes what the player does.
    bool drawn = false;
    uint32_t pictureEveryMs = 33;  // of real time: a picture is made no oftener than this
    std::chrono::steady_clock::time_point pictured{};
    std::function<void(bool)> onTick;  // told after each step of the clock, and whether it made a picture
    const std::atomic<bool>* stop = nullptr;  // set from outside to end the run early
    bool stopped() const { return stop && stop->load(); }
    // The plan as first made: how many steps it had, and how many of them were scenes to reach.
    size_t firstPlanSteps = 0, firstPlanScenes = 0, planScenes = 0;
    uint32_t tries() const { return rollouts; }
    std::string trace;       // one line for each step taken, when a limit is set
    uint64_t playedMs = 0;

    Explorer(Engine& e, uint32_t seed) : engine(e), random(seed) {
        // (Games that drop clicks, or leave the pointer's step out, while a fade waits for its next picture: played
        // undrawn, their fades still move on frame by frame.)
        if (engine.has(Feature::fadeDropsClicks) || engine.has(Feature::effectPointerMark)) engine.setFadesWithoutPictures(true);
    }

    // Runs the game without printing, keeping the lines that tell of something the engine could not do.
    // (In steps of a tenth of a second unless a finer step is asked for, as for a thing that has to be let go
    // of at the right moment.)
    // How long a step of quiet play is. Coarser than a frame by default; a game with a moment that lasts one
    // frame of a film (a jump timed to it) is driven, and gone again, with a step of a frame or less.
    uint32_t quietStepMs = kQuietStepMs;
    // While a drive notes its way, every stretch of time let pass and every settling that no noted line stands for
    // is noted as a line of its own ("wait", "settle"), so that going again lets the same time pass: a way that let
    // time pass unnoted (a puzzle left before a step done from anywhere waited a second and a half) went astray.
    // What a noted line does when it is done, or gone again, is not noted twice: unnoted_ counts the depth of such.
    bool noting_ = false;
    int unnoted_ = 0;
    struct Unnoted {
        int& depth;
        explicit Unnoted(int& d) : depth(d) { ++depth; }
        ~Unnoted() { --depth; }
    };
    bool lostSeen = false;  // (the engine said the game was lost, since this was last looked at)
    bool wonSeen = false;   // (the engine said the game was won)
    void quiet(uint32_t ms, uint32_t stepMs = 0) {
        if (noting_ && unnoted_ == 0 && ms > 0 && (stepMs == 0 || stepMs == quietStepMs)) driven.push_back("wait " + std::to_string(ms));
        if (stepMs == 0) stepMs = quietStepMs;
        for (uint32_t done = 0; done < ms; done += stepMs) {
            bool picture = false;
            if (drawn) {
                const auto now = std::chrono::steady_clock::now();
                picture = now - pictured >= std::chrono::milliseconds(pictureEveryMs);
                if (picture) pictured = now;
                engine.setPicturing(picture);
            }
            engine.tick(stepMs);
            playedMs += stepMs;
            engine.mixer().mix(audio.data(), std::min(audio.size() / 2, size_t(kExplorerAudioRate) * stepMs / 1000), kExplorerAudioRate);
            engine.takeFlagChanges();
            if (onTick) onTick(picture);
            for (const std::string& line : engine.takeLog()) {
                // (For looking into a drive: KROL_LOG_SAY puts every line of the engine's log in the drive's trace.)
                static const bool logSay = std::getenv("KROL_LOG_SAY") != nullptr;
                if (logSay) driveTrace.push_back("  log: " + line);
                // What the game itself says (captions, replies on offer) is not the engine speaking.
                if (line.rfind("caption:", 0) == 0 || line.rfind("choice ", 0) == 0) continue;
                // (A game lost: game 16 goes back to its second chance with no menu between.)
                if (line == "the game is lost") lostSeen = true;
                // (And a game won where it stands, as game 16's credits scroll over its last scene: no screen of
                // credits is opened.)
                if (line == "the game is won") wonSeen = true;
                // A scene passed through between two steps is counted too.
                if (line.rfind("scene ", 0) == 0 && line.size() > 6 && line[6] >= '0' && line[6] <= '9') {
                    scenes.insert(uint16_t(std::atoi(line.c_str() + 6)));
                    passedNow.push_back(uint16_t(std::atoi(line.c_str() + 6)));
                }
                for (const char* word : {"could not", "not built", "not playable", "skipp", "no entry", "has no ", "unknown", "cannot", "program ends"}) {
                    if (line.find(word) != std::string::npos) {
                        problems.insert("scene " + std::to_string(engine.currentScene().scene) + ": " + line);
                        break;
                    }
                }
            }
        }
        scenes.insert(engine.currentScene().scene);
    }

    // What the game has that stays: flags that no record clears and items that none takes away. (Flags that
    // come and go would make a visit to a timed room look like progress that is then never matched again.)
    // Flags that doom the game: one that a step wanting it alone turns into a scene that ends the game, by itself or by
    // scenes that lead on there of themselves, in many scenes. (Game 16's frozen mark, set as the cold timer runs
    // out: set indoors, it waits there, and the next step out of doors ends the game.)
    std::set<uint32_t> doomFlags_;
    bool doomLearned_ = false;
    void learnDoom() {
        if (doomLearned_) return;
        doomLearned_ = true;
        std::set<uint16_t> ending;
        for (const std::string& line : engine.describeGame()) {
            std::istringstream words(line);
            int scene = -1, index = -1, type = -1;
            if ((words >> scene >> index >> type) && type > 0 && engine.mechanicName(uint8_t(type)).rfind("lose-game", 0) == 0) ending.insert(uint16_t(scene));
        }
        // (Only a change of scene the game makes by itself, or a film's at its end, counts, not one clicked or chosen
        // in a talk: those the player can leave alone.)
        const auto byItself = [&](const Rule& r) {
            if (r.kind <= 0 || placedRecords_.count({r.scene, r.index}) != 0) return false;
            const std::string name = engine.mechanicName(uint8_t(r.kind));
            if (name.find("hotspot") != std::string::npos) return false;
            return name.rfind("scene-change", 0) == 0 || name.find("video") != std::string::npos || name.find("movie") != std::string::npos;
        };
        // (Scenes that lead on to an ending of themselves, wanting nothing but flags of their
        // own, as a film there sets. Not one that does so only once a timer has run: it can be left before.)
        for (int pass = 0; pass < 4; ++pass) {
            for (const Rule& r : rules) {
                if (r.scene == kAnywhere || r.gives >= 0x10000u || ending.count(uint16_t(r.gives)) == 0 || !byItself(r) || r.timed) continue;
                bool plain = true;
                for (const std::vector<uint32_t>& group : r.need) plain = plain && group.size() == 1 && group[0] >= 0x1000000u;
                if (plain) ending.insert(r.scene);
            }
        }
        std::map<uint32_t, std::set<uint16_t>> doomScenes;
        for (const Rule& r : rules) {
            if (r.scene == kAnywhere || r.gives >= 0x10000u || ending.count(uint16_t(r.gives)) == 0 || !byItself(r) || r.need.size() != 1 ||
                r.need[0].size() != 1) {
                continue;
            }
            const uint32_t f = r.need[0][0];
            if (f >= 0x10000u && f < 0x20000u) doomScenes[f].insert(r.scene);
        }
        // (Only a flag that ends the game wherever it is met, in three scenes or more, as the frozen mark out of doors:
        // one that only a puzzle's own scene ends the game on, its time run out, is harmless once the puzzle is left.)
        for (const auto& [f, scenes] : doomScenes) {
            if (scenes.size() >= 3) doomFlags_.insert(f);
        }
        // (For looking into a drive: KROL_DOOM_SAY prints the scenes taken to end the game and the flags that do.)
        if (std::getenv("KROL_DOOM_SAY")) {
            std::string line = "  ending scenes:";
            for (uint16_t s : ending) line += " " + std::to_string(s);
            line += "; flags that end the game:";
            for (uint32_t f : doomFlags_) line += " " + thingName(f);
            driveTrace.push_back(line);
        }
    }
    bool isDoomed() const {
        const_cast<Explorer*>(this)->learnDoom();
        if (doomFlags_.empty()) return false;
        for (uint32_t thing : hasNow()) {
            if (doomFlags_.count(thing) != 0) return true;
        }
        return false;
    }
    uint32_t lasting() const {
        if (isDoomed()) return 0;  // (no progress at all: the game is as good as lost)
        // (Nor out of doors with the cold all but run out: a state kept so can only be lost from.)
        if (coldLow()) return 0;
        uint32_t count = 0;
        for (uint32_t thing : hasNow()) {
            if (thing >= 0x10000u && thing < 0x30000u && comesAndGoes.count(thing) == 0) count += thing >= 0x20000u ? 3 : 1;
        }
        // (And a count raised one at a time and never stepped down so, as the fish caught: each one is progress, kept
        // with the state, not thrown away by going back to a state from before it.)
        for (int v : countedValues_) {
            const bool byOnes = std::any_of(adders.begin(), adders.end(), [&](const Adder& a) { return a.value == v && a.amount == 1; });
            const bool stepsDown = std::any_of(lowerers_.begin(), lowerers_.end(), [&](const Adder& a) { return a.value == v && a.amount == -1; });
            const double raw = engine.value(size_t(v));
            if (byOnes && !stepsDown && raw < 9999) count += uint32_t(std::clamp(int(raw), 0, kMostCount));
        }
        return count;
    }
    uint32_t progress() const { return engine.flagsSetCount() + 3 * uint32_t(engine.inventory().size()); }

    // While there is nothing to click and nothing to answer (a clip, a speech, a fade), lets the
    // game run on, up to two minutes of its time.
    void settle() {
        if (noting_ && unnoted_ == 0) driven.push_back("settle");
        Unnoted inside(unnoted_);
        for (int second = 0; second < 120; ++second) {
            if (engine.screenName() != "game" || engine.choiceCount() > 0 || !engine.hotspotAreas().empty()) return;
            // (A film with places to click is something to act on, even between the frames that have them.)
            int32_t fx = 0, fy = 0;
            if (engine.testPoint("iv:film", fx, fy)) return;
            // (So is a map with the car on it: left to run on, a chase is lost.)
            if (engine.testPoint("car", fx, fy)) return;
            // (And a puzzle with a move to make: left to run, a timed one, as the candy sort, is lost.)
            if (engine.testPoint("next", fx, fy)) return;
            quiet(1000);
        }
    }

    int keep(int parent, const std::string& action) {
        // The hour is part of where the game stands: people are in at some hours and not at others.
        const uint64_t number = engine.stateNumber() * 31 + engine.playerMinutes() / 60;
        const auto found = known.find(number);
        if (found != known.end()) return found->second;
        Cell cell;
        cell.state = engine.save();
        cell.parent = parent;
        cell.action = action;
        cell.fresh = pendingFresh;
        cell.seed = pendingSeed;
        cell.progress = progress();
        cell.scene = engine.currentScene().scene;
        cell.hour = uint16_t(engine.playerMinutes() / 60);
        cell.has.push_back(cell.scene);
        for (uint32_t flag : flagThingsNow()) cell.has.push_back(flag);
        for (int16_t item : engine.inventory()) cell.has.push_back(0x20000u + uint16_t(item));
        cell.has.push_back(0x30000u + (uint32_t(cell.scene) << 5) + engine.playerMinutes() / 60);
        for (uint32_t thing : cell.has) ++howMany[thing];
        cells.push_back(std::move(cell));
        for (const std::string& need : engine.describeWaiting()) wants[need].insert(engine.currentScene().scene);
        known[number] = int(cells.size()) - 1;
        return int(cells.size()) - 1;
    }

    // One thing a player might do now, done; returns the script line for it.
    // A press on something the phone names; false if it is not there.
    bool phoneTap(const std::string& name, std::string& lines) {
        int32_t x = 0, y = 0;
        if (!engine.testPoint(name, x, y)) return false;
        engine.pointer(x, y, true);
        quiet(100);
        engine.pointer(x, y, false);
        quiet(200);
        lines += (lines.empty() ? "" : "\n") + std::string("tap @") + name;
        return true;
    }

    // With the phone up: rings one of the numbers it knows, most times, and puts it away otherwise.
    std::string usePhone() {
        std::string lines;
        std::vector<const Phone::Contact*> known;
        for (const Phone::Contact& c : engine.phone().contacts()) {
            if (c.scene != 0) known.push_back(&c);
        }
        if (!known.empty() && krol::UniformInt<int>(0, 3)(random) != 0) {
            const Phone::Contact& who = *known[krol::UniformInt<size_t>(0, known.size() - 1)(random)];
            size_t dialed = 0;
            for (uint8_t digit : who.digits) {
                if (digit >= Phone::kEndOfNumber) break;
                phoneTap("phone:key:" + std::to_string(int(digit)), lines);
                ++dialed;
            }
            if (dialed < Phone::kDigits) phoneTap("phone:call", lines);
            quiet(9000);  // the ringing tone and the pick-up
            lines += "\nwait 9000";
        }
        if (engine.screenName() == "phone") {
            phoneTap("phone:close", lines);
            quiet(300);
            lines += "\nwait 300";
        }
        settle();
        return lines + "\nsettle";
    }

    // The notebook, come up from an item taken in hand, is put away again.
    std::string closeNotebook() {
        std::string lines;
        phoneTap("notebook:close", lines);
        quiet(300);
        settle();
        return lines + "\nwait 300\nsettle";
    }

    std::string act() {
        if (engine.screenName() == "phone") return usePhone();
        if (engine.screenName() == "notebook") return closeNotebook();
        std::string done = actInGame();
        if (engine.screenName() == "phone") done += "\n" + usePhone();
        else if (engine.screenName() == "notebook") done += "\n" + closeNotebook();
        return done;
    }

    std::string actInGame() {
        const std::vector<Rect> spots = engine.hotspotAreas();
        const size_t replies = engine.choiceCount();
        const std::vector<int16_t>& carried = engine.inventory();
        // Replies first when there are any: a conversation waits for one.
        const size_t taking = carried.empty() ? 0 : 1;
        const uint16_t sceneBefore = engine.currentScene().scene;
        // Standing where a next step of the plan is taken, it takes it, most times: the reply that leads to
        // the scene wanted, or a click on the very record.
        if (targetScenes.count(sceneBefore) != 0 && krol::UniformInt<int>(0, 5)(random) != 0) {
            const std::vector<uint16_t> lead = engine.choiceScenes();
            for (const Target& target : targets) {
                if (target.scene != sceneBefore) continue;
                if (replies > 0) {
                    for (size_t i = 0; i < lead.size() && i < replies; ++i) {
                        if (target.gives != lead[i]) continue;
                        engine.choose(int(i));
                        quiet(600);
                                    settle();
                        ++stepsTaken;
                        return chooseLine(int(i));
                    }
                    continue;
                }
                Rect r;
                if (!engine.recordPlace(target.scene, target.index, r)) continue;
                // When an earlier record's hotspot covers the center, scan for a point this record wins.
                int32_t tx = (r.left + r.right) / 2, ty = (r.top + r.bottom) / 2;
                if (engine.recordTakingClick(tx, ty) != int(target.index)) {
                    bool found = false;
                    for (int32_t sy = r.top + 2; sy < r.bottom - 1 && !found; sy += 4)
                        for (int32_t sx = r.left + 2; sx < r.right - 1 && !found; sx += 4)
                            if (engine.recordTakingClick(sx, sy) == int(target.index)) {
                                tx = sx; ty = sy; found = true;
                            }
                    if (!found) continue;
                }
                ++stepsTaken;
                return tapPicture(tx, ty);
            }
        }
        // A puzzle is ended as solved, now and then: the explorer cannot play one.
        const uint32_t minutesBefore = engine.playerMinutes();
        // (More often where that moves the clock and the plan is waiting for an hour.)
        const int oneIn = clockWanted && clockScenes.count(sceneBefore) != 0 ? 1 : 2;
        // (Not while a game is driven along its plan: there every puzzle is played.)
        if (!driving && replies == 0 && engine.hasPuzzle() && krol::UniformInt<int>(0, oneIn)(random) == 0 && engine.testSolve()) {
            quiet(600);
            settle();
            const uint32_t moved = (engine.playerMinutes() + 24 * 60 - minutesBefore) % (24 * 60);
            if (moved > 45) {
                // The hook of a clock picks an hour at random: the way there says which, so that it can be gone again.
                clockScenes.insert(sceneBefore);
                return "solve " + std::to_string(sceneBefore) + "\nclock " + std::to_string(engine.playerMinutesInAll());
            }
            // (The scene is noted with it, so that a way found can be read for which puzzles lie on it.)
            return "solve " + std::to_string(sceneBefore);
        }
        // A view that turns is turned, by holding at one of its edges for a while.
        if (replies == 0 && engine.viewFrames() > 1 && krol::UniformInt<int>(0, 2)(random) == 0) {
            const Rect view = engine.shownViewport();  // (in the measure the pointer is given in)
            const int32_t x = krol::UniformInt<int>(0, 1)(random) ? view.left + 3 : view.right - 4, y = (view.top + view.bottom) / 2;
            const uint32_t ms = uint32_t(krol::UniformInt<int>(2, 20)(random)) * 150;
            engine.pointer(x, y, true);
            quiet(ms);
            engine.pointer(x, y, false);
            quiet(200);
            return "hold " + std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(ms);
        }
        // An item that something here is waiting for is taken in hand, more often than not.
        if (replies == 0 && krol::UniformInt<int>(0, 2)(random) != 0) {
            for (int16_t wanted : engine.wantedInHand()) {
                if (wanted == engine.heldItem() || std::find(carried.begin(), carried.end(), wanted) == carried.end()) continue;
                engine.setHeldItem(wanted);
                quiet(kExplorerFrameMs);
                return "hold-item " + std::to_string(wanted);
            }
        }
        const size_t options = replies > 0 ? replies : spots.size() + 1 + taking;
        // What has been done least often in this scene is the likeliest to be done now.
        // ... at this hour: what a place answers with depends on the time of day.
        const uint64_t scene = (uint64_t(engine.currentScene().scene) << 40) | (uint64_t(engine.playerMinutes() / 60) << 56);
        std::vector<uint64_t> keys(options);
        std::vector<double> weights(options);
        for (size_t i = 0; i < options; ++i) {
            if (replies > 0) keys[i] = scene | (uint64_t(1) << 36) | (uint64_t(replies) << 8) | i;
            else if (i < spots.size()) keys[i] = scene | (uint64_t(spots[i].left & 0x3ff) << 20) | (uint64_t(spots[i].top & 0x3ff) << 10) | uint64_t(spots[i].right & 0x3ff);
            else keys[i] = scene | (uint64_t(2 + (i - spots.size())) << 36);
            const double times = double(tried[keys[i]]);
            weights[i] = 1.0 / ((1.0 + times) * (1.0 + times));
        }
        const size_t pick = std::discrete_distribution<size_t>(weights.begin(), weights.end())(random);
        ++tried[keys[pick]];
        if (replies > 0) {
            engine.choose(int(pick));
            quiet(600);
            settle();
            return chooseLine(pick);
        }
        if (pick < spots.size()) {
            // Mostly its middle; now and then anywhere in it, for a place partly covered by another.
            const Rect& r = spots[pick];
            int32_t x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
            if (krol::UniformInt<int>(0, 3)(random) == 0 && r.right - r.left > 2 && r.bottom - r.top > 2) {
                x = krol::UniformInt<int32_t>(r.left + 1, r.right - 2)(random);
                y = krol::UniformInt<int32_t>(r.top + 1, r.bottom - 2)(random);
            }
            // (As the line "tap" does when gone again.)
            return tapPicture(x, y);
        }
        if (pick == spots.size()) {
            quiet(2500);
            return "wait 2500";
        }
        const int16_t item = carried[krol::UniformInt<size_t>(0, carried.size() - 1)(random)];
        // An item that is looked at, not carried, opens its own scene when taken, as from the inventory. (Not while
        // a scene is kept to come back to, as one is under a close-up: opening another would put that scene out of
        // reach.)
        if (size_t(item) < engine.boot().items.size() &&
            (engine.boot().items[size_t(item)].keep == 3 || engine.boot().items[size_t(item)].keep == 4 ||
             engine.boot().items[size_t(item)].keep == 6) &&
            keptScene() == kNoScene &&
            engine.boot().items[size_t(item)].scene != kNoScene) {
            engine.setHeldItem(-1);
            engine.takeItem(item);
            quiet(600);
            settle();
            return "view-item " + std::to_string(item);
        }
        engine.setHeldItem(engine.heldItem() == item ? int16_t(-1) : item);
        quiet(kExplorerFrameMs);
        return "hold-item " + std::to_string(engine.heldItem());
    }


    // ── planning ──
    //
    // A rule: in a scene, once its conditions hold, something comes about (a scene is entered, a flag is set,
    // an item is given, the game is won). Things are numbered in one list, as in Cell::has, with 0x40000 for
    // the game won. Only conditions that ask for a flag set or an item held are kept; the rest (time, sound,
    // flags wanted clear) are taken as met, so the plan is the least that has to happen, not all of it.
    struct Rule {
        uint32_t gives = 0;
        uint16_t scene = 0, index = 0;  // index: its place among the scene's records
        std::vector<std::vector<uint32_t>> need;  // each inner list: any one of these (empty: nothing)
        bool back = false;                        // it leads back to the scene before (gives is
                                                  // then set at each planning)
        std::vector<uint32_t> forbid;             // flags that must be clear: with one of them set the rule is dead
        bool exit = false;                        // it comes about by leaving a puzzle through its way out
        int kind = 0;                             // the record's type number, as the game's data gives it
        bool chance = false;                      // its conditions include a chance (kind 20), which no plan weighs
        bool timed = false;                       // its conditions include a timer's or a clock's time (kinds 4, 5,
                                                  // 14, 22 to 25): it comes about only once that time has come
        bool flagsOnly = false;                   // its conditions are all flags, but for hours standing alone
        int fromMinute = 0, toMinute = 24 * 60;   // the part of the day it can happen in, by the player's clock (from
                                                  // after to: across midnight, as the night)
        int phone = -1;                           // for a step on the phone: the entry called, or the subject
        std::string dial;                         // for a call on a desk telephone: the number, digit by digit
        std::string contact;                      // (game 17) for a call to an entry of the cell
                                                  // phone's book: its contact
        int16_t hand = -1;                        // an item the record wants used on it from the hand, or -1
        // A test of one of the game's values against a number ("v32>=9"): the value, the comparison, the number; and
        // what the rule needs besides (its needs are worked out afresh from these before each planning).
        int valueIndex = -1, valueNumber = 0;
        std::string valueOp;
        std::vector<std::vector<uint32_t>> baseNeed;
        // Further tests of values, all of which must hold besides the first ("v35>=1&v42>=2").
        struct ValueTest {
            int index = -1, number = 0;
            std::string op;
        };
        std::vector<ValueTest> moreTests;
        // (Game 16) A test of the day against values or numbers that the step's record makes ("day:" and the test,
        // the kind and the five others, as ValueTest writes it): not weighed in planning, waited for by the drive.
        std::string dayTest;
    };
    // A record that raises one of the game's values by an amount, and the flag set beside it under the same
    // conditions (in the same scene), which says that this raising has been had: a thing to count.
    struct Adder {
        int value = 0, amount = 0;
        uint16_t scene = 0, index = 0;
        std::vector<std::vector<uint32_t>> need;
        uint32_t proxy = 0;
    };
    std::vector<Adder> adders;
    std::vector<Adder> lowerers_;  // the same for records that take a value down (for turned values only)
    // Records that set a value outright: the step, with the number set kept in its value field (see readRules).
    std::vector<Rule> setters_;
    std::set<int> resetValues_;  // the values some record sets back to nothing
    // Steps on the later phone, by their kind: a call, a picture taken, a picture sent.
    static constexpr int kPhoneCall = -1, kPhoneShot = -2, kPhoneSend = -3;
    static constexpr int kGoalRule = -4;  // the goal of a drive short of the win, had: the drive is over
    // Game 14's camera: a picture of a marked subject, in its scene, taken with the camera item; and a call
    // on a desk telephone, dialed key by key.
    static constexpr int kCameraShot = -5, kDial = -6;
    // A search of a scene's buttons for a flag that a puzzle of the game's values sets (see readRules), and the
    // values each such step's search keeps apart.
    static constexpr int kValueSearch = -7;
    // A wait for the next alarm of a running timer, which sets a flag (one step for each of the engine's timers, what
    // it gives worked out afresh before each planning: see refreshAlarms).
    static constexpr int kWaitAlarm = -8;
    // A value turned by a button to the number a test asks: the button clicked until the value
    // reads so (see readRules).
    static constexpr int kTurnValue = -9;
    // An item another character carries, had once that character is played (see refreshCharacterItems).
    static constexpr int kCharacterItem = -10;
    // (Game 17) A call to an entry of the cell phone's book, from wherever the player is: one step for each place in
    // the book, what it gives worked out afresh before each planning (see refreshPhoneBook).
    static constexpr int kBookCall = -11;
    static constexpr size_t kBookPlaces = 32;
    static constexpr uint32_t kBookEntry = 0x100000u;  // and a scene's number: an entry calling
                                                       // that scene is in the book
    std::map<std::string, uint32_t> contactOwner_;  // (an entry a character's look adds: that character's flag)
    // (Game 17) The phone to be had where the game stands: its dialog's opener, an interface control, takes a press
    // now. Scenes' records show or enable it (or its panel) as they are entered, and hide or disable it; a call wants
    // it so. Had while it is; given by a record of a scene that shows or enables it.
    static constexpr uint32_t kPhoneHere = 0x130000u;
    std::string phoneOpener_, phoneOpenerPanel_;
    std::set<std::string> phoneEnablers_;  // (panels whose enabling enables the opener, as the facts write them)
    // (While a side stream runs, as a puzzle's film, the phone is kept away until the scene is left: the ways out of
    // the main scene under the stream give it, put in these places afresh before each planning; see refreshPhoneBack.)
    static constexpr size_t kPhoneBackPlaces = 64;
    size_t firstPhoneBack_ = 0;
    bool phoneBackRules_ = false;
    void refreshPhoneBack() {
        if (!phoneBackRules_) return;
        for (size_t t = 0; t < kPhoneBackPlaces; ++t) {
            rules[firstPhoneBack_ + t].gives = kNothing;
            rules[firstPhoneBack_ + t].scene = kAnywhere;
        }
        if (engine.streamReturnScene() == kNoScene) return;
        const uint16_t main = engine.streamReturnScene();
        size_t t = 0;
        for (size_t i = 0; i < firstPhoneBack_ && t < kPhoneBackPlaces; ++i) {
            const Rule& r = rules[i];
            if (r.scene != main || r.gives >= 0x10000u || r.gives == main || r.back) continue;
            if (r.kind > 0 && engine.mechanicName(uint8_t(r.kind)).rfind("begin-stream", 0) == 0) continue;
            Rule& slot = rules[firstPhoneBack_ + t++];
            const size_t keep = slot.index;
            slot = r;
            slot.gives = kPhoneHere;
            (void)keep;
        }
    }
    bool phoneHere() const {
        if (phoneOpener_.empty()) return true;
        ndui::Panel* in = nullptr;
        const ndui::Control* c = engine.panels().control(phoneOpener_, &in);
        // (And the dialog itself takes input: a scene may leave it shown without, as a puzzle's does.)
        const ndui::Panel* dialog = engine.panels().panel(Engine::phoneDialogName());
        return c && in && in->visible() && in->input && c->visible && c->enabled && (!dialog || dialog->input);
    }
    // (Game 17) A board a build puzzle keeps under a name, laid out as a Goldberg record's outcome wants it: had
    // while the kept board holds it; given by laying it out in the puzzle's scene (see readRules).
    static constexpr int kLayBoard = -12;
    static constexpr uint32_t kBoard = 0x110000u;  // and the board's number in boards_
    struct Board {
        std::string key;                    // the board's name, as the facts write it ("_" for its spaces)
        std::vector<std::pair<int, int>> wants;  // each zone and the piece it wants there (-1: none)
    };
    std::vector<Board> boards_;
    std::map<std::string, std::pair<uint16_t, uint16_t>> layScenes_;  // (each board's puzzle: its scene and record)
    std::map<std::string, std::map<int, int>> pieceItems_;             // (each board's pieces from
                                                                       // the inventory: the item)
    // (Game 17) A collection holding the items a test of it asks (types as CollectionCheck's: 0 every item, 1 the
    // items in order, 3 each item at its place, the list repeated): had while it does; given by clicking, in order, the
    // places whose flags set off the records that add each item (see readRules).
    static constexpr int kFillCollection = -13;
    // (Game 1) A way on through the map screen: opened by the frame's map button (index kMapButton) or by a record of
    // the scene that opens it, then one of its places clicked (its number in the phone field), which leads to that
    // place's scene for the time of day (see addMapWays).
    static constexpr int kMapWay = -14;
    static constexpr uint16_t kMapButton = 0xFFFF;
    static constexpr uint32_t kCollection = 0x120000u;  // and the test's number in collectionTests_
    struct CollectionTest {
        std::string name;                // as the facts write it ("_" for spaces)
        int type = 0;
        std::vector<std::string> items;  // each as the hex of its bytes
    };
    std::vector<CollectionTest> collectionTests_;
    struct Adding {
        uint16_t scene = 0, index = 0;
        std::vector<std::vector<uint32_t>> need;
    };
    // (name: item: the records adding it)
    std::map<std::string, std::map<std::string, std::vector<Adding>>> collectionAdds_;
    uint32_t collectionThing(const std::string& text) {
        CollectionTest t;
        const size_t a = text.find(':'), b = a == std::string::npos ? std::string::npos : text.find(':', a + 1);
        if (b == std::string::npos) return kUnplanned;
        t.name = text.substr(0, a);
        t.type = std::atoi(text.c_str() + a + 1);
        std::stringstream items(text.substr(b + 1));
        for (std::string item; std::getline(items, item, ',');) t.items.push_back(item);
        for (size_t i = 0; i < collectionTests_.size(); ++i) {
            const CollectionTest& o = collectionTests_[i];
            if (o.name == t.name && o.type == t.type && o.items == t.items) return kCollection + uint32_t(i);
        }
        collectionTests_.push_back(std::move(t));
        return kCollection + uint32_t(collectionTests_.size() - 1);
    }
    bool collectionHolds(const CollectionTest& t) const {
        std::string name = t.name;
        const Engine::Collection* c = engine.collection(name);
        if (!c) {
            std::replace(name.begin(), name.end(), '_', ' ');
            c = engine.collection(name);
        }
        if (!c) return false;
        static const char* digits = "0123456789abcdef";
        std::vector<std::string> have;
        for (const std::string& item : c->items) {
            std::string hex;
            for (unsigned char ch : item) {
                hex += digits[ch >> 4];
                hex += digits[ch & 15];
            }
            have.push_back(hex);
        }
        if (t.type == 1) return have == t.items;
        if (t.type == 3) {
            // (As the test takes it, but only once the collection is as long as the list: an empty one holds too, by
            // the letter, and is no step.)
            if (t.items.empty() || have.size() < t.items.size()) return false;
            for (size_t i = 0; i < have.size(); ++i) {
                if (have[i] != t.items[i % t.items.size()]) return false;
            }
            return true;
        }
        std::vector<std::string> left = have;
        for (const std::string& w : t.items) {
            const auto at = std::find(left.begin(), left.end(), w);
            if (at == left.end()) return false;
            left.erase(at);
        }
        return true;
    }
    uint32_t boardThing(const std::string& text) {
        const size_t colon = text.find(':');
        Board b;
        b.key = text.substr(0, colon);
        for (size_t at = colon == std::string::npos ? text.size() : colon + 1; at < text.size();) {
            size_t to = text.find('&', at);
            if (to == std::string::npos) to = text.size();
            int zone = 0, piece = 0;
            if (std::sscanf(text.c_str() + at, "%d=%d", &zone, &piece) == 2) b.wants.emplace_back(zone, piece);
            at = to + 1;
        }
        return boardThingOf(std::move(b));
    }
    uint32_t boardThingOf(Board b) {
        std::sort(b.wants.begin(), b.wants.end());
        for (size_t i = 0; i < boards_.size(); ++i) {
            if (boards_[i].key == b.key && boards_[i].wants == b.wants) return kBoard + uint32_t(i);
        }
        boards_.push_back(std::move(b));
        return kBoard + uint32_t(boards_.size() - 1);
    }
    // Whether the board kept under a name holds what it wants, as the Goldberg record reads it: each piece's zone, a
    // later piece in a zone in place of an earlier.
    bool boardHolds(const Board& b) const {
        std::string name = b.key;
        std::string kept = engine.keptTextOf("board " + name);
        if (kept.empty()) {
            std::replace(name.begin(), name.end(), '_', ' ');
            kept = engine.keptTextOf("board " + name);
        }
        if (kept.empty()) return false;
        std::map<int, int> board;
        std::stringstream in(kept);
        for (std::string part; std::getline(in, part, ';');) {
            int piece = 0, zone = -1;
            if (std::sscanf(part.c_str(), "%d,%d", &piece, &zone) == 2 && zone >= 0) board[zone] = piece;
        }
        for (const auto& [zone, piece] : b.wants) {
            const auto at = board.find(zone);
            if (piece == -1 ? at != board.end() : at == board.end() || at->second != piece) return false;
        }
        return true;
    }
    size_t firstBookRule_ = 0;
    bool callsInTalks_ = false;  // (a planning made again with calls in a talk weighed: see nextRule)
    bool bookRules_ = false;
    struct CharacterItem {
        uint8_t character = 0;
        int16_t item = 0;
    };
    std::map<size_t, CharacterItem> characterItems_;
    struct Turn {
        int button = -1;   // the rule clicked
        int value = 0, number = 0;
    };
    std::map<size_t, Turn> turns_;
    bool turnMoved_ = false;  // (the last turning step moved its value: a step toward the number, not a failure)
    // A value stepped by a button that also marks, with flags of its own, that it was pressed (the bait taken for a
    // cast): while the marks are clear, the value is weighed as it will be once the button is pressed.
    struct Pending {
        int amount = 0;
        std::vector<uint32_t> marks;
        std::set<size_t> before;  // (the tests the button itself asks for, weighed as the value stands)
    };
    std::map<int, Pending> pending_;
    size_t firstAlarmRule_ = 0;
    std::vector<uint32_t> alarmWaitMs_;
    std::map<size_t, std::vector<int>> valueSearchValues_;
    static constexpr uint32_t kNothing = 0x7FFFFFFFu;  // what a rule gives that has been set aside
    // What a condition asks that no plan arranges (nothing gives it). (Its own range, apart from kAmount's,
    // so that it is never had along with an amount.)
    static constexpr uint32_t kUnplanned = 0xB0000u;
    struct Target {
        uint16_t scene = 0, index = 0;
        uint32_t gives = 0;
        int fromMinute = 0, toMinute = 24 * 60;
        bool timed() const { return fromMinute > 0 || toMinute < 24 * 60; }
        bool at(int hour) const {
            if (fromMinute > toMinute) return hour * 60 + 59 >= fromMinute || hour * 60 <= toMinute;
            return hour * 60 + 59 >= fromMinute && hour * 60 <= toMinute;
        }
        std::vector<uint32_t> wants;  // what the step needs the state to have
    };
    static constexpr uint32_t kWon = 0x40000u;
    static constexpr uint16_t kAnywhere = 0xFFFFu;  // a rule that holds in whatever scene
    std::set<uint32_t> comesAndGoes;  // flags that some record clears again
    // A flag of the scene (reset on every change of scene; see Engine::sceneOwnFlags). A scene's own flags are kept as
    // the scene's number times kSceneFlagStride and the flag's index, from 0x1000000.
    bool sceneFlag(uint32_t thing) const {
        if (sceneFlagThings_.empty()) {
            for (int16_t label : engine.sceneOwnFlags()) sceneFlagThings_.insert(thingFor('f', label));
            if (sceneFlagThings_.empty()) sceneFlagThings_.insert(0);
        }
        return thing >= 0x10000u && thing < 0x20000u && sceneFlagThings_.count(thing) != 0;
    }
    mutable std::set<uint32_t> sceneFlagThings_;
    std::set<std::pair<uint16_t, uint16_t>> placedRecords_;
    bool aheadJustDone_ = false;  // (a way gone again: the line "ahead" was the last; see redo)  // (the records with a place to click: scene, record)
    int cameraItem_ = -1;             // Game 14's camera item, if the game has a camera
    std::vector<Rule> paying;         // the records that pay, before they are made rules
    static constexpr uint32_t kBack = 0x50000u;     // what a rule gives that leads back to the scene before
    // A flag of a scene's own, as the scene it belongs to has it: 0x1000000, the scene's number times this, and the
    // flag's number below 1000.
    static constexpr uint32_t kSceneFlagStride = 128;
    static constexpr uint32_t kClear = 0x60000u;    // and from here on: a flag cleared (0x60000 and the flag's number)
    // (flags, then items taken away)
    static bool isClear(uint32_t thing) { return thing >= kClear && thing < kClear + 0x20000u; }
    std::vector<Rule> rules;
    std::vector<Target> targets;
    std::set<uint16_t> targetScenes;
    std::set<uint16_t> clockScenes;  // where ending a puzzle as solved moved the player's clock
    bool clockWanted = false;        // a next step of the plan can only be taken at some hours
    size_t planSteps = 0;
    bool planFound = false;
    std::vector<std::string> nextSteps;

    // Amounts: "at least so much of a resource" is a thing of its own, had or not as the game stands.
    static constexpr uint32_t kAmount = 0x90000u;
    static constexpr uint32_t kVisited = 0xA0000u;  // and the scene's number: the scene has been entered at least once
    // A value of the game at least so high, for a value raised by records that no flag marks (shells gathered one by
    // one): each raise is a step that needs the value one lower; had while the value stands so high.
    static constexpr uint32_t kCount = 0xC0000u;
    static constexpr uint32_t kFirstVisit = 0xD0000u;  // and the scene's number: the scene not yet entered
    static constexpr uint32_t kFallback = 0xE0000u;    // a reply's "no other reply here holds" (see refreshFallbacks)
    // A condition that tests a value of the table (kind 13 in the games whose summary says so), and its number in
    // the list of such tests: had while it holds as the game stands.
    static constexpr uint32_t kValueTest = 0xF0000u;
    struct ValueCondition {
        int value = 0, condition = 0, number = 0;
        bool againstValue = false;
        bool operator==(const ValueCondition& o) const {
            return value == o.value && condition == o.condition && number == o.number && againstValue == o.againstValue;
        }
    };
    static std::vector<ValueCondition>& valueConditions() {
        static std::vector<ValueCondition> list;
        return list;
    }
    struct Fallback {
        int rule = -1;
        std::vector<std::vector<uint32_t>> base;  // what it needs besides
    };
    std::vector<Fallback> fallbacks_;
    static std::set<uint16_t>& firstVisitsAsked() {
        static std::set<uint16_t> scenes;
        return scenes;
    }
    static constexpr uint32_t kRevisit = 0x140000u;  // and the scene's number: the scene entered after an earlier visit
    static std::set<uint16_t>& revisitsAsked() {
        static std::set<uint16_t> scenes;
        return scenes;
    }
    static constexpr int kMostCount = 15;
    static uint32_t countThing(int value, int least) { return kCount + uint32_t(value) * 16 + uint32_t(std::clamp(least, 0, kMostCount)); }
    static bool isCount(uint32_t thing) { return thing >= kCount && thing < kCount + 0x10000u; }
    std::set<int> countedValues_;
    static bool isVisit(uint32_t thing) { return thing >= kVisited && thing < kVisited + 0x10000u; }
    std::set<uint16_t> visitsAsked;  // the scenes a condition asks to have been entered
    // The flags some condition wants clear as one of several alternatives (see readConditions).
    static std::set<uint32_t>& clearAlternatives() {
        static std::set<uint32_t> flags;
        return flags;
    }
    // Whether a condition of kind 21 (no other record of its kind ran in the scene) is never arranged by a plan: set
    // for each record read, for game 15's replies (see readConditions and readRules).
    static bool& fallbacksUnplanned() {
        static bool unplanned = false;
        return unplanned;
    }
    // Each character's own flag, by the boot file's list (game 15): a condition on who is played
    // is a condition on that flag.
    static std::vector<int16_t>& playerFlags() {
        static std::vector<int16_t> flags;
        return flags;
    }
    static std::vector<std::pair<int, int>>& amounts() {
        static std::vector<std::pair<int, int>> list;  // (resource, the least of it)
        return list;
    }
    static uint32_t amountThing(int resource, int least) {
        std::vector<std::pair<int, int>>& list = amounts();
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i] == std::make_pair(resource, least)) return kAmount + uint32_t(i);
        }
        list.emplace_back(resource, least);
        return kAmount + uint32_t(list.size() - 1);
    }
    static bool isAmount(uint32_t thing) { return thing >= kAmount && thing < kAmount + 0x10000u; }
    // (Games 17 and 18) Flags numbered below 1000 are flags of their own, not the same as those 1000 higher, as the
    // engine keeps them (Engine::flagIndex): they are numbered after the game's other flags, from kLowFlags, in the
    // flags' own range. (Game 17's conditions ask about four such flags, which no record sets: never had, and a
    // condition wanting one clear is met.)
    static constexpr uint32_t kLowFlags = 2500;
    static bool& lowFlagsApart() {
        static bool apart = false;
        return apart;
    }
    // The flags set now, as things: those below 1000, where they are kept apart, under their own numbers (the engine
    // lists them under their numbers 1000 higher, so that one of these is had only if the engine says it is set).
    std::vector<uint32_t> flagThingsNow() const {
        std::vector<uint32_t> out;
        for (uint16_t flag : engine.flagsSet()) {
            if (lowFlagsApart() && flag < 1000) {
                if (engine.flag(int16_t(1000 + flag), 1)) out.push_back(0x10000u + flag);
                if (engine.flag(int16_t(flag), 1)) out.push_back(0x10000u + kLowFlags + flag);
                continue;
            }
            out.push_back(0x10000u + flag);
        }
        return out;
    }
    // A flag's number as the game's records give it, from the thing it is (from 0x10000 to 0x20000).
    static uint32_t flagLabel(uint32_t thing) {
        if (lowFlagsApart() && thing >= 0x10000u + kLowFlags && thing < 0x10000u + kLowFlags + 1000u) return thing - 0x10000u - kLowFlags;
        return thing - 0x10000u + 1000u;
    }
    static uint32_t thingFor(char what, int32_t number) {
        if (what == 's') return uint32_t(number) & 0xffffu;
        if (what == 'f' && lowFlagsApart() && number >= 0 && number < 1000) return 0x10000u + kLowFlags + uint32_t(number);
        if (what == 'f') return 0x10000u + uint32_t(number >= 1000 ? number - 1000 : number);
        if (what == 'i' || what == 'h') return 0x20000u + (uint32_t(number) & 0xffffu);
        if (what == 'b') return kBack;
        return kWon;
    }

    // Conditions as the facts report writes them, into groups of alternatives. A group with an alternative
    // that asks for nothing is dropped.
    static void readConditions(const std::string& text, std::vector<std::vector<uint32_t>>& out, int* fromMinute = nullptr, int* toMinute = nullptr,
                               std::vector<uint32_t>* forbid = nullptr) {
        std::vector<std::string> parts;
        int depth = 0;
        std::string part;
        for (char ch : text) {
            if (ch == '(') ++depth;
            else if (ch == ')') --depth;
            if (ch == '&' && depth == 0) {
                parts.push_back(part);
                part.clear();
            } else if (ch != '(' && ch != ')' && ch != ' ') {
                part += ch;
            }
        }
        parts.push_back(part);
        // What one condition asks to be had, if it asks for a flag set or an item; 0 otherwise.
        const auto asked = [](const std::string& atom) -> uint32_t {
            if (atom.empty()) return 0;
            if (wordNotFlag(atom)) return 0;
            if (atom[0] == 'f' || atom[0] == 'i') {
                const size_t equals = atom.find('=');
                const int number = std::atoi(atom.c_str() + 1), value = equals == std::string::npos ? 1 : std::atoi(atom.c_str() + equals + 1);
                return value != 0 ? thingFor(atom[0], number) : 0;
            }
            if (atom[0] == 'h') {
                const int number = std::atoi(atom.c_str() + 1);
                return number >= 0 ? thingFor('i', number) : 0;
            }
            int kind = 0, label = 0, value = 0;
            if (std::sscanf(atom.c_str(), "%d:%d:%d", &kind, &label, &value) != 3) return 0;
            if (kind == 9) {
                // (A scene visited more than so many times, or exactly so many: not something a plan arranges, so it
                // is asked for as what nothing gives. Fewer than so many holds as the game begins.)
                int scene = 0, times = 0, how = 0;
                if (std::sscanf(atom.c_str(), "%d:%d:%d:%d:%d:%d", &kind, &label, &value, &scene, &times, &how) == 6 &&
                    ((how == 2 && times >= 1) || (how == 3 && times > 0))) {
                    return kUnplanned;
                }
                return 0;
            }
            // (A sound playing on a channel: it holds only while an earlier record's sound lasts, which no plan
            // arranges, so it is asked for as what nothing gives. Game 3's phoenix eyes hand an item back while
            // their "wait for daylight" line plays; the item itself comes from elsewhere first.)
            if (kind == 17 && value == 1) return kUnplanned;
            if (kind == 2 && value == 1) return thingFor('f', label);
            if ((kind == 1 && value == 1) || (kind == 11 && label >= 0)) return thingFor('i', label);
            return 0;
        };
        for (const std::string& group : parts) {
            // "This and that, or the other and a fourth": one thing of each choice must be had, whichever
            // choice it is. So the alternatives are multiplied out into groups of which each needs one: for
            // every way of taking one thing from each choice, one group. A choice that asks for nothing that
            // is kept track of leaves the whole free.
            if (group.find('&') != std::string::npos && group.find('|') != std::string::npos) {
                std::vector<std::vector<uint32_t>> choices;
                bool open = false;
                for (size_t start = 0; start <= group.size();) {
                    size_t end = group.find('|', start);
                    if (end == std::string::npos) end = group.size();
                    std::vector<uint32_t> things;
                    for (size_t at = start; at <= end;) {
                        size_t stop = group.find('&', at);
                        if (stop == std::string::npos || stop > end) stop = end;
                        const uint32_t thing = asked(group.substr(at, stop - at));
                        if (thing != 0) things.push_back(thing);
                        at = stop + 1;
                    }
                    if (things.empty()) open = true;
                    choices.push_back(std::move(things));
                    start = end + 1;
                }
                if (open) continue;
                std::vector<std::vector<uint32_t>> product{{}};
                for (const std::vector<uint32_t>& things : choices) {
                    std::vector<std::vector<uint32_t>> next;
                    for (const std::vector<uint32_t>& sofar : product) {
                        for (uint32_t thing : things) {
                            std::vector<uint32_t> more = sofar;
                            if (std::find(more.begin(), more.end(), thing) == more.end()) more.push_back(thing);
                            next.push_back(std::move(more));
                        }
                    }
                    product = std::move(next);
                    if (product.size() > 256) break;
                }
                if (product.size() <= 256) {
                    for (std::vector<uint32_t>& one : product) out.push_back(std::move(one));
                }
                continue;
            }
            std::vector<uint32_t> alternatives;
            bool free = false, any = false;
            size_t start = 0;
            while (start <= group.size()) {
                size_t end = group.find_first_of("|&", start);
                if (end == std::string::npos) end = group.size();
                const std::string atom = group.substr(start, end - start);
                start = end + 1;
                if (atom.empty()) continue;
                any = true;
                if (wordNotFlag(atom)) {
                    free = true;
                } else if (atom[0] == 'r') {  // r0=150: at least 150 of resource 0
                    const size_t equals = atom.find('=');
                    alternatives.push_back(amountThing(std::atoi(atom.c_str() + 1), equals == std::string::npos ? 0 : std::atoi(atom.c_str() + equals + 1)));
                } else if (atom[0] == 'f' || atom[0] == 'i') {  // f1234=1
                    const size_t equals = atom.find('=');
                    const int number = std::atoi(atom.c_str() + 1), value = equals == std::string::npos ? 1 : std::atoi(atom.c_str() + equals + 1);
                    if (value != 0) alternatives.push_back(thingFor(atom[0], number));
                    else free = true;
                    if (value == 0 && atom[0] == 'f' && forbid && group.find('|') == std::string::npos) forbid->push_back(thingFor('f', number));
                } else if (atom[0] == 'h') {
                    const int number = std::atoi(atom.c_str() + 1);
                    if (number >= 0) alternatives.push_back(thingFor('i', number));
                    else free = true;
                } else {  // kind:label:value
                    int kind = 0, label = 0, value = 0;
                    int hours = 0, minutes = 0, seconds = 0, last = 0;
                    int amount = 0;
                    if (std::sscanf(atom.c_str(), "%d:%d:%d", &kind, &label, &value) != 3) {
                        free = true;
                    } else if (kind == 10 && std::sscanf(atom.c_str(), "%d:%d:%d:%d", &kind, &label, &value, &amount) == 4) {
                        // (More than, or at least, an amount: a thing to have. Less than: taken as met.)
                        if (value == 1) alternatives.push_back(amountThing(std::max(label, 0), amount + 1));
                        else if (value == 2) alternatives.push_back(amountThing(std::max(label, 0), amount));
                        else free = true;
                    } else if (kind == 6) {
                        // A condition on the clock that stands alone narrows the hours; one of several does not.
                        free = true;
                        const bool alone = group.find('|') == std::string::npos && group.find('&') == std::string::npos;
                        if (alone && fromMinute && toMinute &&
                            std::sscanf(atom.c_str(), "%d:%d:%d:%d:%d:%d:%d", &kind, &label, &value, &hours, &minutes, &seconds, &last) == 7) {
                            const int at = hours * 60 + minutes, until = seconds * 60 + last;
                            // (Across midnight too, as the night is: game 16's room marks a night from ten to seven.)
                            if (value == 0) narrowHours(*fromMinute, *toMinute, at, 24 * 60 - 1);
                            else if (value == 1) narrowHours(*fromMinute, *toMinute, 0, at);
                            else if (value == 3) narrowHours(*fromMinute, *toMinute, at, until);
                        }
                    } else if (kind == 12) {
                        // (The time of day, standing alone, narrows the hours: daytime (label 0) to the game's day,
                        // night (label 1) to the hours from the day's end round to its start, across midnight; with
                        // other hours, to what both allow. Game 16's door out to the lodge's grounds opens by day only,
                        // its woods send the player home at random by night, and its corridor door marks itself from
                        // nightfall to six.)
                        free = true;
                        const bool alone = group.find('|') == std::string::npos && group.find('&') == std::string::npos;
                        // (Game V01: its time of day has three values by the clock: day 7:00 to 18:00, night 19:00 to
                        // 6:00, dusk and dawn between.)
                        if (alone && fromMinute && toMinute && threeValuedDay()) {
                            if (label == 0) narrowHours(*fromMinute, *toMinute, 7 * 60, 18 * 60);
                            else if (label == 1) narrowHours(*fromMinute, *toMinute, 19 * 60, 6 * 60);
                        } else if (alone && fromMinute && toMinute && dayHours().first > 0 && dayHours().first < dayHours().second &&
                            dayHours().second < 24 * 60 - 1) {
                            if (label == 0) narrowHours(*fromMinute, *toMinute, dayHours().first, dayHours().second);
                            else if (label == 1) narrowHours(*fromMinute, *toMinute, dayHours().second + 1, dayHours().first - 1);
                        }
                    } else if (kind == 9) {
                        // (A scene visited more than so many times, or exactly so many: not something a plan arranges,
                        // apart from the first visit and a later one. Fewer than so many holds as the game begins.)
                        // (More than no times is a visit, which a plan arranges by going there.)
                        int scene = 0, times = 0, how = 0;
                        const bool read = std::sscanf(atom.c_str(), "%d:%d:%d:%d:%d:%d", &kind, &label, &value, &scene, &times, &how) == 6;
                        if (read && how == 2 && times == 0 && scene >= 0 && scene < 0x10000) {
                            alternatives.push_back(kVisited + uint32_t(scene));
                        } else if (read && how == 3 && times == 1 && scene >= 0 && scene < 0x10000) {
                            // (Exactly once: the scene's first visit, the count taking in the visit under way, as a
                            // scene's records ask it of themselves. Had while the scene has not yet been entered, so
                            // that a plan comes upon it by going there the first time, and never after.)
                            alternatives.push_back(kFirstVisit + uint32_t(scene));
                            firstVisitsAsked().insert(uint16_t(scene));
                        } else if (read && how == 2 && times == 1 && scene >= 0 && scene < 0x10000) {
                            // (More than once, the count taking in the visit under way: a later visit, which a plan
                            // arranges by going there again once it has been there; see addVisits.)
                            alternatives.push_back(kRevisit + uint32_t(scene));
                            revisitsAsked().insert(uint16_t(scene));
                        } else if (read && ((how == 2 && times >= 1) || (how == 3 && times > 0))) {
                            alternatives.push_back(kUnplanned);
                        } else {
                            free = true;
                        }
                    } else if (kind == 26 && label >= 0 && size_t(label) < playerFlags().size() && playerFlags()[size_t(label)] != 0) {
                        // (Who is played: that character's flag set, or, for "not", clear.)
                        const uint32_t flag = thingFor('f', playerFlags()[size_t(label)]);
                        if (value != 0) {
                            alternatives.push_back(flag);
                        } else {
                            free = true;
                            if (forbid && group.find('|') == std::string::npos) forbid->push_back(flag);
                        }
                    } else if (kind == 13 && std::count(atom.begin(), atom.end(), ':') == 4 && dayTest(atom)) {
                        // (Game 16: a test of a value against the day's (-1), as a daily event's "not yet today": had
                        // once the day has come round, which the drive brings about by letting the clock run; taken
                        // as met when planning.)
                        free = true;
                    } else if (kind == 13 && std::count(atom.begin(), atom.end(), ':') == 4) {
                        // (A test of a value: had while it holds; and for "at least", "more than" or "equals" against a
                        // number, also by raising a counted value so high.)
                        ValueCondition c;
                        int against = 0;
                        std::sscanf(atom.c_str(), "%d:%d:%d:%d:%d", &kind, &c.value, &c.condition, &against, &c.number);
                        c.againstValue = against == 1;
                        std::vector<ValueCondition>& list = valueConditions();
                        auto at = std::find(list.begin(), list.end(), c);
                        if (at == list.end()) at = list.insert(list.end(), c);
                        alternatives.push_back(kValueTest + uint32_t(at - list.begin()));
                        if (!c.againstValue && (c.condition == 0 || c.condition == 1 || c.condition == 2) && c.value >= 0) {
                            alternatives.push_back(countThing(c.value, c.condition == 1 ? c.number + 1 : c.number));
                        }
                    } else if (kind == 21 && fallbacksUnplanned()) {
                        // (game 15: a reply that plays only if no other reply of its scene does, as a
                        // call's fallback. Marked, and weighed at each planning: see refreshFallbacks.)
                        alternatives.push_back(kFallback);
                    } else if (kind == 2 && value == 0 && group.find('|') != std::string::npos) {
                        // (A flag clear as one of several alternatives: had only while the flag is clear, not taken as
                        // met, or a record wanting "this clear or that set" seems open when neither holds.)
                        alternatives.push_back(kClear + (thingFor('f', label) - 0x10000u));
                        clearAlternatives().insert(thingFor('f', label));
                    } else if (kind == 2 && value == 0) {
                        free = true;
                        if (forbid) forbid->push_back(thingFor('f', label));
                    } else if (kind == 1 && value == 0) {
                        // (An item that must not be carried: nothing takes an item away in the map, so a step
                        // that wants this is shut for as long as the item is had.)
                        free = true;
                        if (forbid && group.find('|') == std::string::npos) forbid->push_back(thingFor('i', label));
                    } else if (kind == 2 && value == 1) {
                        alternatives.push_back(thingFor('f', label));
                    } else if (kind == 11 && value == 0 && anyCursorFlagTests()) {
                        // (Game 16: a cursor condition whose value is 0 asks that the item not be in hand, which the
                        // player can always arrange: met.)
                        free = true;
                    } else if ((kind == 1 && value == 1) || (kind == 11 && label >= 0)) {
                        alternatives.push_back(thingFor('i', label));
                    } else if (kind == 17 && value == 1) {
                        // (A sound playing: see "asked" above.)
                        alternatives.push_back(kUnplanned);
                    } else {
                        free = true;
                    }
                }
            }
            if (any && !free) out.push_back(std::move(alternatives));
        }
    }

    // (Game 16) The value that counts the days, where the game counts them so (none: -2), and whether a value test
    // compares against it.
    static int& dayCountValue() {
        static int value = -2;
        return value;
    }
    // (Game 17) A word in a fact's "when" that is no condition, as a puzzle's "failed": not a flag or an item, though
    // it begins with the letter of one. (Up to game 16 such words are read as flag 0.)
    static bool& wordsApart() {
        static bool on = false;
        return on;
    }
    static bool wordNotFlag(const std::string& atom) {
        if (!wordsApart() || atom.size() < 2) return false;
        if (atom[0] != 'f' && atom[0] != 'i' && atom[0] != 'h' && atom[0] != 'r') return false;
        return !std::isdigit(static_cast<unsigned char>(atom[1])) && atom[1] != '-';
    }
    static bool& anyCursorFlagTests() {
        static bool on = false;
        return on;
    }
    // The game's daytime, in minutes after midnight (the boot summary's day start and end), for conditions on the
    // time of day.
    // Narrows a span of the day's minutes (from after to: across midnight; 0 to 24 * 60: the whole day) to the part
    // it shares with another; where the two share nothing, or share two parts apart, the span is left as it was.
    static bool narrowHours(int& from, int& to, int a, int b) {
        constexpr int kDay = 24 * 60;
        const auto in = [](int f, int t, int m) { return f <= t ? m >= f && m <= t : m >= f || m <= t; };
        std::vector<bool> both(kDay);
        int count = 0;
        for (int m = 0; m < kDay; ++m) {
            both[size_t(m)] = in(from, std::min(to, kDay - 1), m) && in(a, b, m);
            count += both[size_t(m)] ? 1 : 0;
        }
        if (count == 0) return false;
        if (count == kDay) return true;
        // (One run, maybe across midnight: its start is a minute shared whose minute before is not.)
        int start = -1, starts = 0;
        for (int m = 0; m < kDay; ++m) {
            if (both[size_t(m)] && !both[size_t((m + kDay - 1) % kDay)]) start = m, ++starts;
        }
        if (starts != 1) return true;
        from = start;
        to = (start + count - 1) % kDay;
        return true;
    }
    static std::pair<int, int>& dayHours() {
        static std::pair<int, int> span{0, 24 * 60};
        return span;
    }
    static bool& threeValuedDay() {
        static bool three = false;
        return three;
    }
    static bool dayTest(const std::string& atom) {
        int kind = 0, value = 0, condition = 0, against = 0, number = 0;
        if (dayCountValue() == -2 || std::sscanf(atom.c_str(), "%d:%d:%d:%d:%d", &kind, &value, &condition, &against, &number) != 5) return false;
        return against == 1 && (number == -1 || number == dayCountValue());
    }

    // A condition that says "this and that, or the other and a fourth" is as many conditions as it has
    // choices: each choice is written out with the rest of the condition, so that each becomes a rule of its
    // own, with what that choice wants set and what it wants clear. (At most 24 are made.)
    static std::vector<std::string> writtenOut(const std::string& text) {
        std::vector<std::string> done, todo{text};
        const auto splitAt = [](const std::string& from, char at) {
            std::vector<std::string> parts;
            int depth = 0;
            std::string part;
            for (char ch : from) {
                if (ch == '(') ++depth;
                else if (ch == ')') --depth;
                if (ch == at && depth == 0) {
                    parts.push_back(part);
                    part.clear();
                } else if (ch != ' ') {
                    part += ch;
                }
            }
            parts.push_back(part);
            return parts;
        };
        const auto wrapped = [](const std::string& in) {
            if (in.size() < 2 || in.front() != '(' || in.back() != ')') return false;
            int depth = 0;
            for (size_t i = 0; i + 1 < in.size(); ++i) {
                if (in[i] == '(') ++depth;
                else if (in[i] == ')') --depth;
                if (depth == 0) return false;
            }
            return true;
        };
        while (!todo.empty()) {
            const std::string one = todo.back();
            todo.pop_back();
            std::vector<std::string> factors = splitAt(one, '&');
            bool split = false;
            for (size_t f = 0; !split && f < factors.size() && done.size() + todo.size() < 24; ++f) {
                std::string factor = factors[f];
                while (wrapped(factor)) factor = factor.substr(1, factor.size() - 2);
                const std::vector<std::string> choices = splitAt(factor, '|');
                // (Also choices among hours of the clock, as game 16's timetable flags set and cleared by the hour:
                // each span becomes a rule of its own, with its own hours, which a drive can wait for.)
                const bool clockChoices = std::any_of(choices.begin(), choices.end(), [](const std::string& c) { return c.rfind("6:", 0) == 0; });
                if (choices.size() < 2 || (factor.find('&') == std::string::npos && !clockChoices)) continue;
                for (const std::string& choice : choices) {
                    std::string whole;
                    for (size_t g = 0; g < factors.size(); ++g) {
                        if (!whole.empty()) whole += '&';
                        whole += g == f ? "(" + choice + ")" : factors[g];
                    }
                    // (A choice in brackets of its own is taken apart when its turn comes: brackets round a
                    // run of "and" say nothing.)
                    std::string flat;
                    std::string inner = choice;
                    while (wrapped(inner)) inner = inner.substr(1, inner.size() - 2);
                    if (inner.find('|') == std::string::npos) {
                        for (size_t g = 0; g < factors.size(); ++g) {
                            if (!flat.empty()) flat += '&';
                            flat += g == f ? inner : factors[g];
                        }
                        whole = flat;
                    }
                    todo.push_back(whole);
                }
                split = true;
            }
            if (!split) done.push_back(one);
        }
        return done;
    }

    // (Each record's places, from the "hotspot" lines: scene, record, the frame of the view it is on (-1 for every
    // frame), the corners, and whether the record waits for nothing.)
    struct Spot {
        int frame = -1, left = 0, top = 0, right = 0, bottom = 0;
        bool always = false;
    };
    using RecordPlaces = std::map<std::pair<uint16_t, uint16_t>, std::vector<Spot>>;

    void readRules() {
        const bool severalPlayers = !engine.boot().players.empty();
        lowFlagsApart() = engine.lowFlagsApart();
        wordsApart() = (engine.gameCode() == "17" || engine.gameCode() == "18");
        findPhoneOpener();
        playerFlags().clear();
        for (const PlayerLook& p : engine.boot().players) playerFlags().push_back(int16_t(p.id));
        anyCursorFlagTests() = engine.has(Feature::flagClickAnyCursor);
        dayHours() = engine.has(Feature::daytimeSixToSixPm) ? std::pair<int, int>{6 * 60, 18 * 60 - 1}
                                                              : std::pair<int, int>{int(engine.boot().dayStartMinutes), int(engine.boot().dayEndMinutes)};
        threeValuedDay() = engine.has(Feature::mapFixedScenes);
        dayCountValue() = engine.has(Feature::dayValueLeads) && engine.boot().endOfDayFlag == kNoFlag ? int(engine.boot().dayValue) : -2;
        std::map<std::pair<uint16_t, uint16_t>, std::vector<Spot>> placeOf;
        // (Game 17: the records that take the phone away again, as those that give it are found: see below.)
        std::vector<Rule> phoneTakers;
        readRecordLines(severalPlayers, placeOf, phoneTakers);
        placedRecords_.clear();
        for (const auto& [record, spots] : placeOf) placedRecords_.insert(record);
        linkAddersAndFallbacks();
        markStepsClearedOnEntry();
        markCoveredPlaces(placeOf);
        wantSceneMarksUndone(placeOf);
        splitByTimetables(placeOf);
        keepToHoursNotCleared(placeOf);
        keepToHoursNotSentOn(placeOf);
        keepToHoursNotSentAway(placeOf);
        findEntrySetters(placeOf);
        holdBackPlacesSentAwayFrom(placeOf);
        orderLeadingRecords(placeOf);
        markTwoCharacterSteps();
        markFlagsWipedOnLeaving();
        addValueSetterTests();
        dropEqualsCountsLowered();
        addValueTurns();
        addCharacterItems();
        mergeBoardStages();
        addCollectionFills();
        addBoardLayouts();
        addAlarmPhoneBackAndBookSteps();
        addCharacterBookCalls();
        holdPhoneWhereTaken(phoneTakers);
        addValueRaises();
        addValueSearches();
        addCameraShots();
        addCloseUps();
        addMapWays();
        addCameraPhoneSteps();
        addPayments();
        addVisits();
        markFleetingItems();
        markComesAndGoes();
        engine.takeLog();
    }

    void findPhoneOpener() {
        phoneOpener_.clear();
        phoneOpenerPanel_.clear();
        phoneEnablers_.clear();
        if (engine.gameCode() == "17") {
            for (const ndui::Panel& panel : engine.panels().all()) {
                for (const ndui::Control& c : panel.children) {
                    for (const ndui::Action& act : c.actions) {
                        if (act.type == ndui::kShow && act.victim == Engine::phoneDialogName() && phoneOpener_.empty()) {
                            phoneOpener_ = c.name;
                            phoneOpenerPanel_ = panel.name();
                            driveTrace.push_back("  the phone is opened by " + c.name + ", of " + panel.name());
                            for (const ndui::Panel& q : engine.panels().all()) {
                                for (const ndui::Action& act : q.back.actions) {
                                    if (act.cause == ndui::kOnEnable && act.type == ndui::kEnable && act.victim == c.name) {
                                        std::string name = q.name();
                                        std::replace(name.begin(), name.end(), ' ', '_');
                                        phoneEnablers_.insert(name);
                                    }
                                }
                            }
                            if (std::getenv("KROL_PANELS_SAY")) {
                                for (const ndui::Panel& q : engine.panels().all()) {
                                    std::string line = "  panel " + q.name() + (q.visible() ? " shown" : "") + ":";
                                    for (const ndui::Control& k : q.children) line += " " + k.name;
                                    for (const ndui::Action& act : q.back.actions) line += " {back " + std::to_string(act.cause) + ":" + std::to_string(act.type) + " " + act.victim + "}";
                                    for (const ndui::Control& k : q.children) {
                                        for (const ndui::Action& act : k.actions) {
                                            if (k.name.find("CellPhone") != std::string::npos) line += " {" + k.name + " " + std::to_string(act.cause) + ":" + std::to_string(act.type) + " " + act.victim + "}";
                                        }
                                    }
                                    driveTrace.push_back(line);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    void readRecordLines(bool severalPlayers, RecordPlaces& placeOf, std::vector<Rule>& phoneTakers) {
        for (const std::string& line : engine.describeGame()) {
            if (line.rfind("hotspot ", 0) == 0) {
                int scene = 0, index = 0, always = 0;
                Spot p;
                if (std::sscanf(line.c_str() + 8, "%d %d %d %d %d %d %d %d", &scene, &index, &p.frame, &p.left, &p.top, &p.right, &p.bottom, &always) == 8) {
                    p.always = always == 1;
                    placeOf[{uint16_t(scene), uint16_t(index)}].push_back(p);
                }
                continue;
            }
            const size_t first = line.find(" |");
            if (first == std::string::npos) continue;
            const size_t second = line.find(" |", first + 2);
            if (second == std::string::npos) continue;
            const uint16_t scene = uint16_t(std::atoi(line.c_str()));
            // (Only a reply's fallback is unplanned: a scene's fallback way on is a real one.)
            {
                std::istringstream head(line.substr(0, first));
                std::string sceneText, indexText, typeText;
                head >> sceneText >> indexText >> typeText;
                fallbacksUnplanned() = severalPlayers && (typeText == "57" || typeText == "58");
            }
            for (const std::string& condition : writtenOut(line.substr(first + 2, second - first - 2))) {
            std::vector<std::vector<uint32_t>> need;
            int fromMinute = 0, toMinute = 24 * 60;
            std::vector<uint32_t> forbid;
            readConditions(condition, need, &fromMinute, &toMinute, &forbid);
            std::istringstream facts(line.substr(second + 2));
            std::string fact;
            while (facts >> fact) {
                readRecordFact(fact, line, scene, condition, need, fromMinute, toMinute, forbid, phoneTakers);
            }
            }
        }
    }

    void readRecordFact(std::string fact, const std::string& line, uint16_t scene, const std::string& condition,
                        const std::vector<std::vector<uint32_t>>& need, int fromMinute, int toMinute,
                        const std::vector<uint32_t>& forbid, std::vector<Rule>& phoneTakers) {
        const size_t equals = fact.find('=');
        if (equals == std::string::npos || std::string("sfiwbrvLCU").find(fact[0]) == std::string::npos) return;
        // (Game 17: the phone's opener, or its panel, shown or enabled by this record:
        // the phone to be had here.)
        if (fact[0] == 'U') {
            const size_t ui = fact.find("[ui:");
            if (ui != std::string::npos && fact.back() == ']' && std::atoi(fact.c_str() + equals + 1) == 0 && !phoneOpener_.empty() &&
                engine.gameCode() == "17") {
                std::string victim = fact.substr(ui + 4, fact.size() - ui - 5), a = phoneOpener_, b = phoneOpenerPanel_;
                std::replace(a.begin(), a.end(), ' ', '_');
                std::replace(b.begin(), b.end(), ' ', '_');
                if (victim == a || victim == b || phoneEnablers_.count(victim) != 0) {
                    Rule away;
                    away.scene = scene;
                    away.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
                    away.need = need;
                    away.forbid = forbid;
                    phoneTakers.push_back(std::move(away));
                }
            }
            if (ui != std::string::npos && fact.back() == ']' && std::atoi(fact.c_str() + equals + 1) == 1 && !phoneOpener_.empty()) {
                std::string victim = fact.substr(ui + 4, fact.size() - ui - 5), a = phoneOpener_, b = phoneOpenerPanel_, d = Engine::phoneDialogName();
                std::replace(a.begin(), a.end(), ' ', '_');
                std::replace(b.begin(), b.end(), ' ', '_');
                std::replace(d.begin(), d.end(), ' ', '_');
                // (Or the dialog itself enabled: a scene that disables it, as the spider puzzle's, leaves it so
                // until one enables it again.)
                if (victim == a || victim == b || victim == d || phoneEnablers_.count(victim) != 0) {
                    Rule here;
                    here.gives = kPhoneHere;
                    here.scene = scene;
                    here.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
                    here.need = need;
                    here.forbid = forbid;
                    for (std::vector<uint32_t>& group : here.need) {
                        for (uint32_t& thing : group) {
                            if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                        }
                    }
                    for (uint32_t& thing : here.forbid) {
                        if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                    }
                    rules.push_back(std::move(here));
                }
            }
            return;
        }
        // (Game 17: a record that adds an item to a collection, "C0=1[add:NAME:ITEM]":
        // kept, with its conditions.)
        if (fact[0] == 'C') {
            const size_t add = fact.find("[add:");
            const size_t colon = add == std::string::npos ? std::string::npos : fact.find(':', add + 5);
            if (colon != std::string::npos && fact.back() == ']') {
                Adding a;
                a.scene = scene;
                a.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
                a.need = need;
                for (std::vector<uint32_t>& group : a.need) {
                    for (uint32_t& thing : group) {
                        if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                    }
                }
                collectionAdds_[fact.substr(add + 5, colon - add - 5)][fact.substr(colon + 1, fact.size() - colon - 2)].push_back(std::move(a));
            }
            return;
        }
        // (And what a test of a collection gives when it holds, "[coll:NAME:TYPE:ITEMS]":
        // the collection so is wanted.)
        std::string collectionWant;
        if (const size_t at = fact.find("[coll:"); at != std::string::npos && fact.back() == ']') {
            collectionWant = fact.substr(at + 6, fact.size() - at - 7);
            fact = fact.substr(0, at);
        }
        // (Game 17: a build puzzle's board, kept under a name, laid out in this record's scene.)
        if (fact[0] == 'L') {
            const size_t lay = fact.find("[lay:"), piece = fact.find("[piece:");
            if (lay != std::string::npos && fact.back() == ']') {
                layScenes_[fact.substr(lay + 5, fact.size() - lay - 6)] = {scene, uint16_t(std::atoi(line.c_str() + line.find(' ') + 1))};
            } else if (piece != std::string::npos && fact.back() == ']') {
                // (A piece that comes from the inventory: the item carried for it, "L7=12[piece:NAME]".)
                pieceItems_[fact.substr(piece + 7, fact.size() - piece - 8)][std::atoi(fact.c_str() + 1)] = std::atoi(fact.c_str() + equals + 1);
            }
            return;
        }
        // (Game 17: an item given to a character named, "[to:NAME]": had in the plan when that character is
        // the one played as it is given; given to another, it is that one's, out
        // of reach until they are played.)
        std::string givenTo;
        if (const size_t at = fact.find("[to:"); at != std::string::npos && fact.back() == ']') {
            givenTo = lowerAscii(fact.substr(at + 4, fact.size() - at - 5));
            fact = fact.substr(0, at);
        }
        // (And what comes about only under a board laid out so, "[board:NAME:3=5&4=-1]":
        // the board is wanted besides.)
        std::string boardWant;
        if (const size_t at = fact.find("[board:"); at != std::string::npos && fact.back() == ']') {
            boardWant = fact.substr(at + 7, fact.size() - at - 8);
            fact = fact.substr(0, at);
        }
        const int number = std::atoi(fact.c_str() + 1), value = std::atoi(fact.c_str() + equals + 1);
        if (fact[0] == 'v' && number == int(engine.boot().dayValue) && engine.boot().endOfDayFlag != kNoFlag) {
            // (A game with days: writing the day's value sends the player to bed, and the end of the day's
            // flag is cleared once the next day begins. Going to bed is a step that clears it.)
            Rule sleep;
            sleep.scene = scene;
            sleep.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
            sleep.need = need;
            sleep.forbid = forbid;
            sleep.gives = kClear + (thingFor('f', engine.boot().endOfDayFlag) - 0x10000u);
            for (std::vector<uint32_t>& group : sleep.need) {
                for (uint32_t& thing : group) {
                    if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                }
            }
            rules.push_back(std::move(sleep));
        }
        if (fact[0] == 'v') {
            // (A value raised: kept, to be counted by the tests of that value. One set
            // outright is not counted.)
            if (value != 0 && fact.find("[set]") == std::string::npos) {
                Adder a;
                a.value = number;
                a.amount = value;
                a.scene = scene;
                a.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
                a.need = need;
                for (std::vector<uint32_t>& group : a.need) {
                    for (uint32_t& thing : group) {
                        if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                    }
                }
                (value > 0 ? adders : lowerers_).push_back(std::move(a));
            } else if (fact.find("[set]") != std::string::npos) {
                Rule set;
                set.scene = scene;
                set.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
                set.need = need;
                set.forbid = forbid;
                set.valueIndex = number;
                set.valueNumber = value;
                for (std::vector<uint32_t>& group : set.need) {
                    for (uint32_t& thing : group) {
                        if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                    }
                }
                for (uint32_t& thing : set.forbid) {
                    if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                }
                setters_.push_back(std::move(set));
            }
            return;
        }
        if (fact[0] == 'r') {
            // (A record that pays: kept, and made a rule for every amount that is asked for anywhere.)
            if (value > 0) {
                Rule pays;
                pays.scene = scene;
                pays.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
                pays.need = need;
                pays.forbid = forbid;
                pays.fromMinute = fromMinute;
                pays.toMinute = toMinute;
                pays.gives = uint32_t(number);  // (the resource, for now)
                for (std::vector<uint32_t>& group : pays.need) {
                    for (uint32_t& thing : group) {
                        if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                    }
                }
                for (uint32_t& thing : pays.forbid) {
                    if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                }
                paying.push_back(std::move(pays));
            }
            return;
        }
        // (An item taken away is the clearing of it, as with a flag: an item that some record takes
        // away comes and goes.)
        // (Game 17: an entry put in the phone's book, "s1894=1[phone]": the record gives the entry, and
        // the entry gives a call to its scene from wherever the player is, from then on.)
        if (fact[0] == 's' && fact.find("[phone]") != std::string::npos && number > 0 && number < 0x10000) {
            Rule put;
            put.gives = kBookEntry + uint32_t(number);
            put.scene = scene;
            put.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
            put.need = need;
            put.forbid = forbid;
            put.fromMinute = fromMinute;
            put.toMinute = toMinute;
            for (std::vector<uint32_t>& group : put.need) {
                for (uint32_t& thing : group) {
                    if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
                }
            }
            for (uint32_t& thing : put.forbid) {
                if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
            }
            rules.push_back(std::move(put));
            Rule call;
            call.gives = thingFor('s', number);
            call.scene = kAnywhere;
            call.kind = kBookCall;
            call.need.push_back({kBookEntry + uint32_t(number)});
            if (!phoneOpener_.empty()) call.need.push_back({kPhoneHere});
            rules.push_back(std::move(call));
            return;
        }
        const bool clears = (fact[0] == 'f' || fact[0] == 'i') && value == 0;
        if (clears && fact[0] == 'f' && sceneFlag(thingFor('f', number))) return;
        Rule rule;
        rule.gives = clears ? kClear + (thingFor(fact[0], number) - 0x10000u) : thingFor(fact[0], number);
        rule.back = rule.gives == kBack;
        rule.scene = scene;
        rule.index = uint16_t(std::atoi(line.c_str() + line.find(' ') + 1));
        {
            const size_t afterIndex = line.find(' ', line.find(' ') + 1);
            rule.kind = afterIndex == std::string::npos ? 0 : std::atoi(line.c_str() + afterIndex + 1);
        }
        rule.need = need;
        rule.forbid = forbid;
        rule.fromMinute = fromMinute;
        rule.toMinute = toMinute;
        {
            const bool joined = condition.find_first_of("|(") != std::string::npos;
            rule.flagsOnly = true;
            size_t start = 0;
            while (start <= condition.size()) {
                size_t end = condition.find_first_of("&|()", start);
                if (end == std::string::npos) end = condition.size();
                const std::string atom = condition.substr(start, end - start);
                start = end + 1;
                if (atom.empty()) continue;
                const int kind = std::atoi(atom.c_str());
                if (kind != 2 && !((kind == 6 || kind == 12) && !joined)) rule.flagsOnly = false;
            }
        }
        for (size_t at = condition.find("20:"); at != std::string::npos && !rule.chance; at = condition.find("20:", at + 3)) {
            rule.chance = at == 0 || !std::isdigit(static_cast<unsigned char>(condition[at - 1]));
        }
        for (size_t start = 0; start <= condition.size() && !rule.timed;) {
            size_t end = condition.find_first_of("&|()", start);
            if (end == std::string::npos) end = condition.size();
            std::string atom = condition.substr(start, end - start);
            start = end + 1;
            // (A condition standing alone comes with the space before it.)
            atom.erase(0, atom.find_first_not_of(' '));
            if (atom.empty() || !std::isdigit(static_cast<unsigned char>(atom[0])) || atom.find(':') == std::string::npos) continue;
            const int kind = std::atoi(atom.c_str());
            rule.timed =kind == 4 || kind == 5 || kind == 14 || (kind >= 22 && kind <= 25);
        }
        // (A condition of the item in hand, kind 11, not merely carried: the item is taken in hand before the
        // click, as for an item to use. Game 15's cave locks open only so.)
        for (size_t at = condition.find("11:"); at != std::string::npos; at = condition.find("11:", at + 3)) {
            // (part of a longer number)
            if (at > 0 && std::isdigit(static_cast<unsigned char>(condition[at - 1]))) continue;
            // (Its value 0 asks the item out of hand only where the game reads the value so; game 1's asks it in hand
            // whatever the value.)
            const int held = std::atoi(condition.c_str() + at + 3);
            const size_t valueAt = at + 3 + std::to_string(held).size();
            const bool inHand = condition.compare(valueAt, 2, ":1") == 0 ||
                                (condition.compare(valueAt, 2, ":0") == 0 && !engine.has(Feature::handConditionValue));
            if (held >= 0 && inHand) rule.hand = int16_t(held);
        }
        const size_t open = fact.find('['), close = fact.rfind(']');
        if (open != std::string::npos && close != std::string::npos && close > open + 1 &&
            fact.compare(open + 1, 5, "dial:") == 0) {
            // (A call: the number dialed on the scene's telephone.)
            rule.kind = kDial;
            rule.dial = fact.substr(open + 6, close - open - 6);
        } else if (open != std::string::npos && close != std::string::npos && close > open + 1) {
            const std::string when = fact.substr(open + 1, close - open - 1);
            rule.exit = when == "exit";
            const size_t op = when.find_first_of("<>=");
            if (when.rfind("day:", 0) == 0) {
                rule.dayTest = when.substr(4);
            } else if (when.size() > 1 && when[0] == 'v' && op != std::string::npos && op > 1) {
                // (One test, or several joined by "&", each "v" and its number, a comparison and a number.)
                size_t from = 0;
                while (from < when.size()) {
                    size_t to = when.find('&', from);
                    if (to == std::string::npos) to = when.size();
                    const std::string one = when.substr(from, to - from);
                    const size_t at = one.find_first_of("<>=");
                    if (one.size() > 1 && one[0] == 'v' && at != std::string::npos && at > 1) {
                        Rule::ValueTest t;
                        t.index = std::atoi(one.c_str() + 1);
                        const size_t opEnd = one.find_first_not_of("<>=", at);
                        t.op = one.substr(at, opEnd - at);
                        t.number = opEnd == std::string::npos ? 0 : std::atoi(one.c_str() + opEnd);
                        if (rule.valueIndex < 0) {
                            rule.valueIndex = t.index;
                            rule.valueOp = t.op;
                            rule.valueNumber = t.number;
                        } else {
                            rule.moreTests.push_back(t);
                        }
                    }
                    from = to + 1;
                }
            } else {
                // ("program" marks a reply the game's program adds; what follows it is what the reply needs.)
                readConditions(when.rfind("program", 0) == 0 ? when.substr(std::min<size_t>(when.size(), 8)) : when, rule.need, nullptr,
                               nullptr, &rule.forbid);
            }
            // (An item to be used on the place, "h" and its number: taken in hand before the click, always.)
            if (when.size() > 1 && when[0] == 'h' && std::all_of(when.begin() + 1, when.end(), [](char c) { return c >= '0' && c <= '9'; })) {
                rule.hand = int16_t(std::atoi(when.c_str() + 1));
            }
        }
        // The first 31 flags are cleared on every change of scene: each scene has its own.
        const auto local = [&](uint32_t& thing) {
            if (sceneFlag(thing)) thing = 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u);
        };
        local(rule.gives);
        for (std::vector<uint32_t>& group : rule.need) {
            for (uint32_t& thing : group) local(thing);
        }
        for (uint32_t& thing : rule.forbid) local(thing);
        if (!boardWant.empty()) rule.need.push_back({boardThing(boardWant)});
        if (!collectionWant.empty()) rule.need.push_back({collectionThing(collectionWant)});
        if (!givenTo.empty()) {
            for (const PlayerLook& who : engine.boot().players) {
                std::string a = lowerAscii(who.character), b = lowerAscii(who.name);
                std::replace(a.begin(), a.end(), ' ', '_');
                std::replace(b.begin(), b.end(), ' ', '_');
                if ((a == givenTo || b == givenTo) && who.id != 0 && who.id != 0xFFFF) rule.need.push_back({thingFor('f', int32_t(who.id))});
            }
        }
        rules.push_back(std::move(rule));
    }

    void linkAddersAndFallbacks() {
        // Each raising of a value is counted by the flag set beside it, under the same conditions, in its scene; and
        // the tests of a value keep what they need besides the count.
        for (Adder& a : adders) {
            for (const Rule& r : rules) {
                if (r.scene == a.scene && r.index != a.index && r.need == a.need && r.gives >= 0x10000u && r.gives < 0x20000u) {
                    a.proxy = r.gives;
                    break;
                }
            }
        }
        for (Rule& r : rules) {
            if (r.valueIndex >= 0) r.baseNeed = r.need;
        }
        fallbacks_.clear();
        for (size_t i = 0; i < rules.size(); ++i) {
            Rule& r = rules[i];
            const auto marked = std::find_if(r.need.begin(), r.need.end(), [](const std::vector<uint32_t>& g) {
                return std::find(g.begin(), g.end(), kFallback) != g.end();
            });
            if (marked == r.need.end()) continue;
            r.need.erase(marked);
            fallbacks_.push_back({int(i), r.need});
        }
    }

    void markStepsClearedOnEntry() {
        // A step that needs a flag its own scene clears, with no conditions, by an earlier record, and that no record
        // of the scene sets again, can never be taken: the flag is gone before the step is weighed (The Creature of
        // Game 15's call to the brothers clears the flag one of its replies asks for).
        std::map<uint16_t, std::set<uint32_t>> setIn;
        for (const Rule& r : rules) {
            if (r.gives >= 0x10000u && r.gives < 0x20000u) setIn[r.scene].insert(r.gives);
        }
        std::vector<std::tuple<uint16_t, uint16_t, uint32_t>> clearedOnEntry;  // (scene, record, flag)
        for (const Rule& r : rules) {
            if (isClear(r.gives) && r.need.empty() && r.scene != kAnywhere) clearedOnEntry.emplace_back(r.scene, r.index, 0x10000u + (r.gives - kClear));
        }
        for (Rule& r : rules) {
            if (r.scene == kAnywhere || r.valueIndex >= 0) continue;
            bool dead = false;
            for (const std::vector<uint32_t>& group : r.need) {
                if (group.size() != 1) continue;
                for (const auto& [scene, index, flag] : clearedOnEntry) {
                    if (scene == r.scene && index < r.index && flag == group[0] && setIn[scene].count(flag) == 0) dead = true;
                }
            }
            if (dead) r.need.push_back({kUnplanned});
        }
    }

    void markCoveredPlaces(const RecordPlaces& placeOf) {
        // A place wholly under an earlier place of the same scene that waits for nothing is never clicked: the first
        // place found under the pointer takes the click, in the original as here (game 15's lockers have a
        // second way out along the bottom, under the first).
        for (Rule& r : rules) {
            if (r.kind <= 0 || r.scene == kAnywhere) continue;
            const auto mine = placeOf.find({r.scene, r.index});
            if (mine == placeOf.end() || mine->second.empty()) continue;
            // (Every place of the record under some place of an earlier one, on the same frame or on every frame.)
            const bool covered = std::all_of(mine->second.begin(), mine->second.end(), [&](const Spot& m) {
                for (const auto& [key, spots] : placeOf) {
                    if (key.first != r.scene || key.second >= r.index) continue;
                    for (const Spot& p : spots) {
                        if (p.always && (p.frame == -1 || p.frame == m.frame) && p.left <= m.left && p.top <= m.top &&
                            p.right >= m.right && p.bottom >= m.bottom) {
                            return true;
                        }
                    }
                }
                return false;
            });
            if (covered) r.need.push_back({kUnplanned});
        }
    }

    // The opposite of a thing a step needs: a flag set, the flag clear (had while it is clear, as an alternative's is:
    // see hasNow), and the other way round; 0 for anything else.
    static uint32_t oppositeOf(uint32_t t) {
        if (t >= 0x10000u && t < 0x20000u) {
            clearAlternatives().insert(t);
            return kClear + (t - 0x10000u);
        }
        if (isClear(t) && t - kClear < 0x10000u) return 0x10000u + (t - kClear);
        return 0;
    }

    void wantSceneMarksUndone(const RecordPlaces& placeOf) {
        // A step that wants a flag of its scene clear, a flag the scene sets by itself as it is entered under some
        // condition, wants the opposite of that condition first: so long as it holds, the flag is set before anything
        // can be clicked. (game 15's hothouse door sets its own mark on entry while either of two
        // flags is clear; the way on wants the mark clear, so both flags set.)
        const auto opposite = [&](uint32_t t) { return oppositeOf(t); };
        const size_t made = rules.size();
        std::vector<Rule> outsideHours;  // (steps taken outside the hours a scene marks itself in; added after)
        for (size_t i = 0; i < made; ++i) {
            Rule& r = rules[i];
            if (r.scene == kAnywhere) continue;
            for (uint32_t f : std::vector<uint32_t>(r.forbid)) {
                if (f < 0x1000000u || (f - 0x1000000u) / kSceneFlagStride != r.scene) continue;
                for (const Rule& g : rules) {
                    if (g.scene != r.scene || g.gives != f || placeOf.count({g.scene, g.index}) != 0) continue;
                    // (Game 17: a mark that a film sets once it has played through, with nothing else wanted,
                    // leaves the scene's places open while it plays; a place clicked then is taken. In game 17
                    // a place on the way to the ending is clicked while its scene's film runs, and the film's end
                    // leads on by the click's mark, or elsewhere without it.)
                    if (engine.gameCode() == "17" && g.need.empty() && g.forbid.empty() && g.kind > 0 && placeOf.count({r.scene, r.index}) != 0) {
                        const std::string film = engine.mechanicName(uint8_t(g.kind));
                        if (film.find("video") != std::string::npos || film.find("movie") != std::string::npos) continue;
                    }
                    // (A mark that a timer sets once its time has run leaves the scene's places open until then: game
                    // 4's library, entered with its alarm counting, is crossed before the alarm's time is up.)
                    if (g.timed) continue;
                    // (A mark that a test of one of the game's values sets: the value decides, and while it is short
                    // of the number the mark stays clear. Game 9's beach marks itself once all nine clam holes are dug.)
                    if (g.valueIndex >= 0) continue;
                    if (!g.forbid.empty()) {
                        if (std::getenv("KROL_NO_MARKFORBID")) continue;  // (for looking into a plan: not weighed)
                        // (Only a condition of flags, with some flag to be set, and at most hours standing alone:
                        // where it has parts a plan does not weigh (a chance, a value, hours among alternatives),
                        // those are what decide, and their opposite cannot be said in flags.)
                        if (g.need.empty() || g.chance || !g.flagsOnly) continue;
                        // (Where the condition also wants flags clear: either undone first, one of those set
                        // among them. Game 16's door out of the lodge marks itself so by day while the cold is
                        // not dressed for, and the way out wants the mark clear.)
                        std::vector<uint32_t> either;
                        bool plain = true;
                        for (const std::vector<uint32_t>& group : g.need) {
                            const uint32_t o = group.size() == 1 ? opposite(group[0]) : 0;
                            if (o == 0) plain = false;
                            else either.push_back(o);
                        }
                        for (uint32_t forbidden : g.forbid) {
                            if (forbidden >= 0x10000u && forbidden < 0x20000u) either.push_back(forbidden);
                            else plain = false;
                        }
                        if (plain && !either.empty() && std::find(r.need.begin(), r.need.end(), either) == r.need.end()) {
                            if (std::getenv("KROL_MARKFORBID_SAY")) {
                                std::fprintf(stderr, "markforbid: scene %u record %u wants one of", unsigned(r.scene), unsigned(r.index));
                                for (uint32_t t : either) std::fprintf(stderr, " %s", thingName(t).c_str());
                                std::fprintf(stderr, " (record %u)\n", unsigned(g.index));
                            }
                            // (A mark set only at some hours: outside them the step wants nothing of the
                            // kind, and is planned so as well, as a step of its own taken at the other hours.
                            // Game 16's corridor door marks itself only from noon to six.)
                            if (g.fromMinute > 0 || g.toMinute < 24 * 60) {
                                // (Each within the step's own hours, where it has some: the lodge's door out opens
                                // by day only.)
                                Rule other = r;
                                narrowHours(other.fromMinute, other.toMinute, (g.toMinute + 1) % (24 * 60), (g.fromMinute + 24 * 60 - 1) % (24 * 60));
                                if (other.fromMinute != r.fromMinute || other.toMinute != r.toMinute) outsideHours.push_back(std::move(other));
                                // (And the step that wants the opposite is the one for the mark's own hours.)
                                narrowHours(r.fromMinute, r.toMinute, g.fromMinute, std::min(g.toMinute, 24 * 60 - 1));
                            }
                            r.need.push_back(either);
                        }
                        continue;
                    }
                    if (g.need.empty()) {
                        r.need.push_back({kUnplanned});
                    } else if (g.need.size() == 1) {
                        // ("This or that clear": both set first.)
                        bool all = true;
                        for (uint32_t a : g.need[0]) all = all && opposite(a) != 0;
                        if (all) {
                            for (uint32_t a : g.need[0]) r.need.push_back({opposite(a)});
                        }
                    } else {
                        // ("This and that": either undone first.)
                        std::vector<uint32_t> either;
                        for (const std::vector<uint32_t>& group : g.need) {
                            if (group.size() == 1 && opposite(group[0]) != 0) either.push_back(opposite(group[0]));
                        }
                        if (either.size() == g.need.size()) r.need.push_back(either);
                    }
                }
            }
        }
        for (Rule& o : outsideHours) rules.push_back(std::move(o));
    }

    void splitByTimetables(const RecordPlaces& placeOf) {
        // A flag of a timetable, set and cleared by the clock (by records that act as their scene is entered, at some
        // hours, wanting nothing else), stands for the time of day: a step that wants it set is taken in the hours it
        // is set in, and one that wants it clear in the hours it is cleared in, a step of its own for each span, which
        // a drive can wait for; the flag itself is not something to fetch and keep, which, wanted set by one step and
        // clear by the next, would have the plan fetch and undo it in turn. (Game 16's landing marks who is where by
        // the hour; what is done with someone is done while they are there.)
        if (!std::getenv("KROL_NO_TIMETABLE")) {
            // (a flag, and the hours it is set or cleared in)
            std::map<uint32_t, std::vector<std::pair<int, int>>> setIn, clearIn;
            for (const Rule& g : rules) {
                const bool timed = g.fromMinute > 0 || g.toMinute < 24 * 60;
                if (!timed || !g.need.empty() || !g.forbid.empty() || g.chance || placeOf.count({g.scene, g.index}) != 0) continue;
                if (g.gives >= 0x10000u && g.gives < 0x20000u) setIn[g.gives].emplace_back(g.fromMinute, g.toMinute);
                else if (isClear(g.gives) && g.gives - kClear < 0x10000u) clearIn[0x10000u + (g.gives - kClear)].emplace_back(g.fromMinute, g.toMinute);
            }
            const auto timetable = [&](uint32_t f) { return setIn.count(f) != 0 && clearIn.count(f) != 0; };
            // (A rule's first want of a timetable's flag, set or clear, with the spans it holds in; false if none.)
            // (A rule's first want of a timetable's flag, set or clear, not yet weighed, with the spans it holds in.)
            const auto firstWant = [&](const Rule& r, const std::set<uint32_t>& weighed, uint32_t& wanted,
                                       const std::vector<std::pair<int, int>>*& spans) {
                for (const std::vector<uint32_t>& group : r.need) {
                    if (group.size() != 1 || weighed.count(group[0]) != 0) continue;
                    const uint32_t t = group[0];
                    if (t >= 0x10000u && t < 0x20000u && timetable(t)) { wanted = t; spans = &setIn[t]; return true; }
                    if (isClear(t) && t - kClear < 0x10000u && timetable(0x10000u + (t - kClear))) {
                        wanted = t;
                        spans = &clearIn[0x10000u + (t - kClear)];
                        return true;
                    }
                }
                for (uint32_t f : r.forbid) {
                    if (weighed.count(f) == 0 && timetable(f)) { wanted = f; spans = &clearIn[f]; return true; }
                }
                return false;
            };
            // (Each rule so split keeps its place with its first step, others put after all: some of the plan's tables
            // name rules by their place. The want itself stays: the flag is set or cleared where the timetable is kept,
            // as the player passes there, and keeps that value until the player passes again; the hours say when
            // the step can follow.)
            std::vector<Rule> extra;
            const size_t made = rules.size();
            for (size_t i = 0; i < made && extra.size() < 4000; ++i) {
                {
                    const Rule& r = rules[i];
                    uint32_t wanted = 0;
                    const std::vector<std::pair<int, int>>* spans = nullptr;
                    if (r.scene == kAnywhere || setIn.count(r.gives) || (isClear(r.gives) && clearIn.count(0x10000u + (r.gives - kClear))) ||
                        !firstWant(r, {}, wanted, spans)) {
                        continue;
                    }
                }
                std::vector<std::pair<Rule, std::set<uint32_t>>> work{{rules[i], {}}};
                std::vector<Rule> done;
                while (!work.empty() && done.size() < 64) {
                    auto [r, weighed] = std::move(work.back());
                    work.pop_back();
                    uint32_t wanted = 0;
                    const std::vector<std::pair<int, int>>* spans = nullptr;
                    if (!firstWant(r, weighed, wanted, spans)) {
                        done.push_back(std::move(r));
                        continue;
                    }
                    weighed.insert(wanted);
                    for (const auto& [from, to] : *spans) {
                        Rule one = r;
                        // (A span that does not meet the rule's own hours gives no step.)
                        if (!narrowHours(one.fromMinute, one.toMinute, from, std::min(to, 24 * 60 - 1))) continue;
                        work.emplace_back(std::move(one), weighed);
                    }
                }
                if (done.empty()) {
                    rules[i].gives = kNothing;  // (no hours in which it can be taken)
                    continue;
                }
                rules[i] = std::move(done[0]);
                for (size_t k = 1; k < done.size(); ++k) extra.push_back(std::move(done[k]));
            }
            for (Rule& e : extra) rules.push_back(std::move(e));
        }
    }

    void keepToHoursNotCleared(const RecordPlaces& placeOf) {
        // A step that needs a flag its own scene clears as it is entered at some hours, and on nothing else, is taken
        // only at the other hours: entered then, the flag is gone before the step's turn. (Game 16's room clears its
        // night mark as Nancy comes in by day; what wants the mark is done by coming in at night.)
        for (Rule& r : rules) {
            if (r.scene == kAnywhere || r.fromMinute != 0 || r.toMinute != 24 * 60) continue;
            for (const std::vector<uint32_t>& group : r.need) {
                if (group.size() != 1 || group[0] < 0x10000u || group[0] >= 0x20000u) continue;
                for (const Rule& c : rules) {
                    if (c.scene != r.scene || c.gives != kClear + (group[0] - 0x10000u) || placeOf.count({c.scene, c.index}) != 0) continue;
                    if (!c.need.empty() || !c.forbid.empty() || c.chance || !(c.fromMinute > 0 || c.toMinute < 24 * 60)) continue;
                    r.fromMinute = (c.toMinute + 1) % (24 * 60);
                    r.toMinute = (c.fromMinute + 24 * 60 - 1) % (24 * 60);
                    break;
                }
                if (r.fromMinute != 0 || r.toMinute != 24 * 60) break;
            }
        }
    }

    void keepToHoursNotSentOn(const RecordPlaces& placeOf) {
        // A step its scene takes as it is entered comes only at the hours when no earlier record of the scene changes
        // the scene first whatever is set: one with those hours alone, or two with them on a flag set and the same
        // flag clear. (Game 16's call to Chantal goes through only by day; by night the earlier records send Nancy
        // back to the telephone, the first of them marking the call unanswered, a mark that shuts a later way.)
        for (Rule& r : rules) {
            if (r.scene == kAnywhere || r.fromMinute > 0 || r.toMinute < 24 * 60 || r.chance || placeOf.count({r.scene, r.index}) != 0) continue;
            std::map<std::pair<int, int>, std::vector<const Rule*>> earlier;
            for (const Rule& c : rules) {
                if (c.scene != r.scene || c.index >= r.index || c.gives >= 0x10000u || c.chance || !(c.fromMinute > 0 || c.toMinute < 24 * 60) ||
                    placeOf.count({c.scene, c.index}) != 0) {
                    continue;
                }
                earlier[{c.fromMinute, c.toMinute}].push_back(&c);
            }
            for (const auto& [hours, those] : earlier) {
                bool always = false;
                for (const Rule* a : those) {
                    if (a->need.empty() && a->forbid.empty()) always = true;
                    if (a->need.size() != 1 || a->need[0].size() != 1 || !a->forbid.empty()) continue;
                    for (const Rule* b : those) {
                        if (b->need.empty() && b->forbid.size() == 1 && b->forbid[0] == a->need[0][0]) always = true;
                    }
                }
                if (!always) continue;
                r.fromMinute = (hours.second + 1) % (24 * 60);
                r.toMinute = (hours.first + 24 * 60 - 1) % (24 * 60);
                break;
            }
        }
    }

    void keepToHoursNotSentAway(const RecordPlaces& placeOf) {
        // And a step into such a scene is taken only at the other hours, where at those hours the scene, as it is
        // entered, sends the player away and sets a flag another step wants clear. (Game 16's call to Chantal, made by
        // night, goes unanswered and is marked so; the mark shuts a later call, so she is called by day.)
        std::map<uint32_t, std::set<uint16_t>> forbidden;  // flag -> the scenes of steps that want it clear
        for (const Rule& r : rules) {
            for (uint32_t f : r.forbid) forbidden[f].insert(r.scene);
        }
        std::map<uint16_t, std::pair<int, int>> sendsAway;  // scene -> the hours it does
        for (const Rule& c : rules) {
            if (c.scene == kAnywhere || c.gives >= 0x10000u || c.chance || !(c.fromMinute > 0 || c.toMinute < 24 * 60) ||
                placeOf.count({c.scene, c.index}) != 0) {
                continue;
            }
            for (const Rule& f : rules) {
                if (f.scene != c.scene || f.index != c.index || f.gives < 0x10000u || f.gives >= 0x20000u) continue;
                const auto wanted = forbidden.find(f.gives);
                if (f.fromMinute != c.fromMinute || f.toMinute != c.toMinute || wanted == forbidden.end()) continue;
                if (std::none_of(wanted->second.begin(), wanted->second.end(), [&](uint16_t s) { return s != c.scene; })) continue;
                sendsAway[c.scene] = {c.fromMinute, c.toMinute};
            }
        }
        for (Rule& r : rules) {
            const auto away = r.gives < 0x10000u ? sendsAway.find(uint16_t(r.gives)) : sendsAway.end();
            if (away == sendsAway.end() || r.scene == uint16_t(r.gives) || r.fromMinute > 0 || r.toMinute < 24 * 60) continue;
            r.fromMinute = (away->second.second + 1) % (24 * 60);
            r.toMinute = (away->second.first + 24 * 60 - 1) % (24 * 60);
        }
    }

    void findEntrySetters(const RecordPlaces& placeOf) {
        // The records that set a flag of their scene as it is entered, by that flag: what such a record sets is set
        // before anything of the scene is clicked (see nextRule).
        entrySetters_.clear();
        for (size_t i = 0; i < rules.size(); ++i) {
            const Rule& r = rules[i];
            if (r.scene == kAnywhere || r.gives < 0x1000000u || r.gives == kNothing || placeOf.count({r.scene, r.index}) != 0) continue;
            entrySetters_[r.gives].push_back(int(i));
        }
    }

    void holdBackPlacesSentAwayFrom(const RecordPlaces& placeOf) {
        // A scene that sends the player away as soon as some flag is set, a flag nothing clears, can have nothing
        // clicked while it is: each place of the scene wants that flag clear. (game 15's plants, once
        // killed, have their keeper send the player out of the feeding puzzle at once, for good.)
        std::set<uint32_t> clearable;
        for (const Rule& r : rules) {
            if (isClear(r.gives)) clearable.insert(0x10000u + (r.gives - kClear));
        }
        for (const Rule& trigger : rules) {
            if (std::getenv("KROL_NO_SENDAWAY")) break;
            if (trigger.scene == kAnywhere || trigger.need.size() != 1 || trigger.need[0].size() != 1) continue;
            // (A word said that sends the player off, as the plants' keeper's: not a talk's
            // branches, which lead on.)
            const auto spoken = [&](const Rule& r) { return r.kind > 0 && engine.mechanicName(uint8_t(r.kind)).rfind("play-sound", 0) == 0; };
            if (!spoken(trigger)) continue;
            // (not a place to click: it acts at once)
            if (placeOf.count({trigger.scene, trigger.index}) != 0) continue;
            const uint32_t flag = trigger.need[0][0];
            if (flag < 0x10000u || flag >= 0x20000u || clearable.count(flag) != 0) continue;
            // (It leads away at once: by a scene of its own giving, or a flag of the scene that
            // one leading away needs.)
            bool away = trigger.gives < 0x10000u && trigger.gives != trigger.scene;
            if (!away && (trigger.gives >= 0x1000000u || (trigger.gives >= 0x10000u && trigger.gives < 0x20000u))) {
                for (const Rule& leave : rules) {
                    away = away || (leave.scene == trigger.scene && leave.gives < 0x10000u && leave.gives != trigger.scene &&
                                     placeOf.count({leave.scene, leave.index}) == 0 && spoken(leave) &&
                                     leave.need.size() == 1 && leave.need[0].size() == 1 && leave.need[0][0] == trigger.gives);
                }
            }
            if (!away) continue;
            if (std::getenv("KROL_SENDS_AWAY")) std::fprintf(stderr, "sends away: scene %u on flag %u\n", unsigned(trigger.scene), unsigned(flag - 0x10000u + 1000u));
            sendsAway_.emplace_back(trigger.scene, flag);
            for (Rule& other : rules) {
                if (other.scene != trigger.scene || &other == &trigger || other.gives == trigger.gives) continue;
                bool leaving = false;  // (the way out it leads to is not held back)
                for (const std::vector<uint32_t>& group : other.need) leaving = leaving || std::find(group.begin(), group.end(), trigger.gives) != group.end();
                if (leaving) continue;
                // (Only what is clicked, or searched by clicks: what the scene does by itself as it is entered is
                // done before it is left.)
                if (placeOf.count({other.scene, other.index}) == 0 && other.kind != kValueSearch) continue;
                // (Where the sending away also wants flags clear, it stops once one of them is set: the place is
                // then open with the flag cleared, or with one of those set (game 16's corridor sends the player
                // away while a flag is set and another clear, until a look at a note sets that other).)
                std::vector<uint32_t> stops;
                for (uint32_t f : trigger.forbid) {
                    if (f >= 0x10000u && f < 0x20000u) stops.push_back(f);
                }
                if (stops.empty()) {
                    if (std::find(other.forbid.begin(), other.forbid.end(), flag) == other.forbid.end()) other.forbid.push_back(flag);
                } else {
                    std::vector<uint32_t> open{kClear + (flag - 0x10000u)};
                    clearAlternatives().insert(flag);
                    open.insert(open.end(), stops.begin(), stops.end());
                    if (std::find(other.need.begin(), other.need.end(), open) == other.need.end()) other.need.push_back(open);
                }
            }
        }
    }

    void orderLeadingRecords(const RecordPlaces& placeOf) {
        // Of the records of a scene that act as it is entered and lead away, an earlier one of the same kind goes
        // first: a later one is reached only while the earlier one's conditions fail, so it wants
        // the opposite of one of them.
        // (game 16's call to an aunt: a busy signal that sends the caller back while two flags are clear comes before
        // the ringing that leads elsewhere, which has no conditions.) Only an earlier record whose conditions are
        // flags, each wanted alone, is weighed; one with alternatives, or with none at all, is not.
        const auto opposite = [&](uint32_t t) { return oppositeOf(t); };
        std::set<std::pair<uint16_t, int>> leading;  // (a scene and a record of it that
                                                     // acts at once and leads away)
        for (const Rule& r : rules) {
            if (r.scene == kAnywhere || r.kind <= 0 || placeOf.count({r.scene, r.index}) != 0) continue;
            if (r.gives < 0x10000u && r.gives != r.scene) leading.insert({r.scene, r.index});
        }
        // (for each such record: had, it does not act)
        std::map<std::pair<uint16_t, int>, std::vector<uint32_t>> unless;
        for (const Rule& r : rules) {
            if (leading.count({r.scene, r.index}) == 0 || unless.count({r.scene, r.index}) != 0) continue;
            std::vector<uint32_t> either;
            // (Only where its conditions are flags alone: with hours, a chance or anything else, those are what may
            // fail, which no flag can stand for. Game 16's call to the Lodge's office
            // answers no one by night only.)
            bool plain = (!r.need.empty() || !r.forbid.empty()) && r.flagsOnly && !r.chance && r.fromMinute == 0 && r.toMinute == 24 * 60;
            for (const std::vector<uint32_t>& group : r.need) {
                const uint32_t o = group.size() == 1 ? opposite(group[0]) : 0;
                if (o == 0) plain = false;
                else either.push_back(o);
            }
            for (uint32_t f : r.forbid) either.push_back(f);
            if (plain) unless[{r.scene, r.index}] = either;
        }
        for (Rule& r : rules) {
            if (leading.count({r.scene, r.index}) == 0) continue;
            for (const auto& [key, either] : unless) {
                if (key.first != r.scene || key.second >= r.index) continue;
                const auto first = std::find_if(rules.begin(), rules.end(), [&](const Rule& g) { return g.scene == key.first && g.index == key.second; });
                if (first == rules.end() || first->kind != r.kind) continue;
                if (std::find(r.need.begin(), r.need.end(), either) == r.need.end()) r.need.push_back(either);
            }
            // (An earlier one that acts only at some hours, wanting flags besides or not: the later is planned for
            // the other hours. Game 16's call to the Lodge's office goes unanswered by night, and is put through by
            // day.)
            for (const Rule& e : rules) {
                if (e.scene != r.scene || e.index >= r.index || e.kind != r.kind || leading.count({e.scene, e.index}) == 0) continue;
                if (!(e.fromMinute > 0 || e.toMinute < 24 * 60) || e.chance) continue;
                narrowHours(r.fromMinute, r.toMinute, (e.toMinute + 1) % (24 * 60), (e.fromMinute + 24 * 60 - 1) % (24 * 60));
            }
        }
    }

    void markTwoCharacterSteps() {
        // A step that needs two characters played at once can never be taken: a talk held as one character whose
        // way out asks for another (game 15's Big Mike), which the plan, where nothing once had
        // is lost, would otherwise take.
        for (Rule& r : rules) {
            std::set<uint32_t> who;
            for (const std::vector<uint32_t>& group : r.need) {
                if (group.size() != 1) continue;
                for (int16_t f : playerFlags()) {
                    if (f != 0 && group[0] == thingFor('f', f)) who.insert(group[0]);
                }
            }
            if (who.size() > 1) r.need.push_back({kUnplanned});
        }
    }

    void markFlagsWipedOnLeaving() {
        // A flag set in a scene that every way out of the scene clears again before it can be used elsewhere is no
        // step on the way: game 15's practice round at the shave-ice stand sets the flags of the
        // syrups poured, and the only way on from it passes a scene that clears them all as it is entered (the round
        // that counts is another scene's). Its giving such a flag is left out of plans, unless the scene itself has
        // a use for the flag.
        // (The flags a scene clears as it is entered, with no conditions.)
        std::map<uint16_t, std::set<uint32_t>> clearsOnEntry;
        std::map<uint16_t, std::vector<uint16_t>> waysOn;  // the scenes each scene leads to
        for (const Rule& r : rules) {
            if (r.scene == kAnywhere || r.scene >= 0x10000u) continue;
            bool bare = true;
            for (const std::vector<uint32_t>& group : r.need) bare = bare && group.empty();
            if (bare && isClear(r.gives) && r.gives - kClear < 0x10000u) clearsOnEntry[r.scene].insert(0x10000u + (r.gives - kClear));
            if (r.gives < 0x10000u && r.gives != r.scene && !r.back) waysOn[r.scene].push_back(uint16_t(r.gives));
        }
        // (Whether going to a scene clears the flag: that scene clears it, or every way on from it, one scene
        // further, leads to one that does.)
        const auto wipes = [&](uint16_t to, uint32_t flag) {
            const auto clears = [&](uint16_t s) {
                const auto found = clearsOnEntry.find(s);
                return found != clearsOnEntry.end() && found->second.count(flag) != 0;
            };
            if (clears(to)) return true;
            const auto on = waysOn.find(to);
            if (on == waysOn.end() || on->second.empty()) return false;
            for (uint16_t next : on->second) {
                if (!clears(next)) return false;
            }
            return true;
        };
        for (Rule& r : rules) {
            if (r.scene == kAnywhere || r.gives < 0x10000u || r.gives >= 0x20000u) continue;
            const auto on = waysOn.find(r.scene);
            if (on == waysOn.end() || on->second.empty()) continue;
            bool usedHere = false;
            for (const Rule& other : rules) {
                if (other.scene != r.scene) continue;
                for (const std::vector<uint32_t>& group : other.need) {
                    usedHere = usedHere || std::find(group.begin(), group.end(), r.gives) != group.end();
                }
            }
            if (usedHere) continue;
            bool allWipe = true;
            for (uint16_t to : on->second) allWipe = allWipe && wipes(to, r.gives);
            if (allWipe) r.need.push_back({kUnplanned});
        }
    }

    void addValueSetterTests() {
        // A record that sets a value outright gives every test of that value against a number that the number set
        // meets (game 15's monitor sets a value to one that a later scene asks to be under seven).
        for (const Rule& set : setters_) {
            // (One that sets it to nothing gives its reset: a count gone past the number a test asks starts again from
            // there, as the steps on the cave's stones are counted again after a call puts the count back.)
            if (set.valueNumber <= 0 && set.valueIndex >= 0) {
                Rule reset = set;
                reset.valueIndex = -1;
                reset.valueNumber = 0;
                reset.gives = countThing(set.valueIndex, 0);
                resetValues_.insert(set.valueIndex);
                rules.push_back(std::move(reset));
            }
            for (size_t i = 0; i < valueConditions().size(); ++i) {
                const ValueCondition& c = valueConditions()[i];
                if (c.againstValue || c.value != set.valueIndex) continue;
                const int v = set.valueNumber, n = c.number;
                const bool meets = c.condition == 0 ? v == n : c.condition == 1 ? v > n : c.condition == 2 ? v >= n
                                   : c.condition == 3 ? v < n : c.condition == 4 ? v <= n : false;
                if (!meets) continue;
                Rule gives = set;
                gives.valueIndex = -1;
                gives.valueNumber = 0;
                gives.gives = kValueTest + uint32_t(i);
                rules.push_back(std::move(gives));
            }
        }
    }

    void dropEqualsCountsLowered() {
        // A test that a value equals a number is not met by raising the value so high where some record takes the value
        // down: it may stand above the number already (the casts left on the fishing dock count down to the casts a
        // fish bites on).
        for (Rule& r : rules) {
            for (std::vector<uint32_t>& group : r.need) {
                for (uint32_t thing : std::vector<uint32_t>(group)) {
                    if (thing < kValueTest || thing >= kValueTest + 0x10000u) continue;
                    const ValueCondition& c = valueConditions()[thing - kValueTest];
                    if (c.againstValue || c.condition != 0) continue;
                    // (Stepped down one at a time, as casts are; not a value spent all at once, as fish handed over.)
                    const bool lowered = std::any_of(lowerers_.begin(), lowerers_.end(), [&](const Adder& a) { return a.value == c.value && a.amount == -1; });
                    if (!lowered) continue;
                    const uint32_t count = countThing(c.value, c.number);
                    group.erase(std::remove(group.begin(), group.end(), count), group.end());
                }
            }
        }
    }

    void addValueTurns() {
        // A test that a value equals a number, where the value is stepped up by one by a record waiting on a flag of
        // its scene that a place there sets: a step of that scene that clicks the place until the value reads so.
        turns_.clear();
        for (size_t i = 0; i < valueConditions().size(); ++i) {
            const ValueCondition& c = valueConditions()[i];
            if (c.againstValue || c.condition != 0) continue;
            std::vector<Adder> steppers = adders;
            steppers.insert(steppers.end(), lowerers_.begin(), lowerers_.end());
            for (const Adder& a : steppers) {
                if (a.value != c.value || (a.amount != 1 && a.amount != -1) || a.need.size() != 1 || a.need[0].size() != 1) continue;
                const uint32_t flag = a.need[0][0];
                if (flag < 0x1000000u || (flag - 0x1000000u) / kSceneFlagStride != a.scene) continue;
                int button = -1;
                for (size_t r = 0; r < rules.size() && button < 0; ++r) {
                    if (rules[r].gives == flag && rules[r].scene == a.scene && rules[r].kind > 0 &&
                        engine.mechanicName(uint8_t(rules[r].kind)).rfind("event-flags", 0) == 0) {
                        button = int(r);
                    }
                }
                if (button < 0) continue;
                Rule turn;
                turn.scene = a.scene;
                turn.index = rules[size_t(button)].index;
                turn.need = rules[size_t(button)].need;
                turn.forbid = rules[size_t(button)].forbid;
                turn.kind = kTurnValue;
                turn.gives = kValueTest + uint32_t(i);
                turns_[rules.size()] = Turn{button, c.value, c.number};
                if (pending_.count(c.value) == 0) {
                    Pending p;
                    p.amount = a.amount;
                    for (const Rule& sibling : rules) {
                        if (sibling.scene == rules[size_t(button)].scene && sibling.index == rules[size_t(button)].index &&
                            sibling.gives >= 0x10000u && sibling.gives < 0x20000u && !sceneFlag(sibling.gives)) {
                            p.marks.push_back(sibling.gives);
                        }
                    }
                    for (const std::vector<uint32_t>& group : rules[size_t(button)].need) {
                        for (uint32_t thing : group) {
                            if (thing >= kValueTest && thing < kValueTest + 0x10000u) p.before.insert(thing - kValueTest);
                        }
                    }
                    if (!p.marks.empty()) pending_[c.value] = p;
                }
                rules.push_back(std::move(turn));
                break;
            }
        }
    }

    void addCharacterItems() {
        // Each item of the game, for each character played in turn: had by handing over to that character, while that
        // character carries it (see refreshCharacterItems). Items are each character's own: one Nancy carries is not
        // Joe's to use, but is to be had by handing back to her.
        characterItems_.clear();
        for (size_t c = 0; c < playerFlags().size(); ++c) {
            if (playerFlags()[c] == 0) continue;
            for (size_t i = 0; i < engine.boot().items.size(); ++i) {
                Rule own;
                own.scene = kAnywhere;
                own.index = uint16_t(i);
                own.kind = kCharacterItem;
                own.need.push_back({thingFor('f', playerFlags()[c])});
                own.gives = kNothing;
                characterItems_[rules.size()] = CharacterItem{uint8_t(c), int16_t(i)};
                rules.push_back(std::move(own));
            }
        }
    }

    void mergeBoardStages() {
        // (Game 17) Records of a scene that read one board, of one kind and waiting for the same, act one after
        // another, each once, and only the first outcome of each leads on (the others set what stops those after):
        // a later record's outcome wants the board as each earlier record's first outcome wants it too, with its own
        // wants where they differ. (Game 17's trap is run so, stage by stage.)
        const auto boardOf = [&](const Rule& r) -> int {
            for (const std::vector<uint32_t>& group : r.need) {
                if (group.size() == 1 && group[0] >= kBoard && group[0] < kBoard + 0x10000u) return int(group[0] - kBoard);
            }
            return -1;
        };
        const auto baseOf = [&](const Rule& r) {
            std::vector<std::vector<uint32_t>> base;
            for (const std::vector<uint32_t>& group : r.need) {
                if (!(group.size() == 1 && group[0] >= kBoard && group[0] < kBoard + 0x10000u)) base.push_back(group);
            }
            return base;
        };
        // (scene, kind, record) -> its first outcome's board
        std::map<std::tuple<uint16_t, int, uint16_t>, int> firstOf;
        for (const Rule& r : rules) {
            const int b = boardOf(r);
            if (b >= 0 && r.scene != kAnywhere) firstOf.emplace(std::make_tuple(r.scene, r.kind, r.index), b);
        }
        std::vector<std::pair<size_t, uint32_t>> merges;  // (each rule, and the board it wants
                                                          // once merged: put in after)
        for (size_t ri = 0; ri < rules.size(); ++ri) {
            const Rule& r = rules[ri];
            const int b = boardOf(r);
            if (b < 0 || r.scene == kAnywhere) continue;
            Board merged = boards_[size_t(b)];
            std::map<int, int> wants(merged.wants.begin(), merged.wants.end());
            for (const auto& [key, first] : firstOf) {
                if (std::get<0>(key) != r.scene || std::get<1>(key) != r.kind || std::get<2>(key) >= r.index) continue;
                if (boards_[size_t(first)].key != merged.key) continue;
                // (Only one waiting for the same as this one.)
                const auto other = std::find_if(rules.begin(), rules.end(), [&](const Rule& o) {
                    return o.scene == r.scene && o.index == std::get<2>(key) && boardOf(o) == first;
                });
                if (other == rules.end() || baseOf(*other) != baseOf(r)) continue;
                for (const auto& [zone, piece] : boards_[size_t(first)].wants) wants.emplace(zone, piece);
            }
            merged.wants.assign(wants.begin(), wants.end());
            merges.emplace_back(ri, boardThingOf(merged));
        }
        for (const auto& [ri, thing] : merges) {
            for (std::vector<uint32_t>& group : rules[ri].need) {
                if (group.size() == 1 && group[0] >= kBoard && group[0] < kBoard + 0x10000u) group[0] = thing;
            }
        }
    }

    void addCollectionFills() {
        // (Game 17) Each collection a test wants, filled in the scene of the records that add
        // to it, a click at a time.
        for (size_t i = 0; i < collectionTests_.size(); ++i) {
            const auto adds = collectionAdds_.find(collectionTests_[i].name);
            if (adds == collectionAdds_.end() || adds->second.empty() || adds->second.begin()->second.empty()) continue;
            Rule fill;
            fill.gives = kCollection + uint32_t(i);
            fill.scene = adds->second.begin()->second.front().scene;
            fill.index = adds->second.begin()->second.front().index;
            fill.kind = kFillCollection;
            fill.phone = int(i);
            // (A collection comes and goes, as scenes delete theirs when entered: it is filled just before its test.)
            comesAndGoes.insert(kCollection + uint32_t(i));
            // (Every item wanted must have a record adding it.)
            for (const std::string& item : collectionTests_[i].items) {
                if (adds->second.count(item) == 0) fill.need.push_back({kUnplanned});
            }
            rules.push_back(std::move(fill));
        }
    }

    void addBoardLayouts() {
        // (Game 17) Each board a Goldberg record's outcome wants, laid out in its build
        // puzzle's scene, piece by piece.
        for (size_t i = 0; i < boards_.size(); ++i) {
            const auto at = layScenes_.find(boards_[i].key);
            if (at == layScenes_.end()) continue;
            Rule lay;
            lay.gives = kBoard + uint32_t(i);
            lay.scene = at->second.first;
            lay.index = at->second.second;
            lay.kind = kLayBoard;
            lay.phone = int(i);
            // (A piece from the inventory wants its item carried.)
            const auto items = pieceItems_.find(boards_[i].key);
            for (const auto& [zone, piece] : boards_[i].wants) {
                if (items == pieceItems_.end()) break;
                const auto item = items->second.find(piece);
                if (item != items->second.end()) lay.need.push_back({thingFor('i', item->second)});
            }
            rules.push_back(std::move(lay));
        }
    }

    void addAlarmPhoneBackAndBookSteps() {
        // One step for each timer of the engine, waiting for its next alarm (see refreshAlarms).
        firstAlarmRule_ = rules.size();
        for (size_t t = 0; t < 16; ++t) {
            Rule wait;
            wait.scene = kAnywhere;
            wait.index = uint16_t(t);
            wait.kind = kWaitAlarm;
            wait.gives = kNothing;
            rules.push_back(std::move(wait));
        }
        alarmWaitMs_.assign(16, 0);
        // (Game 17) The places for the ways out from under a side stream (see refreshPhoneBack).
        firstPhoneBack_ = rules.size();
        // (Off by default: the phone's panels are enabled and disabled as the scenes ask, and the records that
        // enable them give the phone back; these places send the drive into a puzzle's other ways out. KROL_PHONE_BACK
        // turns them on.)
        phoneBackRules_ = engine.gameCode() == "17" && std::getenv("KROL_PHONE_BACK") != nullptr;
        for (size_t t = 0; phoneBackRules_ && t < kPhoneBackPlaces; ++t) {
            Rule slot;
            slot.scene = kAnywhere;
            slot.gives = kNothing;
            rules.push_back(std::move(slot));
        }
        // (Game 17) One step for each place in the cell phone's book (see refreshPhoneBook).
        firstBookRule_ = rules.size();
        bookRules_ = engine.gameCode() == "17";
        for (size_t t = 0; bookRules_ && t < kBookPlaces; ++t) {
            Rule call;
            call.scene = kAnywhere;
            call.index = uint16_t(t);
            call.kind = kBookCall;
            call.gives = kNothing;
            rules.push_back(std::move(call));
        }
    }

    void addCharacterBookCalls() {
        // (And the entries a character's taking on adds to the book (the look's own scene, run as the character is
        // become: Engine::switchLookScenes), found by becoming each character in turn from the game as it stands and
        // putting it back after: called, from anywhere, while that character is played. Once added an entry stays,
        // and is called then by the step for its place in the book.)
        if (bookRules_ && engine.boot().players.size() > 1) {
            const Bytes kept = engine.save();
            std::set<std::string> known;
            for (const Engine::PhoneBookLine& e : engine.phoneBook()) known.insert(e.contact);
            for (size_t c = 0; c < engine.boot().players.size(); ++c) {
                if (c == engine.playingCharacterIndex()) continue;
                engine.changePlayerCharacter(uint8_t(c));
                for (const Engine::PhoneBookLine& e : engine.phoneBook()) {
                    const std::string& scene = e.scene;
                    if (known.count(e.contact) != 0 || scene.size() < 2 || (scene[0] != 's' && scene[0] != 'S') ||
                        scene.find_first_not_of("0123456789", 1) != std::string::npos) {
                        continue;
                    }
                    Rule call;
                    call.scene = kAnywhere;
                    call.kind = kBookCall;
                    call.contact = e.contact;
                    call.gives = thingFor('s', std::atoi(scene.c_str() + 1));
                    const uint32_t id = engine.boot().players[c].id;
                    if (id != 0 && id != 0xFFFF) call.need.push_back({thingFor('f', int32_t(id))});
                    if (id != 0 && id != 0xFFFF) contactOwner_[e.contact] = thingFor('f', int32_t(id));
                    if (!phoneOpener_.empty()) call.need.push_back({kPhoneHere});
                    rules.push_back(std::move(call));
                }
                engine.restore(kept);
            }
            // (Put back, its chance set afresh, and noted as the line "again", which does the same when gone again: a
            // game put back is not quite the one that went on (what a saved game does not keep starts afresh), and
            // without the line a way driven from a new game went astray at its first steps.)
            engine.backToGame();
            const uint32_t seed = ++seedsGiven * 2654435761u + 12345u;
            engine.seed(seed);
            if (noting_ && unnoted_ == 0) driven.push_back("again " + std::to_string(seed));
            engine.takeLog();
            engine.takeFlagChanges();
        }
    }

    void holdPhoneWhereTaken(std::vector<Rule>& phoneTakers) {
        // (Game 17: the phone given by a record of a scene is had only where no later record of the scene takes it
        // away again: each later one that disables it adds a want of one of its conditions failing. Game 17's 3001
        // enables the phone on some flags and disables it on others, later; with both met,
        // the drive waited there for it.)
        // (So does a later change of scene the game makes there by itself: game 17's 3000 gives the phone and goes on
        // at once into 3001, which takes it away.)
        // (Left so, the phone stays given in the scene gone on to, until a record there takes it: it is had there.)
        if (engine.gameCode() == "17") {
            std::vector<Rule> carried;
            for (const Rule& g : rules) {
                if (g.scene == kAnywhere || g.gives >= 0x10000u || g.gives == g.scene || g.kind <= 0) continue;
                const std::string name = engine.mechanicName(uint8_t(g.kind));
                // (By itself: not one clicked, as those with places are, nor one begun on a stream beside the scene.)
                if (name.rfind("scene-change", 0) != 0 || name.find("hotspot") != std::string::npos || name.find("spots") != std::string::npos ||
                    name.find("stream") != std::string::npos) {
                    continue;
                }
                Rule away;
                away.scene = g.scene;
                away.index = g.index;
                away.need = g.need;
                away.forbid = g.forbid;
                phoneTakers.push_back(std::move(away));
                for (const Rule& r : rules) {
                    if (r.gives != kPhoneHere || r.scene != g.scene || r.index >= g.index) continue;
                    Rule there;
                    there.gives = kPhoneHere;
                    there.scene = uint16_t(g.gives);
                    there.index = 0;
                    for (const Rule* from : {&r, &g}) {
                        for (const std::vector<uint32_t>& group : from->need) {
                            if (!(group.size() == 1 && group[0] >= 0x1000000u)) there.need.push_back(group);
                        }
                        for (uint32_t f : from->forbid) {
                            if (f < 0x1000000u) there.forbid.push_back(f);
                        }
                    }
                    carried.push_back(std::move(there));
                }
            }
            for (Rule& c : carried) rules.push_back(std::move(c));
            // (A scene that its changes by itself leave whatever its flags, as 3000's two do, one on any of five flags
            // clear and the other on all five set, gives the phone in it to no step: the wants of one of its changes
            // failing are had both ways in the plan, which never loses what it has.)
            std::map<uint16_t, std::vector<const Rule*>> leaving;
            for (const Rule& t : phoneTakers) leaving[t.scene].push_back(&t);
            for (Rule& r : rules) {
                if (r.gives != kPhoneHere || r.scene == kAnywhere || leaving.count(r.scene) == 0) continue;
                std::vector<const Rule*> changes;
                std::vector<uint32_t> flags;
                bool plain = true;
                for (const Rule* t : leaving[r.scene]) {
                    if (t->index <= r.index) continue;
                    changes.push_back(t);
                    for (const std::vector<uint32_t>& group : t->need) {
                        plain = plain && group.size() == 1 && group[0] >= 0x10000u && group[0] < 0x20000u && !sceneFlag(group[0]);
                        if (plain && std::find(flags.begin(), flags.end(), group[0]) == flags.end()) flags.push_back(group[0]);
                    }
                    for (uint32_t f : t->forbid) {
                        plain = plain && f >= 0x10000u && f < 0x20000u && !sceneFlag(f);
                        if (plain && std::find(flags.begin(), flags.end(), f) == flags.end()) flags.push_back(f);
                    }
                }
                if (!plain || changes.empty() || flags.size() > 12) continue;
                bool escapes = false;
                for (uint32_t bits = 0; bits < (1u << flags.size()) && !escapes; ++bits) {
                    const auto set = [&](uint32_t f) { return (bits >> (std::find(flags.begin(), flags.end(), f) - flags.begin())) & 1u; };
                    bool left = false;
                    for (const Rule* t : changes) {
                        bool holds = true;
                        for (const std::vector<uint32_t>& group : t->need) holds = holds && set(group[0]);
                        for (uint32_t f : t->forbid) holds = holds && !set(f);
                        left = left || holds;
                    }
                    escapes = !left;
                }
                if (!escapes) r.need.push_back({kUnplanned});
            }
        }
        for (Rule& r : rules) {
            if (r.gives != kPhoneHere || r.scene == kAnywhere) continue;
            for (const Rule& t : phoneTakers) {
                if (t.scene != r.scene || t.index <= r.index) continue;
                std::vector<uint32_t> fails;
                bool unknown = false;
                for (const std::vector<uint32_t>& group : t.need) {
                    if (group.size() == 1 && group[0] >= 0x10000u && group[0] < 0x20000u && !sceneFlag(group[0])) fails.push_back(kClear + (group[0] - 0x10000u));
                    else unknown = true;
                }
                for (uint32_t f : t.forbid) {
                    if (f >= 0x10000u && f < 0x20000u && !sceneFlag(f)) fails.push_back(f);
                    else unknown = true;
                }
                if (unknown) continue;  // (a condition the plan cannot weigh: the record may well not take it)
                r.need.push_back(fails.empty() ? std::vector<uint32_t>{kUnplanned} : fails);
            }
        }
    }

    void addValueRaises() {
        // Raises no flag marks: each is a step giving the value at least one higher than it needs it to be.
        countedValues_.clear();
        // (One marked by a flag beside it is made once: it raises the value only so far as its own amount, as the
        // fishing dock's casts are given in game 15.)
        // (A scene that raises a value and tests it there, step by step, for "equals" keeps the count: only its own
        // raises are counted, not a raise of the same value elsewhere, which spoils the run. Game 15's
        // tunnels count the right openings taken in one scene, the wrong in another.)
        std::map<int, std::set<uint16_t>> keepers;
        for (const Rule& r : rules) {
            if (r.valueIndex < 0 || r.valueOp != "==") continue;
            for (const Adder& a : adders) {
                if (a.value == r.valueIndex && a.scene == r.scene && a.amount > 0) keepers[a.value].insert(a.scene);
            }
        }
        for (const Adder& a : adders) {
            if (a.amount <= 0) continue;
            const auto keep = keepers.find(a.value);
            if (keep != keepers.end() && keep->second.count(a.scene) == 0) continue;
            countedValues_.insert(a.value);
            // (Game 17: one marked so raises the value on from wherever others have brought it, but only while its
            // flag is clear, that is once. Game 17's five pages are each found once, in any order, toward a count of
            // five; as only the first, the count past one would come only from the pages already found.)
            const bool onFrom = a.proxy != 0 && engine.gameCode() == "17";
            for (int least = 1; least <= (a.proxy != 0 && !onFrom ? std::min(a.amount, kMostCount) : kMostCount); ++least) {
                Rule raise;
                raise.scene = a.scene;
                raise.index = a.index;
                raise.need = a.need;
                if (onFrom && least > a.amount) raise.forbid.push_back(a.proxy);
                if (least > a.amount) raise.need.push_back({countThing(a.value, least - a.amount)});
                raise.gives = countThing(a.value, least);
                rules.push_back(std::move(raise));
            }
        }
    }

    void addValueSearches() {
        // A puzzle of values (game 15's kiosk): buttons in one scene each mark a flag, and the
        // records of another scene step the game's values by the button marked, hold them within bounds, test them and
        // set that scene's own flags, which together set a lasting flag. No plan can count such steps (no flag marks
        // each), so a step of its own is made in the scene of the buttons: a search of the buttons for the lasting
        // flag (see searchClicks).
        std::map<uint32_t, std::vector<int>> giversOf;
        for (size_t i = 0; i < rules.size(); ++i) giversOf[rules[i].gives].push_back(int(i));
        const size_t made = rules.size();
        for (size_t i = 0; i < made; ++i) {
            const Rule& r = rules[i];
            if (r.gives < 0x10000u || r.gives >= 0x20000u || isClear(r.gives) || r.need.empty()) continue;
            bool byValues = true;
            std::set<int> values;
            for (const std::vector<uint32_t>& group : r.need) {
                if (group.size() != 1 || group[0] < 0x1000000u || (group[0] - 0x1000000u) / kSceneFlagStride != r.scene) {
                    byValues = false;
                    break;
                }
                const auto givers = giversOf.find(group[0]);
                if (givers == giversOf.end()) {
                    byValues = false;
                    break;
                }
                for (int g : givers->second) {
                    if (rules[size_t(g)].valueIndex < 0) byValues = false;
                    else values.insert(rules[size_t(g)].valueIndex);
                }
            }
            // (Game 17: the same where the lasting flag's record tests the values itself, besides what else it
            // wants: game 17's six values stepped by four buttons, through a run of scenes,
            // each held within 0 to 2.
            // What else the record wants is wanted by the search.)
            std::vector<std::vector<uint32_t>> besides;
            if (!byValues && engine.gameCode() == "17") {
                values.clear();
                for (const std::vector<uint32_t>& group : r.need) {
                    bool test = false;
                    for (uint32_t thing : group) {
                        if (thing < kValueTest || thing >= kValueTest + 0x10000u || thing - kValueTest >= valueConditions().size()) continue;
                        test = true;
                        values.insert(valueConditions()[thing - kValueTest].value);
                    }
                    if (!test) besides.push_back(group);
                }
                byValues = !values.empty();
            }
            if (!byValues || values.empty()) continue;
            // The buttons: the flags the values' steps wait on, and the scene of the rules that give them.
            int buttons = -1;
            for (const Adder& a : adders) {
                if (values.count(a.value) == 0 || a.proxy != 0) continue;
                for (const std::vector<uint32_t>& group : a.need) {
                    for (uint32_t thing : group) {
                        // (Game 17: only the flags they wait on: the count of a value is given also where it is
                        // set back to nothing, which is no button.)
                        if (!besides.empty() || engine.gameCode() == "17") {
                            if (thing < 0x10000u || thing >= 0x20000u) continue;
                        }
                        const auto givers = giversOf.find(thing);
                        if (givers != giversOf.end() && !givers->second.empty()) buttons = rules[size_t(givers->second.front())].scene;
                    }
                }
            }
            if (buttons < 0) continue;
            Rule search;
            search.scene = uint16_t(buttons);
            search.index = r.index;
            search.gives = r.gives;
            search.kind = kValueSearch;
            search.need = besides;
            // (A scene that sends the player off on some flag is searched only while that flag is clear.)
            for (const auto& [scene, flag] : sendsAway_) {
                if (scene == search.scene) search.forbid.push_back(flag);
            }
            rules.push_back(std::move(search));
            valueSearchValues_[rules.size() - 1] = std::vector<int>(values.begin(), values.end());
        }
    }

    void addCameraShots() {
        // Game 14's camera: each marked subject is photographed in its scene with the camera item (the
        // item whose close-up holds the camera's album).
        if (engine.boot().camera.built) {
            std::set<uint16_t> albums;
            for (const std::string& line : engine.describeGame()) {
                std::istringstream words(line);
                int scene = -1, index = -1, type = -1;
                if ((words >> scene >> index >> type) && engine.mechanicName(uint8_t(type)) == "camera") albums.insert(uint16_t(scene));
            }
            int cameraItem = -1;
            for (size_t i = 0; i < engine.boot().items.size(); ++i) {
                if (albums.count(engine.boot().items[i].scene) != 0) cameraItem = int(i);
            }
            const std::vector<BootData::Camera::Subject>& subjects = engine.boot().camera.subjects;
            for (size_t i = 0; cameraItem >= 0 && i < subjects.size(); ++i) {
                const BootData::Camera::Subject& s = subjects[i];
                for (int16_t flag : {s.taken, s.label}) {
                    if (flag == kNoFlag) continue;
                    Rule shot;
                    shot.gives = thingFor('f', flag);
                    shot.scene = s.scene;
                    shot.kind = kCameraShot;
                    shot.phone = int(i);
                    shot.need.push_back({thingFor('i', cameraItem)});
                    rules.push_back(std::move(shot));
                }
            }
            cameraItem_ = cameraItem;
        }
    }

    void addMapWays() {
        // (Game 1: from each scene whose frame button opens the map, and by each record that opens it, every place
        // open at the hour leads to its scene: by day, either of the night's flags clear, all four; by night, both
        // set, those open then.)
        std::vector<std::pair<uint16_t, uint16_t>> openers;  // (scene, record or kMapButton)
        std::vector<std::tuple<int, bool, uint16_t>> ways;    // (place, by night, scene)
        int nightA = -1, nightB = -1;
        int dayFrom = -1, dayTo = -1;  // (game V01: the day by the clock, its first and last minutes)
        std::map<std::pair<uint16_t, uint16_t>, std::string> recordConditions;
        for (const std::string& line : engine.describeGame()) {
            std::istringstream words(line);
            std::string what;
            words >> what;
            if (what == "map-button") {
                unsigned scene = 0;
                if (words >> scene) openers.emplace_back(uint16_t(scene), kMapButton);
            } else if (what == "map-call") {
                unsigned scene = 0, record = 0;
                if (words >> scene >> record) openers.emplace_back(uint16_t(scene), uint16_t(record));
            } else if (what == "map-night") {
                words >> nightA >> nightB;
            } else if (what == "map-clock") {
                words >> dayFrom >> dayTo;
            } else if (!what.empty() && std::isdigit(static_cast<unsigned char>(what[0]))) {
                // (A record's line: its conditions, kept for a record that opens the map.)
                const size_t first = line.find(" |");
                const size_t second = first == std::string::npos ? first : line.find(" |", first + 2);
                unsigned index = 0;
                if (second != std::string::npos && (words >> index)) {
                    recordConditions[{uint16_t(std::atoi(what.c_str())), uint16_t(index)}] = line.substr(first + 2, second - first - 2);
                }
            } else if (what == "map-way") {
                int place = 0;
                std::string when;
                unsigned scene = 0;
                if (words >> place >> when >> scene) ways.emplace_back(place, when == "night", uint16_t(scene));
            }
        }
        if (dayFrom >= 0 && dayTo >= dayFrom) {
            // (Game V01: a day way in the day's hours, a night way in all the others.)
            for (const auto& [scene, record] : openers) {
                for (const auto& [place, night, to] : ways) {
                    Rule way;
                    way.gives = thingFor('s', to);
                    way.scene = scene;
                    way.index = record;
                    way.kind = kMapWay;
                    way.phone = place;
                    way.fromMinute = night ? dayTo + 1 : dayFrom;
                    way.toMinute = night ? dayFrom - 1 : dayTo;
                    // (A record that opens the map does so only while its own conditions hold.)
                    if (record != kMapButton) {
                        const auto conditions = recordConditions.find({scene, record});
                        if (conditions != recordConditions.end()) readConditions(conditions->second, way.need, nullptr, nullptr, &way.forbid);
                    }
                    rules.push_back(std::move(way));
                }
            }
            return;
        }
        if (nightA < 0 || nightB < 0) return;
        for (const auto& [scene, record] : openers) {
            for (const auto& [place, night, to] : ways) {
                Rule way;
                way.gives = thingFor('s', to);
                way.scene = scene;
                way.index = record;
                way.kind = kMapWay;
                way.phone = place;
                if (night) {
                    way.need = {{thingFor('f', nightA)}, {thingFor('f', nightB)}};
                    rules.push_back(way);
                } else {
                    for (int clear : {nightA, nightB}) {
                        Rule day = way;
                        day.forbid = {thingFor('f', clear)};
                        rules.push_back(std::move(day));
                    }
                }
            }
        }
    }

    void addCloseUps() {
        // An item that is looked at opens its scene from wherever the player is.
        for (size_t i = 0; i < engine.boot().items.size(); ++i) {
            const ItemInfo& item = engine.boot().items[i];
            if ((item.keep != 3 && item.keep != 4 && item.keep != 6) || item.scene == kNoScene) continue;
            closeUpScenes_.insert(item.scene);
            Rule rule;
            rule.gives = thingFor('s', item.scene);
            rule.scene = kAnywhere;
            rule.need.push_back({thingFor('i', int32_t(i))});
            rules.push_back(std::move(rule));
        }
        // (So is a scene come to only from such a close-up, as the page a filled-in form leads on to: its way back too
        // returns to wherever the close-up was opened from, as for the page game 16's survey shows once handed in: its
        // way back is no way to the room it was last opened in.)
        // (Pages that lead to one another count too, as game 16's map close-up's two pages do: every scene the
        // close-ups lead on to is taken, and then any of them that a scene outside them all leads to is let go,
        // until none is.)
        {
            std::set<uint16_t> inside = closeUpScenes_;
            for (bool more = true; more;) {
                more = false;
                for (const Rule& r : rules) {
                    if (r.gives >= 0x10000u || r.scene == kAnywhere || r.back || inside.count(r.scene) == 0) continue;
                    more = inside.insert(uint16_t(r.gives)).second || more;
                }
            }
            for (bool more = true; more;) {
                more = false;
                for (const Rule& r : rules) {
                    if (r.gives >= 0x10000u || r.scene == kAnywhere || r.back) continue;
                    const uint16_t to = uint16_t(r.gives);
                    if (to == r.scene || closeUpScenes_.count(to) != 0 || inside.count(to) == 0) continue;
                    if (inside.count(r.scene) == 0) more = inside.erase(to) != 0 || more;
                }
            }
            closeUpScenes_ = inside;
        }
    }

    void addCameraPhoneSteps() {
        // The later phone: a call to an entry the directory lists (from wherever the player is); a picture of a
        // marked subject, in its scene; and the sending of a picture that shows it (one that no flag marks as
        // taken is sent as soon as it is taken).
        if (engine.phone().isCameraPhone()) {
            // (In a game of several characters, each carries a phone of their own, called from while they are the
            // one played.)
            const std::vector<PlayerLook>& people = engine.boot().players;
            for (size_t who = 0; who < std::max<size_t>(people.size(), 1); ++who) {
                const Phone& phone = people.empty() ? engine.phone() : engine.characterPhone(uint8_t(who));
                const std::vector<Phone::Contact>& contacts = phone.contacts();
                for (size_t i = 0; i < contacts.size(); ++i) {
                    if (contacts[i].tag == 11 || contacts[i].scene == 0 || contacts[i].scene == kNoScene) continue;
                    Rule rule;
                    rule.gives = thingFor('s', contacts[i].scene);
                    rule.scene = kAnywhere;
                    rule.kind = kPhoneCall;
                    rule.phone = int(i);
                    if (contacts[i].tag != 10) rule.need.push_back({thingFor('f', contacts[i].tag)});
                    if (!people.empty() && people[who].id != 0) rule.need.push_back({thingFor('f', people[who].id)});
                    rules.push_back(std::move(rule));
                }
            }
            const std::vector<Phone::Subject>& subjects = engine.phone().subjects();
            for (size_t i = 0; i < subjects.size(); ++i) {
                const Phone::Subject& s = subjects[i];
                if (s.scene < 0) continue;
                if (s.takenFlag != -1 || s.sentFlag != -1) {
                    Rule shot;
                    shot.gives = thingFor('f', s.takenFlag != -1 ? s.takenFlag : s.sentFlag);
                    shot.scene = uint16_t(s.scene);
                    shot.kind = kPhoneShot;
                    shot.phone = int(i);
                    rules.push_back(std::move(shot));
                }
                if (s.takenFlag != -1 && s.sentFlag != -1) {
                    Rule send;
                    send.gives = thingFor('f', s.sentFlag);
                    send.scene = kAnywhere;
                    send.kind = kPhoneSend;
                    send.phone = int(i);
                    send.need.push_back({thingFor('f', s.takenFlag)});
                    rules.push_back(std::move(send));
                }
            }
        } else {
            // The keypad phone (games 10 and 11): a call to a number it knows, dialed key by key, from wherever the
            // player is. A number that is never listed is not one the player has been given.
            const std::vector<Phone::Contact>& contacts = engine.phone().contacts();
            for (size_t i = 0; i < contacts.size(); ++i) {
                if (contacts[i].tag == 11 || contacts[i].scene == 0 || contacts[i].scene == kNoScene) continue;
                Rule rule;
                rule.gives = thingFor('s', contacts[i].scene);
                rule.scene = kAnywhere;
                rule.kind = kPhoneCall;
                rule.phone = int(i);
                if (contacts[i].tag != 10) rule.need.push_back({thingFor('f', contacts[i].tag)});
                rules.push_back(std::move(rule));
            }
        }
    }

    void addPayments() {
        // What pays gives every amount asked for of its resource (one payment may not be enough: the step is
        // then taken again). Amounts come and go: they are fetched when a step wants them.
        for (size_t a = 0; a < amounts().size(); ++a) {
            comesAndGoes.insert(kAmount + uint32_t(a));
            for (const Rule& pays : paying) {
                if (int(pays.gives) != amounts()[a].first) continue;
                Rule rule = pays;
                rule.gives = kAmount + uint32_t(a);
                rules.push_back(std::move(rule));
            }
        }
    }

    void addVisits() {
        // A scene asked to have been entered is entered by whatever leads to it: each such rule also gives the visit.
        for (const Rule& r : rules) {
            for (const std::vector<uint32_t>& group : r.need) {
                for (uint32_t thing : group) {
                    if (isVisit(thing)) visitsAsked.insert(uint16_t(thing - kVisited));
                }
            }
        }
        // A later visit: whatever leads to the scene once it has been entered before (so the scene's visits are
        // asked for as well).
        for (uint16_t s : revisitsAsked()) visitsAsked.insert(s);
        for (size_t i = 0, n = rules.size(); i < n; ++i) {
            if (rules[i].gives >= 0x10000u || visitsAsked.count(uint16_t(rules[i].gives)) == 0) continue;
            Rule visit = rules[i];
            visit.gives = kVisited + rules[i].gives;
            rules.push_back(std::move(visit));
            if (revisitsAsked().count(uint16_t(rules[i].gives)) == 0) continue;
            Rule again = rules[i];
            again.gives = kRevisit + rules[i].gives;
            again.need.push_back({kVisited + rules[i].gives});
            rules.push_back(std::move(again));
        }
    }

    void markFleetingItems() {
        // An item given in a scene every way out of which leads into a scene that takes it away again as it is
        // entered, with no conditions, is had only for a moment (a page of a handbook that hands over a camera to
        // show it and takes it back on the next): the giving is left out of plans.
        std::map<uint16_t, std::set<uint32_t>> takenOnEntry;
        for (const Rule& r : rules) {
            if (isClear(r.gives) && r.gives - kClear >= 0x10000u && r.need.empty() && r.scene != kAnywhere) takenOnEntry[r.scene].insert(0x10000u + (r.gives - kClear));
        }
        for (size_t i = 0; i < rules.size(); ++i) {
            const Rule& r = rules[i];
            if (r.gives < 0x20000u || r.gives >= 0x30000u || r.scene == kAnywhere) continue;
            bool out = false, allTake = true;
            for (const Rule& exit : rules) {
                if (exit.scene != r.scene || exit.gives >= 0x10000u || exit.gives == r.scene) continue;
                out = true;
                const auto taken = takenOnEntry.find(uint16_t(exit.gives));
                allTake = allTake && taken != takenOnEntry.end() && taken->second.count(r.gives) != 0;
            }
            if (out && allTake) fleeting.insert(int(i));
        }
    }

    void markComesAndGoes() {
        // Flags that some record clears come and go (who is in which room, which bait is in the box): they are
        // no ends in themselves, only things a step needs at the moment it is taken.
        for (const Rule& rule : rules) {
            if (isClear(rule.gives)) comesAndGoes.insert(0x10000u + (rule.gives - kClear));
        }
        // (Game 17: so do the phone to be had, which the scenes' records give and take away, and the count of a value
        // that some record sets back to nothing. Neither is an end in itself: each is had just before the step that
        // wants it. Game 17's twelve steps along the cave's ledge, counted again from nothing whenever the passage
        // before it is come to, would otherwise be broken off each time to fetch the phone from there.)
        if (engine.gameCode() == "17") {
            comesAndGoes.insert(kPhoneHere);
            for (int v : resetValues_) {
                for (int least = 1; least <= kMostCount; ++least) comesAndGoes.insert(countThing(v, least));
            }
            // (And so do the tests of such a value: game 17's lock of ten digits, set back to nothing at its door, is
            // not to be gone through digit by digit before the flag it also wants is fetched.)
            for (size_t i = 0; i < valueConditions().size(); ++i) {
                if (resetValues_.count(valueConditions()[i].value) != 0) comesAndGoes.insert(kValueTest + uint32_t(i));
            }
        }
        // A flag that some step wants clear, as one of its wants (an earlier record's condition undone, so that a later
        // one of its kind acts), is had as cleared while it is clear, as one wanted clear among alternatives is: a flag
        // that nothing ever sets would otherwise never be had so, and the step never taken. (Game 17's phone call
        // to Bess answers by a later reply only while a flag that the game sets only later is clear.)
        // (Game 17 only: on for every game, it gives game 15's drive from a new game a plan where it sees none, and
        // game 14's drive takes fewer steps, neither yet looked into. KROL_CLEAR_WANTS turns it on for every game,
        // KROL_NO_CLEAR_WANTS off for all.)
        const bool clearWants = !std::getenv("KROL_NO_CLEAR_WANTS") && (engine.gameCode() == "17" || std::getenv("KROL_CLEAR_WANTS"));
        for (const Rule& rule : clearWants ? rules : std::vector<Rule>{}) {
            for (const std::vector<uint32_t>& group : rule.need) {
                for (uint32_t thing : group) {
                    if (isClear(thing) && thing - kClear < 0x10000u) clearAlternatives().insert(0x10000u + (thing - kClear));
                }
            }
        }
    }

    // Works forward from the scenes reached and what the furthest state has, a round at a time, to see whether and how
    // the game can be won; then sets as targets the scenes where the plan's first steps are taken.
    void plan() {
        std::map<uint32_t, std::pair<int, int>> have;  // thing -> (round, rule that gives it or -1)
        for (uint16_t scene : scenes) have[scene] = {0, -1};
        // (Flags and items are those of the one state that has got furthest, not of all states together: four
        // things each done in a different state are not four things done, and a plan that takes them for done
        // asks for the step after them, which no state can take.)
        const Cell* furthest = nullptr;
        for (const Cell& cell : cells) {
            if (cell.picks >= 2 && cell.lost == cell.picks) continue;  // (every try from it ended badly)
            if (!furthest || cell.progress > furthest->progress) furthest = &cell;
        }
        if (furthest) {
            for (uint32_t thing : furthest->has) {
                if (thing >= 0x10000u && thing < 0x30000u) have[thing] = {0, -1};
            }
        }
        const auto holds = [&](const Rule& rule) {
            for (const std::vector<uint32_t>& group : rule.need) {
                bool any = false;
                for (uint32_t thing : group) any = any || have.count(thing) != 0;
                if (!any) return false;
            }
            return true;
        };
        for (int round = 1; round < 400; ++round) {
            std::vector<std::pair<uint32_t, int>> fresh;
            std::set<uint32_t> given;
            for (size_t i = 0; i < rules.size(); ++i) {
                const Rule& rule = rules[i];
                if (rule.back || isClear(rule.gives)) continue;
                if (have.count(rule.gives) || given.count(rule.gives) || (rule.scene != kAnywhere && !have.count(rule.scene)) || !holds(rule)) continue;
                fresh.emplace_back(rule.gives, int(i));
                given.insert(rule.gives);
            }
            if (fresh.empty()) break;
            for (const auto& [thing, rule] : fresh) have[thing] = {round, rule};
            if (have.count(kWon)) break;
        }
        targets.clear();
        targetScenes.clear();
        clockWanted = false;
        nextSteps.clear();
        planSteps = 0;
        planScenes = 0;
        planFound = have.count(kWon) != 0;
        if (!planFound) return;
        std::set<uint32_t> seen;
        std::vector<uint32_t> open{kWon};
        while (!open.empty()) {
            const uint32_t thing = open.back();
            open.pop_back();
            const auto found = have.find(thing);
            if (found == have.end() || found->second.second < 0 || !seen.insert(thing).second) continue;
            const Rule& rule = rules[size_t(found->second.second)];
            ++planSteps;
            if (thing < 0x10000u) ++planScenes;
            if (rule.scene != kAnywhere) open.push_back(rule.scene);
            Target target;
            target.scene = rule.scene;
            target.index = rule.index;
            target.gives = thing;
            target.fromMinute = rule.fromMinute;
            target.toMinute = rule.toMinute;
            for (const std::vector<uint32_t>& group : rule.need) {
                uint32_t best = group.empty() ? kUnplanned : group.front();  // (an empty group: never had)
                for (uint32_t alternative : group) {
                    if (have.count(alternative) && (!have.count(best) || have[alternative].first < have[best].first)) best = alternative;
                }
                open.push_back(best);
                if (best < 0x1000000u) target.wants.push_back(best);
            }
            if (found->second.first <= 1 && rule.scene != kAnywhere) {
                targets.push_back(target);
                if (found->second.first == 1) {
                    clockWanted = clockWanted || target.timed();
                    targetScenes.insert(rule.scene);
                    const char* kind = thing == kWon ? "the game won" : thing >= 0x1000000u ? "a flag of the scene, number" : thing >= 0x20000u ? "item" : thing >= 0x10000u ? "flag" : "scene";
                    const uint32_t number = thing >= 0x1000000u ? (thing % kSceneFlagStride) + 1000 : thing >= 0x20000u ? thing - 0x20000u : thing >= 0x10000u ? thing - 0x10000u + 1000 : thing;
                    nextSteps.push_back(std::string(kind) + " " + std::to_string(number) + ", in scene " + std::to_string(rule.scene));
                }
            }
        }
    }

    // How well a kept state stands for one of the plan's next steps: 1 if not at all, up to 12.
    double planWeight(const Cell& cell) const {
        double best = 1.0;
        for (const Target& target : targets) {
            size_t held = 0;
            for (uint32_t thing : target.wants) held += std::find(cell.has.begin(), cell.has.end(), thing) != cell.has.end() ? 1 : 0;
            const bool ready = held == target.wants.size();
            if (target.scene == cell.scene) {
                const double here = target.wants.empty() ? 12.0 : 3.0 + 9.0 * double(held) / double(target.wants.size());
                // At the wrong hour the step cannot be taken from here, whatever the state has.
                best = std::max(best, target.at(cell.hour) ? here : 2.0);
            } else if (ready && !target.wants.empty()) {
                // On the way: with what the step needs, at an hour it can be taken; or where the clock can be moved.
                if (target.at(cell.hour)) best = std::max(best, 6.0);
                else if (clockScenes.count(cell.scene) != 0) best = std::max(best, 8.0);
                else best = std::max(best, 3.0);
            }
        }
        return best;
    }


    // ── walking ──
    //
    // Every click seen to lead from one scene to another is kept. With those, the way from the scene the game
    // is in to a scene of the plan is the shortest chain of such clicks; it is tried, and given up as soon as
    // a click leads somewhere else than it did before.
    std::map<uint16_t, std::map<std::string, uint16_t>> moves;
    std::map<std::pair<uint16_t, std::string>, std::vector<uint16_t>> passed;  // the scenes such a click went through

    std::vector<std::pair<std::string, uint16_t>> wayBetween(uint16_t from, const std::set<uint16_t>& to) const {
        std::map<uint16_t, std::pair<uint16_t, std::string>> cameBy;
        std::deque<uint16_t> open{from};
        cameBy[from] = {from, ""};
        while (!open.empty()) {
            const uint16_t scene = open.front();
            open.pop_front();
            if (scene != from && to.count(scene) != 0) {
                std::vector<std::pair<std::string, uint16_t>> way;
                for (uint16_t at = scene; at != from; at = cameBy[at].first) way.emplace_back(cameBy[at].second, at);
                return std::vector<std::pair<std::string, uint16_t>>(way.rbegin(), way.rend());
            }
            const auto found = moves.find(scene);
            if (found == moves.end()) continue;
            for (const auto& [action, next] : found->second) {
                // A click that goes through a wanted scene on its way elsewhere gets there too.
                const auto through = passed.find({scene, action});
                bool reaches = false;
                if (through != passed.end()) {
                    for (uint16_t on : through->second) reaches = reaches || to.count(on) != 0;
                }
                if (reaches) {
                    std::vector<std::pair<std::string, uint16_t>> way{{action, next}};
                    for (uint16_t at = scene; at != from; at = cameBy[at].first) way.emplace_back(cameBy[at].second, at);
                    return std::vector<std::pair<std::string, uint16_t>>(way.rbegin(), way.rend());
                }
                if (cameBy.count(next) != 0) continue;
                cameBy[next] = {scene, action};
                open.push_back(next);
            }
        }
        return {};
    }

    // Where a kept state should walk to, if anywhere: the scene of a next step it has everything for (at an
    // hour the step can be taken), or a place where the clock can be moved when the hour is wrong.
    std::set<uint16_t> whereTo(const Cell& cell) const {
        std::set<uint16_t> to;
        for (const Target& target : targets) {
            if (target.scene == cell.scene && target.at(cell.hour)) return {};
            bool ready = true;
            for (uint32_t thing : target.wants) ready = ready && std::find(cell.has.begin(), cell.has.end(), thing) != cell.has.end();
            if (!ready) continue;
            if (target.at(cell.hour)) to.insert(target.scene);
            else to.insert(clockScenes.begin(), clockScenes.end());
        }
        to.erase(cell.scene);
        return to;
    }

    // A tap on a point of the game's own picture (a record's place, a hotspot): given to the pointer, and written, in
    // the measure the picture is shown in, as the line "tap" takes it (game 16 shows its picture stretched to its
    // panels' size; elsewhere the two are the same).
    std::string tapPicture(int32_t x, int32_t y) {
        return tapAt("tap " + std::to_string(engine.shownX(x)) + " " + std::to_string(engine.shownY(y)));
    }

    std::string tapAt(const std::string& action) {
        int x = 0, y = 0;
        std::sscanf(action.c_str(), "tap %d %d", &x, &y);
        engine.pointer(x, y, true);
        quiet(100);
        engine.pointer(x, y, false);
        // (A place that is open only for a moment of a timer, as game 15's coin game, which must be
        // clicked within half a second: the wait stops as soon as one is live, so that the next step can be taken
        // in time.)
        // (Step by step as the plain wait would go, so that a way noted before goes again the same where no such place
        // is met.)
        for (uint32_t waited = 0; waited < 600; waited += quietStepMs) {
            quiet(quietStepMs);
            if (engine.timedPlaceLive()) return action;
        }
        settle();
        return action;
    }

    int choose() {
        int best = 0;
        int64_t bestScore = INT64_MIN;
        // The best of a handful drawn at random, by how rare what it has is among the kept states (a scene
        // few of them are in, a flag few of them have set), less for each time it has been tried already.
        for (int tries = 0; tries < 48; ++tries) {
            const int at = krol::UniformInt<int>(0, int(cells.size()) - 1)(random);
            const Cell& cell = cells[size_t(at)];
            double rarity = 0;
            for (uint32_t thing : cell.has) rarity += 1.0 / std::sqrt(double(howMany.at(thing)));
            const int64_t score = int64_t(1000.0 * rarity * planWeight(cell) / (1.0 + cell.picks + 8.0 * cell.lost)) + krol::UniformInt<int>(0, 99)(random);
            if (score > bestScore) {
                bestScore = score;
                best = at;
            }
        }
        return best;
    }

    void run(unsigned seconds) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        engine.setDrawing(drawn);
        quiet(500);
        settle();
        keep(-1, "");
        readRules();
        while (std::chrono::steady_clock::now() < until && won < 0 && (mostTries == 0 || rollouts < mostTries) && !stopped()) {
            if (rollouts % 150 == 0) plan();
            if (firstPlanSteps == 0 && planFound) {
                firstPlanSteps = planSteps;
                firstPlanScenes = planScenes;
            }
            int at = choose();
            ++cells[size_t(at)].picks;
            ++rollouts;
            try {
                putBack(cells[size_t(at)].state, 1);  // (the menu of a game just lost must not lie
                                                      // over the state gone back to)
                quiet(300);
                settle();
                int steps = krol::UniformInt<int>(6, 24)(random);
                // Most times, a state that has what a next step needs walks to where the step is taken.
                std::deque<std::pair<std::string, uint16_t>> walk;
                const std::set<uint16_t> to = whereTo(cells[size_t(at)]);
                if (!to.empty() && krol::UniformInt<int>(0, 4)(random) != 0) {
                    for (auto& leg : wayBetween(engine.currentScene().scene, to)) walk.push_back(std::move(leg));
                    steps += int(walk.size());
                    if (!walk.empty()) ++walks;
                }
                for (int step = 0; step < steps && won < 0 && !stopped(); ++step) {
                    const uint16_t sceneBefore = engine.currentScene().scene;
                    passedNow.clear();
                    std::string action;
                    if (!walk.empty() && engine.screenName() == "game" && engine.choiceCount() == 0) {
                        const uint16_t expected = walk.front().second;
                        action = tapAt(walk.front().first);
                        walk.pop_front();
                        if (engine.currentScene().scene != expected) walk.clear();
                        else if (walk.empty()) ++arrivals;
                    } else {
                        walk.clear();
                        action = act();
                    }
                    if (action.rfind("tap ", 0) == 0 && action.find('\n') == std::string::npos && action.find('@') == std::string::npos &&
                        engine.screenName() == "game" && engine.currentScene().scene != sceneBefore) {
                        moves[sceneBefore][action] = engine.currentScene().scene;
                        passed[{sceneBefore, action}] = passedNow;
                    }
                    const std::string screen = engine.screenName();
                    if (mostTries != 0) {
                        std::string flat = action;
                        std::replace(flat.begin(), flat.end(), '\n', ';');
                        trace += std::to_string(rollouts) + " " + std::to_string(sceneBefore) + " > " +
                                 std::to_string(engine.currentScene().scene) + " " + screen + " " + flat + "\n";
                    }
                    if (screen == "credits") {
                        won = keep(at, action);
                        break;
                    }
                    if (screen != "game" || lostSeen) {  // the menu: the game was lost here
                        lostSeen = false;
                        ++dead;
                        ++cells[size_t(at)].lost;
                        ++deadAt["from scene " + std::to_string(cells[size_t(at)].scene) + " by '" + action + "' to the " + screen + " screen"];
                        break;
                    }
                    const size_t before = cells.size();
                    at = keep(at, action);
                    pendingFresh = 0;
                    // A state met again is put back as it was kept: what follows then follows from the kept
                    // state itself, and not from one that only looks the same.
                    if (cells.size() == before) putBack(cells[size_t(at)].state, 2);
                }
            } catch (const std::exception& ex) {
                problems.insert("scene " + std::to_string(engine.currentScene().scene) + ": error: " + ex.what());
            }
        }
    }

    // Whether a kept state, left alone, is still in play after two and a half minutes of the game's time.
    bool standsAlone(int cell) {
        try {
            engine.restore(cells[size_t(cell)].state);
            engine.backToGame();
            for (int second = 0; second < 150; ++second) {
                quiet(1000);
                if (engine.screenName() == "menu" || engine.screenName() == "credits") return false;
            }
        } catch (const std::exception&) {
            return false;
        }
        return true;
    }

    void putBack(const Bytes& state, uint8_t how) {
        engine.restore(state);
        engine.backToGame();
        pendingFresh = how;
        pendingSeed = ++seedsGiven * 2654435761u + 12345u;
        engine.seed(pendingSeed);
    }
    uint32_t seedsGiven = 0;

    // The way to a kept state as lines that redo() goes again exactly: each action as it was noted, with
    // "fresh SEED" or "again SEED" before one that was begun by putting the parent's state back.
    std::vector<std::string> lineage(int cell) const {
        std::vector<std::string> lines;
        for (int at = cell; at >= 0 && cells[size_t(at)].parent >= 0; at = cells[size_t(at)].parent) {
            const Cell& c = cells[size_t(at)];
            lines.push_back(c.action);
            if (c.fresh != 0) lines.push_back(std::string(c.fresh == 1 ? "fresh " : "again ") + std::to_string(c.seed));
        }
        return std::vector<std::string>(lines.rbegin(), lines.rend());
    }

    // Does again what a line of a lineage says, exactly as it was first done. False for a line it does not know.
    bool redo(const std::string& line) {
        Unnoted inside(unnoted_);  // (the line stands for all it does)
        std::istringstream in(line);
        std::string word, first;
        in >> word;
        if (word.empty() || word[0] == '#') return true;
        if (word != "fresh" && word != "again") aheadJustDone_ = false;
        // ("reload": the game saved and loaded where it stands, as a player may, and a moment let pass; where a way
        // made in stretches joins one stretch to the next, each having begun from the last one's saved game.)
        // ("seed N": the chances dealt from seed N from here on, nothing put back: as a script's own "seed" line, so
        // that a way made in one run with seed lines between its stretches goes again the same.)
        if (word == "seed") {
            uint32_t seed = 0;
            in >> seed;
            engine.seed(seed);
            return true;
        }
        if (word == "reload") {
            const Bytes state = engine.save();
            engine.restore(state);
            engine.backToGame();
            quiet(33, 33);
            return true;
        }
        if (word == "fresh" || word == "again") {
            uint32_t seed = 0;
            in >> seed;
            // (Right after "ahead", which has just put the game back as the drive did, it is not put back again.)
            if (!aheadJustDone_) {
                const Bytes state = engine.save();
                engine.restore(state);
                engine.backToGame();
            }
            aheadJustDone_ = false;
            engine.seed(seed);
            if (word == "fresh") {
                quiet(300);
                settle();
            }
        } else if (word == "tap") {
            in >> first;
            std::string unused;
            if (!first.empty() && first[0] == '@') phoneTap(first.substr(1), unused);
            else tapAt(line);
        } else if (word == "tapwhile") {
            // ("tapwhile NAME SCENE MS": the place the running puzzle names pressed, then MS let run, again and again
            // while the game stays in SCENE: a puzzle played to its end by its named points, the same way whatever its
            // chances deal. While the place is not named (the puzzle busy), MS are let run; twenty such in a row end
            // it.)
            // ("tapwhile NAME SCENE MS LATE": a place newly named is pressed only after LATE more milliseconds, if it
            // is still named then: a film's place pressed well inside the frames that give it, not on its first.)
            std::string name;
            int scene = 0;
            uint32_t ms = 1000, late = 0;
            in >> name >> scene >> ms;
            if (!(in >> late)) late = 0;
            if (!name.empty() && name[0] == '@') name.erase(0, 1);
            std::string unused;
            int idle = 0;
            for (int turns = 0; turns < 4000 && idle < 20 && engine.currentScene().scene == uint16_t(scene) &&
                                engine.screenName() == "game";
                 ++turns) {
                int32_t px = 0, py = 0;
                if (late > 0 && engine.testPoint(name, px, py)) quiet(late);
                idle = phoneTap(name, unused) ? 0 : idle + 1;
                quiet(ms);
            }
        } else if (word == "quietstep") {
            // ("quietstep MS": how long a step of quiet play is from here on, as krolrun's "step" sets it: a puzzle whose
            // pieces slide is played in steps of a frame; "quietstep 0" goes back to the default.)
            uint32_t ms = 0;
            in >> ms;
            quietStepMs = ms == 0 ? kQuietStepMs : ms;
        } else if (word == "typewhile") {
            // ("typewhile NAME SCENE MS": the first character of the text the running puzzle gives under NAME typed,
            // then MS let run, again and again while the game stays in SCENE; while it gives none, MS are let run, and
            // a hundred such in a row end it.)
            std::string name;
            int scene = 0;
            uint32_t ms = 300;
            in >> name >> scene >> ms;
            if (!name.empty() && name[0] == '@') name.erase(0, 1);
            int idle = 0;
            for (int turns = 0; turns < 4000 && idle < 100 && engine.currentScene().scene == uint16_t(scene) &&
                                engine.screenName() == "game";
                 ++turns) {
                const std::string text = engine.testText(name);
                if (text.empty()) {
                    ++idle;
                } else {
                    idle = 0;
                    engine.key(uint8_t(text[0]));
                }
                quiet(ms);
            }
        } else if (word == "ahead") {
            // (The drive's look ahead before it keeps a state, gone again: the game run on as there, then put back. What
            // a saved game does not hold, as the sounds of a game whose load keeps them, is left as the look ahead
            // left it, so the way goes on alike.)
            const Bytes here = engine.save();
            const bool lostBefore = lostSeen, wonBefore = wonSeen;
            const std::vector<uint16_t> passedBefore = passedNow;
            for (int second = 0; second < 150 && engine.screenName() == "game"; ++second) quiet(1000);
            lostSeen = lostBefore;
            wonSeen = wonBefore;
            passedNow = passedBefore;
            engine.restore(here);
            engine.backToGame();
            aheadJustDone_ = true;
            return true;
        } else if (word == "map") {
            // (Game 1: the map screen opened, by the record named or, for -1, by the frame's map button, and the place
            // named clicked once the pointer, which crosses the map at its own pace, has come to it.)
            int place = 0, record = -1;
            in >> place >> record;
            int32_t x = 0, y = 0;
            const auto click = [&]() {
                engine.pointer(x, y, false);
                quiet(100);
                engine.pointer(x, y, true);
                quiet(100);
                engine.pointer(x, y, false);
            };
            if (!engine.mapScreenOpen()) {
                Rect r;
                // (A record that opens it, on another frame of a view that turns: the view turned until it shows, as
                // holding at the view's right edge turns it.)
                const uint16_t scene = engine.currentScene().scene;
                if (record >= 0 && !engine.recordPlace(scene, uint16_t(record), r) && engine.viewFrames() > 1) {
                    const Rect view = engine.shownViewport();
                    // (A view that does not wrap stops at its end: the other edge is held from there.)
                    // (Game V01: its turning strips reach off the view, where no place of the scene lies under them.)
                    const bool offView = engine.has(Feature::mapFixedScenes);
                    const int32_t rightEdge = offView ? view.right + 12 : view.right - 4, leftEdge = offView ? view.left - 12 : view.left + 3;
                    int32_t edgeX = rightEdge;
                    for (uint32_t turn = 0; turn < engine.viewFrames() * 3 && !engine.recordPlace(scene, uint16_t(record), r) &&
                                            engine.currentScene().scene == scene && engine.screenName() == "game"; ++turn) {
                        const uint32_t frameBefore = engine.currentScene().frame;
                        engine.pointer(edgeX, (view.top + view.bottom) / 2, true);
                        quiet(300);
                        engine.pointer(edgeX, (view.top + view.bottom) / 2, false);
                        quiet(200);
                        if (engine.currentScene().frame == frameBefore) edgeX = edgeX == rightEdge ? leftEdge : rightEdge;
                    }
                }
                if (record >= 0 && engine.recordPlace(engine.currentScene().scene, uint16_t(record), r)) {
                    x = (r.left + r.right) / 2;
                    y = (r.top + r.bottom) / 2;
                } else if (!engine.mapPoint(-1, x, y)) {
                    return false;
                }
                click();
                quiet(600);
            }
            if (!engine.mapScreenOpen() || !engine.mapPoint(place, x, y)) return false;
            engine.pointer(x, y, false);
            quiet(3000);
            // (Game V01: the pointer is put at the map's start point once its button's pictures have run: moved to
            // the place again from there.)
            if (engine.has(Feature::mapFixedScenes)) {
                engine.pointer(x, y, false);
                quiet(200);
            }
            click();
            quiet(600);
            // (Game V01: the button's pictures run back before the place's scene is entered.)
            for (int tenth = 0; tenth < 100 && engine.has(Feature::mapFixedScenes) && engine.mapScreenOpen() && engine.screenName() == "game"; ++tenth) quiet(100);
            settle();
        } else if (word == "choose") {
            // ("choose N to SCENE": the reply that leads to that scene, if one on offer does, the Nth first; else the Nth.)
            int index = 0;
            std::string to;
            unsigned scene = 0;
            in >> index >> to >> scene;
            if (to == "to") {
                const std::vector<uint16_t> lead = engine.choiceScenes();
                const bool nth = index >= 0 && size_t(index) < lead.size() && lead[size_t(index)] == scene;
                for (size_t i = 0; !nth && i < lead.size() && i < engine.choiceCount(); ++i) {
                    if (lead[i] == scene) {
                        index = int(i);
                        break;
                    }
                }
            }
            const uint32_t talkerBefore = engine.talker();
            const uint16_t sceneBefore = engine.currentScene().scene;
            engine.choose(index);
            quiet(600);
            // (Game V01: the replies stay on show while the one picked is said: the talk is let run until its line is
            // over and the game has gone on from it.)
            for (int tenth = 0; tenth < 600 && engine.has(Feature::mapFixedScenes) && talkerBefore != 0xFFFFFFFFu && engine.talker() == talkerBefore &&
                                engine.currentScene().scene == sceneBefore && engine.screenName() == "game"; ++tenth) {
                quiet(100);
            }
            settle();
        } else if (word == "await") {
            // (Something that comes about by itself: the game is let run until what it has changes (its scene,
            // a flag, an item) and no further, so that a film that follows is not run through unwatched.)
            int seconds = 30;
            in >> seconds;
            const uint64_t before = engine.stateNumber();
            for (int tenth = 0; tenth < seconds * 10 && engine.stateNumber() == before && engine.screenName() == "game"; ++tenth) quiet(100);
            // (With a step of quiet play finer than the default, set for a game with moments timed to a film, the
            // pause after the change is one step: what follows may have to be pressed at once.)
            quiet(quietStepMs == kQuietStepMs ? 300 : quietStepMs);
        } else if (word == "film") {
            // (A place of a film that sets a flag: pressed where it is, followed while the button is down, let go.)
            int flag = 0;
            in >> flag;
            const std::string name = "iv:flag:" + std::to_string(flag);
            int32_t x = 0, y = 0;
            // (Games 10 and 11: a place just come is pressed a little later, inside the frames that give it: on its first
            // frame the click goes to the place before it.)
            if ((engine.gameCode() == "10" || engine.gameCode() == "11") && engine.testPoint(name, x, y)) quiet(150);
            if (engine.testPoint(name, x, y)) {
                engine.pointer(x, y, true);
                quiet(100);
                engine.testPoint(name, x, y);
                engine.pointer(x, y, false);
            }
            quiet(600);
            settle();
        } else if (word == "drive") {
            unsigned scene = 0;
            in >> scene;
            driveTo(uint16_t(scene));
        } else if (word == "lead") {
            // (The chase, driven: the pointer is held on the point the puzzle names to drive at, for as long
            // as it names one and the scene stays, up to so many milliseconds.)
            uint32_t ms = 0;
            in >> ms;
            const uint16_t from = engine.currentScene().scene;
            int32_t x = 0, y = 0;
            bool down = false;
            // (Held up against something, as the snowmobile against a tree, it is backed off by the down arrow and
            // driven on, as driveTo does: longer each time it is held up near the same place.)
            std::string carWas;
            int still = 0;
            HeldUp held;
            // (Game 16's snowmobile is steered by the arrows, turned toward the point named and driven on once it
            // faces it more or less: its pointer steering takes a move of the pointer, and a press near the
            // snowmobile stands for the space bar. Going forward, left turns it toward a larger heading, right a
            // smaller; it goes along its heading in the usual way of angles, up the screen at ninety.)
            const bool byKeys = anyCursorFlagTests();
            for (uint32_t gone = 0; gone < ms && engine.currentScene().scene == from && engine.screenName() == "game" && engine.testPoint("lead", x, y); gone += 100) {
                int32_t cx = 0, cy = 0;
                if (byKeys && engine.testPoint("car", cx, cy) && !engine.testText("heading").empty()) {
                    const double want = std::atan2(-double(y - cy), double(x - cx)) * 180 / 3.14159265358979;
                    const double off = std::remainder(want - std::atof(engine.testText("heading").c_str()), 360.0);
                    // (A press turns it for at least a seventh of a second, some 25 degrees: small corrections are made
                    // every other tenth only, so that it does not swing past the point and back.)
                    if (std::fabs(off) > 40 || (std::fabs(off) > 12 && (gone / 100) % 2 == 0)) {
                        engine.keyDown(off > 0 ? Engine::Key::Left : Engine::Key::Right);
                    }
                    // (Full throttle but when it faces away from the point, where only a slow snowmobile is pushed on:
                    // the other runs nearly as fast as the snowmobile's top speed, and a throttle held back loses it.)
                    int32_t nowX = 0, nowY = 0, wasX = 0, wasY = 0;
                    std::sscanf(engine.testText("car").c_str(), "%d,%d", &nowX, &nowY);
                    std::sscanf(carWas.c_str(), "%d,%d", &wasX, &wasY);
                    const bool quick = !carWas.empty() && std::hypot(double(nowX - wasX), double(nowY - wasY)) > 5;
                    if (std::fabs(off) < 90 || !quick) engine.keyDown(Engine::Key::Up);
                } else {
                    engine.pointer(x, y, true);
                    down = true;
                }
                quiet(100);
                const std::string at = engine.testText("car");
                if (at.empty() || at != carWas) {
                    carWas = at;
                    still = 0;
                } else if (++still >= 15) {
                    engine.pointer(x, y, false);
                    down = false;
                    gone += uint32_t(1000 * backOff(at, held));
                    still = 0;
                }
            }
            if (down) engine.pointer(x, y, false);
            quiet(3000);
            settle();
        } else if (word == "drag") {
            // (Pressed at one point, moved to another a little at a time with the button down, and let go: as a player
            // drags a picture across.)
            int32_t x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            in >> x1 >> y1 >> x2 >> y2;
            engine.pointer(x1, y1, true);
            quiet(100);
            for (int k = 1; k <= 10; ++k) {
                engine.pointer(x1 + (x2 - x1) * k / 10, y1 + (y2 - y1) * k / 10, true);
                quiet(kExplorerFrameMs);
            }
            engine.pointer(x2, y2, false);
            quiet(300);
        } else if (word == "follow") {
            // (The pointer held on a point the puzzle names, wherever it moves to, for so many milliseconds
            // at most, while the puzzle names it and the scene stays.)
            std::string name;
            uint32_t ms = 0;
            in >> name >> ms;
            const uint16_t from = engine.currentScene().scene;
            int32_t x = 0, y = 0;
            bool down = false;
            for (uint32_t gone = 0; gone < ms && engine.currentScene().scene == from && engine.screenName() == "game" && engine.testPoint(name, x, y); gone += 33) {
                engine.pointer(x, y, true);
                down = true;
                quiet(33, 33);
            }
            if (down) engine.pointer(x, y, false);
            quiet(300);
        } else if (word == "hover") {
            // ("hover NAME MS": the pointer moved, with no button down, onto a point the puzzle names, wherever it
            // moves to, for so many milliseconds at most, while the puzzle names it and the scene stays.)
            std::string name;
            uint32_t ms = 0;
            in >> name >> ms;
            if (!name.empty() && name[0] == '@') name.erase(0, 1);
            const uint16_t from = engine.currentScene().scene;
            int32_t x = 0, y = 0;
            for (uint32_t gone = 0; gone < ms && engine.currentScene().scene == from && engine.screenName() == "game" && engine.testPoint(name, x, y); gone += 33) {
                engine.pointer(x, y, 0u);
                quiet(33, 33);
            }
            quiet(300);
        } else if (word == "keysteer") {
            // ("keysteer SCENE MS": the arrow keys held as the running puzzle's "steer" text says, a frame at a time,
            // and the space bar pressed for "serve", while the game stays in SCENE, for MS milliseconds at most or
            // until the puzzle says nothing.)
            int scene = 0;
            uint32_t ms = 0;
            in >> scene >> ms;
            const auto hold = [&](bool left, bool right) {
                engine.windowsKey(37, left);
                engine.windowsKey(39, right);
            };
            // (A puzzle that names its key ("key:N", "none") has that key held, the one before let go.)
            int heldKey = -1;
            for (uint32_t gone = 0; gone < ms && engine.currentScene().scene == uint16_t(scene) && engine.screenName() == "game"; gone += 33) {
                const std::string steer = engine.testText("steer");
                if (steer.empty()) break;
                if (steer == "none" || steer.rfind("key:", 0) == 0) {
                    const int want = steer == "none" ? -1 : std::atoi(steer.c_str() + 4);
                    if (want != heldKey) {
                        if (heldKey >= 0) engine.windowsKey(uint8_t(heldKey), false);
                        if (want >= 0) engine.windowsKey(uint8_t(want), true);
                        heldKey = want;
                    }
                    quiet(33, 33);
                    continue;
                }
                hold(steer == "left", steer == "right");
                if (steer == "serve") engine.key(uint8_t(' '));
                quiet(33, 33);
            }
            if (heldKey >= 0) engine.windowsKey(uint8_t(heldKey), false);
            else hold(false, false);
            quiet(300);
        } else if (word == "move") {
            // (The pointer moved there with no button down: "move X Y", or "move @NAME" to a point the puzzle names.)
            std::string what;
            in >> what;
            int32_t x = 0, y = 0;
            bool known = true;
            if (!what.empty() && what[0] == '@') known = engine.testPoint(what.substr(1), x, y);
            else {
                x = std::atoi(what.c_str());
                in >> y;
            }
            if (known) engine.pointer(x, y, 0u);
            quiet(100);
        } else if (word == "rclick") {
            // ("rclick X Y", or "rclick @NAME" at a point the running puzzle names.)
            int32_t x = 0, y = 0;
            std::string what;
            in >> what;
            if (!what.empty() && what[0] == '@') {
                if (!engine.testPoint(what.substr(1), x, y)) {
                    quiet(100);
                    return true;
                }
            } else {
                x = std::atoi(what.c_str());
                in >> y;
            }
            engine.pointer(x, y, uint32_t(Engine::kRightButton));
            quiet(100);
            engine.pointer(x, y, 0u);
            quiet(100);
        } else if (word == "answer") {
            // (What the puzzle says is to be typed, typed: the text is the game's and is not written in the way.)
            for (char c : engine.testText("answer")) {
                engine.key(uint8_t(c));
                quiet(2 * kQuietStepMs);
            }
            quiet(4000);
            settle();
        } else if (word == "erase") {
            // (What the box holds already, typed on an earlier visit and kept, taken back before the answer goes in.)
            for (int n = 0; n < 40 && !engine.testText("typed").empty(); ++n) {
                engine.key(8);
                quiet(2 * kQuietStepMs);
            }
            settle();
        } else if (word == "enter") {
            // (The answer typed, given in: some quizzes take a box's answer only on the key that ends it.)
            engine.key(13);
            quiet(4000);
            settle();
        } else if (word == "solve") {
            while (engine.testSolve()) { quiet(600); settle(); }
        } else if (word == "clock") {
            unsigned minutes = 0;
            in >> minutes;
            engine.setPlayerMinutes(minutes);
        } else if (word == "hold") {
            int32_t x = 0, y = 0;
            uint32_t ms = 0;
            in >> x >> y >> ms;
            engine.pointer(x, y, true);
            quiet(ms);
            engine.pointer(x, y, false);
            quiet(200);
        } else if (word == "hold-item") {
            int item = -1;
            in >> item;
            engine.setHeldItem(int16_t(item));
            quiet(kExplorerFrameMs);
        } else if (word == "phone") {
            // (A press on the bar's phone button, as a player's: refused wherever the bar refuses it.)
            std::string unused;
            if (!phoneTap("bar:phone", unused)) {
                driveTrace.push_back("  (no phone button on the bar here)");
                quiet(300);
            }
        } else if (word == "call-entry") {
            // (Game 17: the cell phone's dialog shown, and the line of the book's entry
            // pressed, as a click on it is.)
            std::string name;
            std::getline(in >> std::ws, name);
            // (Not while a talk has the floor or replies are on offer: the phone is the player's between talks.)
            if (engine.talker() != 0xFFFFFFFFu || engine.choiceCount() > 0) {
                driveTrace.push_back("  (no call while a talk has the floor: record " + std::to_string(engine.talker() & 0xFFFFu) + " of scene " +
                                     std::to_string(engine.talker() >> 16) + ", " + std::to_string(engine.choiceCount()) + " replies on offer)");
                quiet(300);
                return true;
            }
            ndui::Panel* dialog = nullptr;
            if (!engine.panels().control(name, &dialog) || !dialog) {
                driveTrace.push_back("  (no line " + name + " in the phone)");
                return false;
            }
            if (!dialog->visible()) {
                // (Opened as the player opens it: by the interface's control that shows it, if that takes a press now.
                // A scene that keeps the phone away, as a puzzle does, takes no call.)
                std::string opener;
                for (const ndui::Panel& panel : engine.panels().all()) {
                    for (const ndui::Control& c : panel.children) {
                        for (const ndui::Action& act : c.actions) {
                            if (act.type == ndui::kShow && act.victim == dialog->name() && opener.empty()) opener = c.name;
                        }
                    }
                }
                if (opener.empty() || !engine.panels().press(opener)) {
                    driveTrace.push_back("  (the phone is not to be had here: " + (opener.empty() ? std::string("nothing opens it") : opener + " takes no press now") + ")");
                    quiet(300);
                    return true;
                }
                quiet(300);
                if (!dialog->visible()) return true;
            }
            const bool pressed = engine.panels().press(name);
            quiet(600);
            // (A line that took no call leaves the dialog shown, which holds the game: it is put away again.)
            if (!pressed) {
                const ndui::Control* line = engine.panels().control(name);
                driveTrace.push_back("  (the line " + name + " took no press: dialog " + (dialog->visible() ? "shown" : "hidden") +
                                     (dialog->input ? "" : ", no input") + (line && !line->visible ? ", line hidden" : "") + (line && !line->enabled ? ", line disabled" : "") + ")");
            }
            if (!pressed && dialog->visible()) {
                engine.panelCommand(ndui::kHide, dialog->name(), "", 0);
                quiet(300);
            }
            settle();
        } else if (word == "view-item") {
            int item = -1;
            in >> item;
            engine.setHeldItem(-1);
            engine.takeItem(int16_t(item));
            quiet(600);
            settle();
        } else if (word == "wait") {
            uint32_t ms = 0;
            in >> ms;
            quiet(ms);
        } else if (word == "settle") {
            settle();
        } else if (word == "ready") {
            // (The game let run while a film or a scene effect has left the pointer's step out, the pointer hidden and
            // a click doing nothing, until the pointer comes back: a minute at most.)
            for (uint32_t waited = 0; waited < 60000 && engine.filmPointerOffNow(); waited += quietStepMs) quiet(quietStepMs);
        } else {
            return false;
        }
        return true;
    }

    // ── driving one game forward along the plan ──
    //
    // The other way to use the rules: no kept states picked by chance, but one game, taken from where it stands
    // to the win a step at a time. At each step the rules are worked forward from what the game has now (its
    // scene, its set flags, its items) until the win is reached, and traced back from the win to the rules that
    // are needed; of those, the one that is nearest and gives something other than a scene is made for, by the
    // chain of scene-entering rules that leads to it, and the first rule of that chain is carried out. A rule that
    // does not bring about what it should three times is left out of the planning. Every action is noted as a
    // line that redo() goes again exactly.
    std::map<int, int> failedRules;
    std::set<uint32_t> doomed;  // scenes (and flags of a scene) from which every way on ends in the loss
    std::set<int> losing;       // the rules that give one of them: never part of a plan

    // The game was lost in this scene. A scene all of whose ways on lead to a scene already known to end in
    // the loss ends in it too, and so does a flag of a scene that only such a way on asks for; this is worked
    // back until nothing more is found. (A scene with a way back to where it was opened from is not counted.)
    size_t noteLossAt(uint16_t scene) {
        if (!doomed.insert(scene).second) return 0;
        const size_t before = losing.size();
        for (bool more = true; more;) {
            more = false;
            std::map<uint32_t, std::pair<int, int>> ways;  // scene or scene's flag -> (ways on, of them to the loss)
            std::set<uint32_t> open;
            for (const Rule& rule : rules) {
                if (rule.scene == kAnywhere) continue;
                if (rule.back) open.insert(rule.scene);
                const bool toScene = rule.gives < 0x10000u, toLocal = rule.gives >= 0x1000000u;
                if (!toScene && !toLocal) continue;
                const bool bad = doomed.count(rule.gives) != 0;
                bool asked = false;
                for (const std::vector<uint32_t>& group : rule.need) {
                    for (uint32_t thing : group) {
                        if (thing < 0x1000000u) continue;
                        asked = true;
                        if (toScene) {
                            ++ways[thing].first;
                            if (bad) ++ways[thing].second;
                        }
                    }
                }
                // (A way on that asks for a flag of the scene is counted for the scene through that flag.)
                if (toScene && !asked) {
                    ++ways[rule.scene].first;
                    if (bad) ++ways[rule.scene].second;
                }
            }
            // (A flag of the scene that no way on asks for leads nowhere and is no way on itself.)
            for (const Rule& rule : rules) {
                if (rule.scene == kAnywhere || rule.gives < 0x1000000u) continue;
                const auto leads = ways.find(rule.gives);
                if (leads == ways.end() || leads->second.first == 0) continue;
                ++ways[rule.scene].first;
                if (doomed.count(rule.gives)) ++ways[rule.scene].second;
            }
            for (const auto& entry : ways) {
                if (entry.second.first == 0 || entry.second.first != entry.second.second) continue;
                if (entry.first < 0x10000u && open.count(entry.first)) continue;
                more = doomed.insert(entry.first).second || more;
            }
        }
        for (size_t i = 0; i < rules.size(); ++i) {
            if (doomed.count(rules[i].gives)) losing.insert(int(i));
        }
        return losing.size() - before;
    }
    std::vector<std::string> driven;
    std::map<uint64_t, uint32_t> replyTurns;
    size_t drivePlanSteps = 0;
    // Where a drive's report of the frontier is written (frontier.txt in the output folder, set by the test tool), when
    // planning finds no way to the win; at most once a drive. Test tools only: this header is not compiled into a
    // distributed build.
    std::string frontierPath;
    std::string frontierText;  // (the latest planning that saw no way to the win; kept in memory,
                               // written by writeFrontier)
    // Called by the test tool when a drive ends: writes frontierPath if the drive ended with no plan to the win, once.
    void writeFrontier(bool won) const {
        if (frontierPath.empty() || frontierText.empty() || won || drivePlanSteps != 0) return;
        if (std::FILE* f = std::fopen(frontierPath.c_str(), "w")) {
            std::fputs(frontierText.c_str(), f);
            std::fclose(f);
        }
    }
    // The scenes that hand over to another character as they are entered (a record with no conditions setting whose
    // turn it is: game 15's calls between Nancy and the brothers). Going into one is a change of
    // character, as setting the flag is.
    // (Game 17) Flags that, once set, shut other steps for good: some step wants each clear, and no record clears it.
    // Such a flag is set in a plan only once nothing else is to be had, so that the steps it shuts are taken first, as
    // a puzzle's way out before its solving: game 17's build puzzle at 3517, solved, sets a flag that the talks in 1500
    // want clear, and its way out gives what they want.
    std::set<uint32_t> lastingBlocks_;
    bool lastingBlocksKnown_ = false;
    const std::set<uint32_t>& lastingBlocks() {
        if (lastingBlocksKnown_) return lastingBlocks_;
        lastingBlocksKnown_ = true;
        if (engine.gameCode() != "17") return lastingBlocks_;
        std::set<uint32_t> cleared, wantedClear;
        for (const Rule& r : rules) {
            if (isClear(r.gives) && r.gives - kClear < 0x10000u) cleared.insert(0x10000u + (r.gives - kClear));
            for (uint32_t f : r.forbid) {
                if (f >= 0x10000u && f < 0x20000u) wantedClear.insert(f);
            }
        }
        for (uint32_t f : wantedClear) {
            if (cleared.count(f) == 0 && !sceneFlag(f)) lastingBlocks_.insert(f);
        }
        return lastingBlocks_;
    }
    // (Pre-computed conflict ordering for the one-at-a-time blocking: blockingConflicts_[B] = set of lasting-block
    // items that must already be in have before B may fire, because some rule needs one of them and forbids B.)
    std::map<uint32_t, std::set<uint32_t>> blockingConflicts_;
    bool blockingConflictsKnown_ = false;
    const std::map<uint32_t, std::set<uint32_t>>& blockingConflicts() {
        if (blockingConflictsKnown_) return blockingConflicts_;
        blockingConflictsKnown_ = true;
        const auto& lb = lastingBlocks();
        for (const Rule& r : rules) {
            std::vector<uint32_t> needsBlocking;
            for (const auto& group : r.need) {
                for (uint32_t n : group) {
                    if (lb.count(n)) needsBlocking.push_back(n);
                }
            }
            if (needsBlocking.empty()) continue;
            for (uint32_t f : r.forbid) {
                if (lb.count(f)) {
                    for (uint32_t nb : needsBlocking) blockingConflicts_[f].insert(nb);
                }
            }
        }
        return blockingConflicts_;
    }
    const std::set<uint16_t>& handOverScenes() {
        if (!handOverScenesKnown_) {
            handOverScenesKnown_ = true;
            for (const Rule& r : rules) {
                if (r.scene == kAnywhere || !r.need.empty()) continue;
                for (int16_t f : playerFlags()) {
                    if (f != 0 && r.gives == thingFor('f', f)) handOverScenes_.insert(r.scene);
                }
            }
        }
        return handOverScenes_;
    }
    std::set<uint16_t> handOverScenes_;
    std::set<uint16_t> timerScenes_;  // (the scenes with a record that tests a timer running out)
    std::set<size_t> watchedTimers_;  // (the timers those records test)
    std::vector<int16_t> warmers_;    // (items whose close-up holds back such a timer: game 16's Toasty Pack)
    uint16_t coldWarned_ = kNoScene;  // (the scene last noted as having no way to warm up)
    bool warming_ = false;            // (on the way back indoors: the steps taken then do not warm up again)
    std::set<uint16_t> timerSetters_; // (the scenes with a record that sets a timer going, holds it or stops it)
    std::map<uint16_t, std::vector<std::pair<int, int>>> timerActs_;  // (by scene: timer and
                                                                      // command of each timer record)
    // (refills: only a scene that gives the time back, clearing the timer or taking time from it; one that only holds
    // it keeps the cold from running while the player stands there, and gives nothing back. Game 16's way into the snow
    // fort holds the cold, and the fight sends Nancy out again with as little as she came in with.)
    bool warmingScene(uint16_t scene, bool refills = false) {
        learnDoom();
        if (timerSetters_.count(scene) == 0) return false;
        // (Where the records tell what they do: a scene that clears, holds or takes time back from the cold's timer,
        // and neither starts it nor adds to it, as the cabin's stove does; not a snowmobile's stop in the woods, which
        // adds to the cold.)
        if (!timerActs_.empty()) {
            if (doomScenes().count(scene) != 0) return false;
            const std::set<size_t> deadly = deadlyTimers();
            bool warms = false;
            for (const auto& [timer, command] : timerActs_[scene]) {
                if (deadly.count(size_t(timer)) == 0) continue;
                if (command == 0 || command == 5) return false;
                warms = warms || command == 1 || command == 6 || (command == 4 && !refills);
            }
            if (!warms) return false;
        }
        for (const Rule& r : rules) {
            if (r.scene == scene && doomFlags_.count(r.gives) != 0) return false;
        }
        return true;
    }
    // The scenes that watch a timer running out, the timers they watch, and the items that hold one back: worked out
    // once from the records' conditions (24 and 25: a timer below or above a time; 22: a timer running).
    void learnTimers() {
        if (!timerScenes_.empty()) return;
        std::map<uint16_t, bool> timerControl, testsRunning;  // (by scene: a timer-control record;
                                                              // a test of a timer running)
        for (const std::string& line : engine.describeGame()) {
            std::istringstream words(line);
            int scene = -1, index = -1, type = -1;
            if (!(words >> scene >> index >> type)) continue;
            if (type > 0 && engine.mechanicName(uint8_t(type)).rfind("timer-control", 0) == 0) {
                timerControl[uint16_t(scene)] = true;
                timerSetters_.insert(uint16_t(scene));
                // (What the record does, where the facts tell it: 1 clears the timer, 4 holds it, 6 takes time
                // back from it; 0 starts it and 5 adds to it.)
                const size_t t = line.find(" t", line.rfind('|'));
                if (t != std::string::npos) {
                    int timer = -1, command = -1;
                    if (std::sscanf(line.c_str() + t + 2, "%d=%d", &timer, &command) == 2) {
                        timerActs_[uint16_t(scene)].push_back({timer, command});
                    }
                }
            }
            const size_t bar = line.find('|');
            if (bar == std::string::npos) continue;
            const std::string condition = " " + line.substr(bar + 1);
            for (size_t at = 0; at < condition.size(); ++at) {
                if (at > 0 && std::isdigit(static_cast<unsigned char>(condition[at - 1]))) continue;
                if (condition.compare(at, 3, "25:") == 0 || condition.compare(at, 3, "24:") == 0) {
                    timerScenes_.insert(uint16_t(scene));
                    watchedTimers_.insert(size_t(std::atoi(condition.c_str() + at + 3)));
                } else if (condition.compare(at, 3, "22:") == 0) {
                    testsRunning[uint16_t(scene)] = true;
                }
            }
        }
        for (size_t i = 0; i < engine.boot().items.size(); ++i) {
            const uint16_t at = engine.boot().items[i].scene;
            if (at != kNoScene && timerControl[at] && testsRunning[at]) warmers_.push_back(int16_t(i));
        }
        timerScenes_.insert(kNoScene);  // (worked out once)
    }
    // How long until a watched timer that runs now reaches its last alarm, read from the timer itself; -1 if none runs.
    // (Of the watched timers, those a record tests in setting a flag that ends the game count, where any does: game
    // 16's cold, which freezes Nancy, and not the warmth pack's own five minutes, which only end its warmth.)
    std::set<size_t> deadlyTimers() {
        if (deadlyTimersKnown_) return deadlyTimers_;
        deadlyTimersKnown_ = true;
        learnTimers();
        learnDoom();
        for (const std::string& line : engine.describeGame()) {
            const size_t bar = line.find('|');
            if (bar == std::string::npos) continue;
            const size_t bar2 = line.find('|', bar + 1);
            if (bar2 == std::string::npos) continue;
            const std::string condition = " " + line.substr(bar + 1, bar2 - bar - 1);
            const std::string effects = " " + line.substr(bar2 + 1);
            bool dooms = false;
            for (uint32_t f : doomFlags_) dooms = dooms || effects.find(" f" + std::to_string(f - 0x10000u + 1000u) + "=1") != std::string::npos;
            if (!dooms) continue;
            for (size_t at = 1; at + 3 <= condition.size(); ++at) {
                if (std::isdigit(static_cast<unsigned char>(condition[at - 1]))) continue;
                if (condition.compare(at, 3, "25:") == 0 || condition.compare(at, 3, "24:") == 0) {
                    const size_t t = size_t(std::atoi(condition.c_str() + at + 3));
                    if (watchedTimers_.count(t) != 0) deadlyTimers_.insert(t);
                }
            }
        }
        // (With no record to tell which, every watched timer is taken for the cold, as in game 16; not from game 17,
        // whose timers time talks and films: game 17's talk at 1100 runs one, which would be taken for the cold.)
        if (deadlyTimers_.empty() && (engine.gameCode() != "17" && engine.gameCode() != "18")) deadlyTimers_ = watchedTimers_;
        return deadlyTimers_;
    }
    // The scenes a flag that ends the game leads to, and those they lead to by themselves (game 16's frozen
    // scenes and the death scene after them).
    std::set<uint16_t> doomScenes() {
        if (doomScenesKnown_) return doomScenes_;
        doomScenesKnown_ = true;
        learnDoom();
        for (const Rule& r : rules) {
            if (r.gives >= 0x10000u || r.scene == kAnywhere) continue;
            for (const std::vector<uint32_t>& group : r.need) {
                if (group.size() == 1 && doomFlags_.count(group[0]) != 0) doomScenes_.insert(uint16_t(r.gives));
            }
        }
        for (bool more = true; more;) {
            more = false;
            for (const Rule& r : rules) {
                if (r.gives >= 0x10000u || r.back || doomScenes_.count(r.scene) == 0 || !r.need.empty()) continue;
                more = doomScenes_.insert(uint16_t(r.gives)).second || more;
            }
        }
        return doomScenes_;
    }
    bool doomScenesKnown_ = false;
    std::set<uint16_t> doomScenes_;
    bool deadlyTimersKnown_ = false;
    std::set<size_t> deadlyTimers_;

    int64_t coldLeftMs(uint32_t* whole = nullptr) {
        learnTimers();
        int64_t least = -1;
        for (size_t t : deadlyTimers()) {
            Timer& timer = engine.timer(t);
            // (A timer held goes on from where it was held: what is left of it is still all there is.)
            if (!timer.counting() && timer.state != Timer::kHeld) continue;
            // (Counted to the first alarm that sets anything, not the last: game 16's cold sets its first mark at seven
            // minutes, after which the way into a shelter, as the cabin at the woods' edge, sends Nancy to freeze.)
            uint32_t last = 0;
            for (const Timer::Alarm& a : timer.alarms) {
                if (!a.flags.empty() && a.atMs > timer.elapsedMs && (last == 0 || a.atMs < last)) last = a.atMs;
            }
            if (last == 0) continue;
            const int64_t left = int64_t(last) - int64_t(timer.elapsedMs);
            if (least < 0 || left < least) {
                least = left;
                if (whole) *whole = last;
            }
        }
        return least;
    }
    // Where a watched timer is running low in a scene that watches it, warms up first: with an item that holds the
    // timer back, if one is carried, else by the shortest known way to a scene that watches no timer. (Game 16: the
    // cold runs out ten minutes out of doors, twenty on a mild day; a Toasty Pack holds it back five minutes.)
    // Whether the cold counts where the player stands: in a scene that watches it, or in any other while a watched
    // timer runs, but for one that holds it back. (Game 16's snow fort tests no timer, yet the cold runs on through
    // its fight from the woods outside, and is all but gone when the fight sends Nancy back out.)
    bool coldCountsHere() {
        learnTimers();
        const uint16_t here = engine.currentScene().scene;
        if (timerScenes_.count(here) != 0) return true;
        return coldLeftMs() >= 0 && !warmingScene(here);
    }
    bool coldLow() const {
        Explorer& self = *const_cast<Explorer*>(this);
        self.learnTimers();
        if (!self.coldCountsHere()) return false;
        uint32_t whole = 0;
        const int64_t left = self.coldLeftMs(&whole);
        return left >= 0 && left <= std::max<int64_t>(60000, int64_t(whole) * 3 / 10);
    }
    bool warmUp() {
        learnTimers();
        const uint16_t here = engine.currentScene().scene;
        // (Out of doors, or anywhere the cold has not been given back, a scene that only holds it among them.)
        if (timerScenes_.count(here) == 0 && !(coldLeftMs() >= 0 && !warmingScene(here, true))) return false;
        uint32_t whole = 0;
        const int64_t left = coldLeftMs(&whole);
        if (std::getenv("KROL_COLD_SAY")) {
            std::string all;
            for (size_t t : watchedTimers_) {
                const Timer& timer = engine.timer(t);
                all += " t" + std::to_string(t) + "=" + std::to_string(int(timer.state)) + "/" + std::to_string(timer.elapsedMs) + "/" + std::to_string(timer.alarms.size());
            }
            std::fprintf(stderr, "cold in %u: left %lld of %u;%s\n", unsigned(here), (long long)left, whole, all.c_str());
        }
        if (left < 0 || left > std::max<int64_t>(60000, int64_t(whole) * 3 / 10)) return false;
        for (int16_t item : warmers_) {
            if (!engine.hasItem(item)) continue;
            if (usedThroughStack(item)) leaveCloseUp(true);
            if (usedThroughStack(item) && stackHeldHere()) continue;
            driveTrace.push_back("  the cold runs low (" + std::to_string(left / 1000) + " s left): warmed with item " + std::to_string(item));
            doNoted("view-item " + std::to_string(item));
            leaveCloseUp();
            if (coldLeftMs() < 0 || coldLeftMs() > left) return true;
        }
        std::set<uint16_t> indoors;
        for (const auto& [scene, out] : moves) {
            if (warmingScene(scene, true)) indoors.insert(scene);
            for (const auto& [action, to] : out) {
                if (warmingScene(to, true)) indoors.insert(to);
            }
        }
        const auto way = wayBetween(here, indoors);
        if (way.empty() && !warming_) {
            // (No way seen walked: the way is found among the game's own records instead, step by step, each a change
            // of scene that wants nothing the game lacks now, nor hours nor chance, and carried
            // out as a step of a plan.)
            warming_ = true;
            const std::set<uint32_t> now = hasNow();
            // (A flag of the step's own scene that it wants is had where a record of that scene gives it wanting
            // nothing the game lacks: that record is carried out first.)
            const auto holdsFlat = [&](const Rule& r) {
                if (r.chance || r.fromMinute > 0 || r.toMinute < 24 * 60 || r.back) return false;
                for (const std::vector<uint32_t>& group : r.need) {
                    if (std::none_of(group.begin(), group.end(), [&](uint32_t t) { return now.count(t) != 0; })) return false;
                }
                for (uint32_t f : r.forbid) {
                    if (f < 0x1000000u && now.count(f) != 0) return false;
                }
                return true;
            };
            const auto markGiver = [&](const Rule& r, uint32_t mark) {
                for (size_t i = 0; i < rules.size(); ++i) {
                    if (rules[i].scene == r.scene && rules[i].gives == mark && holdsFlat(rules[i])) return int(i);
                }
                return -1;
            };
            const auto holdsNow = [&](const Rule& r) {
                if (r.chance || r.fromMinute > 0 || r.toMinute < 24 * 60 || r.back) return false;
                for (const std::vector<uint32_t>& group : r.need) {
                    if (std::none_of(group.begin(), group.end(), [&](uint32_t t) {
                            return now.count(t) != 0 || (t >= 0x1000000u && markGiver(r, t) >= 0);
                        })) return false;
                }
                for (uint32_t f : r.forbid) {
                    if (f < 0x1000000u && now.count(f) != 0) return false;
                }
                return true;
            };
            // (A scene that has its own say over a timer and never sets a flag that dooms the game, as the lodge's
            // door, which warms the player and stops the cold: not merely one that watches no timer, as a close look at
            // something out of doors, nor one out of doors, where the cold sets its frozen mark.)
            std::map<uint16_t, int> cameBy;
            uint16_t found = kNoScene;
            for (int pass = 0; pass < 1 && found == kNoScene; ++pass) {
                cameBy = {{here, -1}};
                std::deque<uint16_t> open{here};
                while (!open.empty() && found == kNoScene) {
                    const uint16_t at = open.front();
                    open.pop_front();
                    for (size_t i = 0; i < rules.size(); ++i) {
                        const Rule& r = rules[i];
                        if (r.scene != at || r.gives >= 0x10000u || cameBy.count(uint16_t(r.gives)) != 0 || !holdsNow(r)) continue;
                        cameBy[uint16_t(r.gives)] = int(i);
                        if (warmingScene(uint16_t(r.gives), true)) {
                            found = uint16_t(r.gives);
                            break;
                        }
                        open.push_back(uint16_t(r.gives));
                    }
                }
            }
            bool walked = false;
            if (found != kNoScene) {
                std::vector<int> steps;
                for (uint16_t at = found; cameBy[at] >= 0; at = rules[size_t(cameBy[at])].scene) steps.push_back(cameBy[at]);
                std::string list;
                for (auto it = steps.rbegin(); it != steps.rend(); ++it) list += "; " + ruleText(*it);
                driveTrace.push_back("  the cold runs low (" + std::to_string(left / 1000) + " s left) in scene " + std::to_string(here) +
                                     ": back indoors by the records, " + std::to_string(steps.size()) + " steps" + list);
                // (A scene the game passes straight through on the way is skipped to the step from where it stands.)
                for (auto it = steps.rbegin(); it != steps.rend(); ++it) {
                    const uint16_t from = engine.currentScene().scene;
                    if (from != rules[size_t(*it)].scene) {
                        auto on = std::find_if(it, steps.rend(), [&](int step) { return rules[size_t(step)].scene == from; });
                        if (on == steps.rend()) break;
                        it = on;
                    }
                    const Rule& step = rules[size_t(*it)];
                    for (const std::vector<uint32_t>& group : step.need) {
                        if (std::any_of(group.begin(), group.end(), [&](uint32_t t) { return hasNow().count(t) != 0; })) continue;
                        for (uint32_t t : group) {
                            const int giver = t >= 0x1000000u ? markGiver(step, t) : -1;
                            if (giver < 0) continue;
                            carryOut(giver);
                            break;
                        }
                    }
                    if (engine.currentScene().scene != from) continue;
                    carryOut(*it);
                    walked = true;
                    if (engine.currentScene().scene == from) break;
                }
            }
            warming_ = false;
            if (walked) return true;
        }
        if (way.empty()) {
            if (coldWarned_ != here) {
                coldWarned_ = here;
                driveTrace.push_back("  the cold runs low (" + std::to_string(left / 1000) + " s left) in scene " + std::to_string(here) +
                                     ": no warming item carried and no way indoors known");
            }
            return false;
        }
        driveTrace.push_back("  the cold runs low (" + std::to_string(left / 1000) + " s left): back indoors, " + std::to_string(way.size()) + " steps");
        for (const auto& [action, to] : way) {
            doNoted(action);
            if (engine.currentScene().scene != to) break;
        }
        return true;
    }
    std::map<std::pair<int, size_t>, uint32_t> alternativeKept_;  // (a rule and a group of its needs:
                                                                  // the alternative gone for last)
    std::map<int, uint32_t> needKept_;  // (a rule in the walk back: which of the things it still
                                        // wants was gone for last)
    std::vector<std::pair<uint16_t, uint32_t>> sendsAway_;  // (a scene, and the flag on which it sends the player off)
    bool handOverScenesKnown_ = false;
    std::vector<int> lastChain;                       // the rules gone back through when the last step
                                                      // was chosen, the end first
    std::map<uint32_t, std::vector<int>> entrySetters_;  // a flag of a scene -> the rules that set
                                                         // it as the scene is entered
    std::vector<int> lastRules;                       // the last steps chosen
    int chainsShown = 0;
    int keptTo = -1, keptToward = -1, keptSteps = 0;  // the rule being kept to, for which goal, and for how many steps
    std::set<uint32_t> hasNowSet;                     // what the game had when the rule now being chosen was looked for
    int driveToward = -1;  // the step that gives something lasting which the rule last chosen is on the way to
    std::set<std::pair<int, int>> shadows;  // a rule, and a record of its scene found to take its clicks
    bool shadowed = false;                  // the rule last carried out was found in another's
                                            // shadow, and nothing was done
    std::map<int, int> clearedInVain;       // how often a rule's clearing of a flag was chosen, came about,
                                            // and the flag was set again
    std::map<uint32_t, int> clearedOnce;    // flag -> the rule whose clearing of it came about since the last gain
    // A way of clearing a flag is chosen. If the same way came about before and the flag is set again, that
    // time was in vain.
    void noteClearing(int by, uint32_t what) {
        const auto once = clearedOnce.find(what);
        if (once != clearedOnce.end() && once->second == by) {
            ++clearedInVain[by];
            clearedOnce.erase(once);
        }
        clearingBy = by;
        clearingWhat = what;
    }
    int goalKept = -1, goalSteps = 0;       // the end last made for, and for how many steps
    int switchesSinceGain = 0;              // changes of the character played since the last gain
    int clearingBy = -1;                    // the clearing rule last chosen to put a flag right
    uint32_t clearingWhat = 0;              // and the flag
    std::map<int, int> timesSinceGain;      // how often each rule has been carried out since
                                            // the game last gained anything
    std::set<int> lossLessons;              // rules that led to a loss and were given a need from it
    // A flag the game had and lost on the way (a record cleared it): the step after which it was gone (-1 for a
    // thing done by chance) and the kept state from before it. A dead end goes back by these (see drive).
    struct LostOnWay {
        uint32_t thing = 0;
        int rule = -1;
        uint32_t kept = 0;
    };
    std::vector<LostOnWay> lostOnWay;
    std::vector<LostOnWay> setOnWay;  // (flags a step set, which nothing clears again, kept the same way)
    int deadEndsUndone = 0;
    std::set<std::pair<uint32_t, int>> blamed;
    std::map<int, int> playFailures;  // how often a puzzle step could not be got through by play
    std::set<std::pair<uint16_t, uint32_t>> dialsInVain;  // (scene, flag sought) the dials did not set, until a gain
                                                          // // (flag, step) already blamed for a dead end: never twice
    int deathsExplained = 0;                // how many times the full account of a plan that died has been written
    std::vector<std::pair<std::string, Bytes>> stuckStates;
    std::map<size_t, Bytes> checkpointSaves;  // the saved state at each of the first checkpoints, by its line's number
    std::vector<std::string> driveTrace;  // one line for each step taken, for whoever reads how it went
    uint32_t driveSteps = 0, driveLosses = 0;
    std::string driveStoppedAt;

    std::set<uint32_t> hasNow() const {
        std::set<uint32_t> has;
        const uint16_t scene = engine.currentScene().scene;
        has.insert(scene);
        for (uint16_t s : visitsAsked) {
            if (engine.sceneCount(s) > 0) has.insert(kVisited + s);
        }
        for (size_t a = 0; a < amounts().size(); ++a) {
            // (A resource number of 100 or more is one character's own: the character, less one, in the hundreds.)
            const int which = amounts()[a].first;
            const double now = which >= 100 ? engine.characterResource(uint8_t(which / 100 - 1), size_t(which % 100)) : engine.resource(size_t(which));
            if (engine.hasResources() && now >= amounts()[a].second) has.insert(kAmount + uint32_t(a));
        }
        for (uint32_t thing : flagThingsNow()) has.insert(sceneFlag(thing) ? 0x1000000u + uint32_t(scene) * kSceneFlagStride + (thing - 0x10000u) : thing);
        for (int16_t item : engine.inventory()) has.insert(0x20000u + uint16_t(item));
        if (engine.heldItem() >= 0) has.insert(0x20000u + uint16_t(engine.heldItem()));
        // (A flag wanted clear as one alternative of several, clear now, is had as cleared; a flag of the scene is
        // taken as clear, as where no alternatives are weighed.)
        for (uint32_t flag : clearAlternatives()) {
            if (sceneFlag(flag) || has.count(flag) == 0) has.insert(kClear + (flag - 0x10000u));
        }
        // (A flag that comes and goes, clear now, is had as cleared: a step may want it so.)
        for (uint32_t thing : comesAndGoes) {
            if (thing >= 0x10000u && thing < 0x20000u && has.count(thing) == 0) has.insert(kClear + (thing - 0x10000u));
        }
        // (An item being looked at is out of the inventory's row only until its close-up is left.)
        if (engine.viewedItem() >= 0) has.insert(0x20000u + uint16_t(engine.viewedItem()));
        for (size_t i = 0; i < boards_.size(); ++i) {
            if (boardHolds(boards_[i])) has.insert(kBoard + uint32_t(i));
        }
        for (size_t i = 0; i < collectionTests_.size(); ++i) {
            if (collectionHolds(collectionTests_[i])) has.insert(kCollection + uint32_t(i));
        }
        if (!phoneOpener_.empty() && phoneHere()) has.insert(kPhoneHere);
        // (Game 17: the entries in the phone's book, by the scene each calls.)
        if (bookRules_) {
            for (const Engine::PhoneBookLine& e : engine.phoneBook()) {
                if (e.scene.size() > 1 && (e.scene[0] == 's' || e.scene[0] == 'S') && e.scene.find_first_not_of("0123456789", 1) == std::string::npos) {
                    has.insert(kBookEntry + uint32_t(std::atoi(e.scene.c_str() + 1) & 0xffff));
                }
            }
        }
        for (size_t i = 0; i < valueConditions().size(); ++i) {
            const ValueCondition& c = valueConditions()[i];
            const auto valueAt = [&](int index) { return index == 0xFF ? 0.0 : engine.value(size_t(index)); };
            double v = valueAt(c.value);
            const double against = c.againstValue ? valueAt(c.number) : double(c.number);
            const auto step = pending_.find(c.value);
            if (step != pending_.end() && v < 9999 && step->second.before.count(i) == 0 &&
                std::none_of(step->second.marks.begin(), step->second.marks.end(), [&](uint32_t m) { return has.count(m) != 0; })) {
                v += step->second.amount;
            }
            // (A value never set fails in game 15; game 14 compares it as it is kept.)
            if (!engine.boot().players.empty() && (v >= 9999 || against >= 9999)) continue;
            const bool holds = c.condition == 0 ? v == against : c.condition == 1 ? v > against : c.condition == 2 ? v >= against
                               : c.condition == 3 ? v < against : c.condition == 4 ? v <= against : false;
            if (holds) has.insert(kValueTest + uint32_t(i));
        }
        for (uint16_t s : firstVisitsAsked()) {
            if (engine.sceneCount(s) == 0 || (s == scene && engine.sceneCount(s) == 1)) has.insert(kFirstVisit + s);
        }
        for (uint16_t s : revisitsAsked()) {
            if (engine.sceneCount(s) >= (s == scene ? 2u : 1u)) has.insert(kRevisit + s);
        }
        for (int v : countedValues_) {
            const double raw = engine.value(size_t(v));
            const int now = raw >= 9999 ? 0 : int(raw);
            for (int least = 1; least <= std::min(now, kMostCount); ++least) has.insert(countThing(v, least));
        }
        return has;
    }

    // A thing of the plan by its name, whatever its kind (for the trace: items only from 0x20000 to 0x2FFFF, the
    // other ranges named for what they are).
    std::string thingName(uint32_t thing) const {
        if (thing == kWon) return "the win";
        if (thing == kNothing) return "nothing (set aside)";
        if (thing == kUnplanned) return "a condition no plan arranges";
        if (thing == kFallback) return "no other reply of its scene holding";
        if (thing == kBack) return "the way back";
        if (thing >= kBookEntry && thing < kBookEntry + 0x10000u) return "the phone's entry for scene " + std::to_string(thing - kBookEntry);
        if (thing >= kCollection && thing < kCollection + 0x10000u) return "collection test " + std::to_string(thing - kCollection) + " holding";
        if (thing == kPhoneHere) return "the phone to be had";
        if (thing >= kBoard && thing < kBoard + 0x10000u) {
            std::string text = "board " + std::to_string(thing - kBoard) + " laid out";
            if (thing - kBoard < boards_.size()) {
                text += " (";
                for (const auto& [zone, piece] : boards_[thing - kBoard].wants) text += " " + std::to_string(zone) + "=" + std::to_string(piece);
                text += " )";
            }
            return text;
        }
        if (thing >= 0x1000000u) return "scene-flag " + std::to_string((thing - 0x1000000u) / kSceneFlagStride) + ":" + std::to_string((thing % kSceneFlagStride) + 1000);
        if (isClear(thing)) return "clear " + std::to_string(thing - kClear + 1000);
        if (isAmount(thing)) {
            const size_t a = thing - kAmount;
            return a < amounts().size() ? "at least " + std::to_string(amounts()[a].second) + " of resource " + std::to_string(amounts()[a].first)
                                        : "amount " + std::to_string(a);
        }
        if (isVisit(thing)) return "a visit to scene " + std::to_string(thing - kVisited);
        if (thing >= kFirstVisit && thing < kFirstVisit + 0x10000u) return "the first visit to scene " + std::to_string(thing - kFirstVisit);
        if (thing >= kRevisit && thing < kRevisit + 0x10000u) return "a later visit to scene " + std::to_string(thing - kRevisit);
        if (isCount(thing)) return "value " + std::to_string((thing - kCount) / 16) + " at least " + std::to_string((thing - kCount) % 16);
        if (thing >= kValueTest && thing < kValueTest + 0x10000u) return "value test " + std::to_string(thing - kValueTest);
        if (thing >= 0x20000u && thing < 0x30000u) return "item " + std::to_string(thing - 0x20000u);
        if (thing >= 0x10000u + kLowFlags && thing < 0x10000u + kLowFlags + 1000u && lowFlagsApart()) return "flag " + std::to_string(thing - 0x10000u - kLowFlags);
        if (thing >= 0x10000u && thing < 0x20000u) return "flag " + std::to_string(thing - 0x10000u + 1000);
        if (thing < 0x10000u) return "scene " + std::to_string(thing);
        return "thing 0x" + [thing] { char b[16]; std::snprintf(b, sizeof b, "%X", thing); return std::string(b); }();
    }

    std::string ruleText(int index) const {
        const Rule& rule = rules[size_t(index)];
        const uint32_t thing = rule.gives;
        if (isCount(thing)) {
            return "value " + std::to_string((thing - kCount) / 16) + " at least " + std::to_string((thing - kCount) % 16) + " by record " +
                   std::to_string(rule.index) + " of scene " + std::to_string(rule.scene);
        }
        // (What else is a thing of its own kind is named as thingName names it: a value test,
        // an amount, a visit first.)
        if (thing != kWon && thing != kNothing && thing >= 0x30000u && thing < 0x1000000u && !isClear(thing) && !isVisit(thing)) {
            return thingName(thing) + " by record " + std::to_string(rule.index) + " of scene " +
                   (rule.scene == kAnywhere ? std::string("(any)") : std::to_string(rule.scene));
        }
        const char* kind = thing == kWon ? "the game won" : thing >= 0x1000000u ? "a flag of the scene, number" : isClear(thing) ? "flag cleared" : isVisit(thing) ? "a visit to scene" : thing >= 0x20000u ? "item" : thing >= 0x10000u ? "flag" : "scene";
        const uint32_t number = thing >= 0x1000000u ? (thing % kSceneFlagStride) + 1000 : isClear(thing) ? thing - kClear + 1000 : isVisit(thing) ? thing - kVisited : thing >= 0x20000u ? thing - 0x20000u : thing >= 0x10000u ? flagLabel(thing) : thing;
        return std::string(kind) + " " + std::to_string(number) + " by record " + std::to_string(rule.index) + " of scene " +
               (rule.scene == kAnywhere ? std::string("(any)") : std::to_string(rule.scene));
    }

    // Where a way back leads, set as the rule's gift: the scene the game keeps to come back to. (From any page of
    // a close-up that is up; otherwise only from the scene the game stands in: a close-up not yet opened would
    // come back to wherever it was opened from, not to a scene kept from some earlier time. A way back of the
    // other kind, out of a place gone into with the scene left kept, leads to that kept scene from any scene of
    // the place.) When the scene kept is the way's own (a close-up opened from the place the way leaves), the
    // way leads where it led when it was last taken, if it has been. False if it leads nowhere known.
    std::map<int, uint16_t> backLedTo;
    std::set<uint16_t> closeUpScenes_;  // the scenes items are looked at in, opened from wherever the player is
    std::set<uint16_t> ruleScenes_;     // (the scenes some rule stands in: see drive)
    bool backWay(Rule& rule, int index) {
        // (Game 17: while a scene runs on a side stream (a call, a close-up), a way back, from any of its scenes,
        // ends the stream and leads to the main stream's scene, parked meanwhile.)
        if (engine.gameCode() == "17" && engine.streamReturnScene() != kNoScene) {
            rule.gives = engine.streamReturnScene();
            return rule.gives != rule.scene;
        }
        // (The way back out of an item's close-up returns to wherever it was opened from: from the close-up that is
        // up, to that place; from any other, planned ahead, nowhere new, as going in and out leaves the player where
        // they stood, which the plan already has. It never leads to a scene some earlier push kept, as if a door.)
        // (Inside a close-up of several scenes, the way back out of any of them returns there too: in game 16 a
        // close-up of an item goes on, by a puzzle, to a second scene, whose way back is the one out.)
        if (closeUpScenes_.count(rule.scene) != 0) {
            if (rule.scene != engine.currentScene().scene && closeUpScenes_.count(engine.currentScene().scene) == 0) return false;
            const uint16_t back = keptScene();
            if (back == kNoScene || back == rule.scene) return false;
            rule.gives = back;
            return true;
        }
        // (The way back out of a call on the phone leads to where the call is made from: where the game stands, if no
        // call is under way. The scene kept from the last call is stale until the next is made.)
        if (rule.kind > 0 && engine.mechanicName(uint8_t(rule.kind)) == "phone-pop-scene") {
            const uint16_t here = engine.currentScene().scene;
            bool inCall = false;
            for (const Rule& r : rules) inCall = inCall || (r.scene == here && r.back && r.kind == rule.kind);
            if (!inCall) {
                rule.gives = here;
                return true;
            }
        }
        // (While an item's close-up is open, its way back returns to where it was opened from; every other way back
        // still returns to the scene a push kept: the fishing hole's own way back to the lodge, in game 16, is not
        // the close-up's.)
        const bool closeUpOpen = engine.viewedItem() >= 0 || keptScene() != engine.stackedSceneNumber();
        const uint16_t kept = closeUpOpen && rule.scene != engine.currentScene().scene ? engine.stackedSceneNumber() : keptScene();
        if (kept != kNoScene && kept != rule.scene &&
            !(engine.viewedItem() < 0 && rule.scene != engine.currentScene().scene && rule.kind == 125)) {
            rule.gives = kept;
            return true;
        }
        // (Not the way back out of a close-up from the inventory: that comes back to wherever it was opened from,
        // not to where it led last time.)
        const auto led = backLedTo.find(index);
        if (led == backLedTo.end() || rule.kind == 125) return false;
        rule.gives = led->second;
        return true;
    }

    // Whether rule i gives something not yet had, from what is had (each thing with the round it came in), in that
    // round of working forward (winWith, reachFrom). A way back is first given where it leads (backWay).
    template <class Have>
    bool givesFrom(size_t i, const Have& have, int round) {
        Rule& rule = rules[i];
        if (rule.back && !backWay(rule, int(i))) return false;
        if (have.count(rule.gives) || (rule.scene != kAnywhere && !have.count(rule.scene))) return false;
        const auto bad = failedRules.find(int(i));
        if (bad != failedRules.end() && bad->second >= 3) return false;
        if (losing.count(int(i)) || undoneNow.count(int(i)) || fleeting.count(int(i)) || bannedUntilGain.count(int(i))) return false;
        bool ok = true;
        for (const std::vector<uint32_t>& group : rule.need) {
            bool any = false;
            for (uint32_t thing : group) any = any || have.count(thing) != 0;
            ok = ok && any;
        }
        for (uint32_t thing : rule.forbid) {
            const auto set = have.find(thing);
            if (set == have.end() || set->second > round) continue;
            ok = ok && thing < 0x1000000u && have.count(kClear + (thing - 0x10000u)) != 0;
        }
        if (isClear(rule.gives)) {
            const auto set = have.find(0x10000u + (rule.gives - kClear));
            ok = ok && set != have.end() && set->second == 0;
        }
        return ok;
    }

    // Whether the win is reached from what the game has now, with some things taken as had besides. The same
    // working forward as nextRule does, kept apart so that it can be asked many times over.
    bool winWith(const std::vector<uint32_t>& besides, std::map<uint32_t, int>* by = nullptr) {
        std::unordered_map<uint32_t, int> have;
        for (uint32_t thing : hasNow()) have[thing] = 0;
        for (uint32_t thing : besides) have[thing] = 1;
        for (int round = 1; round < 1000; ++round) {
            std::vector<uint32_t> fresh;
            for (size_t i = 0; i < rules.size(); ++i) {
                if (!givesFrom(i, have, round)) continue;
                const uint32_t gives = rules[i].gives;
                fresh.push_back(gives);
                if (by && !by->count(gives)) (*by)[gives] = int(i);
            }
            if (fresh.empty()) break;
            for (uint32_t thing : fresh) have.emplace(thing, round + 1);
            for (uint32_t sc : fresh) {
                if (sc >= 0x10000u) continue;
                for (uint32_t f : flagThingsNow()) {
                    if (!sceneFlag(f)) continue;
                    have.emplace(0x1000000u + sc * kSceneFlagStride + (f - 0x10000u), round + 1);
                }
            }
            if (have.count(kWon)) return true;
        }
        return have.count(kWon) != 0;
    }

    // A test of a value needs, besides what it needs anyway, as many of the raisings of that value not yet had as the
    // value is short of its number (each counted by its flag), or what nothing gives if there are not that many. Worked
    // out afresh from the value as the game stands.
    // A running timer's next alarm that sets a flag gives that flag by waiting: the steps that wait are given it.
    void refreshAlarms() {
        for (size_t t = 0; t < 16 && firstAlarmRule_ + t < rules.size(); ++t) {
            Rule& wait = rules[firstAlarmRule_ + t];
            wait.gives = kNothing;
            alarmWaitMs_[t] = 0;
            const Timer& timer = engine.timer(t);
            if (!timer.counting()) continue;
            const Timer::Alarm* next = nullptr;
            for (const Timer::Alarm& a : timer.alarms) {
                if (a.fired || a.atMs < timer.elapsedMs) continue;
                bool sets = false;
                for (const auto& [flag, value] : a.flags) sets = sets || (flag != kNoFlag && value != 0);
                if (sets && (!next || a.atMs < next->atMs)) next = &a;
            }
            if (!next) continue;
            for (const auto& [flag, value] : next->flags) {
                if (flag == kNoFlag || value == 0) continue;
                wait.gives = thingFor('f', flag);
                break;
            }
            alarmWaitMs_[t] = next->atMs - timer.elapsedMs;
        }
    }

    // A reply's fallback is open while none of the other replies of its scene (of its record kind, with no fallback
    // of their own) holds as the game stands, and shut otherwise.
    void refreshFallbacks() {
        if (fallbacks_.empty()) return;
        const std::set<uint32_t> standing = hasNow();
        std::set<uint32_t> now = standing;
        const auto holds = [&](const Rule& r) {
            for (const std::vector<uint32_t>& group : r.need) {
                if (std::none_of(group.begin(), group.end(), [&](uint32_t t) { return now.count(t) != 0; })) return false;
            }
            for (uint32_t f : r.forbid) {
                if (now.count(f) != 0) return false;
            }
            return true;
        };
        std::set<int> isFallback;
        for (const Fallback& f : fallbacks_) isFallback.insert(f.rule);
        for (const Fallback& f : fallbacks_) {
            Rule& r = rules[size_t(f.rule)];
            r.need = f.base;
            // (Game 17: the other replies are weighed as they will hold when the fallback can play, with the flags
            // and items it wants itself had: game 17's calls answer by a reply of their own only once the caller is
            // the one played, which a plan made before arranges.)
            now = standing;
            if (engine.gameCode() == "17") {
                for (const std::vector<uint32_t>& group : f.base) {
                    if (group.size() != 1 || group[0] < 0x10000u || group[0] >= 0x30000u) continue;
                    now.insert(group[0]);
                    if (group[0] < 0x20000u) now.erase(kClear + (group[0] - 0x10000u));
                }
                // (And a flag every other reply of the scene wants clear is taken as clear: the talk is had only so, as
                // game 17's calls to Nancy, which every reply but the fallback wants made while
                // she is not the one played.)
                std::set<uint32_t> common;
                bool first = true;
                for (size_t i = 0; i < rules.size(); ++i) {
                    const Rule& o = rules[i];
                    if (int(i) == f.rule || isFallback.count(int(i)) || o.scene != r.scene || o.kind != r.kind || o.index == r.index) continue;
                    std::set<uint32_t> mine;
                    for (uint32_t t : o.forbid) {
                        if (t >= 0x10000u && t < 0x20000u) mine.insert(t);
                    }
                    if (first) common = mine;
                    else {
                        std::set<uint32_t> both;
                        for (uint32_t t : common) {
                            if (mine.count(t)) both.insert(t);
                        }
                        common = both;
                    }
                    first = false;
                }
                for (uint32_t t : common) {
                    now.erase(t);
                    now.insert(kClear + (t - 0x10000u));
                }
            }
            // (Each other record of the scene that holds now plays in the fallback's place, once: as a talk's
            // greetings, each played once and then no longer holding, game 16's Lou's last of all. The fallback
            // then wants one of those, a record at a time: what one of its ways gives that is not had yet. A record
            // that holds and gives nothing new keeps the fallback shut.)
            std::map<uint16_t, std::vector<uint32_t>> holding;  // (each other record that holds: what its ways give)
            std::map<uint16_t, const Rule*> holder;             // (and one of its rules, for its conditions)
            std::map<uint16_t, bool> flagGiven;                 // (whether any of its ways sets or clears a flag)
            for (size_t i = 0; i < rules.size(); ++i) {
                const Rule& o = rules[i];
                if (int(i) == f.rule || isFallback.count(int(i)) || o.scene != r.scene || o.kind != r.kind || o.index == r.index) continue;
                if (!holds(o)) continue;
                std::vector<uint32_t>& gives = holding[o.index];
                holder[o.index] = &o;
                // (A flag of the game's own, set or cleared; a scene's flags are gone again when it is left.)
                if ((o.gives >= 0x10000u && o.gives < 0x20000u) || (isClear(o.gives) && o.gives - kClear < 0x10000u)) flagGiven[o.index] = true;
                if (now.count(o.gives) == 0 && o.gives != kNothing && std::find(gives.begin(), gives.end(), o.gives) == gives.end()) gives.push_back(o.gives);
            }
            for (const auto& [index, gives] : holding) {
                // (A record whose ways only lead to scenes, setting nothing, is not stopped by being played: game 16's
                // greeting at the cabin's door holds every time and leads in. The fallback then wants its conditions
                // undone, one of them: a flag it wants set cleared, or one it wants clear set; where those are not
                // all flags wanted alone, it is left unchanged.)
                if (!flagGiven[index] && !std::getenv("KROL_NO_FALLBACK_UNDO")) {
                    const Rule& o = *holder[index];
                    std::vector<uint32_t> undo;
                    bool plain = !o.need.empty() || !o.forbid.empty();
                    for (const std::vector<uint32_t>& group : o.need) {
                        // (Groups of alternatives, as the plan's own additions are, are passed over: undoing one
                        // flag wanted alone is enough.)
                        if (group.size() != 1) continue;
                        if (group[0] >= 0x10000u && group[0] < 0x20000u) undo.push_back(kClear + (group[0] - 0x10000u));
                        else plain = false;
                    }
                    // (Game 17: an item it wants not carried is undone by carrying it, as a flag wanted clear by
                    // setting it. Game 17's call to Bess goes to her answering machine every time while the caller
                    // carries nothing of the kind.)
                    bool items = false;
                    for (uint32_t t : o.forbid) {
                        if (t >= 0x10000u && t < 0x20000u) undo.push_back(t);
                        else if (engine.gameCode() == "17" && t >= 0x20000u && t < 0x30000u) undo.push_back(t), items = true;
                        else plain = false;
                    }
                    if (plain && !undo.empty() && (o.flagsOnly || (items && o.fromMinute == 0 && o.toMinute == 24 * 60)) && !o.chance) {
                        r.need.push_back(undo);
                        continue;
                    }
                }
                r.need.push_back(gives.empty() ? std::vector<uint32_t>{kUnplanned} : gives);
            }
        }
    }

    void refreshValueNeeds() {
        const std::set<uint32_t> now = hasNow();
        for (Rule& r : rules) {
            if (r.valueIndex < 0) continue;
            r.need = r.baseNeed;
            std::vector<Rule::ValueTest> tests{{r.valueIndex, r.valueNumber, r.valueOp}};
            tests.insert(tests.end(), r.moreTests.begin(), r.moreTests.end());
            for (const Rule::ValueTest& t : tests) {
                const double raw = engine.value(size_t(t.index));
                const int have = raw >= 9999 ? 0 : int(raw);
                const int k = t.number;
                const bool holds = t.op == ">=" ? have >= k : t.op == ">" ? have > k : t.op == "==" ? have == k
                                   : t.op == "<" ? have < k : t.op == "<=" ? have <= k : false;
                if (holds) continue;
                int short_ = t.op == ">=" || t.op == "==" ? k - have : t.op == ">" ? k + 1 - have : -1;
                if (short_ <= 0) {
                    // (Gone past an "equals": put back to nothing first, where some record does
                    // so; counted afresh then.)
                    r.need.push_back({t.op == "==" && resetValues_.count(t.index) != 0 ? countThing(t.index, 0) : kUnplanned});
                    continue;
                }
                std::vector<uint32_t> open;
                for (const Adder& a : adders) {
                    if (a.value != t.index || a.proxy == 0 || now.count(a.proxy) != 0) continue;
                    if (std::find(open.begin(), open.end(), a.proxy) == open.end()) open.push_back(a.proxy);
                }
                if (int(open.size()) >= short_) {
                    for (int i = 0; i < short_; ++i) r.need.push_back({open[size_t(i)]});
                } else if (countedValues_.count(t.index) && have + short_ <= kMostCount) {
                    // (An "equals" too: such a test is made as the raise that brings the value to its number is.)
                    r.need.push_back({countThing(t.index, have + short_)});  // (raised one by one to so high)
                } else {
                    r.need.push_back({kUnplanned});
                }
            }
        }
    }

    // Clears that do not last as the game stands: a flag cleared with no conditions by a record of a scene, which a
    // later record of the same scene sets again under conditions that hold now (an offer cleared on coming in and
    // shown again while there is money to spend). Worked out afresh before each planning.
    std::set<int> undoneNow;
    int pendingLesson = -1;
    std::map<int, int> lossesAfter;
    std::set<int> bannedUntilGain;
    int costlyPending = -1;  // a step that paid for a puzzle now running, to be barred if the puzzle gains nothing
    std::set<int> exitLessons;
    std::map<int, std::vector<uint32_t>> lessonForbids;  // the flags a loss lesson held each step to want clear first
                                                         // // the ways out of puzzles already held to want their puzzle
                                                         // solved  // steps left out after leading to the ending again
                                                         // and again, until a gain  // how many times each step has
                                                         //                          been followed by the ending
    std::vector<uint32_t> pendingClearFirst;
    std::set<int> fleeting;  // (items given only for a moment: see where the rules are made)
    std::vector<std::pair<int, int>> clearThenSet_;  // (the clearing rule, a later rule of its
                                                     // scene that sets the flag)
    bool clearThenSetKnown_ = false;
    void refreshUndone(const std::set<uint32_t>& now) {
        if (!clearThenSetKnown_) {
            clearThenSetKnown_ = true;
            for (size_t a = 0; a < rules.size(); ++a) {
                if (!isClear(rules[a].gives) || !rules[a].need.empty() || rules[a].scene == kAnywhere) continue;
                const uint32_t flag = 0x10000u + (rules[a].gives - kClear);
                for (size_t b = 0; b < rules.size(); ++b) {
                    // (Only a setter with a condition the plan can see met, as there being money: one that seems
                    // to have none may set it by chance, which is no certainty.)
                    if (rules[b].gives == flag && rules[b].scene == rules[a].scene && rules[b].index > rules[a].index && !rules[b].need.empty()) clearThenSet_.emplace_back(int(a), int(b));
                }
            }
        }
        undoneNow.clear();
        for (const auto& [a, b] : clearThenSet_) {
            bool holds = true;
            for (const std::vector<uint32_t>& group : rules[size_t(b)].need) {
                bool any = false;
                for (uint32_t thing : group) any = any || now.count(thing) != 0;
                holds = holds && any;
            }
            if (holds) undoneNow.insert(a);
        }
    }

    // Every flag that some rule needs set (worked out once).
    const std::set<uint32_t>& neededFlags() {
        if (neededFlags_.empty()) {
            for (const Rule& r : rules) {
                for (const std::vector<uint32_t>& group : r.need) {
                    for (uint32_t thing : group) {
                        if (thing >= 0x10000u && thing < 0x20000u) neededFlags_.insert(thing);
                    }
                }
            }
        }
        return neededFlags_;
    }
    std::set<uint32_t> neededFlags_;
    uint16_t undoLogged = 0xFFFF;  // the scene the last such note was made in
    uint16_t enteredScene = 0xFFFF;       // the scene the game was in at the last planning
    std::set<uint32_t> flagsOnEntering;   // what it had when that planning was first made in it

    // The rule to carry out now, or -1 if no way to the win is seen from here.
    // (Game 17) An entry in the cell phone's book is called from wherever the player is, and runs its scene, as a
    // close-up's item opens its own: each place in the book gives the scene of the entry there now. The book is the
    // engine's one book, whoever is played (see Engine::phoneBook), and an entry once added stays, so the call needs
    // nothing more.
    void refreshPhoneBook() {
        if (!bookRules_) return;
        const std::vector<Engine::PhoneBookLine> book = engine.phoneBook();
        for (size_t t = 0; t < kBookPlaces && firstBookRule_ + t < rules.size(); ++t) {
            Rule& call = rules[firstBookRule_ + t];
            call.gives = kNothing;
            if (t >= book.size()) continue;
            const std::string& scene = book[t].scene;
            if (scene.size() < 2 || (scene[0] != 's' && scene[0] != 'S') || scene.find_first_not_of("0123456789", 1) != std::string::npos) continue;
            call.gives = thingFor('s', std::atoi(scene.c_str() + 1));
            call.contact = book[t].contact;
            // (An entry that a character's look adds is that character's to call: the original keeps a phone for each
            // character, of which the engine keeps one book.)
            call.need.clear();
            const auto owner = contactOwner_.find(book[t].contact);
            if (owner != contactOwner_.end()) call.need.push_back({owner->second});
            if (!phoneOpener_.empty()) call.need.push_back({kPhoneHere});
        }
    }
    // The name of the line the book's entry for a contact shows, as its dialog names it ("PB:" and the text shown: the
    // number while its flag is clear, the contact otherwise, as Engine::showPhoneBook makes it).
    // (Found by its contact, or, with none known, by the scene it calls.)
    std::string bookLine(const std::string& contact, uint32_t scene) const {
        for (const Engine::PhoneBookLine& e : engine.phoneBook()) {
            const bool calls = e.scene.size() > 1 && std::atoi(e.scene.c_str() + 1) == int(scene);
            if (contact.empty() ? calls : e.contact == contact) {
                return "PB:" + (e.flag != 0xFFFF && !engine.flag(int16_t(e.flag), 1) ? e.number : e.contact);
            }
        }
        return "PB:" + contact;
    }

    void refreshCharacterItems() {
        for (const auto& [index, ci] : characterItems_) {
            Rule& r = rules[index];
            r.gives = ci.character != engine.playingCharacterIndex() && engine.characterHasItem(ci.character, ci.item)
                          ? 0x20000u + uint16_t(ci.item) : kNothing;
        }
    }

    // A planning's reach: thing -> (the round it is had at, the rule that gives it or -1).
    using Reach = std::unordered_map<uint32_t, std::pair<int, int>>;

    int nextRule() {
        refreshCharacterItems();
        refreshValueNeeds();
        refreshAlarms();
        refreshPhoneBook();
        refreshPhoneBack();
        refreshFallbacks();
        // (Unless no way to the win is seen so: then calls are weighed after all, as below.)
        const bool talkNow = bookRules_ && !callsInTalks_ && (engine.talker() != 0xFFFFFFFFu || engine.choiceCount() > 0);
        std::unordered_map<uint32_t, std::pair<int, int>> have;
        reachFromHere(have, talkNow);
        traceHaveSay(have);
        if (!have.count(kWon) && talkNow) {
            callsInTalks_ = true;
            const int again = nextRule();
            callsInTalks_ = false;
            return again;
        }
        drivePlanSteps = 0;
        dumpHadNow();
        if (!have.count(kWon)) {
            traceReach(have);
            traceWinGap(have);
            return -1;
        }
        std::set<uint32_t> seen;
        std::vector<std::pair<int, int>> candidates;  // (round, rule) of every step of the plan
                                                      // that gives something lasting
        std::set<uint32_t> stillWanted;                // what the game has now that some step of the plan needs
        std::set<uint32_t> wantedClear;                // what the game has not, that stays once had, and that some step
                                                       // of the plan wants not had
        collectPlanSteps(have, seen, candidates, stillWanted, wantedClear);
        int nearest = chooseNearestStep(have, candidates, stillWanted, wantedClear);
        return chainBack(nearest, have, seen);
    }

    void reachFromHere(Reach& have, bool talkNow) {
        hasNowSet = hasNow();
        refreshUndone(hasNowSet);
        for (uint32_t thing : hasNowSet) have[thing] = {0, -1};
        // (A flag cleared by the rule chosen for it, and found set again when it is next wanted clear, was
        // cleared in vain: the way from there to where it is wanted sets it again. After two such times that
        // way of clearing it is left out, until something is gained.)
        if (clearingBy >= 0 && hasNowSet.count(clearingWhat) == 0) {
            clearedOnce[clearingWhat] = clearingBy;
            clearingBy = -1;
        }
        const auto holds = [&](const Rule& rule) {
            // (And not where one want can be met only by a flag set and another only by the same flag clear: both are
            // had, as the plan never loses what it has, but never at once. Game 16's door out of the lodge, by day,
            // wants Nancy told to dress and undressed, where only dressed for the cold would do.)
            std::set<uint32_t> onlySet, onlyClear;
            for (const std::vector<uint32_t>& group : rule.need) {
                bool any = false;
                uint32_t only = 0;
                int had = 0;
                for (uint32_t thing : group) {
                    if (have.count(thing) == 0) continue;
                    any = true;
                    only = thing;
                    ++had;
                }
                if (!any) return false;
                if (had != 1) continue;
                if (only >= 0x10000u && only < 0x20000u) onlySet.insert(only);
                else if (isClear(only) && only - kClear < 0x10000u) onlyClear.insert(0x10000u + (only - kClear));
            }
            // (Nor a step that wants a flag of its scene clear which the scene sets as it is entered, at this hour and
            // with what is had: game 16's lodge sets one of its hour marks on entering by day, and its way to the
            // front desk, wanting them all clear, opens only by night.)
            // (Such a record is taken to act where what it wants is had and cannot be had clear by the plan: a flag it
            // wants that the plan can clear, as the lodge's by-day mark cleared by night, opens the step then. Its
            // hours are not weighed: the plan's steps fall at hours of their own.)
            // (Off unless KROL_ENTRY_CHECK is set: on, it leaves game 16 no way to the win from a new game.)
            static const bool entryCheck = std::getenv("KROL_ENTRY_CHECK") != nullptr;
            for (uint32_t f : entryCheck ? rule.forbid : std::vector<uint32_t>{}) {
                const auto setters = entrySetters_.find(f);
                if (setters == entrySetters_.end()) continue;
                for (int e : setters->second) {
                    const Rule& entry = rules[size_t(e)];
                    if (entry.scene != rule.scene) continue;
                    bool fires = true;
                    for (const std::vector<uint32_t>& group : entry.need) {
                        fires = fires && std::any_of(group.begin(), group.end(), [&](uint32_t t) {
                            if (have.count(t) == 0) return false;
                            return !(t >= 0x10000u && t < 0x20000u && have.count(kClear + (t - 0x10000u)) != 0);
                        });
                    }
                    for (uint32_t clear : entry.forbid) fires = fires && have.count(clear) == 0;
                    if (fires) return false;
                }
            }
            static const bool noClash = std::getenv("KROL_NO_CLASH") != nullptr;  // (for looking into a plan)
            for (uint32_t f : onlySet) {
                if (!noClash && onlyClear.count(f) != 0) {
                    if (std::getenv("KROL_CLASH_SAY")) {
                        std::fprintf(stderr, "clash: scene %u record %u on flag %u\n", unsigned(rule.scene), unsigned(rule.index), unsigned(f - 0x10000u + 1000u));
                    }
                    return false;
                }
            }
            return true;
        };
        // (Scenes that, as soon as they are entered, clear a flag set now that some rule still needs: the reach is
        // first worked out without going into them from the scene the game is in, as a puzzle's way out may undo
        // what the puzzle gave while another way on keeps it; and only if the win is not seen that way, with them.)
        // (Only for flags set since the game came into this scene, as a puzzle's: a flag had from before is left to
        // the plan, or going round two scenes, each barring the other's way on, has no end.)
        const uint16_t here = engine.currentScene().scene;
        if (here != enteredScene) {
            enteredScene = here;
            flagsOnEntering = hasNowSet;
        }
        std::set<uint16_t> undoing;
        for (const Rule& r : rules) {
            if (!isClear(r.gives) || !r.need.empty() || r.scene == kAnywhere) continue;
            const uint32_t flag = 0x10000u + (r.gives - kClear);
            const auto set = have.find(flag);
            if (set != have.end() && set->second.first == 0 && neededFlags().count(flag) != 0 && flagsOnEntering.count(flag) == 0) undoing.insert(r.scene);
        }
        const std::unordered_map<uint32_t, std::pair<int, int>> start = have;
        for (int pass = undoing.empty() ? 1 : 0; pass < 2; ++pass) {
        std::map<int, int> earnOpened;  // (the round each way to earn an amount was first open in)
        std::map<int, int> hoursOpened;  // (the round each step to be waited for was first open in)
        // (Only where there is another way to what it gives: a step that is the one way there is waited for, not gone
        // round. Game 16's call to the Lodge's office goes through by day only, and is the one way to its talk.)
        std::map<int, int> chanceOpened;  // (the round each step that comes about by chance was first open in)
        std::map<uint32_t, int> waysTo;
        for (const Rule& r : rules) ++waysTo[r.gives];
        const int nowMinute = int(engine.playerMinutes() % (24 * 60));
        if (pass == 1 && !undoing.empty()) {
            have = start;
            if (undoLogged != here) {
                undoLogged = here;
                std::string list;
                for (uint16_t s : undoing) list += " " + std::to_string(s);
                driveTrace.push_back("  from scene " + std::to_string(here) + " no win is seen without the scenes that undo a flag needed (" +
                                     std::to_string(undoing.size()) + ":" + list.substr(0, 120) + "); they are let in");
            }
        }
        const auto& blockingWaitsFor = blockingConflicts();
        for (int round = 1; round < 1000; ++round) {
            std::vector<std::pair<uint32_t, int>> fresh;
            std::set<uint32_t> given;
            bool heldBack = false;
            // (A change of the character played is taken only in a round where nothing else is reached: what the one
            // played can reach alone is reached that way first, and a plan hands over only for what needs the other.
            // Otherwise a hand-over, open in a few rounds, beat a longer way of the one played, and each character's
            // plan handed over to the other in turn.)
            std::vector<std::pair<uint32_t, int>> handOvers;
            std::vector<std::pair<uint32_t, int>> blocking;
            for (size_t i = 0; i < rules.size(); ++i) {
                Rule& rule = rules[i];
                // (A way back leads to the scene the game keeps to come back to, from whichever scene of a
                // close-up's pages it stands in; with no scene kept it is left out.)
                if (rule.back && !backWay(rule, int(i))) continue;
                // (Game 17: no call is made while a talk has the floor, nor while replies are on offer: the phone is
                // the player's between talks, and a call made in one leaves the talk's scene with none of its records
                // running when the call ends.)
                if (rule.kind == kBookCall && talkNow) continue;
                if (pass == 0 && rule.scene == here && rule.gives < 0x10000u && undoing.count(uint16_t(rule.gives)) != 0) continue;
                if (have.count(rule.gives) || given.count(rule.gives) || (rule.scene != kAnywhere && !have.count(rule.scene)) || !holds(rule)) continue;
                // (An amount not had is earned only some rounds after a way to earn it is open: a way that spends
                // what is had now comes first, as the cheaper of two prices does when one is within reach; and of
                // two ways to earn it, the one open sooner.)
                if (isAmount(rule.gives)) {
                    const int opened = earnOpened.emplace(int(i), round).first->second;
                    if (round < opened + 25) {
                        heldBack = true;
                        continue;
                    }
                }
                // (A step that can only be taken at hours the clock is not at now waits for them to come round:
                // it is open only some rounds after its conditions are, so a way open now comes first where there
                // is one (game 16's woods, which by night may send the player home at random, are walked out of by
                // day; waiting there for the night lets the cold end the game).)
                if ((rule.fromMinute > 0 || rule.toMinute < 24 * 60) && engine.boot().endOfDayFlag == kNoFlag && waysTo[rule.gives] > 1 &&
                    (rule.fromMinute > rule.toMinute ? nowMinute > rule.toMinute && nowMinute < rule.fromMinute
                                                     : nowMinute < rule.fromMinute || nowMinute > rule.toMinute)) {
                    const int opened = hoursOpened.emplace(int(i), round).first->second;
                    if (round < opened + 12) {
                        heldBack = true;
                        continue;
                    }
                }
                // (A step that comes about only by chance, where there is a sure way too, likewise waits some rounds:
                // game 16's door out of the lodge, turning back one not dressed for the cold, sends her on to the
                // telephone by chance, which is not the way there.)
                if (rule.chance && waysTo[rule.gives] > 1) {
                    const int opened = chanceOpened.emplace(int(i), round).first->second;
                    if (round < opened + 6) {
                        heldBack = true;
                        continue;
                    }
                }
                const auto bad = failedRules.find(int(i));
                if (bad != failedRules.end() && bad->second >= 3) continue;
                if (losing.count(int(i)) || undoneNow.count(int(i)) || fleeting.count(int(i)) || bannedUntilGain.count(int(i))) continue;
                bool dead = false;
                for (uint32_t thing : rule.forbid) {
                    const auto set = have.find(thing);
                    if (set == have.end() || set->second.first != 0) continue;   // (not set as the game stands)
                    // (A flag of the scene the game stands in is gone once the scene is left: the step is taken on
                    // coming back in, which the drive sees to.)
                    if (thing >= 0x1000000u && (thing - 0x1000000u) / kSceneFlagStride == here && rule.scene == here) continue;
                    dead = dead || thing >= 0x1000000u || have.count(kClear + (thing - 0x10000u)) == 0;
                }
                if (dead) continue;
                // (Clearing a flag that is not set gives nothing.)
                if (isClear(rule.gives)) {
                    const auto vain = clearedInVain.find(int(i));
                    if (vain != clearedInVain.end() && vain->second >= 2) continue;
                    const auto set = have.find(0x10000u + (rule.gives - kClear));
                    if (set == have.end() || set->second.first != 0) continue;
                }
                if (std::any_of(playerFlags().begin(), playerFlags().end(), [&](int16_t f) { return f != 0 && rule.gives == thingFor('f', f); }) ||
                    (rule.gives < 0x10000u && handOverScenes().count(uint16_t(rule.gives)) != 0)) {
                    handOvers.emplace_back(rule.gives, int(i));
                    continue;
                }
                if (lastingBlocks().count(rule.gives) != 0) {
                    blocking.emplace_back(rule.gives, int(i));
                    continue;
                }
                fresh.emplace_back(rule.gives, int(i));
                given.insert(rule.gives);
            }
            // (KROL_NO_HANDOVER, for looking into a plan: no change of character at all, to see what the one played
            // reaches alone.)
            if (fresh.empty() && !heldBack && !std::getenv("KROL_NO_HANDOVER")) fresh = handOvers;
            // (And a flag that shuts other steps for good is set only once nothing else is
            // to be had: see lastingBlocks.
            // Items with dependencies fire in layers: all items whose dependencies are in have go together, so that
            // rules needing one lasting-block item set and another clear get a planning window between the two layers.
            // The conflict graph is pre-computed above in O(B^2); within each layer, items fire together.)
            if (fresh.empty() && !heldBack && !blocking.empty()) {
                for (const auto& b : blocking) {
                    const auto deps = blockingWaitsFor.find(b.first);
                    if (deps == blockingWaitsFor.end()) {
                        fresh.push_back(b);
                    } else {
                        bool ready = true;
                        for (uint32_t dep : deps->second) {
                            if (!have.count(dep)) { ready = false; break; }
                        }
                        if (ready) fresh.push_back(b);
                    }
                }
                if (fresh.empty()) fresh.push_back(blocking.front());
            }
            if (fresh.empty() && !heldBack) break;
            for (const auto& [thing, rule] : fresh) have[thing] = {round, rule};
            for (const auto& [sc, by] : fresh) {
                if (sc >= 0x10000u) continue;
                for (uint32_t f : flagThingsNow()) {
                    if (!sceneFlag(f)) continue;
                    have.emplace(0x1000000u + sc * kSceneFlagStride + (f - 0x10000u), std::make_pair(round, -1));
                }
            }
            if (have.count(kWon)) break;
        }
        if (have.count(kWon)) break;
        }
    }

    void traceHaveSay(const Reach& have) {
        // (For looking into a plan: KROL_HAVE_SAY names things by number, scenes as such, and for each the round it is
        // had in and by which rule, from where the game stands.)
        if (const char* say = std::getenv("KROL_HAVE_SAY")) {
            std::istringstream names(say);
            std::string line = "  from scene " + std::to_string(engine.currentScene().scene) + ":";
            for (std::string one; std::getline(names, one, ',');) {
                const uint32_t thing = uint32_t(std::stoul(one));
                const auto got = have.find(thing);
                line += " " + one + (got == have.end() ? "=never" : "=round " + std::to_string(got->second.first) + " by " +
                                                              (got->second.second >= 0 ? ruleText(got->second.second) : std::string("now")));
            }
            driveTrace.push_back(line);
        }
    }

    void dumpHadNow() {
        // (KROL_NOW_DUMP names a file that what the game has now is written to, at the first planning, win seen or not:
        // to set beside a KROL_RULES_DUMP made elsewhere.)
        static bool nowDumped = false;
        if (const char* dump = std::getenv("KROL_NOW_DUMP"); dump && !nowDumped) {
            nowDumped = true;
            if (std::FILE* f = std::fopen(dump, "w")) {
                for (uint32_t thing : hasNowSet) std::fprintf(f, "now: %s\n", thingName(thing).c_str());
                std::fclose(f);
            }
        }
    }

    void traceReach(const Reach& have) {
        // (What can be reached from here, for whoever looks for the gap.)
        size_t scenesReached = 0;
        std::string list;
        for (const auto& [thing, how] : have) {
            if (thing >= 0x10000u) continue;
            ++scenesReached;
            if (scenesReached <= 60) list += " " + std::to_string(thing);
        }
        driveTrace.push_back("no way to the win from scene " + std::to_string(engine.currentScene().scene) + ": " + std::to_string(have.size()) +
                             " things can be reached, " + std::to_string(scenesReached) + " of them scenes:" + list);
        // (Every scene reached, on a line of its own, for a look at where the reach ends.)
        std::string all;
        for (const auto& [thing, how] : have) {
            if (thing < 0x10000u) all += " " + std::to_string(thing);
        }
        driveTrace.push_back("  every scene reached:" + all);
        // (For finding a gap: KROL_REACH_DUMP names a file that every thing reached is written to, with the round
        // it is had at and the rule that gives it.)
        if (const char* dump = std::getenv("KROL_REACH_DUMP")) {
            if (std::FILE* f = std::fopen(dump, "w")) {
                for (const auto& [thing, how] : have) {
                    std::fprintf(f, "%u round %d: %s\n", unsigned(thing), how.first, how.second >= 0 ? ruleText(how.second).c_str() : "had");
                }
                for (size_t i = 0; i < valueConditions().size(); ++i) {
                    const ValueCondition& c = valueConditions()[i];
                    std::fprintf(f, "value test %zu: v%d %d %s%d: %s\n", i, c.value, c.condition, c.againstValue ? "v" : "", c.number,
                                 have.count(kValueTest + uint32_t(i)) ? "reached" : "NOT reached");
                }
                std::fclose(f);
            }
        }
        // (And KROL_RULES_DUMP names a file that every rule is written to, as the planning held it: what it gives,
        // whether that was reached, and each group of its needs, with a mark on every thing in it that was. Only
        // the first planning that sees no win writes it: that from a new game, where a drive is begun from one.)
        static bool rulesDumped = false;
        if (const char* dump = std::getenv("KROL_RULES_DUMP"); dump && !rulesDumped) {
            rulesDumped = true;
            if (std::FILE* f = std::fopen(dump, "w")) {
                for (size_t i = 0; i < rules.size(); ++i) {
                    const Rule& r = rules[i];
                    std::string text = ruleText(int(i)) + (have.count(r.gives) ? " [had]" : "") + " | needs:";
                    if (r.scene != kAnywhere && !have.count(r.scene)) text += " (its scene/)";
                    for (const std::vector<uint32_t>& group : r.need) {
                        text += " (";
                        for (uint32_t t : group) text += thingName(t) + (have.count(t) ? "+" : "") + "/";
                        text += ")";
                    }
                    text += " | clear:";
                    for (uint32_t t : r.forbid) text += " " + thingName(t);
                    const auto bad = failedRules.find(int(i));
                    if (bad != failedRules.end()) text += " | failed " + std::to_string(bad->second);
                    std::fprintf(f, "rule %zu: %s\n", i, text.c_str());
                }
                for (const auto& [thing, how] : have) std::fprintf(f, "had: %s\n", thingName(thing).c_str());
                for (uint32_t thing : hasNowSet) std::fprintf(f, "now: %s\n", thingName(thing).c_str());
                std::fprintf(f, "played: %u\n", unsigned(engine.playingCharacterIndex()));
                for (const Engine::PhoneBookLine& e : engine.phoneBook()) std::fprintf(f, "phone book: %s %s\n", e.contact.c_str(), e.scene.c_str());
                std::fclose(f);
            }
        }
    }

    void traceWinGap(const Reach& have) {
        // What the win hangs on that nothing reached gives: back from the win through every rule that would
        // give a thing wanted, to the things that no rule gives at all (or only rules left out as failed).
        std::map<uint32_t, std::vector<int>> givers;
        for (size_t i = 0; i < rules.size(); ++i) {
            if (!rules[i].back) givers[rules[i].gives].push_back(int(i));
        }
        std::set<uint32_t> looked, bare;
        std::vector<uint32_t> stack{kWon};
        while (!stack.empty()) {
            const uint32_t thing = stack.back();
            stack.pop_back();
            if (have.count(thing) || !looked.insert(thing).second) continue;
            const auto by = givers.find(thing);
            if (by == givers.end()) {
                bare.insert(thing);
                continue;
            }
            for (int index : by->second) {
                const Rule& rule = rules[size_t(index)];
                if (rule.scene != kAnywhere) stack.push_back(rule.scene);
                for (const std::vector<uint32_t>& group : rule.need) {
                    for (uint32_t alternative : group) stack.push_back(alternative);
                }
            }
        }
        std::string missing;
        for (uint32_t thing : bare) missing += " [" + thingName(thing) + "]";
        driveTrace.push_back("  wanted on the way to the win and given by no rule:" + missing);
        // And what rules standing in scenes that can be reached are held up by: a flag set that they want
        // clear, a thing they want that is not reached, or their having failed.
        std::map<std::string, int> held;
        for (size_t i = 0; i < rules.size(); ++i) {
            const Rule& rule = rules[i];
            if (rule.back || have.count(rule.gives) || (rule.scene != kAnywhere && !have.count(rule.scene))) continue;
            const auto bad = failedRules.find(int(i));
            if (bad != failedRules.end() && bad->second >= 3) ++held["failed: " + ruleText(int(i))];
            for (uint32_t thing : rule.forbid) {
                const auto set = have.find(thing);
                if (set != have.end() && set->second.first == 0 && thing < 0x1000000u) ++held["set, wanted clear: flag " + std::to_string(thing - 0x10000u + 1000)];
            }
            for (const std::vector<uint32_t>& group : rule.need) {
                bool any = false;
                for (uint32_t thing : group) any = any || have.count(thing) != 0;
                if (any) continue;
                for (uint32_t thing : group) {
                    if (thing >= 0x1000000u) continue;
                    ++held[std::string("not reached: ") + thingName(thing)];
                }
            }
        }
        std::vector<std::pair<int, std::string>> most;
        for (const auto& [what, times] : held) most.emplace_back(times, what);
        std::sort(most.rbegin(), most.rend());
        std::string heldText;
        for (size_t i = 0; i < most.size() && i < 25; ++i) heldText += " [" + most[i].second + " x" + std::to_string(most[i].first) + "]";
        driveTrace.push_back("  rules in reach are held up by:" + heldText);
        // And the chain back from the win: for each thing not reached, the rules that would give it and what
        // each of them lacks, a few levels down.
        const auto name = [&](uint32_t thing) { return thingName(thing); };
        std::set<uint32_t> told;
        int linesLeft = 160;
        const std::function<void(uint32_t, int)> why = [&](uint32_t thing, int depth) {
            if (have.count(thing) || linesLeft <= 0 || depth > 90) return;
            const std::string pad(size_t(std::min(depth, 20)) + 4, ' ');
            if (!told.insert(thing).second) return;
            const auto by = givers.find(thing);
            if (by == givers.end()) {
                driveTrace.push_back(pad + name(thing) + ": nothing gives it");
                --linesLeft;
                return;
            }
            int shown = 0;
            for (int index : by->second) {
                if (shown++ >= (depth < 12 ? 1 : 3) || linesLeft <= 0) break;
                const Rule& rule = rules[size_t(index)];
                std::vector<uint32_t> lacks;
                std::string text;
                if (rule.scene != kAnywhere && !have.count(rule.scene)) lacks.push_back(rule.scene);
                for (const std::vector<uint32_t>& group : rule.need) {
                    bool any = false;
                    for (uint32_t alternative : group) any = any || have.count(alternative) != 0;
                    if (!any) lacks.insert(lacks.end(), group.begin(), group.end());
                }
                for (uint32_t forbidden : rule.forbid) {
                    const auto set = have.find(forbidden);
                    if (set == have.end() || set->second.first != 0) continue;
                    if (forbidden >= 0x1000000u) text += " [its scene's flag is set]";
                    else if (!have.count(kClear + (forbidden - 0x10000u))) lacks.push_back(kClear + (forbidden - 0x10000u));
                }
                const auto bad = failedRules.find(index);
                if (bad != failedRules.end() && bad->second >= 3) text += " [left out: it failed]";
                for (uint32_t lack : lacks) text += " " + name(lack) + ";";
                driveTrace.push_back(pad + name(thing) + " by record " + std::to_string(rule.index) + " of scene " + std::to_string(rule.scene) + " lacks:" + text);
                --linesLeft;
                for (uint32_t lack : lacks) why(lack, depth + 1);
            }
        };
        why(kWon, 0);
        // The frontier, for whoever reads a drive's result (frontier.txt): walking back from the win, the things
        // not reached that lie nearest to what is reached (the fewest conditions still lacking), each with what
        // blocks it. Kept as text while the drive goes on, and written at most once, at the drive's end,
        // if it ends with no plan.
        if (!frontierPath.empty() && driveSteps > 0) {
            std::vector<std::pair<size_t, std::string>> entries;
            std::string bareText;
            size_t bareCount = 0;
            for (uint32_t thing : looked) {
                const auto by = givers.find(thing);
                if (by == givers.end()) {
                    if (++bareCount <= 40) bareText += " " + name(thing) + ";";
                    continue;
                }
                size_t fewest = SIZE_MAX;
                std::string best;
                for (int index : by->second) {
                    const Rule& rule = rules[size_t(index)];
                    size_t count = 0;
                    std::string text;
                    if (rule.scene != kAnywhere && !have.count(rule.scene)) {
                        ++count;
                        text += " " + name(rule.scene) + " not reached" + (givers.count(rule.scene) ? ";" : " (nothing gives it);");
                    }
                    for (const std::vector<uint32_t>& group : rule.need) {
                        bool any = false;
                        for (uint32_t alternative : group) any = any || have.count(alternative) != 0;
                        if (any) continue;
                        ++count;
                        text += " needs one of (";
                        for (size_t k = 0; k < group.size() && k < 4; ++k) {
                            text += (k ? ", " : "") + name(group[k]) + (givers.count(group[k]) ? "" : " [nothing gives it]");
                        }
                        text += group.size() > 4 ? ", ...);" : ");";
                    }
                    for (uint32_t forbidden : rule.forbid) {
                        const auto set = have.find(forbidden);
                        if (set == have.end() || set->second.first != 0) continue;
                        ++count;
                        text += " blocked while " + name(forbidden) + " is set;";
                    }
                    const auto bad = failedRules.find(index);
                    if (bad != failedRules.end() && bad->second >= 3) {
                        ++count;
                        text += " left out: it failed " + std::to_string(bad->second) + " times;";
                    }
                    if (count < fewest) {
                        fewest = count;
                        best = ruleText(index) + " |" + text;
                    }
                }
                entries.emplace_back(fewest, best);
            }
            std::sort(entries.begin(), entries.end());
            char head[400];
            std::snprintf(head, sizeof head, "frontier: no way to the win from scene %u; %zu things reached; %zu things on the way back from the win are not (%zu of them given by no rule)\n",
                          unsigned(engine.currentScene().scene), have.size(), looked.size(), bareCount);
            frontierText = head;
            frontierText += "given by no rule:" + (bareText.empty() ? std::string(" none") : bareText) + "\n";
            frontierText += "nearest unreached, fewest conditions lacking first (count, rule giving it | what blocks it):\n";
            for (size_t i = 0; i < entries.size() && i < 40; ++i) frontierText += std::to_string(entries[i].first) + "  " + entries[i].second + "\n";
        }
        if (deathsExplained < 4) {
            ++deathsExplained;
            // Every thing wanted on some way to the win that nothing reached gives: a thing no rule gives, a
            // flag set that is wanted clear and that nothing clears, a rule left out as failed. For each,
            // whether having it (or the rule back) would by itself bring the win within reach again.
            std::set<uint32_t> looked2, bare2;
            std::set<int> leftOut;
            std::vector<uint32_t> stack2{kWon};
            while (!stack2.empty()) {
                const uint32_t thing = stack2.back();
                stack2.pop_back();
                if (have.count(thing) || !looked2.insert(thing).second) continue;
                const auto by = givers.find(thing);
                if (by == givers.end()) {
                    bare2.insert(thing);
                    continue;
                }
                for (int index : by->second) {
                    const Rule& rule = rules[size_t(index)];
                    const auto bad = failedRules.find(index);
                    if (bad != failedRules.end() && bad->second >= 3) leftOut.insert(index);
                    if (rule.scene != kAnywhere) stack2.push_back(rule.scene);
                    for (const std::vector<uint32_t>& group : rule.need) {
                        for (uint32_t alternative : group) stack2.push_back(alternative);
                    }
                    for (uint32_t forbidden : rule.forbid) {
                        const auto set = have.find(forbidden);
                        if (set != have.end() && set->second.first == 0 && forbidden < 0x1000000u) stack2.push_back(kClear + (forbidden - 0x10000u));
                    }
                }
            }
            std::string alone;
            for (uint32_t thing : bare2) {
                std::map<uint32_t, int> by;
                if (!winWith({thing}, &by)) continue;
                alone += " [" + name(thing) + "]";
                // (Back from the win along the rules that gave each thing: those that want this one.)
                std::set<uint32_t> walked;
                std::vector<uint32_t> todo{kWon};
                std::string users;
                int shownUsers = 0;
                while (!todo.empty()) {
                    const uint32_t t = todo.back();
                    todo.pop_back();
                    const auto found = by.find(t);
                    if (found == by.end() || !walked.insert(t).second) continue;
                    const Rule& rule = rules[size_t(found->second)];
                    bool uses = false;
                    if (rule.scene != kAnywhere) {
                        todo.push_back(rule.scene);
                        uses = uses || rule.scene == thing;
                    }
                    for (const std::vector<uint32_t>& group : rule.need) {
                        for (uint32_t alternative : group) {
                            todo.push_back(alternative);
                            uses = uses || alternative == thing;
                        }
                    }
                    for (uint32_t forbidden : rule.forbid) {
                        if (forbidden < 0x1000000u) {
                            todo.push_back(kClear + (forbidden - 0x10000u));
                            uses = uses || kClear + (forbidden - 0x10000u) == thing;
                        }
                    }
                    if (uses && shownUsers++ < 6) users += " {" + ruleText(found->second) + "}";
                }
                driveTrace.push_back("    with " + name(thing) + " the way to the win would use it at:" + users);
            }
            driveTrace.push_back("  of " + std::to_string(bare2.size()) + " things wanted that nothing gives, these would each alone bring the win within reach:" +
                                 (alone.empty() ? std::string(" none") : alone));
            std::string back;
            for (int index : leftOut) {
                const int was = failedRules[index];
                failedRules[index] = 0;
                if (winWith({})) back += " [" + ruleText(index) + "]";
                failedRules[index] = was;
            }
            driveTrace.push_back("  of " + std::to_string(leftOut.size()) + " rules left out as failed, these would each alone bring it within reach:" +
                                 (back.empty() ? std::string(" none") : back));
        }
    }

    void collectPlanSteps(Reach& have, std::set<uint32_t>& seen, std::vector<std::pair<int, int>>& candidates,
                          std::set<uint32_t>& stillWanted, std::set<uint32_t>& wantedClear) {
        std::vector<uint32_t> open{kWon};
        while (!open.empty()) {
            const uint32_t thing = open.back();
            open.pop_back();
            const auto found = have.find(thing);
            if (found == have.end() || found->second.second < 0 || !seen.insert(thing).second) continue;
            const Rule& rule = rules[size_t(found->second.second)];
            ++drivePlanSteps;
            // (For finding why a plan goes as it does: KROL_PLAN_DUMP names a file each plan is written to, a
            // thing, the round it is had at and the rule that gives it, from the win back.)
            if (const char* dump = std::getenv("KROL_PLAN_DUMP")) {
                if (std::FILE* f = std::fopen(dump, open.size() == 0 && drivePlanSteps == 1 ? "w" : "a")) {
                    std::fprintf(f, "round %d: %s\n", found->second.first, ruleText(found->second.second).c_str());
                    std::fclose(f);
                }
            }
            // (A flag of a scene is no end in itself: it is lost when the scene is left, and is only set on the
            // way to something else.)
            // (Not a flag that comes and goes, nor the clearing of one: those are seen to on the way to the
            // step that needs them.)
            if (thing >= 0x10000u && (thing < 0x1000000u || thing == kWon) && !isClear(thing) && comesAndGoes.count(thing) == 0) {
                candidates.emplace_back(found->second.first, found->second.second);
            }
            if (rule.scene != kAnywhere) open.push_back(rule.scene);
            // (A thing that is an alternative in more than one of the step's needs, within reach, meets them all at
            // once: it is gone for in each, before alternatives of one need alone, which may undo one another (game
            // 16's corridor door wants Nancy undressed or dressed for the cold, and told to dress or dressed for it:
            // only dressed for it meets both).)
            std::map<uint32_t, int> shared;
            for (const std::vector<uint32_t>& group : rule.need) {
                if (group.size() < 2) continue;
                for (uint32_t alternative : group) {
                    if (have.count(alternative)) ++shared[alternative];
                }
            }
            for (size_t g = 0; g < rule.need.size(); ++g) {
                const std::vector<uint32_t>& group = rule.need[g];
                uint32_t best = group.empty() ? kUnplanned : group.front();  // (an empty group: never had)
                for (uint32_t alternative : group) {
                    if (have.count(alternative) && (!have.count(best) || have[alternative].first < have[best].first)) best = alternative;
                }
                if (group.size() > 1 && have.count(best) && have[best].first > 0) {
                    uint32_t both = 0;
                    for (uint32_t alternative : group) {
                        if (shared[alternative] >= 2 && (both == 0 || have[alternative].first < have[both].first)) both = alternative;
                    }
                    if (both != 0) best = both;
                }
                // (Of two ways to what a step needs, the one gone for last is kept to while it is still open and not
                // much the further: which is the nearer changes as the game moves, and the driver walked to and fro
                // between the two (game 16's way into the shed, by either of two flags got far apart). One had
                // already is taken at once.)
                if (group.size() > 1) {
                    const std::pair<int, size_t> key{found->second.second, g};
                    const auto kept = alternativeKept_.find(key);
                    if (kept != alternativeKept_.end() && kept->second != best && shared[best] < 2 && have.count(kept->second) && have.count(best) && have[best].first > 0 &&
                        have[kept->second].first <= have[best].first + 40) {
                        best = kept->second;
                    }
                    alternativeKept_[key] = best;
                }
                open.push_back(best);
                const auto had = have.find(best);
                if (had != have.end() && had->second.first == 0) stillWanted.insert(best);
            }
            for (uint32_t thing : rule.forbid) {
                const auto set = have.find(thing);
                if (set != have.end() && set->second.first == 0 && thing < 0x1000000u) open.push_back(kClear + (thing - 0x10000u));
                if ((set == have.end() || set->second.first != 0) && thing < 0x1000000u && comesAndGoes.count(thing) == 0) wantedClear.insert(thing);
            }
        }
    }

    int chooseNearestStep(const Reach& have, std::vector<std::pair<int, int>>& candidates, const std::set<uint32_t>& stillWanted,
                          const std::set<uint32_t>& wantedClear) {
        int nearest = -1, nearestRound = 0;
        // The nearest step that gives something lasting is made for; but not one whose record, in giving it,
        // clears a flag the game has and the plan still needs (of three baits only one is in the box at a time:
        // what the bait now in the box is wanted for is done first), unless there is no other.
        std::sort(candidates.begin(), candidates.end());
        // (The end made for is kept to while it is still a step of the plan, for up to 250 steps: which of
        // two ends is the nearer changes as the game moves, and the driver walked to and fro between them.)
        // (Not after two changes of the character played with nothing gained: each character's way to that end can
        // begin with handing over to the other, as in game 15, and the two hand back and forth.)
        if (goalKept >= 0 && goalSteps < 250 && switchesSinceGain < 2) {
            for (const auto& [round, index] : candidates) {
                if (index != goalKept) continue;
                nearest = index;
                nearestRound = round;
                ++goalSteps;
            }
        }
        if (nearest < 0) goalSteps = 0;
        // (Nor, first, one whose way there, followed back through the plan, goes by a record that sets for good a flag
        // a step of the plan wants clear and that no step clears again: game 17's build puzzle, solved, is on the way
        // to two ends, and sets a flag the talks in 1500 want clear; those talks are had first. Only the flags of
        // lastingBlocks, so only game 17.)
        std::set<std::pair<uint16_t, int>> blockingRecords;
        for (const Rule& other : rules) {
            if (!isClear(other.gives) && wantedClear.count(other.gives) != 0 && lastingBlocks().count(other.gives) != 0) {
                blockingRecords.insert({other.scene, other.index});
            }
        }
        std::map<int, bool> wayHarmsKnown;
        std::function<bool(int)> wayHarms = [&](int index) -> bool {
            const auto known = wayHarmsKnown.find(index);
            if (known != wayHarmsKnown.end()) return known->second;
            wayHarmsKnown[index] = false;  // (a ring: no harm by it)
            const Rule& rule = rules[size_t(index)];
            bool harms = blockingRecords.count({rule.scene, rule.index}) != 0;
            const auto follow = [&](uint32_t thing) {
                const auto had = have.find(thing);
                if (!harms && had != have.end() && had->second.first > 0 && had->second.second >= 0) harms = wayHarms(had->second.second);
            };
            if (rule.scene != kAnywhere) follow(rule.scene);
            for (const std::vector<uint32_t>& group : rule.need) {
                uint32_t best = 0;
                int bestRound = INT_MAX;
                for (uint32_t alternative : group) {
                    const auto had = have.find(alternative);
                    if (had != have.end() && had->second.first < bestRound) {
                        best = alternative;
                        bestRound = had->second.first;
                    }
                }
                if (bestRound != INT_MAX) follow(best);
            }
            wayHarmsKnown[index] = harms;
            return harms;
        };
        for (int pass = 0; pass < 2 && nearest < 0; ++pass) {
            for (const auto& [round, index] : candidates) {
                bool harms = false;
                if (pass == 0 && !blockingRecords.empty()) harms = wayHarms(index);
                if (pass == 0) {
                    const Rule& rule = rules[size_t(index)];
                    for (const Rule& other : rules) {
                        if (other.scene != rule.scene || other.index != rule.index) continue;
                        // (Nor one that sets for good a flag a later step of the plan wants clear: a talk
                        // that is only had before some other thing is done is had first.)
                        if (!isClear(other.gives)) {
                            harms = harms || wantedClear.count(other.gives) != 0;
                            continue;
                        }
                        harms = harms || stillWanted.count(0x10000u + (other.gives - kClear)) != 0;
                    }
                }
                if (harms) continue;
                nearest = index;
                nearestRound = round;
                break;
            }
        }
        driveToward = nearest;
        goalKept = nearest;
        return nearest;
    }

    int chainBack(int nearest, Reach& have, const std::set<uint32_t>& seen) {
        // Back from it to a rule that can be carried out where the game stands: first to the scene the rule is
        // in, then to whatever else it still wants (the flags of that scene; all else it wants is had already, or
        // what gives it would have been the nearer).
        // (What was begun is gone on with: if the rule last chosen to put something right is not done and its
        // scene can still be reached, the way is worked out to it and not afresh from the far end, where the
        // choice between two ways of putting the same thing right can fall differently at every step.)
        int startAt = nearest;
        lastChain.clear();
        // (KROL_CHAIN_DUMP: where going back from the end made for found nothing to go on with, and why.)
        const auto chainGaveUp = [&](int at, int why) {
            if (const char* dump = std::getenv("KROL_CHAIN_DUMP")) {
                if (std::FILE* f = std::fopen(dump, "a")) {
                    std::fprintf(f, "  gave up (%d) at: %s\n", why, ruleText(at).c_str());
                    std::fclose(f);
                }
            }
        };
        if (keptTo >= 0 && keptToward == nearest) {
            const Rule& kept = rules[size_t(keptTo)];
            const bool done = isClear(kept.gives) ? hasNowSet.count(0x10000u + (kept.gives - kClear)) == 0 : hasNowSet.count(kept.gives) != 0;
            const auto bad = failedRules.find(keptTo);
            if (!done && (kept.scene == kAnywhere || have.count(kept.scene)) && !(bad != failedRules.end() && bad->second >= 3) && keptSteps < 60) {
                startAt = keptTo;
                ++keptSteps;
            } else {
                keptTo = -1;
            }
        } else {
            keptTo = -1;
        }
        keptToward = nearest;
        for (int at = startAt, guard = 0; at >= 0 && guard < 4000; ++guard) {
            const Rule& rule = rules[size_t(at)];
            int before = -1;
            // First what comes and goes and is wrong for this rule as the game stands: a flag set that it wants
            // clear, a flag it needs that is not set. These are put right elsewhere, before the walk.
            for (size_t f = 0; before < 0 && f < rule.forbid.size(); ++f) {
                const uint32_t thing = rule.forbid[f];
                const auto set = have.find(thing);
                if (set == have.end() || set->second.first != 0 || thing >= 0x1000000u) continue;
                const auto cleared = have.find(kClear + (thing - 0x10000u));
                if (cleared == have.end()) { chainGaveUp(at, 1); return -1; }
                before = cleared->second.second;
                noteClearing(before, thing);
                if (keptTo < 0) {
                    keptTo = before;
                    keptSteps = 0;
                }
            }
            // (Of the alternatives had, the soonest; but not one whose giver this run of rules has already gone back
            // through, while another is had: that leads round in a ring, as an item handed back only on a flag set by
            // the very click that uses the item up.)
            const auto bestOf = [&](const std::vector<uint32_t>& group) {
                uint32_t best = group.empty() ? kUnplanned : group.front();  // (an empty group: never had)
                bool bestInRing = true;
                for (uint32_t alternative : group) {
                    const auto had = have.find(alternative);
                    if (had == have.end()) continue;
                    const bool inRing = had->second.second >= 0 &&
                                        (had->second.second == at ||
                                         std::find(lastChain.begin(), lastChain.end(), had->second.second) != lastChain.end());
                    if (!have.count(best) || (bestInRing && !inRing) || (bestInRing == inRing && had->second.first < have[best].first)) {
                        best = alternative;
                        bestInRing = inRing;
                    }
                }
                return best;
            };
            // (A flag that comes and goes, not had, which a record of the rule's own scene sets: it is set
            // there, once the scene is reached. Set elsewhere it may be cleared again on the way, as the
            // flag for a fish on the line is by the dock between two fishing places.)
            const auto ownGiver = [&](uint32_t thing) {
                if (thing >= 0x1000000u || comesAndGoes.count(thing) == 0 || hasNowSet.count(thing) != 0 || rule.scene == kAnywhere) return -1;
                for (size_t q = 0; q < rules.size(); ++q) {
                    if (rules[q].scene != rule.scene || rules[q].gives != thing || losing.count(int(q)) != 0) continue;
                    const auto bad = failedRules.find(int(q));
                    if (bad != failedRules.end() && bad->second >= 3) continue;
                    // (Only one the plan can carry out: a record of the first visit, the scene seen before, is none.
                    // Nor one whose needs are had only through the steps this run of rules has gone back through,
                    // followed through the scene's own flags a few deep: an item handed back only on a flag the click
                    // that uses the item up sets leads round in a ring.)
                    std::function<bool(int, int)> canDo = [&](int r, int depth) {
                        for (const std::vector<uint32_t>& group : rules[size_t(r)].need) {
                            const bool any = std::any_of(group.begin(), group.end(), [&](uint32_t t) {
                                const auto had = have.find(t);
                                if (had == have.end()) return false;
                                const int g = had->second.second;
                                if (g < 0) return true;
                                if (g == at || std::find(lastChain.begin(), lastChain.end(), g) != lastChain.end()) return false;
                                return t < 0x1000000u || depth <= 0 || canDo(g, depth - 1);
                            });
                            if (!any) return false;
                        }
                        return true;
                    };
                    if (!canDo(int(q), 3)) continue;
                    return int(q);
                }
                return -1;
            };
            // (Of the records of a scene that give a flag of the scene a step needs, the one that wants most of what
            // the step wants besides: the shell is clicked while the shell the step needs is the one shown, not
            // another, as game 15's spinner of shells asks.)
            const auto sceneFlagGiver = [&](uint32_t flag, const Rule& of, int fallback) {
                int chosen = fallback, most = -1;
                const auto inRing = [&](int q) { return q == at || std::find(lastChain.begin(), lastChain.end(), q) != lastChain.end(); };
                for (size_t q = 0; q < rules.size(); ++q) {
                    const Rule& g = rules[q];
                    if (g.gives != flag || g.scene != of.scene || losing.count(int(q)) != 0 || inRing(int(q))) continue;
                    const auto bad = failedRules.find(int(q));
                    if (bad != failedRules.end() && bad->second >= 3) continue;
                    bool canDo = true;
                    for (const std::vector<uint32_t>& group : g.need) {
                        canDo = canDo && std::any_of(group.begin(), group.end(), [&](uint32_t t) { return have.count(t) != 0; });
                    }
                    if (!canDo) continue;
                    int shared = 0;
                    for (const std::vector<uint32_t>& group : of.need) {
                        if (group.size() == 1 && group[0] >= 0x1000000u) continue;
                        if (std::find(g.need.begin(), g.need.end(), group) != g.need.end()) ++shared;
                    }
                    if (shared > most || (shared == most && int(q) == fallback)) {
                        most = shared;
                        chosen = int(q);
                    }
                }
                // (Never a step this run of rules has gone back through, while another can give it.)
                if (fallback >= 0 && inRing(fallback) && most >= 0) return chosen;
                return most > 0 ? chosen : fallback;
            };
            // (An amount first: what comes and goes, as a seller's offer does, is had only just before it is wanted,
            // while what was earned stays.)
            // (Of several things still wanted, the one the plan reaches soonest first: a change of character, reached
            // last, waits until what the one played can do is done, as Nancy's call that frees the brothers' way.)
            // (And what lasts before what comes and goes: game 16's snowshoes are put on only out of doors, a flag the
            // lodge's door clears again, so the snowshoes are fetched first and the door gone out of last.)
            for (int pass = 0; pass < 3 && before < 0; ++pass) {
                const bool amountsFirst = pass == 0, fleetingLast = pass == 2;
                // (What comes and goes waits also for the scene the step is in, where that is still to be reached: the
                // snowshoes' close-up, where they are put on out of doors, is opened only once they are had.)
                // (But a close-up opened from anywhere is opened last, once what it opens with is had: going to it
                // before going out of doors would have it opened indoors, for nothing, and again.)
                // (And only where the way to the scene wants something besides scenes that is not had now, as the
                // snowshoes: a scene merely walked to is walked to last, after what comes and goes is fetched. Going
                // there first would have the drive turn back for it each time it set out for the flag, game 16's 4113.)
                if (fleetingLast && rule.scene != kAnywhere) {
                    const auto in = have.find(rule.scene);
                    if (in != have.end() && in->second.first > 0 && in->second.second >= 0) {
                        const std::set<uint32_t> now = hasNow();
                        bool wantsMore = false;
                        uint32_t at = rule.scene;
                        for (int hops = 0; hops < 400 && !wantsMore; ++hops) {
                            const auto by = have.find(at);
                            if (by == have.end() || by->second.first <= 0 || by->second.second < 0) break;
                            const Rule& opener = rules[size_t(by->second.second)];
                            for (const std::vector<uint32_t>& group : opener.need) {
                                bool any = false, lasting = false;
                                for (uint32_t thing : group) {
                                    any = any || now.count(thing) != 0;
                                    // (An item not had counts however it may later go: it is still to be fetched.
                                    // Game 16's item 23, used up as it is looked at, taken for nothing to get, would
                                    // have a flag that the way to it clears fetched first, and again, each time.)
                                    lasting = lasting || (thing >= 0x10000u && thing < 0x1000000u &&
                                                          (comesAndGoes.count(thing) == 0 || (thing >= 0x20000u && thing < 0x30000u)));
                                }
                                wantsMore = wantsMore || (!any && lasting);
                            }
                            if (opener.scene == kAnywhere || now.count(opener.scene) != 0) break;
                            at = opener.scene;
                        }
                        if (wantsMore) break;
                    }
                }
                int soonest = INT_MAX;
                uint32_t soonestThing = 0;
                std::vector<uint32_t> wanting;
                for (size_t g = 0; g < rule.need.size(); ++g) {
                    const uint32_t best = bestOf(rule.need[g]);
                    if (isAmount(best) != amountsFirst) continue;
                    if (!amountsFirst && (comesAndGoes.count(best) != 0) != fleetingLast) continue;
                    if (best >= 0x1000000u) continue;  // (a flag of the scene: after the scene is reached)
                    if (ownGiver(best) >= 0) continue;
                    const auto got = have.find(best);
                    if (got == have.end()) { chainGaveUp(at, 4); return -1; }
                    if (got->second.second >= 0) wanting.push_back(best);
                    if (got->second.second >= 0 && got->second.first < soonest) {
                        soonest = got->second.first;
                        before = got->second.second;
                        soonestThing = best;
                    }
                }
                // (Of several things a step still wants, the one gone for last is kept to while it is still wanted and
                // not much the further: which is the soonest changes as the game moves, and the drive walked to and
                // fro between them, game 16's item 15 up the stairs and flag 2503 out by the lodge, each the nearer
                // from the other's side.)
                if (before >= 0) {
                    const auto kept = needKept_.find(at);
                    if (kept != needKept_.end() && kept->second != soonestThing &&
                        std::find(wanting.begin(), wanting.end(), kept->second) != wanting.end()) {
                        const auto got = have.find(kept->second);
                        if (got->second.first <= soonest + 40) {
                            before = got->second.second;
                            soonestThing = kept->second;
                        }
                    }
                    needKept_[at] = soonestThing;
                }
            }
            // The same for the rule that gives a flag of the scene this rule needs: what that one wants from
            // elsewhere is fetched before the scene is walked to, not found wanting once there (which sent the
            // driver out again, and back, and out).
            // (And so on inwards: what gives a flag of the scene may itself want another flag of the scene, or a
            // flag that comes and goes and is set in the scene, whose givers are looked at in turn.)
            {
                std::vector<int> inner;
                std::set<int> looked;
                const auto queue = [&](const Rule& of) {
                    for (const std::vector<uint32_t>& group : of.need) {
                        const uint32_t best = bestOf(group);
                        int giver = -1;
                        if (best >= 0x1000000u) {
                            const auto got = have.find(best);
                            if (got != have.end()) giver = sceneFlagGiver(best, of, got->second.second);
                        } else {
                            giver = ownGiver(best);
                        }
                        if (giver >= 0 && looked.insert(giver).second) inner.push_back(giver);
                    }
                };
                queue(rule);
                for (size_t at2 = 0; before < 0 && at2 < inner.size() && at2 < 12; ++at2) {
                    const Rule& giver = rules[size_t(inner[at2])];
                    for (size_t f = 0; before < 0 && f < giver.forbid.size(); ++f) {
                        const uint32_t thing = giver.forbid[f];
                        const auto set = have.find(thing);
                        if (set == have.end() || set->second.first != 0 || thing >= 0x1000000u) continue;
                        const auto cleared = have.find(kClear + (thing - 0x10000u));
                        if (cleared == have.end()) { chainGaveUp(at, 5); return -1; }
                        before = cleared->second.second;
                        noteClearing(before, thing);
                    }
                    for (int amountsFirst = 1; amountsFirst >= 0; --amountsFirst) {
                        for (size_t n = 0; before < 0 && n < giver.need.size(); ++n) {
                            const uint32_t wanted = bestOf(giver.need[n]);
                            if (isAmount(wanted) != (amountsFirst == 1)) continue;
                            if (wanted >= 0x1000000u || ownGiver(wanted) >= 0) continue;
                            const auto had = have.find(wanted);
                            if (had == have.end()) { chainGaveUp(inner[at2], 6000000 + int(wanted)); return -1; }
                            before = had->second.second;
                        }
                    }
                    queue(giver);
                }
            }
            // Then the scene the rule is in.
            if (before < 0 && rule.scene != kAnywhere) {
                const auto scene = have.find(rule.scene);
                if (scene == have.end()) { chainGaveUp(at, 7); return -1; }
                before = scene->second.second;
                // (Game 17: of the ways into the scene from the same scene, as soon had, one that is taken by
                // a choice that also gives something the plan wants and the game has not: game 17's lock of ten digits
                // is gone through a scene a digit, each choice setting its digit and leading on, and the plan went on
                // through each by the first choice, setting every digit wrong but the one it went for.)
                if (engine.gameCode() == "17" && before >= 0) {
                    const auto keeps = [&](int q) {
                        const Rule& g = rules[size_t(q)];
                        for (const Rule& s : rules) {
                            if (s.scene != g.scene || &s == &g || s.gives < 0x10000u || s.gives >= 0x1000000u || isClear(s.gives)) continue;
                            if (seen.count(s.gives) == 0 || hasNowSet.count(s.gives) != 0) continue;
                            for (const std::vector<uint32_t>& group : g.need) {
                                if (group.size() == 1 && group[0] >= 0x1000000u && std::find(s.need.begin(), s.need.end(), group) != s.need.end()) return true;
                            }
                        }
                        return false;
                    };
                    const int round = scene->second.first;
                    const uint16_t from = rules[size_t(before)].scene;
                    for (size_t q = 0; q < rules.size() && !keeps(before); ++q) {
                        const Rule& g = rules[q];
                        if (g.gives != rule.scene || g.scene != from || int(q) == before || losing.count(int(q)) != 0) continue;
                        const auto bad = failedRules.find(int(q));
                        if (bad != failedRules.end() && bad->second >= 3) continue;
                        bool can = true;
                        for (const std::vector<uint32_t>& group : g.need) {
                            can = can && std::any_of(group.begin(), group.end(), [&](uint32_t t) {
                                const auto had = have.find(t);
                                return had != have.end() && had->second.first < round;
                            });
                        }
                        if (can && keeps(int(q))) before = int(q);
                    }
                }
            }
            // Then the flags of that scene: first what comes and goes and is set there (the bait taken), then
            // the scene's own flags (the cast, which with no bait taken sends the player back to the dock).
            for (int pass = 0; pass < 2; ++pass) {
                for (size_t g = 0; before < 0 && g < rule.need.size(); ++g) {
                    const uint32_t best = bestOf(rule.need[g]);
                    if (best < 0x1000000u) {
                        if (pass == 0) before = ownGiver(best);
                        continue;
                    }
                    if (pass == 0) continue;
                    const auto got = have.find(best);
                    if (got == have.end()) { chainGaveUp(at, 8); return -1; }
                    before = sceneFlagGiver(best, rule, got->second.second);
                }
            }
            lastChain.push_back(at);
            // (KROL_CHAIN_DUMP names a file each chain is written to, from the end made for to the step taken.)
            if (const char* dump = std::getenv("KROL_CHAIN_DUMP")) {
                if (std::FILE* f = std::fopen(dump, "a")) {
                    std::fprintf(f, "%s%s\n", lastChain.size() == 1 ? "chain: " : "  then: ", ruleText(at).c_str());
                    std::fclose(f);
                }
            }
            if (before == at) {
                // (A step that leads back to itself: for KROL_CHAIN_DUMP, what it needs, and no way from here.)
                if (const char* dump = std::getenv("KROL_CHAIN_DUMP")) {
                    if (std::FILE* f = std::fopen(dump, "a")) {
                        std::fprintf(f, "  leads to itself (rule %d); it needs:", at);
                        for (const std::vector<uint32_t>& group : rules[size_t(at)].need) {
                            std::fprintf(f, " [");
                            for (uint32_t t : group) std::fprintf(f, " %X%s(by %d)", t, have.count(t) ? "" : "(not had)", have.count(t) ? have[t].second : -2);
                            std::fprintf(f, " ]");
                        }
                        std::fprintf(f, "\n");
                        std::fclose(f);
                    }
                }
                chainGaveUp(at, 9);
                return -1;
            }
            if (before < 0) {
                if (!leftForGood(at)) return at;
                ++leftForGoodDepth_;
                const int instead = nextRule();
                --leftForGoodDepth_;
                return instead;
            }
            at = before;
        }
        return -1;
    }

    // Game 17: a step that takes the game out of where it stands, by a way that does not lead back (a call from a
    // passage come to only once, by a puzzle's ending), when from where it leads the win is no longer to be had, is
    // set aside until something is gained, and the plan is worked out again without it: what wants doing there is
    // done before it is left. Game 17's passage behind the solved build puzzle leads on to the caves, and a call
    // from it, toward a flag elsewhere, left both behind for good. (Not on a stream beside the main one: its ending
    // goes back to the main scene by itself.)
    int leftForGoodDepth_ = 0;
    bool leftForGood(int at) {
        const Rule& rule = rules[size_t(at)];
        const uint16_t here = engine.currentScene().scene;
        if (engine.gameCode() != "17" || engine.streamReturnScene() != kNoScene || leftForGoodDepth_ >= 8) return false;
        // (Where it leads: the scene it gives, or, for a flag of the scene stood in, the scenes that the scene's
        // records go to on that flag: game 17's choice in 4567 sets a flag of the scene, and
        // a film on it leaves for 4580.)
        std::set<uint32_t> to;
        if (rule.gives < 0x10000u && rule.gives != here) to.insert(rule.gives);
        if (rule.gives >= 0x1000000u && rule.scene == here) {
            for (const Rule& on : rules) {
                if (on.scene != here || on.gives >= 0x10000u || on.gives == here) continue;
                if (std::find(on.need.begin(), on.need.end(), std::vector<uint32_t>{rule.gives}) != on.need.end()) to.insert(on.gives);
            }
        }
        if (to.empty()) return false;
        std::map<uint32_t, int> from;
        for (uint32_t thing : hasNowSet) {
            // (all but the scenes stood in and their flags)
            if (thing >= 0x10000u && thing < 0x1000000u) from[thing] = 0;
        }
        bool shuts = false;
        for (uint32_t scene : to) {
            std::map<uint32_t, int> there = from;
            there[scene] = 0;
            shuts = shuts || !(reachFrom(there, here) || reachFrom(there, kWon));
        }
        if (!shuts) return false;
        bannedUntilGain.insert(at);
        driveTrace.push_back("  " + ruleText(at) + " would leave scene " + std::to_string(here) +
                             " for good, and the win with it: set aside until something is gained");
        return true;
    }
    // Whether a thing can be had from what is given (each had now), as winWith works it out.
    bool reachFrom(std::map<uint32_t, int> have, uint32_t wanted) {
        for (int round = 1; round < 1000 && !have.count(wanted); ++round) {
            std::vector<uint32_t> fresh;
            for (size_t i = 0; i < rules.size(); ++i) {
                if (givesFrom(i, have, round)) fresh.push_back(rules[i].gives);
            }
            if (fresh.empty()) break;
            for (uint32_t thing : fresh) have.emplace(thing, round + 1);
        }
        return have.count(wanted) != 0;
    }

    // The lines that carry out a step on the later phone, through its keys as a player presses them.
    std::string phoneSteps(const Rule& rule) {
        const Phone& phone = engine.phone();
        std::string lines = "phone";
        const auto sendTo = [&](int16_t row) {
            lines += "\ntap @phone:soft:2\ntap @phone:row:" + std::to_string(row) + "\ntap @phone:soft:2\ntap @phone:screen";
        };
        if (rule.kind == kPhoneCall && !phone.isCameraPhone()) {
            // (The keypad phone: the number's keys, then the call key where the number is shorter than the most.)
            const Phone::Contact& who = phone.contacts()[size_t(rule.phone)];
            size_t dialed = 0;
            for (uint8_t digit : who.digits) {
                if (digit >= Phone::kEndOfNumber) break;
                lines += "\ntap @phone:key:" + std::to_string(int(digit));
                ++dialed;
            }
            if (dialed < Phone::kDigits) lines += "\ntap @phone:call";
            lines += "\nwait 9000\nsettle";
            return lines;
        }
        if (rule.kind == kPhoneCall) {
            lines += "\ntap @phone:soft:2\ntap @phone:contact:" + std::to_string(rule.phone) + "\ntap @phone:soft:0\nwait 9000\nsettle";
            return lines;
        }
        const Phone::Subject& subject = phone.subjects()[size_t(rule.phone)];
        if (rule.kind == kPhoneShot) {
            // (With the camera full, the newest picture goes first.)
            if (phone.pictures().size() >= phone.mostPictures()) {
                lines += "\ntap @phone:soft:1\ntap @phone:pictures\ntap @phone:soft:1\ntap @phone:soft:1\ntap @phone:screen\ntap @phone:back";
            }
            lines += "\ntap @phone:soft:0\ntap @phone:subject:" + std::to_string(rule.phone);
            if (subject.takenFlag == -1) sendTo(subject.sendTo);
        } else {
            // The newest picture that shows the subject, reached from the newest of all.
            size_t at = phone.pictures().size();
            for (size_t i = 0; i < phone.pictures().size(); ++i) {
                const std::vector<int16_t>& has = phone.pictures()[i].subjects;
                if (std::find(has.begin(), has.end(), int16_t(rule.phone)) != has.end()) at = i;
            }
            lines += "\ntap @phone:soft:1\ntap @phone:pictures";
            for (size_t i = at; i + 1 < phone.pictures().size(); ++i) lines += "\ntap @phone:earlier";
            sendTo(subject.sendTo);
        }
        lines += "\ntap @phone:close\nwait 300\nsettle";
        return lines;
    }

    // The lines that take a picture of a camera subject (game 14): the camera looked at, "take", the
    // viewfinder's click on the subject, and the album left again.
    std::string cameraSteps(const Rule& rule) const {
        const BootData::Camera::Subject& s = engine.boot().camera.subjects[size_t(rule.phone)];
        const Rect& view = engine.boot().viewport;
        const int32_t x = engine.shownX(view.left + (s.area.left + s.area.right) / 2), y = engine.shownY(view.top + (s.area.top + s.area.bottom) / 2);
        return "view-item " + std::to_string(cameraItem_) + "\ntap @take\nwait 1500\ntap " + std::to_string(x) + " " +
               std::to_string(y) + "\nwait 1500\ntap @exit\nwait 600\nsettle";
    }
    // The lines that make a call on the scene's desk telephone: each digit's key, then the call heard out.
    static std::string dialSteps(const Rule& rule) {
        std::string lines;
        for (char d : rule.dial) lines += "tap @key:" + std::string(1, d) + "\nwait 600\n";
        return lines + "await 120\nsettle";
    }

    // The line that picks a reply on offer: its number, and the scene it leads to where that is known, so that a way
    // gone again picks the same reply should the replies on offer stand in another order.
    std::string chooseLine(int index) const {
        const std::vector<uint16_t> lead = engine.choiceScenes();
        std::string line = "choose " + std::to_string(index);
        if (index >= 0 && size_t(index) < lead.size()) line += " to " + std::to_string(lead[size_t(index)]);
        return line;
    }

    void doNoted(const std::string& lines) {
        std::istringstream each(lines);
        for (std::string line; std::getline(each, line);) {
            driven.push_back(line);
            redo(line);
        }
    }

    // A rule found in the shadow of an earlier record of its scene (one that takes its clicks, or holds the floor
    // of the conversation): it is noted that the rule waits for that record to be dead, which it is when one of
    // the flags it wants clear is set.
    void noteShadow(int index, int taker) {
        const Rule& rule = rules[size_t(index)];
        // (Only what every rule of that record wants clear: the record's own conditions, and not those of one
        // reply or another of a conversation.)
        std::vector<uint32_t> kills;
        bool first = true;
        for (const Rule& other : rules) {
            if (other.scene != rule.scene || int(other.index) != taker) continue;
            std::vector<uint32_t> mine;
            for (uint32_t thing : other.forbid) {
                if (thing < 0x1000000u && (first || std::find(kills.begin(), kills.end(), thing) != kills.end())) mine.push_back(thing);
            }
            kills = mine;
            first = false;
        }
        // (Not a flag the rule itself wants clear: asking for it set would ask for what shuts the rule too,
        // and the driver then set and cleared it by turns.)
        kills.erase(std::remove_if(kills.begin(), kills.end(),
                                   [&](uint32_t thing) { return std::find(rule.forbid.begin(), rule.forbid.end(), thing) != rule.forbid.end(); }),
                    kills.end());
        // (Nothing known that it wants clear: a flag that every rule of that record wants set, and that some
        // record clears again, kills it as well once cleared.)
        if (kills.empty()) {
            std::vector<uint32_t> wanted;
            bool firstTaker = true;
            for (const Rule& other : rules) {
                if (other.scene != rule.scene || int(other.index) != taker) continue;
                std::vector<uint32_t> mine;
                for (const std::vector<uint32_t>& group : other.need) {
                    if (group.size() != 1 || group[0] < 0x10000u || group[0] >= 0x20000u) continue;
                    if (firstTaker || std::find(wanted.begin(), wanted.end(), group[0]) != wanted.end()) mine.push_back(group[0]);
                }
                wanted = mine;
                firstTaker = false;
            }
            for (uint32_t thing : wanted) {
                if (comesAndGoes.count(thing) != 0) kills.push_back(kClear + (thing - 0x10000u));
            }
        }
        driveTrace.push_back("  in the shadow of record " + std::to_string(taker) + " of the scene: " + ruleText(index) +
                             (kills.empty() ? " (nothing known kills that record)" : ""));
        if (shadows.insert({index, taker}).second && !kills.empty()) {
            rules[size_t(index)].need.push_back(kills);
            timesSinceGain.clear();  // (something was learned: the way here was not walked in vain)
            clearedInVain.clear();
        } else {
            failedRules[index] = std::max(failedRules[index], 3);
        }
        shadowed = true;
    }

    // A number made from the whole of what a saved game would hold now: two games that stand alike have the same.
    static uint32_t stateMark(Engine& engine) {
        uint32_t mark = 2166136261u;
        for (uint8_t byte : engine.save()) mark = (mark ^ byte) * 16777619u;
        return mark;
    }
    // (For finding why a way gone again parts from the way first gone: what a saved game does not hold, the panels
    // as they stand and the streams, as a line. KROL_RUNTIME_SAY prints it at every "# at" of a drive and of a relive.)
    static std::string runtimeText(Engine& engine) {
        uint32_t mark = 2166136261u;
        const auto mix = [&](uint32_t v) { mark = (mark ^ v) * 16777619u; };
        std::string shown;
        for (const ndui::Panel& p : engine.panels().all()) {
            mix(uint32_t(p.shown));
            mix(p.input ? 1u : 0u);
            if (p.visible()) shown += " " + p.name() + (p.input ? "" : "(no input)");
            for (const ndui::Control& c : p.children) {
                mix((c.visible ? 1u : 0u) | (c.enabled ? 2u : 0u) | (c.checked ? 4u : 0u));
                mix(uint32_t(c.value));
            }
        }
        return std::to_string(mark) + " |" + shown + " | " + engine.streamsText() + " | talker " + std::to_string(engine.talker()) + " choices " +
               std::to_string(engine.choiceCount()) + " held " + std::to_string(engine.heldItem());
    }

    // A scene's places that set a flag (its event-flags records' rules, one for each record): with gameFlagsOnly, those
    // that set one of the game's flags, not one of the scene's own.
    std::vector<int> flagPlaces(uint16_t scene, bool gameFlagsOnly) const {
        std::vector<int> places;
        for (size_t r = 0; r < rules.size(); ++r) {
            const Rule& d = rules[r];
            if (d.scene != scene || d.gives < 0x10000u || (gameFlagsOnly && d.gives >= 0x1000000u) || isClear(d.gives) || d.kind <= 0) continue;
            if (engine.mechanicName(uint8_t(d.kind)).rfind("event-flags", 0) != 0) continue;
            bool seen = false;
            for (int other : places) seen = seen || rules[size_t(other)].index == d.index;
            if (!seen) places.push_back(int(r));
        }
        return places;
    }

    // The game's chance set afresh after it was put back, a moment let pass, and noted as the line "fresh" (which does
    // the same when gone again): a game put back is not one that went on.
    void noteFresh() {
        const uint32_t seed = ++seedsGiven * 2654435761u + 12345u;
        engine.seed(seed);
        {
            Unnoted fresh(unnoted_);  // (what the line "fresh" does when gone again)
            quiet(300);
            settle();
        }
        driven.push_back("fresh " + std::to_string(seed));
    }

    // Carries a rule out; whether what it gives then holds.
    // A scene of dials: places that each set a flag the scene then turns into a step of one of the game's values,
    // and tests of the values that set the scene's own flags. The flags `want` are sought by turning: each dial is
    // clicked up to twelve times from where the scene stands, and the number of clicks that leaves most of them set
    // is kept (the game put back and clicked again so many times), until all are set or no dial does better.
    // A search of a scene's buttons (every place of it that sets a flag) for the flag a puzzle of the game's values
    // sets: breadth first, from kept states, each state told by the values the puzzle tests and the flags set; the
    // clicks found are then made from where the scene stood. Nothing of the puzzle's arithmetic is assumed: what each
    // click does is seen.
    bool searchClicks(int index) {
        const Rule& rule = rules[size_t(index)];
        const uint16_t scene = rule.scene;
        const uint32_t want = rule.gives;
        const std::vector<int> buttons = flagPlaces(scene, false);
        if (buttons.empty() || engine.currentScene().scene != scene) return false;
        const std::vector<int>& values = valueSearchValues_[size_t(index)];
        const auto key = [&] {
            std::string k;
            for (int v : values) k += std::to_string(int(engine.value(size_t(v)))) + ",";
            for (uint16_t f : engine.flagsSet()) k += std::to_string(f) + ",";
            return k;
        };
        const auto click = [&](int button) {
            carryOut(button);
            quiet(1500);
            settle();
        };
        struct Node {
            Bytes state;
            std::vector<int> path;
        };
        const Bytes start = engine.save();
        const size_t lines = driven.size();
        std::deque<Node> queue;
        queue.push_back({start, {}});
        std::set<std::string> seenStates{key()};
        std::vector<int> found;
        bool solved = false;
        size_t tried = 0;
        for (size_t expanded = 0; !queue.empty() && expanded < 2000 && !solved; ++expanded) {
            const Node node = std::move(queue.front());
            queue.pop_front();
            for (int button : buttons) {
                engine.restore(node.state);
                engine.backToGame();
                quiet(300);
                settle();
                click(button);
                ++tried;
                if (hasNow().count(want) != 0) {
                    found = node.path;
                    found.push_back(button);
                    solved = true;
                    break;
                }
                if (engine.currentScene().scene != scene || engine.screenName() != "game") continue;
                if (!seenStates.insert(key()).second) continue;
                Node next{engine.save(), node.path};
                next.path.push_back(button);
                queue.push_back(std::move(next));
            }
        }
        // (Put back as it was, and noted as a line of its own, "fresh", that going again does the same: a game put
        // back is not one that went on, and without the line the way noted went astray after every search.)
        engine.restore(start);
        engine.backToGame();
        driven.resize(lines);
        noteFresh();
        driveTrace.push_back("  search of the buttons of scene " + std::to_string(scene) + " for " + ruleText(index) + ": " +
                             (solved ? std::to_string(found.size()) + " clicks" : "none found") + " (" + std::to_string(tried) + " tried, " +
                             std::to_string(seenStates.size()) + " states)");
        if (!solved) return false;
        for (int button : found) click(button);
        return hasNow().count(want) != 0;
    }

    bool turnDials(uint16_t scene, const std::vector<uint32_t>& want) {
        const std::vector<int> dials = flagPlaces(scene, true);
        if (dials.empty() || want.empty() || dialsInVain.count({scene, want.front()}) != 0) return false;
        const auto count = [&] {
            const std::set<uint32_t> now = hasNow();
            size_t n = 0;
            for (uint32_t w : want) n += now.count(w);
            return n;
        };
        const auto click = [&](int dial) {
            carryOut(dial);
            quiet(1500);
            settle();
            return engine.currentScene().scene == scene && engine.screenName() == "game";
        };
        for (int pass = 0; pass < 4 && count() < want.size(); ++pass) {
            bool better = false;
            for (int dial : dials) {
                const Bytes start = engine.save();
                const size_t lines = driven.size();
                size_t bestN = count();
                int bestK = 0;
                for (int k = 1; k <= 12; ++k) {
                    if (!click(dial)) break;
                    const size_t n = count();
                    if (n > bestN) {
                        bestN = n;
                        bestK = k;
                    }
                    if (n == want.size()) break;
                }
                engine.restore(start);
                engine.backToGame();
                driven.resize(lines);
                // (Noted as "fresh", as after a search of buttons: see there.)
                noteFresh();
                for (int k = 0; k < bestK; ++k) click(dial);
                better = better || bestK > 0;
                if (count() == want.size()) break;
            }
            if (!better) break;
        }
        driveTrace.push_back("  dials of scene " + std::to_string(scene) + ": " + std::to_string(count()) + " of the " + std::to_string(want.size()) +
                             " flags wanted are set");
        if (count() < want.size()) dialsInVain.insert({scene, want.front()});
        return count() == want.size();
    }

    // (For the trace: the scenes the step passed through, if any.)
    std::string passedText() const {
        if (passedNow.empty()) return "";
        std::string out = "; passed";
        for (uint16_t s : passedNow) out += " " + std::to_string(s);
        return out;
    }

    // Out of a scene by one of its ways and straight back in by a way of the scene reached, both open as the game
    // stands; false if no such pair is found or the game is not back. One at a time: a step of the way out or back
    // that would itself step out and back again (a scene change that never comes about by itself, as game 8's) is
    // taken alone, with no other stepped into from it.
    bool steppingOut_ = false;
    bool stepOutAndBack(uint16_t scene) {
        if (steppingOut_) return false;
        steppingOut_ = true;
        const bool back = stepOutAndBackOnce(scene);
        steppingOut_ = false;
        return back;
    }
    bool stepOutAndBackOnce(uint16_t scene) {
        const std::set<uint32_t> now = hasNow();
        const auto open = [&](const Rule& r, uint16_t at) {
            if (r.scene != at || r.kind <= 0 || r.gives >= 0x10000u) return false;
            // Auto-execute scene-change records (no hotspot or spots) fire by themselves on
            // scene entry; calling carryOut for them from here recurses without clicking.
            {
                const std::string mname = engine.mechanicName(uint8_t(r.kind));
                if (mname.rfind("scene-change", 0) == 0 &&
                    mname.find("hotspot") == std::string::npos &&
                    mname.find("spots") == std::string::npos) {
                    Rect placed;
                    if (!engine.recordPlace(r.scene, r.index, placed)) return false;
                }
            }
            for (const std::vector<uint32_t>& group : r.need) {
                bool any = false;
                for (uint32_t thing : group) any = any || now.count(thing) != 0 || thing == at;
                if (!any) return false;
            }
            for (uint32_t thing : r.forbid) {
                if (now.count(thing) != 0) return false;
            }
            return true;
        };
        for (size_t a = 0; a < rules.size(); ++a) {
            const Rule& out = rules[a];
            if (!open(out, scene) || out.gives == scene || out.back) continue;
            for (size_t b = 0; b < rules.size(); ++b) {
                const Rule& in = rules[b];
                if (in.gives != scene || !open(in, uint16_t(out.gives))) continue;
                if (!carryOut(int(a))) return false;
                if (engine.currentScene().scene != out.gives) return false;
                carryOut(int(b));
                return engine.currentScene().scene == scene;
            }
        }
        // (Fallback for 'back' exits: they give kBack rather than a fixed scene, so the standard loop
        // above skips them.  Execute the exit to reach whatever scene it leads to, then find a rule
        // from there back.  Used when a scene's only exits are 'back' navigation.)
        for (size_t a = 0; a < rules.size(); ++a) {
            const Rule& out = rules[a];
            if (out.scene != scene || out.kind <= 0 || !out.back) continue;
            bool ok = true;
            for (const std::vector<uint32_t>& group : out.need) {
                bool any = false;
                for (uint32_t thing : group) any = any || now.count(thing) != 0 || thing == scene;
                if (!any) { ok = false; break; }
            }
            for (uint32_t thing : out.forbid) if (ok && now.count(thing) != 0) ok = false;
            if (!ok) continue;
            if (!carryOut(int(a))) continue;
            const uint16_t landed = engine.currentScene().scene;
            if (landed == scene) continue;
            for (size_t b = 0; b < rules.size(); ++b) {
                const Rule& in = rules[b];
                if (in.gives != scene || !open(in, landed)) continue;
                carryOut(int(b));
                return engine.currentScene().scene == scene;
            }
            return false;
        }
        return false;
    }

    // How many scene changes of the facts it takes at least to come from one scene to another (0 if they are the
    // same), whatever the changes' conditions; `limit` or more if not within fewer than `limit`.
    int scenesBetween(uint16_t from, uint16_t to, int limit) const {
        if (from == to) return 0;
        std::set<uint16_t> seen{from};
        std::vector<uint16_t> ring{from};
        for (int hops = 1; hops < limit && !ring.empty(); ++hops) {
            std::vector<uint16_t> next;
            for (const Rule& r : rules) {
                if (r.gives >= 0x10000u || std::find(ring.begin(), ring.end(), r.scene) == ring.end()) continue;
                const uint16_t into = uint16_t(r.gives);
                if (into == to) return hops;
                if (seen.insert(into).second) next.push_back(into);
            }
            ring = std::move(next);
        }
        return limit;
    }

    // Leaves an item's close-up that is up by its own way back, clicked as a player would (a few times, for pages):
    // a step that can be taken from anywhere is not taken from inside one, as a close-up opened over another keeps
    // the first one's way back, and one left by any other way leaves the game with no way back from the next.
    // (A page of a close-up with no way back of its own, as a dossier's, is left by the place that leads, at once or
    // by a flag of its scene, to a scene that has one.)
    // Whether the scene the game stands in is left by the scene the stack keeps, and the stack keeps another: an
    // item used from the inventory (game 16's snowshoes and warmth packs) keeps the scene it is used in in that
    // one place, as the original does, and the way back would then lead to this scene again, for good.
    bool stackHeldHere() {
        const uint16_t here = engine.currentScene().scene;
        if (engine.viewedItem() >= 0 || engine.screenName() != "game") return false;
        const uint16_t kept = engine.stackedSceneNumber();
        if (kept == kNoScene || kept == here) return false;
        for (const Rule& r : rules) {
            if (!r.back || r.scene != here) continue;
            if (r.kind > 0 && engine.mechanicName(uint8_t(r.kind)) == "phone-pop-scene") continue;
            return true;
        }
        return false;
    }

    // Whether item ITEM opens its scene through the stack when used from the inventory (see Engine::takeItem).
    bool usedThroughStack(int16_t item) {
        if (item < 0 || size_t(item) >= engine.boot().items.size()) return false;
        const auto& info = engine.boot().items[size_t(item)];
        return (info.keep == 4 || info.keep == 6) && info.scene != kNoScene;
    }

    // A quiz up now, about to be left by its way out (which hands it in, as game 16's survey): answered first, once it
    // has set itself up (it says nothing of its boxes before it first runs), as a player fills it in before sending it.
    void answerQuiz() {
        const uint16_t here = engine.currentScene().scene;
        if (!engine.hasPuzzle()) return;
        for (int moment = 0; moment < 5 && engine.testText("right").empty() && engine.currentScene().scene == here; ++moment) {
            doNoted("wait 300");
        }
        for (int answers = 0; answers < 32 && quizToAnswer() && engine.currentScene().scene == here; ++answers) {
            const std::string answer = engine.testText("answer"), rightBefore = engine.testText("right");
            if (!engine.testText("typed").empty() && engine.testText("typed") != answer) doNoted("erase");
            if (engine.testText("typed") != answer) doNoted("answer");
            if (engine.testText("answer") == answer && engine.testText("typed") == answer) doNoted("enter");
            doNoted("wait 400");
            // (No box came right of it: its answer not taken; left as it is. Two boxes may well take the same word.)
            if (engine.testText("right") == rightBefore) break;
        }
    }

    // (With OUT_OF_STACK, the scene the stack is to bring the game back from is left by its way back as well.)
    // The scene the game goes back to out of a close-up or a scene gone into with the scene left kept; for game 17,
    // out of a scene run on a stream beside the main one (an item looked at, a call): the main stream's, parked.
    uint16_t keptScene() const {
        const uint16_t pushed = engine.pushedSceneNumber();
        return pushed != kNoScene ? pushed : engine.streamReturnScene();
    }
    // (Game 17) An item's close-up open on a stream of its own.
    bool closeUpStream() const { return engine.streamReturnScene() != kNoScene && closeUpScenes_.count(engine.currentScene().scene) != 0; }
    void leaveCloseUp(bool outOfStack = false) {
        const auto hasBack = [&](uint16_t scene) {
            for (const Rule& r : rules) {
                if (r.back && r.scene == scene) return true;
            }
            return false;
        };
        for (int tries = 0; tries < 6 && (engine.viewedItem() >= 0 || closeUpStream() || (outOfStack && stackHeldHere())) && engine.screenName() == "game"; ++tries) {
            const uint16_t here = engine.currentScene().scene;
            int pick = -1;
            for (size_t i = 0; i < rules.size() && pick < 0; ++i) {
                if (rules[i].back && rules[i].scene == here) pick = int(i);
            }
            for (size_t i = 0; i < rules.size() && pick < 0; ++i) {
                const Rule& r = rules[i];
                if (r.scene != here || r.back) continue;
                if (r.gives < 0x10000u && hasBack(uint16_t(r.gives))) pick = int(i);
                if (r.gives < 0x1000000u || r.gives == kWon) continue;
                for (const Rule& then : rules) {
                    if (then.scene != here || then.gives >= 0x10000u || !hasBack(uint16_t(then.gives))) continue;
                    for (const std::vector<uint32_t>& group : then.need) {
                        if (std::find(group.begin(), group.end(), r.gives) != group.end()) pick = int(i);
                    }
                }
            }
            // (A way with no place of its own is taken by the place in its scene that gives what it waits for.)
            Rect place;
            if (pick < 0) return;
            bool placed = engine.recordPlace(rules[size_t(pick)].scene, rules[size_t(pick)].index, place);
            for (size_t i = 0; i < rules.size() && !placed; ++i) {
                const Rule& r = rules[i];
                if (r.scene != here || int(i) == pick) continue;
                bool wanted = false;
                for (const std::vector<uint32_t>& group : rules[size_t(pick)].need) {
                    wanted = wanted || std::find(group.begin(), group.end(), r.gives) != group.end();
                }
                placed = wanted && engine.recordPlace(r.scene, r.index, place);
            }
            if (!placed) return;
            answerQuiz();  // (a close-up that is a quiz, as game 16's survey, is filled in before it is handed in)
            // (In the measure the picture is shown in, as the line "tap" takes it: see tapPicture.)
            doNoted("tap " + std::to_string(engine.shownX((place.left + place.right) / 2)) + " " + std::to_string(engine.shownY((place.top + place.bottom) / 2)));
            for (int w = 0; w < 3 && engine.currentScene().scene == here; ++w) doNoted("await 12");
        }
    }

    // The name a puzzle's place for a thing is asked by: "for:SCENE" or "forflag:FLAG", a flag of the scene as its own
    // number. Empty for anything else.
    static std::string puzzleToward(uint32_t thing) {
        if (thing < 0x10000u) return "for:" + std::to_string(thing);
        if (thing < 0x20000u) return "forflag:" + std::to_string(flagLabel(thing));
        if (thing >= 0x1000000u && thing != kNothing) return "forflag:" + std::to_string((thing - 0x1000000u) % kSceneFlagStride + 1000u);
        return "";
    }
    // A quiz with boxes still not right, whose answers it can say: answered before its way out, which hands it in.
    // (Game 16's survey is handed in by its way out once every box is right; left sooner, it is only left.)
    bool quizToAnswer() const {
        const std::string right = engine.testText("right");
        return !right.empty() && right.find('0') != std::string::npos && !engine.testText("answer").empty();
    }
    // (Game 16) Whether a day test (Rule::dayTest) holds as the game stands, as the record tests it: the day against
    // the values named (kind 2) or the numbers written (kind 3), any of the five not none (0xFC); 0 equal, 1 greater,
    // 2 at least, 3 less, 4 at most, 5 not equal.
    bool dayTestHolds(const std::string& test) const {
        int c[7] = {};
        if (std::sscanf(test.c_str(), "%d:%d:%d:%d:%d:%d:%d", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6]) != 7) return true;
        const auto valueOf = [&](int n) { return engine.value(size_t(uint16_t(int16_t(int8_t(uint8_t(n)))))); };
        const double day = valueOf(0xFF);
        for (int i = 2; i < 7; ++i) {
            if (c[i] == 0xFC) continue;
            const double b = c[1] == 2 ? valueOf(c[i]) : double(int8_t(uint8_t(c[i])));
            switch (c[0]) {
                case 0: if (std::fabs(day - b) <= 0.001) return true; break;
                case 1: if (day > b) return true; break;
                case 2: if (day >= b) return true; break;
                case 3: if (day < b) return true; break;
                case 4: if (day <= b) return true; break;
                case 5: if (std::fabs(day - b) > 0.001) return true; break;
                default: break;
            }
        }
        return false;
    }
    // (Game 16) Before a step on the way to one whose record tests the day, or that needs a flag of its scene that
    // such a record sets (game 16's housekeeping comes once a day: a room's flags are put back only on a day after
    // the one last kept): where the test does not hold, the clock is let run past midnight, as a player waits for the
    // next day; otherwise the drive goes in and out of the room for nothing. Followed only through steps that go from
    // scene to scene, from this one. Gives the step reached so (the first that does more than change the scene), or -1.
    int waitForNewDay(int index) {
        if (engine.boot().endOfDayFlag != kNoFlag || engine.boot().minuteLengthMs == 0) return -1;
        const auto blocked = [&](const Rule& r) {
            if (!r.dayTest.empty() && !dayTestHolds(r.dayTest)) return true;
            for (const std::vector<uint32_t>& group : r.need) {
                if (group.size() != 1 || group[0] < 0x1000000u || group[0] == kNothing) continue;
                for (const Rule& g : rules) {
                    if (g.scene == r.scene && g.gives == group[0] && !g.dayTest.empty() && !dayTestHolds(g.dayTest)) return true;
                }
            }
            return false;
        };
        int at = index, timed = -1;
        bool wait = false;
        for (int hop = 0; hop < 8 && at >= 0 && !wait; ++hop) {
            const Rule& r = rules[size_t(at)];
            if (blocked(r)) {
                wait = true;
                break;
            }
            // (The first step on the way that can be taken only at some hours is the one whose hours are waited for:
            // game 16's wolf comes by night, out of doors, where the cold forbids waiting; so the night is waited for
            // indoors, on the way out.)
            if (timed < 0 && at != index && (r.fromMinute > 0 || r.toMinute < 24 * 60)) timed = at;
            if (r.gives >= 0x10000u || r.gives == r.scene) break;
            int next = -1;
            for (int later : lastChain) {
                if (later >= 0 && size_t(later) < rules.size() && later != at && rules[size_t(later)].scene == r.gives) next = later;
            }
            if (next < 0) break;
            at = next;
        }
        if (timed >= 0) at = timed;
        if (!wait) return at;
        learnTimers();
        if (timerScenes_.count(engine.currentScene().scene) != 0) return at;
        // (On to the next day's start, the boot summary's, not just past midnight: a room's night marks hold until the
        // morning, and a visit by night would use up the day's housekeeping for nothing.)
        const int now = int(engine.playerMinutes() % (24 * 60));
        const int minutes = 24 * 60 - now + std::max(1, int(engine.boot().dayStartMinutes) + 1);
        if (std::getenv("KROL_DAY_SAY")) {
            std::fprintf(stderr, "waiting %d minutes for a new day before rule %d (day %g, v15 %g, clock %u)\n", minutes, index,
                         engine.value(0xFFFF), engine.value(15), unsigned(engine.playerMinutes()));
        }
        doNoted("wait " + std::to_string(uint64_t(minutes) * engine.boot().minuteLengthMs + 1000) + "\nsettle");
        return at;
    }
    bool carryOut(int index) {
        if (!warming_) warmUp();
        const Rule& rule = rules[size_t(index)];
        Rect placeOf;
        // (A step that can only be taken at some hours, the player's clock outside them: the game is let run until the
        // hours come round, as a player waits, the clock going on by itself (game 16's door to the grounds opens by
        // day only). Not where the game's day ends by a flag of its own: there the day is ended by going to bed.)
        // (So too a step that leads into a scene where the plan's next step there is such a one: a scene passed through
        // at once, as game 16's landing, which marks who is where by the clock as the player crosses it, cannot be
        // waited in.)
        const auto waitForHours = [&](const Rule& timed) {
            if (!(timed.fromMinute > 0 || timed.toMinute < 24 * 60) || engine.boot().endOfDayFlag != kNoFlag || engine.boot().minuteLengthMs == 0) return;
            const int now = int(engine.playerMinutes() % (24 * 60));
            const bool outside = timed.fromMinute > timed.toMinute ? now > timed.toMinute && now < timed.fromMinute
                                                                   : now < timed.fromMinute || now > timed.toMinute;
            if (!outside) return;
            // (Not in a scene that watches one of the game's timers: game 16's cold runs out on a player who stands
            // about outside, and the hours are better waited for indoors, where the step is planned afresh.)
            learnTimers();
            if (timerScenes_.count(engine.currentScene().scene) != 0) return;
            const int minutes = (timed.fromMinute - now + 24 * 60) % (24 * 60);
            if (minutes > 0) doNoted("wait " + std::to_string(uint64_t(minutes) * engine.boot().minuteLengthMs + 1000) + "\nsettle");
        };
        waitForHours(rule);
        // (And the hours of the step that the scenes passed through lead to, some scenes on: game 16's housekeeping
        // puts a room's night marks back only by day, beyond the stairs, the landing and the hall.)
        const int ahead = waitForNewDay(index);
        if (ahead >= 0 && ahead != index) waitForHours(rules[size_t(ahead)]);
        if (rule.gives < 0x10000u && rule.gives != rule.scene) {
            for (int later : lastChain) {
                if (later < 0 || later == index || size_t(later) >= rules.size()) continue;
                const Rule& next = rules[size_t(later)];
                if (next.scene != rule.gives) continue;
                if (next.fromMinute > 0 || next.toMinute < 24 * 60) {
                    waitForHours(next);
                    break;
                }
                // (Or a flag of that scene the step wants, set as the scene is entered only at some hours: game 16's
                // corridor door marks itself, and so has Nancy told to dress, only from noon to six.)
                const Rule* timedMark = nullptr;
                for (const std::vector<uint32_t>& group : next.need) {
                    if (group.size() != 1 || group[0] < 0x1000000u) continue;
                    for (const Rule& g : rules) {
                        if (g.scene == next.scene && g.gives == group[0] && (g.fromMinute > 0 || g.toMinute < 24 * 60)) timedMark = &g;
                    }
                }
                if (timedMark) {
                    waitForHours(*timedMark);
                    break;
                }
            }
        }
        if (rule.scene == kAnywhere || rule.kind == kPhoneCall || rule.kind == kPhoneShot || rule.kind == kPhoneSend || rule.kind == kCameraShot) {
            // (A step done from anywhere is not done from inside a puzzle, whose screen keeps the bar away: the
            // puzzle is left by its way out first.)
            for (int tries = 0; tries < 3 && engine.hasPuzzle(); ++tries) {
                answerQuiz();
                int32_t ex = 0, ey = 0;
                if (!engine.testPoint("exit", ex, ey)) break;
                doNoted("tap " + std::to_string(ex) + " " + std::to_string(ey));
                quiet(1500);
                settle();
            }
            leaveCloseUp();
            // (Game 17: a talk under way is ended first, the phone being the player's between talks: its last reply
            // on offer taken, as the leaving one stands last, until the talk lets go. Game 17's talks end so.)
            for (int replies = 0; replies < 6 && engine.gameCode() == "17" && rule.kind == kBookCall && engine.screenName() == "game" &&
                                  (engine.choiceCount() > 0 || engine.talker() != 0xFFFFFFFFu);
                 ++replies) {
                if (engine.choiceCount() > 0) doNoted(chooseLine(int(engine.choiceCount()) - 1));
                else doNoted("await 12");
            }
        }
        // (A step that wants clear a flag of the scene it is in, set now: the scene is left by a way seen before and
        // come back to by another, which clears it, as a player steps back from a door and comes to it again. Game 16's
        // door out of the lodge marks itself while Nancy is not dressed for the cold, and the mark stays until she
        // comes back to the door.)
        if (rule.scene != kAnywhere && rule.scene == engine.currentScene().scene) {
            const std::set<uint32_t> now = hasNow();
            bool marked = false;
            for (uint32_t f : rule.forbid) marked = marked || (f >= 0x1000000u && (f - 0x1000000u) / kSceneFlagStride == rule.scene && now.count(f) != 0);
            // (Game 17: so is a step that acts by itself as its scene is entered, with no place of its own, once it
            // has not come about where the game stands: the scene was come back to from a side stream (a call), which
            // runs none of its records afresh, and is entered again. Game 17's greeting at Renee's after a call.)
            {
                Rect place;
                const auto bad = failedRules.find(index);
                if (engine.gameCode() == "17" && !engine.recordPlace(rule.scene, rule.index, place)) {
                    if (bad != failedRules.end() && bad->second >= 1 && rule.kind > 0) marked = true;
                }
            }
            const auto out = moves.find(rule.scene);
            for (auto it = marked && out != moves.end() ? out->second.begin() : std::map<std::string, uint16_t>::const_iterator();
                 marked && out != moves.end() && it != out->second.end(); ++it) {
                const auto in = moves.find(it->second);
                if (it->second == rule.scene || in == moves.end()) continue;
                std::string back;
                for (const auto& [action, to] : in->second) {
                    if (to == rule.scene) back = action;
                }
                if (back.empty()) continue;
                doNoted(it->first);
                if (engine.currentScene().scene == it->second) doNoted(back);
                break;
            }
        }
        // (Game 17: the phone's dialog, shown again as a call ends, is put away before the next step, as a player
        // closes the phone: left up, it takes the clicks meant for the scene.)
        if (bookRules_ && rule.kind != kBookCall) {
            for (const Engine::PhoneBookLine& e : engine.phoneBook()) {
                ndui::Panel* dialog = nullptr;
                if (!engine.panels().control(bookLine(e.contact, 0), &dialog) || !dialog || !dialog->visible()) continue;
                engine.panelCommand(ndui::kHide, dialog->name(), "", 0);
                quiet(300);
                break;
            }
        }
        // (Game 17: an item left in hand that the step does not ask for is put away before any step, not only before
        // a click: with it in hand a talk does not begin.)
        if (engine.gameCode() == "17" && engine.heldItem() >= 0 && rule.hand != engine.heldItem() && rule.kind != kLayBoard) {
            bool asked = false;
            for (const std::vector<uint32_t>& group : rule.need) {
                for (uint32_t thing : group) asked = asked || thing == 0x20000u + uint32_t(uint16_t(engine.heldItem()));
            }
            if (!asked) doNoted("hold-item -1");
        }
        const uint16_t sceneBefore = engine.currentScene().scene;
        passedNow.clear();
        if (rule.kind == kGoalRule || rule.kind == kCharacterItem) return true;  // (had once the character is played)
        if (rule.kind == kPhoneCall || rule.kind == kPhoneShot || rule.kind == kPhoneSend) {
            // (The keypad phone is taken up only as its bar button would take it: not while the button is off, nor while
            // a conversation runs or offers replies (a call among them); nor without a signal, where no call goes
            // through.)
            if (!engine.phone().isCameraPhone() && (engine.barIconOff(3) || engine.talker() != 0xFFFFFFFFu || engine.choiceCount() > 0 ||
                                                     engine.keptTextOf("phone setting 10 b") == "1")) {
                return false;
            }
            doNoted(phoneSteps(rule));
        } else if (rule.kind == kCameraShot) {
            doNoted(cameraSteps(rule));
        } else if (rule.kind == kDial) {
            doNoted(dialSteps(rule));
        } else if (rule.kind == kValueSearch) {
            searchClicks(index);
        } else if (rule.kind == kTurnValue) {
            // (The button clicked, the value read after each click, until it reads the number or has gone round.)
            const auto turn = turns_.find(size_t(index));
            turnMoved_ = false;
            if (turn != turns_.end()) {
                for (int clicks = 0; clicks < 25 && engine.currentScene().scene == rule.scene; ++clicks) {
                    const double now = engine.value(size_t(turn->second.value));
                    if (now < 9999 && int(now) == turn->second.number) break;
                    {
                        std::string held;
                        const std::set<uint32_t> standing = hasNow();
                        for (uint32_t f : rules[size_t(turn->second.button)].forbid) {
                            if (standing.count(f)) held += " " + std::to_string(f >= 0x10000u && f < 0x20000u ? f - 0x10000u + 1000u : f);
                        }
                        driveTrace.push_back("  turning value " + std::to_string(turn->second.value) + " from " + std::to_string(int(now)) + " to " +
                                             std::to_string(turn->second.number) + (held.empty() ? std::string() : "; the button wants clear:" + held));
                        if (!held.empty()) break;  // (the button is not there until those are
                                                   // put right: planned afresh)
                    }
                    carryOut(turn->second.button);
                    quiet(1200);
                    settle();
                    // (the click did not turn it: planned afresh)
                    if (engine.value(size_t(turn->second.value)) == now) break;
                    turnMoved_ = true;
                }
            }
        } else if (rule.kind == kFillCollection) {
            // (Each item wanted, in order: the place whose flag sets off a record adding it, clicked; the scene,
            // entered again after each click as its puzzles are, let settle.)
            const CollectionTest t = collectionTests_[size_t(rule.phone)];
            const auto adds = collectionAdds_.find(t.name);
            for (const std::string& item : t.items) {
                const bool here = engine.currentScene().scene == rule.scene;
                if (adds == collectionAdds_.end() || !here) break;
                const auto by = adds->second.find(item);
                if (by == adds->second.end()) break;
                bool clicked = false;
                for (const Adding& a : by->second) {
                    if (a.scene != rule.scene || clicked) continue;
                    for (const std::vector<uint32_t>& group : a.need) {
                        if (group.size() != 1 || group[0] < 0x1000000u || clicked) continue;
                        for (const Rule& r : rules) {
                            Rect place;
                            if (r.scene != a.scene || r.gives != group[0] || !engine.recordPlace(r.scene, r.index, place)) continue;
                            doNoted("tap " + std::to_string(engine.shownX((place.left + place.right) / 2)) + " " +
                                    std::to_string(engine.shownY((place.top + place.bottom) / 2)));
                            doNoted("await 6");
                            clicked = true;
                            break;
                        }
                    }
                }
                if (!clicked) break;
            }
            quiet(300);
        } else if (rule.kind == kLayBoard) {
            // (Each piece wanted taken up and put into its zone, by the puzzle's places; a zone wanted empty is left.)
            const Board b = boards_[size_t(rule.phone)];
            const auto items = pieceItems_.find(b.key);
            // (Played as a player would, a click at a time, looking at the puzzle after each through its test text
            // "pieces": each piece's state (0 resting, 1 held, 2 shown close), its zone, and the piece held. A held
            // piece goes to the zone wanting it, or back to the shelf; a piece shown close is taken up; otherwise
            // the first want not met is worked on: its piece clicked (or its item taken in hand), or what
            // fills a zone wanted empty.)
            for (int clicks = 0; clicks < 60 && engine.hasPuzzle(); ++clicks) {
                std::map<int, std::pair<int, int>> pieces;  // (piece: its state and zone)
                int held = -1;
                {
                    std::istringstream words(engine.testText("pieces"));
                    for (std::string w; words >> w;) {
                        int piece = 0, kind = 0, state = 0, zone = -1;
                        if (w == "held") {
                            words >> held;
                            break;
                        }
                        if (std::sscanf(w.c_str(), "%d:k%ds%dz%d", &piece, &kind, &state, &zone) == 4) pieces[piece] = {state, zone};
                    }
                }
                const auto itemOf = [&](int piece) {
                    if (items == pieceItems_.end()) return -1;
                    const auto at = items->second.find(piece);
                    return at == items->second.end() ? -1 : at->second;
                };
                std::string click;
                if (held >= 0) {
                    // (Back to the shelf; one with no place there into a zone no want names and nothing fills.)
                    int32_t x = 0, y = 0;
                    if (engine.testPoint("shelf:" + std::to_string(held), x, y)) {
                        click = "tap @shelf:" + std::to_string(held);
                    } else {
                        for (int zone = 0; zone < 64 && click.empty() && engine.testPoint("zone:" + std::to_string(zone), x, y); ++zone) {
                            const bool named = std::any_of(b.wants.begin(), b.wants.end(), [&](const std::pair<int, int>& w) { return w.first == zone; });
                            const bool filled = std::any_of(pieces.begin(), pieces.end(), [&](const auto& p) { return p.second.second == zone; });
                            if (!named && !filled) click = "tap @zone:" + std::to_string(zone);
                        }
                    }
                    for (const auto& [zone, piece] : b.wants) {
                        if (piece == held) click = "tap @zone:" + std::to_string(zone);
                    }
                } else {
                    for (const auto& [piece, how] : pieces) {
                        if (how.first == 2) click = "tap @piece:" + std::to_string(piece);
                    }
                }
                for (const auto& [zone, piece] : b.wants) {
                    if (!click.empty()) break;
                    if (piece >= 0) {
                        if (pieces.count(piece) && pieces[piece].second == zone) continue;
                        const int item = itemOf(piece);
                        const bool fromHand = item >= 0 && (pieces.count(piece) == 0 || pieces[piece].second < 0);
                        click = fromHand ? "hold-item " + std::to_string(item) + "\ntap @zone:" + std::to_string(zone) : "tap @piece:" + std::to_string(piece);
                    } else {
                        for (const auto& [other, how] : pieces) {
                            if (how.second == zone) click = "tap @piece:" + std::to_string(other);
                        }
                    }
                }
                if (click.empty()) break;
                doNoted(click);
                quiet(300);
            }
            quiet(300);
        } else if (rule.kind == kBookCall) {
            doNoted("call-entry " + bookLine(rule.contact, rule.gives));
        } else if (rule.kind == kMapWay) {
            doNoted("map " + std::to_string(rule.phone) + " " + std::to_string(rule.index == kMapButton ? -1 : int(rule.index)));
        } else if (rule.kind == kWaitAlarm) {
            // (The time to the alarm, and a little more, passed where the game stands.)
            const uint32_t ms = rule.index < alarmWaitMs_.size() ? alarmWaitMs_[rule.index] : 0;
            doNoted("wait " + std::to_string(std::min<uint32_t>(ms + 1000, 600000)));
            settle();
        } else if (rule.scene == kAnywhere) {
            const int16_t item = int16_t(rule.need.front().front() - 0x20000u);
            if (usedThroughStack(item)) leaveCloseUp(true);
            if (usedThroughStack(item) && stackHeldHere()) return false;
            doNoted("view-item " + std::to_string(item));
        } else if (engine.screenName() == "phone" || engine.screenName() == "notebook") {
            passedNow.clear();
            std::string lines;
            {
                Unnoted done(unnoted_);  // (its lines stand for all it does, waits included)
                lines = act();           // (done already: only noted)
            }
            std::istringstream each(lines);
            for (std::string line; std::getline(each, line);) driven.push_back(line);
        } else if (engine.choiceCount() > 0) {
            const std::vector<uint16_t> lead = engine.choiceScenes();
            int pick = -1;
            for (size_t i = 0; i < lead.size() && i < engine.choiceCount(); ++i) {
                if (rule.gives < 0x10000u && lead[i] == rule.gives) pick = int(i);
            }
            // (A reply that does not matter to the rule itself, which gives no scene: the one whose scene leads, by
            // the facts, soonest to the scene of the next step of the plan in another scene, else of the step the
            // rule is on the way to, as the cheaper of two prices leads to its own sale.)
            if (pick < 0 && rule.gives >= 0x10000u && driveToward >= 0 && driveToward != index) {
                uint16_t aim = rules[size_t(driveToward)].scene;
                if (!lastChain.empty() && lastChain.back() == index) {
                    for (size_t c = lastChain.size() - 1; c-- > 0;) {
                        if (rules[size_t(lastChain[c])].scene == rule.scene || rules[size_t(lastChain[c])].scene == kAnywhere) continue;
                        aim = rules[size_t(lastChain[c])].scene;
                        break;
                    }
                }
                int nearest = 7;
                for (size_t i = 0; i < lead.size() && i < engine.choiceCount(); ++i) {
                    const int hops = scenesBetween(lead[i], aim, nearest);
                    if (hops < nearest) nearest = hops, pick = int(i);
                }
            }
            // (Not offered: a reply to another scene the same record names will do, as a goodbye whose scene is
            // picked by chance each time it is offered.)
            for (size_t i = 0; pick < 0 && i < lead.size() && i < engine.choiceCount(); ++i) {
                for (const Rule& other : rules) {
                    if (other.scene == rule.scene && other.index == rule.index && other.gives == lead[i] && !other.back) pick = int(i);
                }
            }
            if (pick < 0) {
                const uint64_t key = (uint64_t(sceneBefore) << 8) | engine.choiceCount();
                pick = int(replyTurns[key]++ % engine.choiceCount());
            }
            // (The conversation that has the floor may be an earlier record's, not the rule's: a reply is still
            // picked, to get on, but the rule is noted as in that record's shadow.)
            const uint32_t talking = engine.talker();
            const bool others = talking != 0xFFFFFFFFu && uint16_t(talking >> 16) == rule.scene && uint16_t(talking & 0xFFFFu) != rule.index;
            if (others) noteShadow(index, int(talking & 0xFFFFu));
            doNoted(chooseLine(pick));
            if (others) return false;
            // (The reply is said before it leads anywhere: the step is waited out until the scene changes or more
            // replies are offered, so that a scene the reply passes through is counted as come to.)
            for (int waits = 0; waits < 5 && engine.currentScene().scene == sceneBefore && engine.choiceCount() == 0 &&
                                engine.screenName() == "game"; ++waits) {
                doNoted("await 12");
            }
        } else {
            // An item in hand that the rule does not ask for is put away first: with it in hand a click is a try
            // to use it, and a way that wants a plain click does not come about.
            if (engine.heldItem() >= 0) {
                bool asked = false;
                for (const std::vector<uint32_t>& group : rule.need) {
                    for (uint32_t thing : group) asked = asked || thing == 0x20000u + uint32_t(uint16_t(engine.heldItem()));
                }
                if (!asked) doNoted("hold-item -1");
            }
            // An item the record wants used on it is taken in hand first, if it is carried.
            if (rule.hand >= 0 && engine.heldItem() != rule.hand) {
                const std::vector<int16_t>& has = engine.inventory();
                if (std::find(has.begin(), has.end(), rule.hand) != has.end()) doNoted("hold-item " + std::to_string(rule.hand));
            }
            // An item the rule asks for, and something here waits for in hand, is taken in hand first.
            const std::vector<int16_t> wanted = engine.wantedInHand();
            const std::vector<int16_t>& carried = engine.inventory();
            // (A group asks for any one of its things: one item of it is taken in hand, and none if one is held.)
            for (const std::vector<uint32_t>& group : rule.need) {
                if (engine.heldItem() >= 0 &&
                    std::find(group.begin(), group.end(), 0x20000u + uint32_t(uint16_t(engine.heldItem()))) != group.end()) {
                    continue;
                }
                for (uint32_t thing : group) {
                    if (engine.heldItem() >= 0 && std::find(group.begin(), group.end(), 0x20000u + uint32_t(uint16_t(engine.heldItem()))) != group.end()) break;
                    if (thing < 0x20000u || thing >= 0x30000u) continue;
                    const int16_t item = int16_t(thing - 0x20000u);
                    // (If the rule has failed once already, the item is taken in hand whether or not anything
                    // says it waits for it: a place that leads to one scene or another by what is held says nothing.)
                    const auto failedBefore = failedRules.find(index);
                    const bool anyway = failedBefore != failedRules.end() && failedBefore->second > 0;
                    if (item == engine.heldItem() || std::find(carried.begin(), carried.end(), item) == carried.end() ||
                        (!anyway && std::find(wanted.begin(), wanted.end(), item) == wanted.end())) {
                        continue;
                    }
                    doNoted("hold-item " + std::to_string(item));
                }
            }
            Rect r;
            int32_t x = 0, y = 0;
            // A flag that a place of a film sets: the film is watched until the place shows, and clicked there.
            const int flagNumber = rule.gives >= 0x1000000u ? int(rule.gives % kSceneFlagStride) + 1000
                                   : rule.gives >= 0x10000u && rule.gives < 0x20000u ? int(flagLabel(rule.gives)) : -1;
            bool film = false;
            const bool filmHere = flagNumber >= 0 && engine.testPoint("iv:sets:" + std::to_string(flagNumber), x, y);
            for (int tenth = 0; filmHere && tenth < 200 && !film && engine.currentScene().scene == sceneBefore; ++tenth) {
                film = engine.testPoint("iv:flag:" + std::to_string(flagNumber), x, y);
                if (!film) doNoted("wait 100");
            }
            if (film) {
                doNoted("film " + std::to_string(flagNumber));
                if (hasNow().count(rule.gives) != 0 || engine.currentScene().scene != sceneBefore) return true;
            }
            // In a view that turns, the record's place may be on another frame: the view is turned, a little at a
            // time, until the place shows or the view has been all the way round.
            if (!engine.recordPlace(rule.scene, rule.index, r) && engine.viewFrames() > 1 && !engine.hasPuzzle()) {
                const Rect view = engine.shownViewport();  // (in the measure the pointer is given in)
                const uint32_t frames = engine.viewFrames();
                // (A view that does not wrap stops at its end: the other edge is held from there.)
                // (Game V01: its turning strips reach off the view, where no place of the scene lies under them.)
                const bool offView = engine.has(Feature::mapFixedScenes);
                const int32_t rightEdge = offView ? view.right + 12 : view.right - 4, leftEdge = offView ? view.left - 12 : view.left + 3;
                int32_t edgeX = rightEdge;
                for (uint32_t turn = 0; turn < frames * 3 && !engine.recordPlace(rule.scene, rule.index, r) &&
                                        engine.currentScene().scene == sceneBefore && engine.screenName() == "game"; ++turn) {
                    const uint32_t frameBefore = engine.currentScene().frame;
                    doNoted("hold " + std::to_string(edgeX) + " " + std::to_string((view.top + view.bottom) / 2) + " 300");
                    if (engine.currentScene().frame == frameBefore) edgeX = edgeX == rightEdge ? leftEdge : rightEdge;
                }
            }
            // (Game V01: in a scene taller than the view, a place near the view's top or foot lies under the strip that
            // moves the view up or down, which takes the click: the view is moved, by holding in that strip, until the
            // place's middle is clear of it or the view goes no further.)
            if (engine.has(Feature::mapFixedScenes) && !engine.hasPuzzle()) {
                const Rect view = engine.shownViewport();
                for (int step = 0; step < 20 && engine.recordPlace(rule.scene, rule.index, r) && engine.currentScene().scene == sceneBefore &&
                                   engine.screenName() == "game"; ++step) {
                    const int32_t middle = engine.shownY((r.top + r.bottom) / 2);
                    const bool up = middle < view.top + 30, down = middle > view.bottom - 30;
                    if (!up && !down) break;
                    doNoted("hold " + std::to_string((view.left + view.right) / 2) + " " + std::to_string(up ? view.top + 2 : view.bottom - 3) + " 300");
                    Rect after;
                    if (!engine.recordPlace(rule.scene, rule.index, after) || (after.top == r.top && after.bottom == r.bottom)) break;
                }
            }
            // (A puzzle just come to may not have set itself up yet: a quiz says nothing of its
            // boxes before it first runs.
            // Before a step in a puzzle it is given a moment, so that a quiz is answered before it is handed in.)
            for (int moment = 0; moment < 5 && rule.kind > 0 && engine.mechanicName(uint8_t(rule.kind)).rfind("quiz", 0) == 0 &&
                                 engine.hasPuzzle() && engine.testText("right").empty() &&
                                 engine.currentScene().scene == sceneBefore; ++moment) {
                doNoted("wait 300");
            }
            // (Not a quiz's way out while it has answers still to type: game 16's survey, its way out also its place,
            // would be handed in blank; it is answered first, below.)
            if (engine.recordPlace(rule.scene, rule.index, r) && !(engine.hasPuzzle() && quizToAnswer())) {
                // The click goes to the first record, in the scene's order, whose place holds the point (as the
                // original does). A point of this record's place that no earlier record's
                // place covers is looked for. If there is none, the rule is in another's shadow: it is noted
                // that it can only be carried out once that other record is dead, which it is when one of
                // the flags it wants clear is set; and nothing is done now.
                int32_t tx = (r.left + r.right) / 2, ty = (r.top + r.bottom) / 2;
                int taker = engine.recordTakingClick(tx, ty);
                for (int32_t gy = r.top + 2; taker != int(rule.index) && gy < r.bottom - 1; gy += 4) {
                    for (int32_t gx = r.left + 2; gx < r.right - 1; gx += 4) {
                        if (engine.recordTakingClick(gx, gy) != int(rule.index)) continue;
                        tx = gx;
                        ty = gy;
                        taker = int(rule.index);
                        break;
                    }
                }
                if (taker >= 0 && taker != int(rule.index)) {
                    noteShadow(index, taker);
                    return false;
                }
                // (The point is found in the game's own picture, where records' places are; it is tapped in the measure
                // the picture is shown in, as the line "tap" takes it: see tapPicture.)
                doNoted("tap " + std::to_string(engine.shownX(tx)) + " " + std::to_string(engine.shownY(ty)));
            } else if (engine.hasPuzzle() && rule.gives < 0x10000u && engine.testPoint("to:" + std::to_string(rule.gives), x, y)) {
                doNoted("drive " + std::to_string(rule.gives));
            } else if (rule.exit && engine.hasPuzzle() && !quizToAnswer() &&
                       ((rule.gives < 0x10000u && engine.testPoint("exit:" + std::to_string(rule.gives), x, y)) ||
                        (rule.gives >= 0x10000u && rule.gives < 0x20000u && engine.testPoint("exitflag:" + std::to_string(flagLabel(rule.gives)), x, y)) ||
                        (rule.gives < 0x1000000u && engine.testPoint("exit", x, y)))) {
                // (A puzzle with several ways out: the one that leads where the rule does, or that sets its flag. The
                // puzzle may name clicks to make before it, as a zone to fill first: they are made, one after another,
                // while the puzzle stands.)
                const std::string named = rule.gives < 0x10000u ? "exit:" + std::to_string(rule.gives)
                                          : rule.gives < 0x20000u ? "exitflag:" + std::to_string(flagLabel(rule.gives)) : "exit";
                for (int clicks = 0; clicks < 60; ++clicks) {
                    doNoted("tap " + std::to_string(x) + " " + std::to_string(y));
                    doNoted("wait 700");
                    if (engine.currentScene().scene != sceneBefore || !engine.hasPuzzle()) break;
                    if (!engine.testPoint(named, x, y) && !engine.testPoint("exit", x, y)) break;
                }
            } else if (engine.gameCode() == "17" && engine.hasPuzzle() && rule.gives < 0x10000u &&
                       (engine.testPoint("scene:" + std::to_string(rule.gives), x, y) || engine.testPoint("drag:" + std::to_string(rule.gives), x, y))) {
                // (Game 17's drag surface: the picture dragged until the place leading to the scene is in view, then
                // pressed. From the point the puzzle names toward the middle of the view, as far again each time.)
                const Rect& view = engine.boot().viewport;
                for (int drags = 0; drags < 12 && engine.currentScene().scene == sceneBefore && engine.hasPuzzle(); ++drags) {
                    if (engine.testPoint("scene:" + std::to_string(rule.gives), x, y)) {
                        doNoted("tap " + std::to_string(x) + " " + std::to_string(y));
                        doNoted("await 6");
                        break;
                    }
                    int32_t fx = 0, fy = 0, tx = 0, ty = 0;
                    if (!engine.testPoint("drag:" + std::to_string(rule.gives), x, y) ||
                        !engine.testPoint("dragfrom:" + std::to_string(rule.gives), fx, fy) || !engine.testPoint("dragto:" + std::to_string(rule.gives), tx, ty)) {
                        break;
                    }
                    (void)view;
                    doNoted("drag " + std::to_string(fx) + " " + std::to_string(fy) + " " + std::to_string(tx) + " " + std::to_string(ty));
                }
            } else if (engine.hasPuzzle() && engine.testPoint("lead", x, y)) {
                doNoted("lead 120000");
            } else if (engine.hasPuzzle() && engine.testPoint("car", x, y)) {
                // (On the map with no way seen to the place wanted: nothing is done. The map is never ended as
                // a puzzle is, which would put the car anywhere.)
                doNoted("wait 500");
            } else if (engine.hasPuzzle() && puzzleToward(rule.gives).size() > 0 && engine.testPoint(puzzleToward(rule.gives), x, y)) {
                // (A puzzle with several right settings, each leading somewhere else or setting a flag of its own: it
                // is played toward the one wanted, a click at a time, and then left to rest on it. A flag of the scene
                // counts, as a boat's chart with a place for each landing.)
                const std::string toward = puzzleToward(rule.gives);
                // (While the puzzle plays its own part, as game 16's fox taking its turn, it is waited on.)
                for (int clicks = 0; clicks < 200 && engine.currentScene().scene == sceneBefore && engine.hasPuzzle(); ++clicks) {
                    if (!engine.testPoint(toward, x, y)) {
                        if (engine.testText("busy") != "1") break;
                        doNoted("wait 400");
                        continue;
                    }
                    doNoted("tap " + std::to_string(x) + " " + std::to_string(y));
                    doNoted("wait 900");
                }
                if (engine.currentScene().scene == sceneBefore) doNoted("wait 4000");
            } else if (engine.hasPuzzle() && engine.puzzleRecord() == int(rule.index) && !rule.exit && !engine.testText("state").empty() &&
                       !engine.testText("strokes").empty()) {
                // (A hole of the golf is played, a stroke at a time: what follows it may ask how many were taken.)
                for (int strokes = 0; strokes < 16 && engine.currentScene().scene == sceneBefore && engine.screenName() == "game"; ++strokes) {
                    if (engine.testPoint("next", x, y)) doNoted("tap " + std::to_string(x) + " " + std::to_string(y));
                    if (engine.currentScene().scene != sceneBefore) break;
                    doNoted("wait 3000");
                }
            } else if (engine.hasPuzzle() && (!rule.exit || quizToAnswer() || rule.gives >= 0x1000000u) &&
                       (engine.puzzleRecord() == int(rule.index) || (rule.scene == sceneBefore && !engine.recordPlace(rule.scene, rule.index, placeOf)))) {
                // (Also a step of the scene that comes about by itself while its puzzle runs: what the puzzle's play
                // leads to, as the scene change a fight's outcome sets off.)
                // A puzzle is played, by the points it names for its own tests: the next click of a plain way
                // of solving it, a point to steer at or to turn by (held a little at a time), an answer to
                // type. Only if it names nothing for a while and still stands is it ended by the test's hook,
                // which the trace says.
                std::string lastAnswer;  // (the answer last typed: each box of a quiz is typed in turn)
                std::string lastRight;   // (which boxes were right as it was typed)
                int answers = 0;
                int nothing = 0, sameNext = 0;
                int32_t lastX = -1, lastY = -1;
                const auto given = [&] { return !isClear(rule.gives) && hasNow().count(rule.gives) != 0; };
                for (int acts = 0; acts < 900 && nothing < 8 && engine.currentScene().scene == sceneBefore && engine.screenName() == "game" &&
                                   engine.hasPuzzle() && !given(); ++acts) {
                    int32_t tx = 0, ty = 0;
                    if (engine.testPoint("unturned", x, y)) {
                        // (A piece that lies turned wrongly is turned first, by the other button.)
                        doNoted("rclick " + std::to_string(x) + " " + std::to_string(y));
                        doNoted("wait 200");
                        nothing = 0;
                    } else if (engine.testPoint("next", x, y)) {
                        // (The same click named three times running with nothing changed, and a piece that can
                        // be turned: the piece is turned, by the other button.)
                        sameNext = x == lastX && y == lastY ? sameNext + 1 : 0;
                        lastX = x;
                        lastY = y;
                        if (sameNext >= 3 && engine.testPoint("turn", tx, ty)) {
                            doNoted("rclick " + std::to_string(tx) + " " + std::to_string(ty));
                            sameNext = 0;
                        } else {
                            doNoted("tap " + std::to_string(x) + " " + std::to_string(y));
                        }
                        if (engine.currentScene().scene != sceneBefore) break;
                        doNoted("wait 400");
                        nothing = 0;
                    } else if (engine.testPoint("steer", x, y)) {
                        doNoted("follow steer 60000");
                        nothing = 0;
                    } else if (engine.testPoint("turn", x, y)) {
                        doNoted("follow turn 60000");
                        nothing = 0;
                    } else if (answers < 64 && !engine.testText("answer").empty() &&
                               (engine.testText("answer") != lastAnswer || engine.testText("right") != lastRight)) {
                        // (A box is typed again only where the last typing made some box right: two boxes in a row may
                        // well take the same word, as game 16's survey's "Right" and "No".)
                        lastAnswer = engine.testText("answer");
                        lastRight = engine.testText("right");
                        doNoted("wait 800");
                        if (!engine.testText("typed").empty() && engine.testText("typed") != lastAnswer) doNoted("erase");
                        if (engine.testText("typed") != lastAnswer) doNoted("answer");
                        // (Still on the same box, its answer typed: given in, and the quiz moves on to the next.)
                        if (engine.testText("answer") == lastAnswer && engine.testText("typed") == lastAnswer) doNoted("enter");
                        ++answers;
                        nothing = 0;
                    } else if (engine.testText("busy") == "1") {
                        // (A puzzle that plays itself out a while, as game 16's wolf running the commands given:
                        // waited on, not left.)
                        doNoted("wait 1000");
                        nothing = 0;
                    } else {
                        if (engine.currentScene().scene != sceneBefore) break;
                        doNoted("wait 1000");
                        ++nothing;
                    }
                }
                if (engine.currentScene().scene == sceneBefore && engine.screenName() == "game" && engine.hasPuzzle() && !given()) {
                    if (playOnly) {
                        // (For a route: a puzzle is never ended by the test's hook. It is left by its way out, and
                        // the step counts as not come about.)
                        driveTrace.push_back("  the puzzle of scene " + std::to_string(sceneBefore) + " could not be got through by play: left" +
                                             (engine.testText("right").empty() ? std::string() : " (boxes right: " + engine.testText("right") + ")"));
                        // (Twice, and the step is left out of plans for good: play goes the same way each time, and
                        // a puzzle can be set to be lost, as a game whose best score cannot be beaten in its time.)
                        if (++playFailures[index] >= 2) {
                            losing.insert(index);
                            driveTrace.push_back("  that puzzle step is left out of plans from now on");
                        }
                        if (engine.testPoint("exit", x, y)) doNoted("tap " + std::to_string(x) + " " + std::to_string(y));
                        return false;
                    }
                    driveTrace.push_back("  the puzzle of scene " + std::to_string(sceneBefore) + " was not got through by play: ended by the test's hook");
                    doNoted("solve " + std::to_string(sceneBefore));
                }
            } else {
                // (What comes about by itself may come after other changes in the scene, as a film that sets the
                // scene's flags as it plays before it leads on: it is waited for again while the scene stays.)
                for (int waits = 0; waits < 6; ++waits) {
                    doNoted("await 12");
                    if (engine.currentScene().scene != sceneBefore || engine.screenName() != "game") break;
                    if (rule.gives < 0x40000u && !isClear(rule.gives) && hasNow().count(rule.gives) != 0) break;
                }
                // (An auto-execute step whose conditions are now met but that did not fire during the wait:
                // leaving the scene and coming back may re-trigger it, as in game 17's chained scene flags.)
                if (engine.currentScene().scene == sceneBefore && engine.screenName() == "game" && rule.gives >= 0x1000000u) {
                    bool allMet = rule.need.empty();
                    if (!allMet) {
                        allMet = true;
                        for (const std::vector<uint32_t>& group : rule.need) {
                            if (!allMet) break;
                            allMet = !group.empty() &&
                                std::any_of(group.begin(), group.end(), [&](uint32_t t) { return hasNow().count(t) != 0; });
                        }
                    }
                    if (allMet && !hasNow().count(rule.gives)) stepOutAndBack(sceneBefore);
                }
                // (A navigation record with no hotspot: an exit by scene number may be available via a test point;
                // failing that, re-entering the scene re-triggers a non-clickable scene-change record whose
                // conditions are now met, as for kind-44 above but giving a scene visit rather than a flag.)
                if (engine.currentScene().scene == sceneBefore && engine.screenName() == "game" && rule.gives < 0x10000u) {
                    int32_t nx = 0, ny = 0;
                    if (engine.testPoint("to:" + std::to_string(rule.gives), nx, ny) ||
                        engine.testPoint("exit:" + std::to_string(rule.gives), nx, ny) ||
                        (rule.exit && engine.testPoint("exit", nx, ny))) {
                        doNoted("tap " + std::to_string(nx) + " " + std::to_string(ny));
                    } else {
                        bool allMet = rule.need.empty();
                        if (!allMet) {
                            allMet = true;
                            for (const std::vector<uint32_t>& group : rule.need) {
                                if (!allMet) break;
                                allMet = !group.empty() &&
                                    std::any_of(group.begin(), group.end(), [&](uint32_t t) { return hasNow().count(t) != 0; });
                            }
                        }
                        if (allMet) stepOutAndBack(sceneBefore);
                    }
                }
            }
        }
        if (rule.gives == kWon) return engine.screenName() == "credits" || wonSeen;
        if (isClear(rule.gives)) return hasNow().count(0x10000u + (rule.gives - kClear)) == 0;
        if (hasNow().count(rule.gives) != 0) return true;
        // (A flag of the scene that took the game on, were it only into the same scene anew, did its work.)
        if (rule.gives >= 0x1000000u && (engine.currentScene().scene != sceneBefore || !passedNow.empty())) return true;
        if (rule.gives >= 0x10000u) return false;
        if (std::find(passedNow.begin(), passedNow.end(), uint16_t(rule.gives)) != passedNow.end()) return true;
        // (A record that leads to one of several scenes by chance, as a goodbye does: any of them is the step done.)
        for (const Rule& other : rules) {
            if (other.scene == rule.scene && other.index == rule.index && other.gives < 0x10000u && !other.back &&
                std::find(passedNow.begin(), passedNow.end(), uint16_t(other.gives)) != passedNow.end()) {
                return true;
            }
        }
        return false;
    }

    // Drives the game for up to that many seconds of real time. True if the game was won.
    bool driving = false;  // a game is being driven along its plan
    // A goal short of the win, for driving the game a stretch at a time (0: the win itself): a scene, flag or
    // item, as thingFor numbers them. The drive ends as soon as it is had.
    uint32_t goal = 0;
    // For a route (krolrun's "playonly"): no puzzle is ended by the test's hook.
    bool playOnly = false;
    // Flags to keep set while driving (krolrun's "keep"): every step of a record that would clear one is left out.
    std::set<int> keepFlags;
    static uint32_t goalFor(const std::string& text) {
        if (text.size() < 2 || std::string("sfic").find(text[0]) == std::string::npos) return 0;
        // (c and a flag's number: that flag cleared.)
        if (text[0] == 'c') return kClear + (thingFor('f', std::atoi(text.c_str() + 1)) - 0x10000u);
        return thingFor(text[0], std::atoi(text.c_str() + 1));
    }
    bool drive(unsigned seconds) {
        wonSeen = false;
        driving = true;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        engine.setDrawing(drawn);
        noting_ = true;  // (each wait and settling from here on is noted as it is made: see quiet)
        struct StopNoting {
            bool& on;
            ~StopNoting() { on = false; }
        } stopNoting{noting_};
        quiet(500);
        settle();
        if (rules.empty()) readRules();
        // (For looking into a plan: KROL_RULES_OF=SCENE prints that scene's rules as the planner holds them.)
        if (const char* of = std::getenv("KROL_RULES_OF")) {
            for (size_t i = 0; i < rules.size(); ++i) {
                const Rule& r = rules[i];
                if (r.scene != std::atoi(of)) continue;
                std::string text = ruleText(int(i)) + " | needs:";
                for (const std::vector<uint32_t>& group : r.need) {
                    text += " (";
                    for (uint32_t t : group) text += thingName(t) + "/";
                    text += ")";
                }
                text += " | clear:";
                for (uint32_t t : r.forbid) text += " " + thingName(t);
                text += " | hours " + std::to_string(r.fromMinute) + "-" + std::to_string(r.toMinute) + (r.exit ? " exit" : "");
                std::fprintf(stderr, "rule %zu: %s\n", i, text.c_str());
            }
        }
        // (A flag to keep: no step is taken of a record that clears it, whatever else that record does.)
        for (int flag : keepFlags) {
            const uint32_t cleared = kClear + (thingFor('f', flag) - 0x10000u);
            for (size_t i = 0; i < rules.size(); ++i) {
                if (rules[i].gives != cleared) continue;
                for (size_t j = 0; j < rules.size(); ++j) {
                    if (rules[j].scene == rules[i].scene && rules[j].index == rules[i].index) failedRules[int(j)] = 100;
                }
                // (Nor a step of the scene that gives a flag of the scene that record waits for: a click that sets it
                // sets that record going.)
                for (const std::vector<uint32_t>& group : rules[i].need) {
                    for (uint32_t thing : group) {
                        if (thing < 0x1000000u) continue;
                        for (size_t j = 0; j < rules.size(); ++j) {
                            if (rules[j].scene == rules[i].scene && rules[j].gives == thing) failedRules[int(j)] = 100;
                        }
                    }
                }
            }
        }
        // (With a goal, the plan leads to it: what wins the game is left aside, and having the goal is the win.)
        if (goal != 0) {
            for (Rule& rule : rules) {
                if (rule.gives == kWon) rule.gives = kNothing;
            }
            Rule reached;
            reached.gives = kWon;
            reached.scene = kAnywhere;
            reached.kind = kGoalRule;
            reached.need.push_back({goal});
            rules.push_back(std::move(reached));
        }
        struct Kept {
            Bytes state;
            size_t lines = 0;
            uint32_t serial = 0;
            uint16_t scene = kNoScene;  // (the scene it was kept in)
        };
        // (A drive never ends doomed, by a flag that ends the game at the next step out: it goes back to the state last
        // kept, which never is, so that the stretch it ends is not kept as a gain.)
        // (Nor in a scene the game has been lost in, as its ending screen: back to the latest state kept outside
        // one: game 16's game-over scene shows the loss only after a while.)
        const auto backFromDoom = [&](std::vector<Kept>& kept) {
            if (kept.empty() || engine.screenName() != "game") return;
            const bool lostHere = doomed.count(engine.currentScene().scene) != 0;
            if (!lostHere && !isDoomed() && !coldLow()) return;
            while (kept.size() > 1 && doomed.count(kept.back().scene) != 0) kept.pop_back();
            engine.restore(kept.back().state);
            engine.backToGame();
            driven.resize(kept.back().lines);
            driveTrace.push_back(lostHere ? "  the drive ends in a scene the game is lost in: back to the state last kept outside one"
                                          : "  the drive ends doomed: back to the state last kept");
        };
        // (The states kept, the latest last. Three losses running from the latest and it is given up for the one
        // before: a state kept with a timer all but run out can only be lost from.)
        std::vector<Kept> keptStates{Kept{engine.save(), driven.size(), 0, engine.currentScene().scene}};
        uint32_t keptSerial = 0;
        // The flags of the game as it stands (a scene's own left out: they come and go with every scene).
        // (Money that nothing in the game pays back, game 15's: having at least an amount of it is
        // weighed as a flag is, so that spending it on one thing, when another needs it, is a loss the dead-end
        // handler can take back. A resource some record pays is not: what is spent comes again.)
        std::set<int> paidBack;
        for (const Rule& pays : paying) paidBack.insert(int(pays.gives));
        const auto flagsNow = [&] {
            std::set<uint32_t> out;
            for (uint32_t thing : hasNow()) {
                // (flags only: an item used up is no misstep)
                if (thing >= 0x10000u && thing < 0x20000u && !sceneFlag(thing)) out.insert(thing);
                if (isAmount(thing) && paidBack.count(amounts()[thing - kAmount].first) == 0) out.insert(thing);
            }
            return out;
        };
        // (Flags that some record sets on there being enough of something to spend, as a seller's offers are shown:
        // spending clears them, which is the price paid, not a step gone wrong.)
        std::set<uint32_t> amountFlags;
        for (const Rule& r : rules) {
            if (r.gives < 0x10000u || r.gives >= 0x20000u) continue;
            bool paid = false;
            for (const std::vector<uint32_t>& group : r.need) {
                bool all = !group.empty();
                for (uint32_t thing : group) all = all && isAmount(thing);
                paid = paid || all;
            }
            if (paid) amountFlags.insert(r.gives);
        }
        // (Nor a flag that says where the game is: one some scene sets as it is entered, with no conditions, and some
        // record clears again. Going back sets it again.)
        {
            std::set<uint32_t> setOnEntry, cleared;
            for (const Rule& r : rules) {
                if (r.scene == kAnywhere) continue;
                // (Conditions only on who is played count as none: game 15's rooms set a flag on
                // entering as Nancy.)
                bool onlyWho = true;
                for (const std::vector<uint32_t>& group : r.need) {
                    for (uint32_t thing : group) {
                        bool who = false;
                        for (int16_t f : playerFlags()) who = who || (f != 0 && thing == thingFor('f', f));
                        onlyWho = onlyWho && who;
                    }
                }
                if (onlyWho && r.gives >= 0x10000u && r.gives < 0x20000u) setOnEntry.insert(r.gives);
                else if (isClear(r.gives) && r.gives - kClear < 0x10000u) cleared.insert(0x10000u + (r.gives - kClear));
            }
            for (uint32_t flag : setOnEntry) {
                if (cleared.count(flag) != 0) amountFlags.insert(flag);
            }
        }
        // (A step whose record clears a flag on purpose, as an errand finished: neither that flag, nor what the same
        // record sets beside it, is blamed for a dead end. Nor is a flag a step was taken to set, or one set by the
        // step the plan was making for: what the plan wants is not "set too soon".)
        const auto clearsOnPurpose = [&](int rule) {
            if (rule < 0) return false;
            for (const Rule& sibling : rules) {
                if (sibling.scene == rules[size_t(rule)].scene && sibling.index == rules[size_t(rule)].index && isClear(sibling.gives)) return true;
            }
            return false;
        };
        // (Each character has their own money: a change of who is played is not money lost.)
        uint8_t playedAtNote = engine.playerCharacter();
        const auto noteLost = [&](const std::set<uint32_t>& before, int rule) {
            const std::set<uint32_t> after = flagsNow();
            const bool switched = engine.playerCharacter() != playedAtNote;
            playedAtNote = engine.playerCharacter();
            for (uint32_t thing : before) {
                if (isAmount(thing) && switched) continue;
                if (after.count(thing) == 0 && amountFlags.count(thing) == 0 && !clearsOnPurpose(rule)) lostOnWay.push_back({thing, rule, keptStates.back().serial});
            }
            for (uint32_t thing : after) {
                if (before.count(thing) == 0 && rule >= 0 && rule != driveToward && rules[size_t(rule)].gives != thing && comesAndGoes.count(thing) == 0 && !clearsOnPurpose(rule)) setOnWay.push_back({thing, rule, keptStates.back().serial});
            }
        };
        int lossesFromLatest = 0;
        uint32_t best = lasting(), idle = 0;
        int last = -1;
        int lastPlanned = -1;  // the last step of the plan taken, kept through the moves made by chance after it
        int lastExit = -1;     // the last puzzle left by its way out since the state last kept
        int justLeftScene = -1;  // the scene left in the previous step (for two-room oscillation detection)
        timesSinceGain.clear();
        while (std::chrono::steady_clock::now() < until && !stopped()) {
            if (engine.screenName() == "credits" || wonSeen) return true;
            if (goal != 0 && engine.screenName() == "game" && hasNow().count(goal) != 0) return true;
            // (A state doomed by a flag that ends the game at the next step out is a game lost, as surely as one gone
            // to the menu.)
            if (!lostSeen && engine.screenName() == "game" && isDoomed()) {
                lostSeen = true;
                std::string which;
                for (uint32_t thing : hasNow()) {
                    if (doomFlags_.count(thing) != 0) which += " " + std::to_string(thing - 0x10000u + 1000u);
                }
                driveTrace.push_back("  a flag that ends the game is set (" + which.substr(which.empty() ? 0 : 1) + "): taken for a game lost");
            }
            // (The cold is minded between all steps, the moves made by chance among them.)
            if (!lostSeen && engine.screenName() == "game") warmUp();
            // (And where it is all but gone with no warming to be had, the game is as good as lost to it; a loss to
            // the cold, or to a flag that ends the game while the cold is watched, is the state's, not the scenes':
            // they are not left out for it, as game 16's way home from the woods, where Nancy can freeze.)
            // (Doomed now, or passed on the way through a scene only a flag that ends the game leads to: the second
            // chance is taken at once, so that the flag is clear again by the time the loss is seen.)
            bool lostToCold = lostSeen && !watchedTimers_.empty() &&
                              (isDoomed() || std::any_of(passedNow.begin(), passedNow.end(), [&](uint16_t p) { return doomScenes().count(p) != 0; }));
            if (!lostSeen && engine.screenName() == "game" && coldCountsHere()) {
                const int64_t left = coldLeftMs();
                if (left >= 0 && left <= 45000) {
                    lostSeen = lostToCold = true;
                    driveTrace.push_back("  the cold is all but gone (" + std::to_string(left / 1000) + " s left) with no warming to be had: taken for a game lost");
                }
            }
            if (engine.screenName() == "menu" || lostSeen) {
                lostSeen = false;
                // Lost: back to the state last kept, with what was just tried counted against it.
                ++driveLosses;
                if (!passedNow.empty() && !lostToCold) {
                    const size_t found = noteLossAt(passedNow.back());
                    if (found != 0) {
                        driveTrace.push_back("  the game was lost in scene " + std::to_string(passedNow.back()) + "; " + std::to_string(found) +
                                             " steps that can only end there are left out from now on" + passedText());
                    }
                }
                // What the loss teaches: among the scenes the game ran through on its way to the ending, a record
                // that set a flag (set now) only because some other flag was clear is taken for what did the
                // harm, and the step that led there is held to need one of those other flags set first. If
                // nothing of the kind is found, the step is simply left out.
                // (Lost while moves were made by chance, as when a clock set going by the last step of the plan runs
                // out: that step is what is weighed.)
                if (last < 0) last = lastPlanned;
                // (A loss to the cold teaches nothing of the steps taken: the state is gone
                // back from, and that is all.)
                if (lostToCold) last = -1, lastExit = -1;
                // (A step that has led to the ending three times is left out until something is gained, whatever was
                // learned: what made it end the game may be put right by then, as a trap defused.)
                // (Lost after a puzzle was left unsolved by its way out since the state last kept, as a trap left
                // set: that way out is held to want the puzzle solved first, the flag its solving sets.)
                if (lastExit >= 0 && exitLessons.insert(lastExit).second) {
                    const Rule& out = rules[size_t(lastExit)];
                    for (const Rule& solved : rules) {
                        if (solved.scene != out.scene || solved.index != out.index || solved.exit) continue;
                        if (solved.gives < 0x10000u || solved.gives >= 0x20000u) continue;
                        rules[size_t(lastExit)].need.push_back({solved.gives});
                        driveTrace.push_back("  the game was lost after " + ruleText(lastExit) + " left its puzzle unsolved; that way out is now held to need first flag " +
                                             std::to_string(solved.gives - 0x10000u + 1000));
                        break;
                    }
                }
                lastExit = -1;
                if (last >= 0 && ++lossesAfter[last] >= 3 && bannedUntilGain.insert(last).second) {
                    lossesAfter[last] = 0;
                    driveTrace.push_back("  " + ruleText(last) + " has led to the ending three times: it is left out until something is gained");
                }
                if (last >= 0) {
                    const std::set<uint32_t> lostWith = hasNow();
                    std::vector<uint32_t> saves;
                    for (uint16_t scene : passedNow) {
                        for (const Rule& other : rules) {
                            if (other.scene != scene || other.gives < 0x10000u || other.gives >= 0x20000u || lostWith.count(other.gives) == 0) continue;
                            for (uint32_t thing : other.forbid) {
                                if (thing >= 0x1000000u || lostWith.count(thing) != 0 || std::find(saves.begin(), saves.end(), thing) != saves.end()) continue;
                                // (Not a flag that only a timer's alarm sets: waiting for the clock saves nothing.)
                                bool givenOtherwise = false;
                                for (const Rule& giver : rules) {
                                    givenOtherwise = givenOtherwise || (giver.gives == thing && giver.kind != 104 && giver.kind != 69);
                                }
                                if (givenOtherwise) saves.push_back(thing);
                            }
                        }
                    }
                    if (!saves.empty() && lossLessons.insert(last).second) {
                        rules[size_t(last)].need.push_back(saves);
                        std::string text;
                        for (uint32_t thing : saves) text += " " + std::to_string(thing - 0x10000u + 1000);
                        driveTrace.push_back("  the game was lost after " + ruleText(last) + "; that step is now held to need one of the flags" + text);
                    } else {
                        // (Or a record on the way to the ending ran because a flag was set, one that comes and goes, as
                        // an errand under way: the step is then held to want that flag clear first, the errand done.)
                        std::vector<uint32_t> clearFirst;
                        for (uint16_t scene : passedNow) {
                            for (const Rule& other : rules) {
                                if (other.scene != scene) continue;
                                for (const std::vector<uint32_t>& group : other.need) {
                                    for (uint32_t thing : group) {
                                        if (thing < 0x10000u || thing >= 0x20000u || comesAndGoes.count(thing) == 0 || lostWith.count(thing) == 0) continue;
                                        if (std::find(clearFirst.begin(), clearFirst.end(), thing) == clearFirst.end()) clearFirst.push_back(thing);
                                    }
                                }
                            }
                        }
                        // (Weighed once the game is back where it was kept: see below.)
                        if (!clearFirst.empty() && lossLessons.count(last) == 0) {
                            pendingLesson = last;
                            pendingClearFirst = clearFirst;
                        } else {
                            failedRules[last] += 3;
                        }
                    }
                }
                if (++lossesFromLatest >= 3 && keptStates.size() > 1) {
                    keptStates.pop_back();
                    lossesFromLatest = 0;
                }
                const Kept& kept = keptStates.back();
                // (What was lost after the state gone back to was lost on a way given up.)
                lostOnWay.erase(std::remove_if(lostOnWay.begin(), lostOnWay.end(), [&](const LostOnWay& l) {
                    if (l.kept == kept.serial) return true;
                    for (const Kept& k : keptStates) {
                        if (k.serial == l.kept) return false;
                    }
                    return true;
                }), lostOnWay.end());
                engine.restore(kept.state);
                engine.backToGame();
                driven.resize(kept.lines);
                best = lasting();
                noteFresh();
                idle += 5;
                // (The lesson of wanting flags clear first, each flag only if a way to the win is still seen from
                // the state gone back to with the step held to want it clear: a flag that stays set for good,
                // wanted clear, would shut the step for good.)
                if (pendingLesson >= 0) {
                    std::string text;
                    for (uint32_t thing : pendingClearFirst) {
                        rules[size_t(pendingLesson)].forbid.push_back(thing);
                        if (!winWith({})) {
                            rules[size_t(pendingLesson)].forbid.pop_back();
                            driveTrace.push_back("  (" + ruleText(pendingLesson) + " is not held to want flag " + std::to_string(thing - 0x10000u + 1000) +
                                                 " clear: no way to the win would be seen)");
                            continue;
                        }
                        text += " " + std::to_string(thing - 0x10000u + 1000);
                    }
                    if (!text.empty()) {
                        lossLessons.insert(pendingLesson);
                        for (uint32_t thing : pendingClearFirst) {
                            const std::vector<uint32_t>& f = rules[size_t(pendingLesson)].forbid;
                            if (std::find(f.begin(), f.end(), thing) != f.end()) lessonForbids[pendingLesson].push_back(thing);
                        }
                        driveTrace.push_back("  the game was lost after " + ruleText(pendingLesson) + "; that step is now held to want clear first the flags" + text);
                    } else {
                        failedRules[pendingLesson] += 3;
                        driveTrace.push_back("  the game was lost after " + ruleText(pendingLesson) + "; that step is set aside until something is gained");
                    }
                    pendingLesson = -1;
                }
            }
            // (Game 17: a scene run by name on a stream beside the main one, such as a film the game plays by itself,
            // has no records the plan knows: it is let run until the game stands in a scene the plan knows again, for
            // a minute at most. Game 17's trap plays its films so.)
            if (engine.streamReturnScene() != kNoScene) {
                if (ruleScenes_.empty()) {
                    for (const Rule& r : rules) ruleScenes_.insert(r.scene);
                }
                for (int w = 0; w < 60 && engine.screenName() == "game" && engine.streamReturnScene() != kNoScene &&
                                ruleScenes_.count(engine.currentScene().scene) == 0;
                     ++w) {
                    doNoted("wait 1000");
                }
            }
            const int rule = nextRule();
            ++driveSteps;
            // (For whoever looks into a to-and-fro: when the same two steps have alternated for a while, the
            // whole run of rules the step was chosen from is noted, a few times in all.)
            lastRules.push_back(rule);
            if (lastRules.size() > 30) lastRules.erase(lastRules.begin());
            if (lastRules.size() == 30 && chainsShown < 40 && std::count(lastRules.begin(), lastRules.end(), rule) >= 4) {
                ++chainsShown;
                driveTrace.push_back("  to and fro; the step was chosen from this run of rules (the end first), kept to: " +
                                     (keptTo >= 0 ? ruleText(keptTo) : std::string("nothing")));
                for (size_t c = 0; c < lastChain.size(); ++c) {
                    if (c < 45 || c + 6 > lastChain.size()) driveTrace.push_back("      " + ruleText(lastChain[c]));
                }
                lastRules.clear();
                if (keptTo < 0 && rule < 0) {
                    const int toban = lastChain.empty() ? -1 : lastChain.back();
                    if (toban >= 0 && bannedUntilGain.insert(toban).second)
                        driveTrace.push_back("  " + ruleText(toban) + " set aside until something is gained: chosen again and again without progress");
                }
            }
            // (No way seen: a lesson of wanting flags clear first that now shuts the only way, as those flags have come
            // to stay set, is dropped.)
            if (rule < 0) {
                for (auto it = lessonForbids.begin(); it != lessonForbids.end();) {
                    std::vector<uint32_t>& forbid = rules[size_t(it->first)].forbid;
                    const std::vector<uint32_t> kept = forbid;
                    for (uint32_t thing : it->second) forbid.erase(std::remove(forbid.begin(), forbid.end(), thing), forbid.end());
                    if (winWith({})) {
                        driveTrace.push_back("  the lesson for " + ruleText(it->first) + " is dropped: it shut the only way to the win");
                        it = lessonForbids.erase(it);
                        break;
                    }
                    forbid = kept;
                    ++it;
                }
            }
            if (rule < 0 && deadEndsUndone < 40) {
                // A dead end: if a flag lost on the way, had again, would open a way to the win, the game goes back
                // to the state kept before the step that lost it, and that step is held from now on to need first
                // one of the things the flag leads to (or, with none, is left out of plans).
                // (The flag blamed is the one that leads to fewest things, the latest of those: a flag that much
                // depends on marks a stage of the story, and losing it is the story moving on, not a misstep.)
                const auto leadsToOf = [&](uint32_t lostThing) {
                    std::vector<uint32_t> out;
                    for (const Rule& other : rules) {
                        // (not a scene's own flag: it is gone again on leaving)
                        if (other.gives >= 0x1000000u || other.gives == kWon) continue;
                        bool uses = false;
                        for (const std::vector<uint32_t>& group : other.need) uses = uses || std::find(group.begin(), group.end(), lostThing) != group.end();
                        if (uses && std::find(out.begin(), out.end(), other.gives) == out.end()) out.push_back(other.gives);
                    }
                    return out;
                };
                constexpr size_t kMostLeadsTo = 12;
                // (What was counted against rules is forgotten first, as it is below when no way is seen: a rule
                // that failed for want of the very flag lost would otherwise hide the way the flag opens.)
                failedRules.clear();
                clearedInVain.clear();
                int culprit = -1;
                size_t fewest = kMostLeadsTo + 1;
                const std::set<uint32_t> standing = hasNow();
                // (What can be had again from where the game stands is not what shut the way: the bait taken for each
                // cast, lost and taken again at every cast, is not the fishing's dead end.)
                std::map<uint32_t, int> reachableNow;
                // (And if, with what was counted against rules forgotten, the way to the win is open from here, it
                // was a step left out as failed that hid it, as a switch to another character tried too soon: no
                // flag is blamed and nothing is undone.)
                const bool openAgain = winWith({}, &reachableNow);
                if (openAgain) driveTrace.push_back("  no dead end: the way to the win opens again with the steps left out as failed forgotten");
                // (What was lost since the last gain first: going back past a gain throws it away, as it would
                // the sixth fish caught on the dock, for a bait flag lost before it. Only if nothing lost since would
                // open a way is an older loss weighed, as a hand-over that closed a character's way some gains before.)
                for (int sinceGain = 1; sinceGain >= 0 && culprit < 0 && !openAgain; --sinceGain) {
                    for (int k = int(lostOnWay.size()) - 1; k >= 0; --k) {
                        const uint32_t thing = lostOnWay[size_t(k)].thing;
                        if (standing.count(thing) != 0 || blamed.count({thing, lostOnWay[size_t(k)].rule}) != 0) continue;
                        if ((lostOnWay[size_t(k)].kept == keptStates.back().serial) != (sinceGain == 1)) continue;
                        const size_t leads = leadsToOf(thing).size();
                        if (reachableNow.count(thing) != 0) continue;
                        if (leads >= fewest || !winWith({thing})) continue;
                        culprit = k;
                        fewest = leads;
                    }
                }
                size_t back = keptStates.size();
                if (culprit >= 0) {
                    for (size_t s = 0; s < keptStates.size(); ++s) {
                        if (keptStates[s].serial == lostOnWay[size_t(culprit)].kept) back = s;
                    }
                }
                // (With no flag lost to blame: a flag set on the way that nothing clears again, and that, clear,
                // would open a way to the win, as an item taken too soon marks a talk as past. The game goes back
                // to the state kept before the step that set it, and that step is set aside until something is
                // gained, so that what wanted the flag clear is done first.)
                if (culprit < 0 && !openAgain) {
                    for (int k = int(setOnWay.size()) - 1, pass = 0; back == keptStates.size() && pass < 2; k > 0 ? --k : (k = int(setOnWay.size()) - 1, ++pass)) {
                        if (k < 0 || setOnWay.empty()) break;
                        const LostOnWay& set = setOnWay[size_t(k)];
                        if (standing.count(set.thing) == 0 || blamed.count({kClear + (set.thing - 0x10000u), set.rule}) != 0) continue;
                        // (since the last gain first, as above)
                        if ((set.kept == keptStates.back().serial) != (pass == 0)) continue;
                        if (!winWith({kClear + (set.thing - 0x10000u)})) continue;
                        for (size_t s = 0; s < keptStates.size(); ++s) {
                            if (keptStates[s].serial == set.kept) back = s;
                        }
                        if (back == keptStates.size()) continue;
                        // (A state kept in the very scene of the step, as in a puzzle whose every way out sets the
                        // flag or fails, is no way round it: further back, to before the scene was come to.)
                        while (back > 0 && set.rule >= 0 && keptStates[back].scene == rules[size_t(set.rule)].scene) --back;
                        blamed.insert({kClear + (set.thing - 0x10000u), set.rule});
                        ++deadEndsUndone;
                        driveTrace.push_back("  dead end: flag " + std::to_string(set.thing - 0x10000u + 1000) + " was set by " + ruleText(set.rule) +
                                             " and nothing clears it; back to the state kept before it, the step set aside until something is gained");
                        keptStates.resize(back + 1);
                        const auto gone = [&](const LostOnWay& l) {
                            for (const Kept& kk : keptStates) {
                                if (kk.serial == l.kept) return l.kept == keptStates.back().serial;
                            }
                            return true;
                        };
                        lostOnWay.erase(std::remove_if(lostOnWay.begin(), lostOnWay.end(), gone), lostOnWay.end());
                        setOnWay.erase(std::remove_if(setOnWay.begin(), setOnWay.end(), gone), setOnWay.end());
                        const Kept& kept = keptStates.back();
                        engine.restore(kept.state);
                        engine.backToGame();
                        driven.resize(kept.lines);
                        best = lasting();
                        noteFresh();
                        failedRules.clear();
                        failedRules[set.rule] = 3;
                        clearedInVain.clear();
                        timesSinceGain.clear();
                        justLeftScene = -1;
                        idle = 0;
                        back = keptStates.size() + 1;  // (done: not taken again below)
                        break;
                    }
                    if (back == keptStates.size() + 1) continue;
                }
                if (back < keptStates.size()) {
                    const LostOnWay lost = lostOnWay[size_t(culprit)];
                    blamed.insert({lost.thing, lost.rule});
                    ++deadEndsUndone;
                    std::string lesson = "taken again as it was";
                    if (lost.rule >= 0) {
                        // (Only what the game does not have already: a need it meets now changes nothing.)
                        std::vector<uint32_t> leadsTo;
                        for (uint32_t thing : leadsToOf(lost.thing)) {
                            if (standing.count(thing) == 0) leadsTo.push_back(thing);
                        }
                        if (leadsTo.empty()) {
                            failedRules[lost.rule] = 3;  // (until something is gained: a step is
                                                         // never left out for good)
                            lesson = "set aside until something is gained";
                        } else {
                            rules[size_t(lost.rule)].need.push_back(leadsTo);
                            lesson = "held to need first one of " + std::to_string(leadsTo.size()) + " things the flag leads to";
                        }
                    }
                    const std::string what = isAmount(lost.thing)
                                                 ? "having " + std::to_string(amounts()[lost.thing - kAmount].second) + " of resource " +
                                                       std::to_string(amounts()[lost.thing - kAmount].first)
                                                 : "flag " + std::to_string(lost.thing - 0x10000u + 1000);
                    driveTrace.push_back("  dead end: " + what + " was lost after " +
                                         (lost.rule >= 0 ? ruleText(lost.rule) : std::string("a thing done by chance")) + "; back to the state kept before it, the step " + lesson);
                    keptStates.resize(back + 1);
                    lostOnWay.erase(std::remove_if(lostOnWay.begin(), lostOnWay.end(), [&](const LostOnWay& l) {
                        for (const Kept& k : keptStates) {
                            if (k.serial == l.kept) return false;
                        }
                        return true;
                    }), lostOnWay.end());
                    lostOnWay.erase(std::remove_if(lostOnWay.begin(), lostOnWay.end(), [&](const LostOnWay& l) { return l.kept == keptStates.back().serial; }), lostOnWay.end());
                    const Kept& kept = keptStates.back();
                    engine.restore(kept.state);
                    engine.backToGame();
                    driven.resize(kept.lines);
                    best = lasting();
                    noteFresh();
                    // (What was counted against rules is forgotten, but for the step just set aside.)
                    const auto setAside = lost.rule >= 0 ? failedRules.find(lost.rule) : failedRules.end();
                    const int asideCount = setAside != failedRules.end() ? setAside->second : 0;
                    failedRules.clear();
                    if (asideCount > 0) failedRules[lost.rule] = asideCount;
                    clearedInVain.clear();
                    timesSinceGain.clear();
                    justLeftScene = -1;
                    idle = 0;
                    lossesFromLatest = 0;
                    last = -1;
                    continue;
                }
            }
            if (rule < 0 || idle > 60) {
                // No way seen, or nothing gained for a long while: what was counted against rules is forgotten,
                // and a few things are done by chance, as the automatic player does them.
                if (idle > 600) {
                    driveStoppedAt = rule < 0 ? "no way to the win is seen from here" : "nothing gained in 600 steps; the step being tried: " + ruleText(rule);
                    backFromDoom(keptStates);
                    return false;
                }
                if (rule < 0) failedRules.clear();
                if (rule < 0) clearedInVain.clear();
                const std::set<uint32_t> before = flagsNow();
                for (int k = 0; k < 4 && engine.screenName() != "menu" && engine.screenName() != "credits"; ++k) {
                    std::string lines;
                    {
                        Unnoted done(unnoted_);  // (its lines stand for all it does, waits included)
                        lines = act();
                    }
                    std::istringstream each(lines);
                    for (std::string line; std::getline(each, line);) driven.push_back(line);
                    if (engine.screenName() == "game") warmUp();
                }
                noteLost(before, -1);
                idle += 4;
                last = -1;
            } else {
                last = rule;
                lastPlanned = rule;
                if (rules[size_t(rule)].exit) lastExit = rule;
                const int toward = driveToward;
                const uint16_t from = engine.currentScene().scene;
                const size_t lines = driven.size();
                // (The state a rule is about to fail in for the third time is kept, for whoever looks into why.)
                const auto failedSoFar = failedRules.find(rule);
                if (failedSoFar != failedRules.end() && failedSoFar->second == 2 && stuckStates.size() < 8) {
                    stuckStates.emplace_back(ruleText(rule), engine.save());
                }
                shadowed = false;
                // (A step taken for an amount has done its work if there is more than before, enough or not;
                // and more of anything to spend is a gain like any other.)
                const double hadBefore = engine.hasResources() ? engine.resource(0) : 0;
                // (The counted and turned values as they stand: a step that moves one, as a cast or a catch, is a
                // step on the way, neither idle nor failed, though no flag marks it.)
                const auto valuesNow = [&] {
                    std::vector<double> out;
                    for (int v : countedValues_) out.push_back(engine.value(size_t(v)));
                    for (const auto& [at, turn] : turns_) out.push_back(engine.value(size_t(turn.value)));
                    return out;
                };
                const std::vector<double> valuesBefore = valuesNow();
                const uint8_t playedBefore = engine.playingCharacterIndex();  // (each character has money of their own)
                const uint16_t standing = engine.currentScene().scene, keptBefore = keptScene();
                const std::set<uint32_t> flagsBefore = flagsNow();
                bool came = carryOut(rule);
                if (rules[size_t(rule)].kind == kTurnValue && turnMoved_) came = true;
                // (A step that comes about by chance as the scene is entered, and did not: the game is taken out by a
                // way of the scene and straight back in, a few times, as a player tries again; waiting in the scene
                // throws no new chance. Game 16's wolf by night in 4764, by 35 and 40 in a hundred.)
                for (int again = 0; again < 4 && !came && rules[size_t(rule)].chance && rules[size_t(rule)].scene == standing &&
                                    engine.currentScene().scene == standing && engine.screenName() == "game";
                     ++again) {
                    const bool back = stepOutAndBack(standing);
                    // (Back in, the chance may have come about at once, the scene moving on by it.)
                    came = hasNow().count(rules[size_t(rule)].gives) != 0 || engine.currentScene().scene == rules[size_t(rule)].gives;
                    if (!back) break;
                    if (!came && engine.currentScene().scene == standing) came = carryOut(rule);
                }
                // (A test of one of the game's values, waited for in vain: such a value is mostly a count kept by the
                // scene itself, raised each time it is entered. The game is taken out by a way of the scene and
                // straight back in by a way back, and the rule is tried again.)
                if (!came && engine.mechanicName(uint8_t(rules[size_t(rule)].kind)) == "value-test" && engine.currentScene().scene == standing) {
                    // (First the scene's dials, if it has any: the flags sought are the scene's own that the step
                    // being made for wants, if that step is of this scene, else the one this rule gives.)
                    std::vector<uint32_t> want;
                    const int aim = toward >= 0 ? toward : rule;
                    if (rules[size_t(aim)].scene == standing) {
                        for (const std::vector<uint32_t>& group : rules[size_t(aim)].need) {
                            for (uint32_t thing : group) {
                                if (thing >= 0x1000000u && (thing - 0x1000000u) / kSceneFlagStride == standing && std::find(want.begin(), want.end(), thing) == want.end()) want.push_back(thing);
                            }
                        }
                    }
                    if (want.empty()) want.push_back(rules[size_t(rule)].gives);
                    if (turnDials(standing, want)) {
                        came = hasNow().count(rules[size_t(rule)].gives) != 0;
                    } else if (engine.currentScene().scene == standing && stepOutAndBack(standing)) {
                        came = carryOut(rule);
                    }
                }
                noteLost(flagsBefore, rule);
                // (A step that brought the game back to the scene kept, by a way back of the scene left or by one
                // that followed by itself, teaches where that scene's ways back lead.)
                const uint16_t now = engine.currentScene().scene;
                if (now != standing && engine.screenName() == "game" && (rules[size_t(rule)].back || now == keptBefore)) {
                    for (size_t r = 0; r < rules.size(); ++r) {
                        if (rules[r].back && rules[r].scene == standing &&
                            !(rules[r].kind > 0 && engine.mechanicName(uint8_t(rules[r].kind)) == "phone-pop-scene")) {
                            backLedTo[int(r)] = now;  // (not a call's way back: see backWay)
                        }
                    }
                }
                if (engine.playingCharacterIndex() != playedBefore) {
                    ++switchesSinceGain;
                }
                if (engine.hasResources() && engine.resource(0) > hadBefore && engine.playingCharacterIndex() == playedBefore) {
                    came = came || isAmount(rules[size_t(rule)].gives);
                    idle = 0;
                    timesSinceGain.clear();
                    justLeftScene = -1;
                }
                if (valuesNow() != valuesBefore) came = true;
                if (!came && !shadowed) ++failedRules[rule];
                // (A rule carried out four times with nothing gained in between leads round in a ring, whatever
                // it seemed to bring about: it is left out like one that failed. Two rooms back and forth without
                // gain are caught at three goes instead of six.)
                if (++timesSinceGain[rule] >= (now == justLeftScene ? 3 : 6)) failedRules[rule] = std::max(failedRules[rule], 3);
                // (A step that cost money nothing pays back, and gained nothing, is not tried again until something is
                // gained: game 15's coin machines take a coin at every try, and the money is short.
                // Held among the steps barred until a gain, which forgetting the failed steps does not free.)
                // (A step that starts a puzzle paid for, as a round at the shave-ice stand, is judged when the puzzle
                // is over: only if it then gained nothing is the paying step barred.)
                if (costlyPending >= 0 && !engine.hasPuzzle() && lasting() <= best) {
                    bannedUntilGain.insert(costlyPending);
                    costlyPending = -1;
                }
                if (engine.hasResources() && engine.resource(0) < hadBefore && engine.playingCharacterIndex() == playedBefore &&
                    paidBack.count(0) == 0 && lasting() <= best) {
                    if (engine.hasPuzzle()) costlyPending = rule;
                    else bannedUntilGain.insert(rule);
                }
                driveTrace.push_back("in scene " + std::to_string(from) + ": " + ruleText(rule) + " (rule " + std::to_string(rule) + ", " + std::to_string(timesSinceGain[rule]) + " since a gain) by '" + (driven.size() > lines ? driven.back() : std::string()) +
                                     "' -> scene " + std::to_string(engine.currentScene().scene) +
                                     (engine.streamReturnScene() != kNoScene ? " (on a side stream; main " + std::to_string(engine.streamReturnScene()) + "; " + engine.streamsText() + ")" : "") +
                                     (came ? "" : "  (did not come about" + passedText() + ")") +
                                     (toward >= 0 && toward != rule ? "  [toward " + ruleText(toward) + "]" : "") +
                                     (engine.hasResources() ? "  (has " + std::to_string(std::lround(engine.resource(0))) + ")" : ""));
                // (Where the game stands after the step, as a line that going again checks and does nothing on.)
                driven.push_back("# at " + std::to_string(engine.currentScene().scene) + " " + std::to_string(engine.flagsSetCount()) + " " +
                                 std::to_string(engine.inventory().size()) + " " + std::to_string(stateMark(engine)));
                if (std::getenv("KROL_RUNTIME_SAY")) std::fprintf(stderr, "runtime %zu: %s\n", driven.size(), runtimeText(engine).c_str());
                // (KROL_SAVE_AT=LINE: the game at that "# at" line written to drive-save-at.sav,
                // to set beside a relive's.)
                if (const char* at = std::getenv("KROL_SAVE_AT"); at && std::to_string(driven.size()) == at) {
                    const Bytes state = engine.save();
                    std::ofstream("drive-save-at.sav", std::ios::binary).write(reinterpret_cast<const char*>(state.data()), std::streamsize(state.size()));
                }
                // (for whoever compares a going-again with this)
                if (driven.size() <= 260) checkpointSaves[driven.size()] = engine.save();
                justLeftScene = int(from);
                // (A step that came about and was not taken before since the last gain is a way being walked,
                // not time lost.)
                if (!came || timesSinceGain[rule] > 1) ++idle;
                // (A rule whose only give is a scene's own flag — one gone again on leaving — is set aside if
                // it has been tried many times without any lasting gain: the loop in a telephone-book scene
                // that can never advance from here is handled this way.)
                if (came && rules[size_t(rule)].gives >= 0x1000000u && rules[size_t(rule)].gives != kNothing && timesSinceGain[rule] > 5 && bannedUntilGain.insert(rule).second)
                    driveTrace.push_back("  " + ruleText(rule) + " set aside: gives only a scene-own flag, tried too many times without gain");
            }
            if (engine.screenName() == "game" && lasting() > best && engine.currentScene().scene != kNoScene) {
                best = lasting();
                idle = 0;
                switchesSinceGain = 0;
                timesSinceGain.clear();
                justLeftScene = -1;
                clearedInVain.clear();
                clearedOnce.clear();
                failedRules.clear();
                bannedUntilGain.clear();
                costlyPending = -1;
                dialsInVain.clear();
                // (Kept only if the game, left alone from here, is still in play two and a half minutes on: a
                // state on its way to an ending, or with a timer about to run out, is nothing to go back to.
                // The game is then put back as it was, which the way noted says as a line of its own.)
                // (Not from a scene that adds to a value as it is entered: putting the game back enters it again, and
                // the value would be raised twice. Game 9's clam scenes count the clams found.)
                const uint16_t at = engine.currentScene().scene;
                const bool entryAdds = std::any_of(adders.begin(), adders.end(), [&](const Adder& a) { return a.scene == at && a.need.empty(); });
                if (!entryAdds) {
                    const Bytes here = engine.save();
                    bool sound = true;
                    {
                        Unnoted ahead(unnoted_);  // (a look ahead, undone: not part of the way)
                        // (What the look ahead saw, a game lost or won and the scenes passed, is undone with it.)
                        const bool lostBefore = lostSeen, wonBefore = wonSeen;
                        const std::vector<uint16_t> passedBefore = passedNow;
                        for (int second = 0; second < 150 && sound; ++second) {
                            quiet(1000);
                            sound = engine.screenName() == "game";
                        }
                        lostSeen = lostBefore;
                        wonSeen = wonBefore;
                        passedNow = passedBefore;
                    }
                    engine.restore(here);
                    engine.backToGame();
                    driven.push_back("ahead");
                    noteFresh();
                    if (sound && doomed.count(engine.currentScene().scene) == 0 && !coldLow()) {
                        keptStates.push_back(Kept{engine.save(), driven.size(), ++keptSerial, engine.currentScene().scene});
                        if (keptStates.size() > 60) keptStates.erase(keptStates.begin() + 1);
                        lossesFromLatest = 0;
                        lastPlanned = -1;
                        lastExit = -1;
                    }
                }
            }
        }
        driveStoppedAt = "time ran out";
        backFromDoom(keptStates);
        return engine.screenName() == "credits" || wonSeen;
    }

    // Where a car (or a snowmobile) was last held up, and how many times running it has been held up near there.
    struct HeldUp {
        int32_t x = -1000, y = -1000;
        int times = 0;
    };
    // A car held up against something (its place "x,y") backed off by the down arrow, for a second, and a second more
    // each time it is held up again near the same place (nose to a bank, a second's backing brought it straight back
    // to the bank), up to five. The seconds backed off.
    int backOff(const std::string& at, HeldUp& held) {
        int32_t carX = 0, carY = 0;
        std::sscanf(at.c_str(), "%d,%d", &carX, &carY);
        if (std::abs(carX - held.x) + std::abs(carY - held.y) > 120) held.times = 0;
        held.x = carX;
        held.y = carY;
        held.times = std::min(held.times + 1, 5);
        for (int k = 0; k < 10 * held.times; ++k) {
            engine.keyDown(Engine::Key::Down);
            quiet(100);
        }
        return held.times;
    }

    // The way to a scene by the car, driven: the puzzle names a point to steer for ("to:" and the scene) and says
    // when the car stands in a place that wants the space bar there ("at:" and the scene), which a press on the
    // car stands in for.
    void driveTo(uint16_t scene) {
        const uint16_t from = engine.currentScene().scene;
        const std::string name = std::to_string(scene);
        int32_t x = 0, y = 0;
        bool down = false;
        std::string carWas;
        int still = 0;
        bool careful = false;
        int steered = 0, stood = 0, noWay = 0, backedOff = 0;
        HeldUp held;
        for (int tenth = 0; tenth < 2400 && engine.currentScene().scene == from && engine.screenName() == "game"; ++tenth) {
            if (engine.testPoint("at:" + name, x, y)) {
                ++stood;
                if (down) engine.pointer(x, y, false);
                down = false;
                quiet(1500);
                if (engine.currentScene().scene != from) continue;
                if (!engine.testPoint("at:" + name, x, y)) {
                    careful = true;
                    continue;
                }
                engine.pointer(x, y, true);
                quiet(100);
                engine.pointer(x, y, false);
                quiet(600);
                continue;
            }
            if (!engine.testPoint("to:" + name, x, y)) {
                ++noWay;
                quiet(100);
                continue;
            }
            engine.pointer(x, y, true);
            down = true;
            ++steered;
            quiet(100);
            // (Once it has run on through a place it has to stand in, the car is driven in short pushes.)
            if (careful) {
                engine.pointer(x, y, false);
                down = false;
                quiet(300);
            }
            // (Held up against a wall: with no headway for a second and a half, the car is backed off for a
            // second by the down arrow, and the way is taken up again.)
            const std::string at = engine.testText("car");
            if (at != carWas) {
                carWas = at;
                still = 0;
            } else if (++still >= 15) {
                engine.pointer(x, y, false);
                down = false;
                backOff(at, held);
                still = 0;
                ++backedOff;
                tenth += 10;
            }
        }
        if (down) engine.pointer(x, y, false);
        if (engine.currentScene().scene == from) {
            driveTrace.push_back("  the car did not get to " + name + ": steered " + std::to_string(steered) + " tenths, no way named " + std::to_string(noWay) +
                                 ", stood in the place " + std::to_string(stood) + " times, backed off " + std::to_string(backedOff) + " times; car " + engine.testText("car") +
                                 "; screen " + engine.screenName());
        }
        quiet(600);
        settle();
    }

    std::vector<std::string> wayTo(int cell) const {
        std::vector<std::string> lines;
        for (int at = cell; at >= 0 && cells[size_t(at)].parent >= 0; at = cells[size_t(at)].parent) {
            lines.push_back(cells[size_t(at)].action);
        }
        return std::vector<std::string>(lines.rbegin(), lines.rend());
    }
};

// What a run found, as the lines the test tool prints; also writes explore-wants.txt (what waiting
// records needed) and explore-path.txt (the way to the state that got furthest) into the folder.
inline std::string exploreReport(Explorer& explorer, Engine& engine, const std::string& out, const std::vector<int>& watched) {
    std::string text;
    const auto say = [](std::string& to, const char* format, auto... values) {
        if constexpr (sizeof...(values) == 0) {
            to += format;
        } else {
            const int length = std::snprintf(nullptr, 0, format, values...);
            if (length <= 0) return;
            std::string line(size_t(length) + 1, '\0');
            std::snprintf(line.data(), line.size(), format, values...);
            line.resize(size_t(length));
            to += line;
        }
    };
    engine.setDrawing(true);
    // The furthest state is the one with most done that is not already lost: a state from which the game ends
    // badly by itself within two and a half minutes (the scenes that follow being caught, say) is passed over.
    std::vector<int> order(explorer.cells.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return explorer.cells[size_t(a)].progress > explorer.cells[size_t(b)].progress; });
    int furthest = 0;
    for (size_t k = 0; k < order.size() && k < 400; ++k) {
        if (k == 0) furthest = order[0];
        if (explorer.standsAlone(order[k])) {
            furthest = order[k];
            break;
        }
    }
    if (explorer.won >= 0) furthest = explorer.won;
    say(text, "  explored: %zu states, %zu scenes, %u dead ends; the furthest has %u points (flags set, and 3 for each item)%s\n",
                explorer.cells.size(), explorer.scenes.size(), explorer.dead, explorer.cells.empty() ? 0u : explorer.cells[size_t(furthest)].progress,
                explorer.won >= 0 ? "; THE GAME WAS WON" : "");
    say(text, "  %u walks set out on, %u arrived; %u times a step of the plan was taken on purpose\n", explorer.walks, explorer.arrivals, explorer.stepsTaken);
    say(text, "  %u tries, %llu seconds of the game played\n", explorer.rollouts, static_cast<unsigned long long>(explorer.playedMs / 1000));
    std::string visited;
    for (uint16_t scene : explorer.scenes) visited += " " + std::to_string(scene);
    say(text, "  scenes:%s\n", visited.c_str());
    for (const auto& [where, times] : explorer.deadAt) say(text, "  dead end, %u times: %s\n", times, where.c_str());
    for (const std::string& problem : explorer.problems) say(text, "  problem: %s\n", problem.c_str());
    std::ofstream wanted(out + "/explore-wants.txt");
    for (const auto& [need, where] : explorer.wants) {
        wanted << need << "  in scenes";
        for (uint16_t scene : where) wanted << ' ' << scene;
        wanted << '\n';
    }
    explorer.plan();
    if (explorer.planFound) say(text, "  plan: %zu steps not yet taken lead to winning" "\n", explorer.planSteps);
    else say(text, "  plan: no way to winning found from what was reached" "\n");
    for (const std::string& step : explorer.nextSteps) say(text, "  next step: %s" "\n", step.c_str());
    // The scenes named on the script line too, with nothing asked of the state.
    for (int scene : watched) {
        Explorer::Target also;
        also.scene = uint16_t(scene);
        explorer.targets.push_back(also);
    }
    for (const Explorer::Target& target : explorer.targets) {
        std::map<int, int> hours, ready;
        for (const Explorer::Cell& cell : explorer.cells) {
            if (cell.scene != target.scene) continue;
            ++hours[cell.hour];
            bool all = true;
            for (uint32_t thing : target.wants) all = all && std::find(cell.has.begin(), cell.has.end(), thing) != cell.has.end();
            if (all) ++ready[cell.hour];
        }
        std::string text;
        for (const auto& [hour, count] : hours) text += " " + std::to_string(hour) + "h:" + std::to_string(count) + "/" + std::to_string(ready[hour]);
        say(text, "  kept states in scene %u by hour (all, and those with what the step needs):%s\n", unsigned(target.scene), text.c_str());
    }
    std::string flagsSeen, itemsSeen;
    for (const auto& [thing, count] : explorer.howMany) {
        if (thing >= 0x30000u) continue;
        if (thing >= 0x20000u) itemsSeen += " " + std::to_string(thing - 0x20000u);
        else if (thing >= 0x10000u) flagsSeen += " " + std::to_string(thing - 0x10000u + 1000);
    }
    say(text, "  flags seen set:%s\n  items seen held:%s\n", flagsSeen.c_str(), itemsSeen.c_str());
    say(text, "  %zu unmet conditions written to explore-wants.txt\n", explorer.wants.size());
    // The furthest state itself, so that a later run can take up from it (see krolrun's "restore FILE").
    if (!explorer.cells.empty()) {
        const Bytes& state = explorer.cells[size_t(furthest)].state;
        std::ofstream(out + "/explore-furthest.sav", std::ios::binary).write(reinterpret_cast<const char*>(state.data()), std::streamsize(state.size()));
    }
    {
        // (The way to the same state as lines for "relive", which goes it again exactly. The first two lines are
        // what the run itself did before it kept its first state.)
        std::ofstream lineage(out + "/explore-lineage.txt");
        lineage << "wait 500\nsettle\n";
        for (const std::string& line : explorer.lineage(furthest)) lineage << line << "\n";
    }
    std::ofstream path(out + "/explore-path.txt");
    path << "# found by krolrun's explore; the way to the state that got furthest\nwait 500\n";
    for (const std::string& action : explorer.wayTo(furthest)) {
        std::istringstream each(action);
        std::string line;
        while (std::getline(each, line)) {
            if (line.rfind("hold-item", 0) == 0) path << "take" << line.substr(9) << "\n";
            else if (line.rfind("view-item", 0) == 0) path << "view" << line.substr(9) << "\nwait 600\nsettle\n";
            else if (line.rfind("tap @", 0) == 0) path << line << "\nwait 100\n";
            else if (line.rfind("wait", 0) == 0 || line.rfind("hold", 0) == 0 || line.rfind("clock", 0) == 0 || line == "settle") path << line << "\n";
            else path << line << "\nwait 500\nsettle\n";
        }
    }
    return text;
}

}  // namespace krol::game
