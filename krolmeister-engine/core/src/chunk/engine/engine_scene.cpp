// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── scenes ──────────────────────────────────────────────────────────────

uint16_t Engine::sceneNumberFor(const std::string& name) {
    if (name.size() > 1 && (name[0] == 's' || name[0] == 'S') &&
        std::all_of(name.begin() + 1, name.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return uint16_t(std::atoi(name.c_str() + 1));
    }
    for (const auto& [number, known] : namedScenes_) {
        if (lowerAscii(known) == lowerAscii(name)) return number;
    }
    const uint16_t number = uint16_t(60000 + namedScenes_.size());
    namedScenes_[number] = name;
    return number;
}

void Engine::beginStream(const std::string& stream, const std::string& scene, uint32_t frame, bool blocks) {
    if (streamsSideBySide()) {
        // (The settings as the original's defaults have them: at the head of the list, no further depth. Game 17's
        // the same, its stream manager read to be game 18's.)
        std::array<uint8_t, 8> settings{};
        settings[1] = blocks ? 1 : 0;
        settings[2] = 1;
        beginParallelStream(stream, scene, frame, settings);
        return;
    }
    SceneChange to;
    to.scene = sceneNumberFor(scene);
    to.frame = uint16_t(frame);
    if (lowerAscii(stream) == "mainstream") {
        changeSceneOn(stream, to);
        return;
    }
    for (const SideStream& s : streams_) {
        if (lowerAscii(s.name) == lowerAscii(stream)) {
            changeScene(to);  // (already running: its scene changes)
            return;
        }
    }
    streams_.push_back({stream, current_, blocks, running_});
    log("stream " + stream + " begun with scene " + scene + (blocks ? " (keeping clicks from the streams under it)" : ""));
    changeScene(to);
}

void Engine::endStream(const std::string& stream) {
    if (streamsSideBySide()) {
        // (Game 17: the call's stream ended lets the phone's dialog be used again, as the phone disabled it when the
        // call began; see engine_panelhost.h.)
        if (has(Feature::callStreamFreesPhone)) {
            const ParallelStream* s = stream.empty() ? streamIn_ : parallelStream(stream);
            if (s && !s->main && lowerAscii(s->name) == "cellphonestream") panelCommand(ndui::kEnable, "CellPhoneDialog", "", 1.0);
        }
        endParallelStream(stream);
        return;
    }
    // (No stream named: the one the scene runs on, the latest begun.)
    size_t at = streams_.size();
    for (size_t i = 0; i < streams_.size(); ++i) {
        if (stream.empty() || lowerAscii(streams_[i].name) == lowerAscii(stream)) at = i;
    }
    if (at == streams_.size()) {
        if (!stream.empty() && lowerAscii(stream) != "mainstream") log("stream " + stream + " ended, which is not running");
        return;
    }
    SceneChange back = streams_[at].main;
    back.continueSound = true;
    streams_.resize(at);
    log("stream ended: back to scene " + std::to_string(back.scene));
    returningFromStream_ = true;  // (going back to the main stream's own scene is no change of it)
    changeScene(back);
    returningFromStream_ = false;
}

void Engine::changeSceneOn(const std::string& stream, const SceneChange& to) {
    // (Games 17 and 18: the change goes to the stream named, whose scene changes as its own
    // step comes; the first change asked for it is kept. None named: the stream the record runs on.)
    if (streamsSideBySide()) {
        ParallelStream* s = stream.empty() ? nullptr : parallelStream(stream);
        if (stream.empty() || s == streamIn_ || (s && s->main && !streamIn_)) {
            changeScene(to);
        } else if (s) {
            if (!s->asked && to.scene != 0x7FFF) {
                s->asked = std::make_unique<SceneChange>(to);
                s->askedBy = running_;
            }
        } else {
            log("a scene change on stream " + stream + ", which is not running");
        }
        return;
    }
    if (stream.empty() || lowerAscii(stream) == "mainstream") {
        streams_.clear();
        changeScene(to);
        return;
    }
    if (!streams_.empty() && lowerAscii(streams_.back().name) == lowerAscii(stream)) {
        changeScene(to);
        return;
    }
    log("a scene change on stream " + stream + ", which is not running");
}

// ── scene changes, pushes and pops ───────────────────────────────────────

void Engine::fadeOutChannel(int channel, uint32_t ms) {
    ChannelFade f;
    f.volume = mixer_.volume(channel);
    const uint32_t steps = std::max<uint32_t>(ms / 50, 1);
    f.step = f.volume / steps;
    f.untilNextMs = 50;
    fades_[channel] = f;
}

void Engine::changeScene(const SceneChange& to) {
    if (prepping_) {
        prepNext_ = to.scene;  // the notebook's scenes are read through, not entered
        return;
    }
    // (For looking into the streams: KROL_CHANGE_SAY logs every change of scene asked for, and what stands then.)
    if (std::getenv("KROL_CHANGE_SAY")) log("change asked to " + std::to_string(to.scene) + (loading_ ? " while loading " + std::to_string(next_.scene) : "") + (streamIn_ ? " on " + streamIn_->name : ""));
    // (Game 14: the change writes the main-rendering word from its word, as the word is not
    // 1, before it is asked for. A change Krolmeister makes with no word read from the record leaves the word as it is:
    // the item's close-up, the phone's pop and calls and a load carry none; those that carry one (a pop, a
    // close-up's way back, the camera's way back) pass 2.)
    if (has(Feature::changeWritesRendering) && to.soundWord >= 0) mainRendering_ = to.soundWord != 1;
    // (Games 1 to 12: a record's change that names
    // a scene writes the main-rendering word its record carries, 1 off and anything else on, as the change is asked
    // for, whether or not a change already waits: the full sounds, the films' ends (games 1 to 6), the overlays,
    // the puzzles' outcomes and the hint.)
    if (rendersByRecordWords() && to.rendering >= 0 && to.scene != kNoScene) mainRendering_ = to.rendering != 1;
    // (Game 16: the scene manager refuses a frame above 20 before it asks whether a change
    // waits, and a scene not in the archive after; each with its warning, the scene staying.)
    if (has(Feature::sceneRefusedAtChange) && to.scene != kNoScene && sceneFrameRefused(to.frame, to.scene)) return;
    // (Game 17, as it keeps a scene's change: one waits already (a puzzle's, until its sound is over), so
    // this one is dropped.)
    // (Game 2: a record's change asked while another waits, its records running on, replaces it.)
    const bool replaces = loading_ && runningRecords_ && has(Feature::recordsRunPastChange);
    if (to.scene == kNoScene || (loading_ && !replaces) || waitingChannel_ >= 0) return;
    if (has(Feature::sceneRefusedAtChange) && sceneFileMissing(to.scene)) return;
    // (Game V01: a change that carries a palette index writes it as the next scene's, and
    // whether that load puts the scene's palette in force, with the rest of the change.)
    if (has(Feature::scenePalettes) && to.paletteIndex >= 0) {
        nextPaletteIndex_ = uint16_t(to.paletteIndex);
        appliesPalette_ = to.appliesPalette;
    }
    // (Games 17 and 18: 32767, no scene to go to (as after a sound), is no change of scene, and fires no watch.
    // Game 17 writes 32767 in its records where 16 wrote 9999.)
    if (has(Feature::noSceneIs32767) && to.scene == 0x7FFF) return;
    // (Game 17: the change is kept by its stream, later ones dropped, and its refusals are made
    // at the stream's step (Engine::refuseKeptChange).)
    // (Before game 17: the main stream's scene changing sets the flags its watches asked for.)
    if (!mainWatches_.empty() && streams_.empty() && !returningFromStream_ && to.scene != current_.scene) {
        for (const auto& [flag, value] : mainWatches_) setFlag(Flag{flag, value});
        mainWatches_.clear();
    }
    if (sceneChangers_.size() < 64) sceneChangers_.push_back(running_);
    next_ = to;
    loading_ = true;
}

void Engine::changeSceneAfterSound(const SceneChange& to, int channel) {
    if (!has(Feature::changeWaitsForSound) || channel < 0 || !mixer_.playing(channel) || prepping_) {
        changeScene(to);
        return;
    }
    if (to.scene == kNoScene || to.scene == 0x7FFF || loading_ || waitingChannel_ >= 0) return;
    if (sceneChangers_.size() < 64) sceneChangers_.push_back(running_);
    waitingChange_ = to;
    waitingChannel_ = channel;
}

// (Game 17, as its stream's step asks a waiting change whether it is ready: once its channel is silent, the change
// is made as any other.)
void Engine::takeWaitingChange() {
    if (waitingChannel_ < 0 || mixer_.playing(waitingChannel_)) return;
    const SceneChange to = waitingChange_;
    waitingChannel_ = -1;
    waitingChange_ = SceneChange{};
    if (loading_) return;
    next_ = to;
    loading_ = true;
}

// (Game 17: a stream keeps the change asked of it, and its step, after its scene's records,
// takes it: a frame above 20 and then a scene not in the archive are refused there, each with its warning, the change
// dropped and the scene staying; a change waiting on a sound is taken so at the first step, before its sound is over.
// While a change is kept, another asked is dropped, a refused one included. Checking a change that stands again finds
// nothing new.)
void Engine::refuseKeptChange() {
    if (!has(Feature::lateChangeRefused)) return;
    if (loading_ && next_.scene != kNoScene && (sceneFrameRefused(next_.frame, next_.scene) || sceneFileMissing(next_.scene))) {
        loading_ = false;
    }
    if (waitingChannel_ >= 0 && (sceneFrameRefused(waitingChange_.frame, waitingChange_.scene) || sceneFileMissing(waitingChange_.scene))) {
        waitingChannel_ = -1;
        waitingChange_ = SceneChange{};
    }
}

void Engine::popScene(int32_t soundWord) {
    // The way back from a looked-at item's close-up: to the scene the inventory kept, which is then forgotten,
    // and the item goes back into the inventory's row. (The original has a record kind of its own for this;
    // here the one kind serves both, and which is meant is told by whether an item is being looked at.)
    // (Game 14: the change back writes the main-rendering word from the word the push
    // or the close-up's opening kept, which is always 2, so the word is set; the phone's pop writes none. The caller
    // passes that word; see PopScene and PhonePopScene.)
    if (viewedItem_ >= 0 || viewReturn_.scene != kNoScene) {
        SceneChange back = viewReturn_;
        if (back.scene == kNoScene) back.scene = 0;  // (the original: "going to scene 0")
        back.continueSound = true;
        back.soundWord = soundWord;
        back.rendering = -1;
        if (has(Feature::lookedItemTakenOut) && viewedItem_ >= 0 && size_t(viewedItem_) < items_.size()) {
            // (Games 10 to 12: the item looked at was out of the inventory; it goes back silently, no news.)
            if (!items_[size_t(viewedItem_)]) itemOrder_.push_back(viewedItem_);
            items_[size_t(viewedItem_)] = true;
        } else if (has(Feature::viewedItemAddedOnReturn) && viewedItem_ >= 0) {
            // (Game 9: the item looked at is added as any add is, heard and first in the row, whether or not it was
            // carried before its close-up.)
            addItem(viewedItem_);
        } else if (viewedItem_ >= 0 && hasItem(viewedItem_) && std::find(itemOrder_.begin(), itemOrder_.end(), viewedItem_) == itemOrder_.end()) {
            itemOrder_.push_back(viewedItem_);
        }
        viewedItem_ = -1;
        viewReturn_.scene = kNoScene;
        changeScene(back);
        return;
    }
    // (Games 1 to 10: a pop with no scene pushed shows
    // the original's error message and ends the game. The box is a plain message box, its caption the
    // game's application title, placed by
    // the packager.)
    if (pushedScene_.scene == kNoScene && has(Feature::popWithoutPushEnds)) {
        const std::string message = placedText("scene-stack", "pop_error");
        endProgramWithMessage(message.empty() ? std::string("a pop found no scene pushed") : message, placedText("scene-stack", "caption"));
        return;
    }
    // (Game 16: a pop takes the scene last pushed off the stack and changes to it, at its
    // frame; with none there it gives the error routine's warning (its words and module from the package) and the
    // scene stays. The stack's top is kept in pushedScene_, the rest in pushedBelow_.)
    if (has(Feature::sceneStack) && pushedScene_.scene == kNoScene) {
        programWarning(placedText("program-error", "pop_empty"), placedText("program-error", "pop_module"));
        return;
    }
    SceneChange to = pushedScene_;
    to.continueSound = true;
    to.soundWord = soundWord;
    if (has(Feature::sceneStack)) {
        pushedScene_ = SceneChange{};
        if (!pushedBelow_.empty()) {
            pushedScene_ = pushedBelow_.back();
            pushedBelow_.pop_back();
        }
    }
    changeScene(to);
}

// Keeps the scene now showing for a pop to come back to. (Game 16: the scene manager keeps a
// stack of them with no bound, each push on top of the others. It is not among a saved game's parts and nothing but
// the game's end clears it, so a load keeps the stack as it stands (see Engine::restore). The other games keep one,
// the last pushed.)
void Engine::pushScene() {
    if (has(Feature::sceneStack) && pushedScene_.scene != kNoScene) pushedBelow_.push_back(pushedScene_);
    pushedScene_ = current_;
    // (Games 1 to 9: every push keeps the word 2 for the pop's change, so the
    // pop turns main rendering on; see SceneChange::rendering.)
    pushedScene_.rendering = rendersByRecordWordsKeepScreen() ? 2 : -1;
    // (Game 1: the scene pushed keeps the top it was entered at, not the window's top now.)
    if (has(Feature::pushedSceneKeepsTop)) pushedScene_.verticalOffset = uint16_t(filmWindow_.startTop);
}

// ── loading a scene ──────────────────────────────────────────────────────

// (Games 16 and 17: the scene manager refuses a change to a frame above 20 (its number
// taken whole, without its sign) with the error routine's warning: the frame word, then the form with the frame and
// the scene (16: its number; 17: its name); its module the scene change's.)
bool Engine::sceneFrameRefused(uint32_t frame, uint16_t scene) {
    if (!has(Feature::programWarnings) || frame <= 20) return false;
    const std::string form = placedText("program-error", "frame_form");
    const std::string text = placedText("program-error", "frame_word") +
                             (has(Feature::sceneWarningsByNumber) ? fillFormList(form, {int64_t(int32_t(frame)), int64_t(scene)}, {})
                                                : fillFormList(form, {int64_t(int32_t(frame))}, {sceneFileName(scene)}));
    log("scene change to " + std::to_string(scene) + " at frame " + std::to_string(frame) + " refused");
    programWarning(text, placedText("program-error", "scene_change_module"));
    return true;
}

// (Games 16 and 17: a change to a scene whose file the archive lacks is refused by the scene
// loader with the error routine's warning (16: its words alone; 17: its form with the scene's name), its module the
// loader's, and the scene stays.)
bool Engine::sceneFileMissing(uint16_t scene) {
    if (!has(Feature::programWarnings)) return false;
    const std::string name = sceneFileName(scene);
    if (resources_.has(name)) return false;
    log("scene " + name + " is not in the archive: the change is refused");
    const std::string text = has(Feature::sceneWarningsByNumber) ? placedText("program-error", "scene_missing")
                                               : fillForm(placedText("program-error", "scene_missing"), {}, {name});
    programWarning(text, placedText("program-error", "scene_loader_module"));
    return true;
}

void Engine::loadScene() {
    // (Games 17 and 18: a side stream's scene changing is that stream's alone: what belongs to the screen or the main
    // scene (a fade, the words up, the replies, the inventory, a drag, the pictures held, the way back) is left alone.)
    const bool onParallelStream = streamsSideBySide() && streamIn_ != nullptr;
    // (Games 17 and 18: a change of scene always makes a new scene, the same scene included, so
    // the records are read afresh and the old scene's records go, deleting the collections they were made to; what a
    // record keeps between visits goes through the kept store.)
    // (Game 17: a change waiting on a sound goes with the scene it was asked in.)
    waitingChannel_ = -1;
    frameInventoryRun_.pointerTaken = false;  // (games 1 to 9: the load's input reset clears the pointer's
                                     // marks; see tickFrameInventory)
    pointerTravelLimitOff_ = false;  // (game 1: the scene data's set-up clears it)
    // (Games 3 to 15: likewise; games 7 to 15 set it again while a scene effect is under way. See filmPointerOff.)
    filmPointerOff_ = has(Feature::effectPointerMark) && effect_.phase != Effect::kNone;
    secondaryFilmUp_ = false;  // (games 1 to 9: likewise; see setSecondaryFilmUp)
    // (Game V01: every scene load takes the text box's words down, the frame showing there,
    // and gives its thumb the whole page to scroll; see blankFrameText.)
    if (boot_.frameTextBox.read) blankFrameText();
    const bool restoring = justRestored_;
    // (Game 15: the scene load that follows a saved game's load first clears every film the
    // films' manager holds; see LooseFilm.)
    if (has(Feature::looseFilms) && justRestored_) dropLooseFilms();
    if ((next_.scene != current_.scene || has(Feature::sameSceneReloads)) && !justRestored_) {
        for (const std::string& name : collectionsOfScene_) collections_.erase(name);
        collectionsOfScene_.clear();
    }
    const std::string name = sceneFileName(next_.scene);
#ifdef KROL_TEST_TOOLS
    testhooks::fallbackWhere() = name;
#endif
    loading_ = false;
    if (!onParallelStream) beginEffect();  // a fade the scene being left asked for
    // A scene entered in play is progress not yet saved; the scene a saved game opens on is not.
    if (justRestored_) justRestored_ = false;
    else if (!morePages_ && next_.scene != 0) unsaved_ = true;
    wonMarkAtSceneLoad();  // (games 1 to 15: the won line and the won flag, before the scene's records)
    std::vector<Chunk> chunks;
    std::vector<std::pair<std::string, std::string>> unopened;
    try {
        chunks = resources_.chunksWithIncludes(name, &unopened);
    } catch (const Error& ex) {
        log("scene " + name + " could not be loaded: " + ex.what());
        return;
    }
    // (Games 16 and 17: an include of the scene's file (or of a file it includes) that
    // cannot be opened gives the scene file's warning, always, its words with the include's name and then the name
    // of the file that names it, and is passed over.)
    if (has(Feature::programWarnings)) {
        for (const auto& [include, includer] : unopened) {
            programWarning(placedText("program-error", "include_open") + include + placedText("program-error", "include_in") + includer,
                           placedText("program-error", "include_module"));
        }
    }
    const Chunk* summary = findChunk(chunks, "TSUM");
    const bool ssum = !summary;
    if (!summary) summary = findChunk(chunks, "SSUM");
    if (!summary) {
        log("scene " + name + " has no summary this engine understands");
        return;
    }
    startListener3D(ssum ? &summary->data : nullptr);  // (games 3 to 15: the listener for the scene's 3-D sounds)
    // (Games 6 to 9: each scene load takes the view's two turning times from the scene
    // summary's words at 160 and 162 (the second, 77, also turns the edge pointers the other way; see pointerTurnLeft);
    // a terse summary (games 8 and 9) sets 400 and 66. The boot summary's byte before its own two times, when set, puts
    // those in their place; it is 0 in all four games. Games 14 and 15: the same, the scene
    // summary copied whole and its two words at 160 and 162 then taken over by the boot
    // summary's when its byte is set.)
    if (has(Feature::sceneTurnTimes) && !boot_.ownMoveTimes) {
        if (ssum && summary->data.size() >= 164) {
            boot_.slowMoveMs = uint32_t(std::max<int16_t>(int16_t(summary->data[160] | (summary->data[161] << 8)), 1));
            boot_.fastMoveWord = int16_t(summary->data[162] | (summary->data[163] << 8));
        } else if (!ssum) {
            boot_.slowMoveMs = 400;
            boot_.fastMoveWord = 66;
        }
    }
    In in(summary->data);
    sceneDescription_ = in.name(0x32);
    // (Games 1 and 2: the summary's wrap word at 104 (1 round, 2 stop at the ends, 0 no
    // turning) and step word at 112, which the edges and arrow keys turn the view by; see Engine::turnViewFrame.)
    if (has(Feature::sceneViewWrapWords) && !has(Feature::sceneSummaryWithPalettes) && summary->data.size() >= 114) {
        const auto word16 = [&](size_t at) { return int16_t(summary->data[at] | (summary->data[at + 1] << 8)); };
        viewWrap_ = word16(104);
        viewStep_ = word16(112);
        // (Game 1: V01's film window (see placeFilmWindow) from its own words: the drawing kind at
        // 62, the up-and-down step at 114 and the turning strips' widths at 116 and 118. Game 2 has no window.)
        if (filmWindow()) {
            filmWindow_.doubled = word16(62) == 1;
            filmWindow_.step = filmWindow_.doubled ? (word16(114) / 2) * 2 : word16(114);
            filmWindow_.sideStrip = word16(116);
            filmWindow_.upDownStrip = word16(118);
        }
    } else if (has(Feature::sceneSummaryWithPalettes) && summary->data.size() >= 154) {
        // (Game V01: the same two words at 138 and 146, kept and used as games 1's and 2's;
        // and its film window's words: the drawing kind at 62 (1 the film drawn doubled, 2 as it is), the up-and-down
        // step at 148 and the turning strips' widths at 150 and 152, see placeFilmWindow.)
        const auto word16 = [&](size_t at) { return int16_t(summary->data[at] | (summary->data[at + 1] << 8)); };
        viewWrap_ = word16(138);
        viewStep_ = word16(146);
        filmWindow_.doubled = word16(62) == 1;
        filmWindow_.step = filmWindow_.doubled ? (word16(148) / 2) * 2 : word16(148);
        filmWindow_.sideStrip = word16(150);
        filmWindow_.upDownStrip = word16(152);
        // (The words the pan of a sound anchored to a frame is worked out by, see Engine::anchorSoundPan: the film's
        // frame count at 140, the pan's step at 142 and the turn the frames make, in degrees, at 144.)
        panFrameCount_ = word16(140);
        panStep_ = word16(142);
        panDegrees_ = word16(144);
    } else if (has(Feature::sceneTurnStripWords) && summary->data.size() >= 160) {
        // (Games 3 to 5: the wrap word at 136 and the step word at 152, as games 1's and 2's; the turning strips'
        // widths at 156 (beside the view) and 158 (above and below), see Engine::turnWay.)
        const auto word16 = [&](size_t at) { return int16_t(summary->data[at] | (summary->data[at + 1] << 8)); };
        viewWrap_ = word16(136);
        viewStep_ = word16(152);
        filmWindow_.sideStrip = word16(156);
        filmWindow_.upDownStrip = word16(158);
    } else {
        viewWrap_ = viewStep_ = 1;
    }
    std::string video, soundName;
    uint16_t soundChannel = 0, soundVolume = 0;
    uint32_t soundLoops = 1;
    if (has(Feature::sceneSummaryWithPalettes) || has(Feature::sceneSummaryShortNames)) {
        // (Game V01's 159-byte summary: the film's name of 10 bytes at 50; four
        // words, the last two the first palette entry and the count of entries the scene's palette sets (at 64 and 66);
        // the scene's palette list, three names of 10 bytes at 68, which the palette index picks from; then the scene's
        // sound as game 1's 34-byte description at 98: name, channel, eight bytes, the loops (a dword), a word, the
        // volume. Games 1's and 2's 125-byte summary is the same without the palette's two words and list: the film at
        // 50, two words, the sound's description at 64, its channel four bytes later than V01's: see below.)
        video = in.name(10);
        in.skip(4);
        if (has(Feature::sceneSummaryWithPalettes)) {
            scenePalette_.first = in.u16();
            scenePalette_.count = in.u16();
            for (std::string& name : scenePalette_.names) name = in.name(10);
        }
        soundName = in.name(10);
        if (has(Feature::sceneSummaryWithPalettes)) {
            soundChannel = in.u16();
            in.skip(8);
        } else {
            // (Games 1 and 2: the scene's sound starts on the word four bytes on (0 in
            // every scene), not on the first word after the name, which the sound loader is handed and never reads;
            // between them the stream word, and after the channel the format byte, a pad and
            // a word kept and never used.)
            in.skip(4);
            soundChannel = in.u16();
            in.skip(4);
        }
        soundLoops = in.u32();
        in.skip(2);
        soundVolume = in.u16();
    } else {
    video = in.name();
    // (Games 3 to 5's "SSUM", games 4 and 5 by their loaders' size test: two words after the
    // video's name, the sound's name at 87, a word, the loop word at 122 (2 loops), the channel at 124, a dword, and
    // the volume words at 132 and 134, the first played.)
    if (ssum) in.skip(4);
    soundName = in.name();
    if (ssum) in.skip(2);
    const uint16_t ssumLoopWord = ssum ? in.u16() : 0;
    soundChannel = in.u16();
    soundLoops = ssum ? (in.skip(4), in.skip(2), ssumLoopWord == 2 ? 0u : 1u) : in.u32();
    soundVolume = in.u16();
    }
    // (Game 17: the summary holds two volume words and the second is the one played.)
    if (has(Feature::sceneSummaryTwoVolumes)) soundVolume = in.u16();
    sceneSoundName_ = soundName;
    // (Game V01: each scene load makes the palette index asked for next the current one and
    // puts the scene's part of the palette (its summary's first entry and count) from the list's palette of that index
    // into the palette in force, before the scene's art is loaded.)
    // (The load leaves the palette as it is when the change asked so, and asks for it again for every load after.)
    if (has(Feature::scenePalettes)) {
        paletteIndex_ = nextPaletteIndex_;
        if (appliesPalette_) applyScenePalette(paletteIndex_, scenePalette_.first, scenePalette_.count);
        appliesPalette_ = true;
        // (The scene's data cleared: no lightning, no secondary film's palette kept; then the storm's lightning set
        // for the new scene, see setStormForScene.)
        stormOn_ = false;
        secondaryFilmPalette_ = SecondaryFilmPalette{};
        setStormForScene();
    }

    const std::string videoKey = lowerAscii(video);
    // (Games 17 and 18: no scene with no art of its own; a stream's scene change tears the
    // old scene down with every one of its records, none handed over. Their word for a scene with no picture is
    // "NO_BG", any capitals, which with an empty name only leaves the background out.)
    const bool backgroundByVideoKey = has(Feature::noBackgroundWord);
    const bool noArt = videoKey == "no_art_scene" && !backgroundByVideoKey;
    const bool keepsPicture = noArt || videoKey == "popup_prep_scene";
    const bool noBackground = backgroundByVideoKey && (videoKey.empty() || videoKey == "no_bg");

    // (Games 17 and 18: the records going with the old scene are torn down first, and a fade
    // overlay torn down before its time sets its flag then. Not done for the scene a saved game replaces:
    // the load tears every stream down with its records before the saved parts are read, so the saved
    // flags overwrite what the tearing set and nothing of it lasts.)
    if (backgroundByVideoKey && !restoring) {
        for (const std::unique_ptr<Record>& r : records_) r->droppedWithScene(*this);
    }
    // (Games 17 and 18: each stream's scene has its own scene flags, swapped in with it while it runs.)
    // The scene's own flags are reset as it is entered: game V01 sets its flags 110 to 114 false (1) as the scene's
    // data is made anew; game 1 sets its flags 44 to 53, 63 to 73 and 75 to 84 false (1); game 2 sets its flags 0 to 30
    // false (1); the later engines clear their scene flags (sceneFlagFirst, sceneFlagCount) to 0.
    if (!has(Feature::sceneSummaryWithPalettes) || has(Feature::sceneSetsFlags110To114)) {
        // (The scene's own flags reset as it is entered are no change a record made: not reported to the tests.)
        const size_t reported = flagChanges_.size();
        const uint8_t clear = has(Feature::sceneSetsFlags44To84) || has(Feature::sceneSetsFlags0To30) || has(Feature::sceneSetsFlags110To114) ? 1 : 0;
        for (int16_t f : sceneOwnFlags()) setFlag(f, clear);
        flagChanges_.resize(std::min(reported, flagChanges_.size()));
    }
    // (Game 17: a scene beginning on any stream, the one played marked by a switch, writes
    // every character's "one played" flag, cleared, then the one played's set, through the new scene, and the mark
    // goes; see switchLookScenes.)
    if (has(Feature::playedFlagsAtScene) && playedMarkDue_) {
        playedMarkDue_ = false;
        setPlayedFlags(player_);
    }
    for (const auto& [label, value] : entryFlags_) setFlag(label, value);  // a test's doing; see setEntryFlags
    entryFlags_.clear();
    // A caption that is timed stays for its time across the change of scene: many places
    // (a lever that reloads its own scene, a remark followed at once by the next scene)
    // change scene while their words should still be read. Text that stays until something
    // takes it away (a conversation's) goes with the scene that showed it.
    if (captionLasting_ && !onParallelStream) {
        caption_.clear();
        captionLasting_ = false;
    }
    if (!onParallelStream) {
        choices_.clear();
        inventoryOpen_ = false;
        dragging_ = nullptr;
    }
    // What the scene's records did to the panels is undone, and they no longer answer the panels' actions.
    const std::vector<std::function<void()>> undos = std::move(sceneUndos_);
    sceneUndos_.clear();
    panelHandlers_.clear();
    for (const std::function<void()>& undo : undos) undo();
    // (Games 12 to 15: a scene with no art drops only
    // the records of types 10, 32, 57, 58, 71 and 129 to 131 (game 12 also 59, 60, 62 and 63), and 75, 76 and 81 only
    // while the cell phone's word is set (its scene is up, see phoneSceneUp_); every other record is kept and the new
    // scene's are added after them.)
    const bool dropListed = has(Feature::recordsDroppedWithScene);
    const auto keptOnNoArt = [&](const Record& r) {
        if (!dropListed) return r.survivesNoArtScene();
        switch (r.type) {
            case 10: case 32: case 57: case 58: case 71: case 129: case 130: case 131: return false;
            case 59: case 60: case 62: case 63: return !has(Feature::conversationRecordsKept);
            case 75: case 76: case 81: return !phoneSceneUp_;
            default: return true;
        }
    };
    // (Game 16: into a scene with no art every record is handed over but those of types 57,
    // 58, 71, 72 and 129 to 131, and 76 and 81 while the original's word for them is set; from a scene with no art back
    // to the scene it was entered from, that scene's own records come back; on any other change only the records of
    // type 43 are handed over. The word's one writer in game 16, at its reset, stores 0, so it is never set.
    // The scene then reads its own records, skipping any whose scene and index are already among
    // those handed over, which stand in for their own.)
    // (Game 16's figures: the frame a scene was entered at; a scene with no art keeps the
    // scene's before.)
    if (has(Feature::figuresByFrame) && !noArt) figuresFrame_ = next_.frame;
    if (has(Feature::recordsHandedOver) && !justRestored_) {
        const bool back = inNoArtScene_ && !noArt && next_.scene == noArtEnteredFrom_;
        const auto handed = [&](const Record& r) {
            if (noArt) {
                switch (r.type) {
                    case 57: case 58: case 71: case 72: case 129: case 130: case 131: return false;
                    default: return true;
                }
            }
            if (back) return r.fromScene == next_.scene;
            return r.type == 43;
        };
        records_.erase(std::remove_if(records_.begin(), records_.end(),
                                      [&](const std::unique_ptr<Record>& r) { return !handed(*r); }),
                       records_.end());
        if (noArt && !inNoArtScene_) noArtEnteredFrom_ = current_.scene;
        inNoArtScene_ = noArt;
        if (!noArt) noArtEnteredFrom_ = kNoScene;
    } else {
        if (has(Feature::recordsHandedOver)) {
            inNoArtScene_ = noArt;
            noArtEnteredFrom_ = kNoScene;
        }
        // (Game 15: a record going with the scene is torn down, which some records act on;
        // see Record::droppedWithScene. Not done for the scene a saved game replaces: the original tears them down,
        // then the saved flags overwrite what they set, so nothing of it lasts.)
        if (has(Feature::recordsTornDown) && !restoring) {
            for (const std::unique_ptr<Record>& r : records_) {
                if (!(noArt && keptOnNoArt(*r))) r->droppedWithScene(*this);
            }
        }
        records_.erase(std::remove_if(records_.begin(), records_.end(),
                                      [&](const std::unique_ptr<Record>& r) { return !(noArt && keptOnNoArt(*r)); }),
                       records_.end());
    }
    sceneNoArt_ = noArt;
    typesRun_.fill(false);
    previousRecordRan_ = false;
    randomFilmMarks_ = 0;  // (game 13: every scene load clears them)
    // The floor is free again unless the conversation holding it is still among the records.
    if (std::none_of(records_.begin(), records_.end(), [&](const std::unique_ptr<Record>& r) { return r.get() == talking_; })) {
        talking_ = nullptr;
    }

    const SceneChange previous = current_;
    // Scenes without artwork of their own are steps within a place, not places to go back to.
    if (!keepsPicture && previous.scene != kNoScene && previous.scene != next_.scene && !onParallelStream) previous_ = previous;
    current_ = next_;
    current_.rendering = -1;  // (the word was written as the change was asked for; the scene entered carries none)
    if (keepsPicture && previous.scene != kNoScene) current_.frame = previous.frame;
    sceneArt_ = video;
    log("scene " + std::to_string(current_.scene) + " \"" + sceneDescription_ + "\" art " + video);
    if (has(Feature::recordLists)) runLists();

    uint16_t index = 0;
    {
        // (Game 16: a record of this scene and index already handed over is skipped, the one
        // handed over standing for it.)
        std::set<uint32_t> handedOver;
        if (has(Feature::recordsHandedOver)) {
            for (const std::unique_ptr<Record>& r : records_) handedOver.insert((uint32_t(r->fromScene) << 16) | r->fromIndex);
        }
        for (const Chunk& chunk : chunks) {
            if (chunk.tag != "ACT") continue;
            if (handedOver.count((uint32_t(current_.scene) << 16) | index) != 0) {
                ++index;
                continue;
            }
            // (Games 12 to 15: the records held, those kept from the scenes before included, fill a table of 240; a
            // record that finds no room ends the game after the program's box, its words from the package.)
            if (has(Feature::recordTableOf240) && records_.size() >= 240) {
                std::string words = placedText("program-error", "too_many_records");
                if (const size_t at = words.find("%d"); at != std::string::npos) words.replace(at, 2, std::to_string(current_.scene));
                endProgramWithMessage(placedText("program-error", "general_failure") + words, placedText("conditions", "caption"));
                return;
            }
            if (std::unique_ptr<Record> record = loadRecord(chunk.data, *this, &chunk)) {
                record->fromScene = current_.scene;
                record->fromIndex = index;
                records_.push_back(std::move(record));
            }
            // (Games 3 to 15: a record whose conditions the original refuses ends the game as the scene
            // loads, after its message box; see loadRecord. The box's caption is the game's application title,
            // as the packager places it.)
            if (const std::string message = takeInvalidRecord(); !message.empty()) {
                endProgramWithMessage(message, placedText("conditions", "caption"));
                return;
            }
            ++index;
        }
        if (!pendingRecordStates_.empty()) {
            if (pendingRecordKeys_.size() == pendingRecordStates_.size()) {
                // (As the original does: each saved state goes to the record of the same scene and place in it,
                // wherever it now stands in the list, so records handed over from earlier scenes shift nothing.)
                for (const std::unique_ptr<Record>& r : records_) {
                    const uint32_t key = (uint32_t(r->fromScene) << 16) | r->fromIndex;
                    for (size_t i = 0; i < pendingRecordKeys_.size(); ++i) {
                        if (pendingRecordKeys_[i] == key && !pendingRecordStates_[i].empty()) {
                            r->restoreState(pendingRecordStates_[i]);
                            break;
                        }
                    }
                }
            } else {
                // (A game saved before the states were kept with their records' places: by place in the list.)
                for (size_t i = 0; i < records_.size() && i < pendingRecordStates_.size(); ++i) {
                    if (!pendingRecordStates_[i].empty()) records_[i]->restoreState(pendingRecordStates_[i]);
                }
            }
            pendingRecordStates_.clear();
            pendingRecordKeys_.clear();
        }
    }

    if (!held_.empty() && !onParallelStream) {
        const bool film = std::any_of(records_.begin(), records_.end(),
                                      [](const std::unique_ptr<Record>& r) { return !r->videoName().empty(); });
        // A scene with no picture of its own is a step within the place: what is held stays as it is.
        if (keepsPicture) {
        } else if (film) {
            heldUntilMs_ = totalTimeMs_ + kHeldPictureMs;
        } else {
            held_.clear();
        }
    }
    backgroundWay_ = 0;  // (games 16 to 18: each scene makes its background afresh, with no
                         // way; see stepBackgroundTurn)
    if (!keepsPicture && noBackground) {
        background_.reset();
        backgroundFrameShown_ = -1;
        backgroundFrame_ = Surface();
    } else if (!keepsPicture) {
        background_.reset();
        backgroundFrameShown_ = -1;
        backgroundFrame_ = Surface();
        try {
            background_ = resources_.video(video);
            if (!background_ && resources_.has(video)) backgroundFrame_ = *resources_.image(video);
            // (Games 16 and 17: a scene's film of the view's own size (the boot's view
            // rectangle, its stored corners subtracted) that carries an alpha plane gives the background loader's
            // warning with the film's name, always; the film is drawn all the same.)
            if (has(Feature::programWarnings) && background_ && background_->hasAlpha() &&
                int32_t(background_->width()) == boot_.viewport.width() - 1 &&
                int32_t(background_->height()) == boot_.viewport.height() - 1) {
                programWarning(fillForm(placedText("program-error", "background_alpha"), {}, {video}),
                               placedText("program-error", "background_module"));
            }
        } catch (const Error& ex) {
            log("scene art " + video + " could not be opened: " + ex.what());
        }
        if (!background_ && backgroundFrame_.pixels.empty()) {
            log("scene art " + video + " is not in the package");
            // (Game 15: a scene's picture that cannot be found ends the game, the scene's
            // records never run. Only scene 3806 names one, and play cannot reach it.)
            if (has(Feature::missingSceneArtFatal)) {
                endProgram("scene art " + video + " is not in the game");
                return;
            }
        }
        if (background_ && current_.frame >= background_->frameCount()) current_.frame = 0;
    }
    if (filmWindow()) placeFilmWindow(current_.verticalOffset);
    // (Game V01 and games 1 and 3 to 5: as the scene loads, a film of one frame clears the summary's
    // turning-strip word, so such a scene has no side or corner strips; see Engine::turnWay.)
    if (turnsByStrips() && background_ && background_->frameCount() == 1) filmWindow_.sideStrip = 0;

    // (Games 17 and 18, as the original's stream does on a change of the main scene: a scene of another part of the
    // world than the last runs the old part's leaving scene and the new part's coming scene; then the scene's sound
    // starts. Game 17: the part change looks at no sound and no continuing-sound mark, so a
    // change that keeps the sound changes the part too; the part's name is the scene's sound name, "NO SOUND" giving
    // none; its scene's sound is started as game 18's but for the two differences below, the volume the summary's
    // second word after the loops.)
    if (streamsSideBySide()) {
        const std::string code = lowerAscii(soundName) == "no sound" ? std::string() : lowerAscii(soundName);
        // (As the original's stream does as its scene changes: its children begun to go with its scene end.)
        if (!parallelStreams_.empty()) {
            const std::string own = streamIn_ ? streamIn_->name : std::string("MainStream");
            for (const auto& s : parallelStreams_) {
                if (!s->main && !s->ended && s->mode == 1 && lowerAscii(s->parent) == lowerAscii(own)) endParallelStream(s->name);
            }
        }
        if (!onParallelStream && (has(Feature::sceneSoundAlwaysPlays) || !current_.continueSound) && code != environment_) {
            if (!code.empty()) log("the scene's part is written " + soundName);
            changeEnvironment(code);
        }
        // The scene's sound, as the original starts it: nothing if its channel is still playing (whatever plays
        // there goes on); else a piece of the part's music picked by chance, or, for a code with no music, the
        // sound of that name; "silence" stops the channel.
        // (Game 17: the scene's start always plays its sound, with no continuing-sound test
        // (the busy channel does the keeping), and always on channel 0, whatever the summary gives.)
        const int channel = has(Feature::sceneSoundAlwaysPlays) ? 0 : int(soundChannel);
        if (has(Feature::sceneSoundAlwaysPlays) || !current_.continueSound) {
            // (As the original: a scene ending stops none of the sounds its records began; the game's own StopSound
            // records do that.)
            if (!code.empty() && !mixer_.playing(channel)) {
                const auto place = boot_.musicPlaces.find(code);
                const bool listed = place != boot_.musicPlaces.end() && !place->second.empty();
                const std::string name =
                    listed ? place->second[krol::UniformInt<size_t>(0, place->second.size() - 1)(random_)] : soundName;
                if (lowerAscii(name) == "silence") mixer_.stop(channel);
                else playSound(name, channel, soundLoops, soundVolume);
            }
        }
        // (V01: see restoredSceneTime_)
        sceneTimeMs_ = restoredSceneTime_ >= 0 ? uint32_t(restoredSceneTime_) : 0;
        restoredSceneTime_ = -1;
        ++sceneCounts_[current_.scene];
        return;
    }
    // A scene of a game with a music table names a part of the world: one of that part's pieces plays, picked
    // by chance, and goes on playing for as long as the scenes entered are of the same part.
    std::string toPlay = soundName;
    bool keeps = false;
    const auto place = boot_.musicPlaces.find(lowerAscii(soundName));
    if (place != boot_.musicPlaces.end()) {
        keeps = place->first == musicPlace_ && mixer_.playing(soundChannel);
        if (!current_.continueSound) {
            musicPlace_ = place->first;
            musicChannel_ = int(soundChannel);
            musicLoops_ = soundLoops;
            musicVolume_ = soundVolume;
        }
        toPlay = place->second.empty() ? std::string("NO SOUND")
                                       : place->second[krol::UniformInt<size_t>(0, place->second.size() - 1)(random_)];
    } else if (!current_.continueSound) {
        musicPlace_.clear();
    }
    // (Game 1: every scene load sets the map's day-or-night index anew, night being event
    // flags 40 and 95 both set, as the map's opening does; the stop below takes the channel by it.)
    if (has(Feature::overheadMap)) mapNight_ = flag(40, 2) && flag(95, 2);
    if (!current_.continueSound) {
        // (Game 16: a change of scene stops no sound; a scene's sounds play on to their own
        // end, channels 0 to 13 being stopped only as the menu opens and on a load.)
        // (Games 13 to 15: every scene entry with the word 0, a load's too, stops channels
        // 1 to 13, never 0, which plays on; game 12 stops 0 to 13. The menu's own sound, which these entries unload
        // as well, is on a screen channel here, stopped as the screen closes.)
        // (Games 1 and 2: the entry's stop takes channels 0 to 8, on a load as
        // on any change, and the ambient sound's channel unless the scene entered is 9 to 11, 666, 888, 1200, 1250 or
        // 1666. Game 1's ambient sound is the map's day or night sound, by the index the scene load has just set, and
        // only while the mark set as the map's sound starts is up; the stop clears it. Game
        // 2's stop has the same test, but the mark that the map's sound plays is only ever cleared in game 2, never
        // set, so it stops no further channel there.)
        const int firstStopped = has(Feature::sceneStopKeepsChannel0) ? 1 : 0;
        const int lastStopped = has(Feature::sceneStopsEightChannels) ? 8 : kSceneSoundChannels - 1;
        for (int c = firstStopped; c <= lastStopped && !has(Feature::sceneKeepsChannels); ++c) {
            if (!(keeps && c == int(soundChannel))) mixer_.stop(c);
        }
        const uint16_t entered = current_.scene;
        // (Game V01, in its stop of a scene's sounds: the map's sound plays on into the scenes 0 and
        // 15 to 27, its outdoor ones, and is stopped entering any other; its channel the map look's description's.)
        const bool ambientKept = has(Feature::bootSummaryWithPalette) ? (entered == 0 || (entered >= 15 && entered <= 27))
                                           : (entered >= 9 && entered <= 11) || entered == 666 || entered == 888 ||
                                                 entered == 1200 || entered == 1250 || entered == 1666;
        if (has(Feature::overheadMap) && mapSoundOn_ && !ambientKept && boot_.mapChunk.size() >= 494) {
            mapSoundOn_ = false;
            const size_t at = has(Feature::bootSummaryWithPalette) ? 84 + 32 * size_t(mapLook_) + 10 : 24 + (mapNight_ ? 32 : 0) + 10;
            const int ambient = int16_t(boot_.mapChunk[at] | (boot_.mapChunk[at + 1] << 8));
            if (ambient >= 0 && !(keeps && ambient == int(soundChannel))) mixer_.stop(ambient);
        }
        if (!keeps) playSound(toPlay, soundChannel, soundLoops, soundVolume);
    }
    // (Game V01: the scene load after a saved game's load keeps the scene's time as saved.)
    sceneTimeMs_ = restoredSceneTime_ >= 0 ? uint32_t(restoredSceneTime_) : 0;
    restoredSceneTime_ = -1;
    ++sceneCounts_[current_.scene];
}

void Engine::changeSceneVideo(const std::string& video) {
    std::unique_ptr<Video> film;
    Surface still;
    try {
        film = resources_.video(video);
        if (!film && resources_.has(video)) still = *resources_.image(video);
    } catch (const Error& ex) {
        log("scene art " + video + " could not be opened: " + ex.what());
        return;
    }
    if (!film && still.pixels.empty()) {
        log("scene art " + video + " is not in the package");
        return;
    }
    background_ = std::move(film);
    backgroundFrame_ = std::move(still);
    backgroundFrameShown_ = -1;
    sceneArt_ = video;
    current_.frame = 0;
    log("scene art changed to " + video);
}

void Engine::prepareSceneVideo(uint16_t scene) {
    if (scene == kNoScene) return;
    try {
        for (const Chunk& chunk : resources_.chunksWithIncludes("S" + std::to_string(scene))) {
            if (chunk.tag != "ACT") continue;
            const std::unique_ptr<Record> record = loadRecord(chunk.data, *this, &chunk);
            if (!record || record->wrongSize || record->videoName().empty()) continue;
            resources_.prepareVideo(record->videoName());
            return;
        }
    } catch (const Error&) {
        // The scene will say what is wrong with it when it is entered.
    }
}

// ── running the records ──────────────────────────────────────────────────

namespace {
// (Game 14) The record types that set the main-rendering word as they start: 53, 119, 133, 159 to 167, 169 to 182, 217
// and 238.
bool factoryMadeType(uint8_t type) {
    return type == 53 || type == 119 || type == 133 || (type >= 159 && type <= 167) || (type >= 169 && type <= 182) ||
           type == 217 || type == 238;
}

// The record types that set the main-rendering word to 1 as they start (their first state), by game. Game 14: the
// types above. Games 10 to 12: the types whose run writes 1 outright at its start (the overlays, sounds, films, event
// places, the "on" record, the puzzles and others); not the conversations (57 to 63, which set it as their line begins:
// see Conversation) nor the records that write it from a word of their own at their end (46, 102, 111, 125, 150, 154,
// 155, 157 to 161; 149 in game 12).
bool startsMainRendering(RenderingStartTypes types, bool type108, bool ownTypes, uint8_t type) {
    if (types == RenderingStartTypes::factoryMadeTypes) return factoryMadeType(type);
    // (Games 1 and 2: the scene changes with places (10, 11, 13, 14) and the map's (61, 62), the films (53) and
    // overlays (54; 55 in game 1), the event places (106), the show-item (122), the sound with places (153) and every
    // puzzle (108, 114 to 118, 200 to 205) write 1 as they start. Games 3 to 9: the same and the later scene changes
    // (13 to 24), the hotspot flag records (98, 99), the table-index value (67, games 6 to 9), the order-items lock
    // (119), the clock (170) and every puzzle from 200 up; 108 in games 3 to 6 only (games 7 to 9's 108 writes none).
    // The secondary films (51, 52) write it each time they draw (see SecondaryVideo), the conversations at their line
    // (see BranchingConversation).)
    if (types == RenderingStartTypes::placedChangeTypes) {
        return type == 10 || type == 11 || type == 13 || type == 14 || type == 53 || type == 54 || type == 55 ||
               type == 61 || type == 62 || type == 106 || type == 108 || (type >= 114 && type <= 118) || type == 122 ||
               type == 153 || (type >= 200 && type <= 205);
    }
    if (types == RenderingStartTypes::hotspotFlagTypes) {
        return type == 10 || type == 11 || (type >= 13 && type <= 24) || type == 53 || type == 54 || type == 61 ||
               type == 62 || type == 67 || type == 98 || type == 99 || type == 106 || (type == 108 && type108) ||
               (type >= 114 && type <= 119) || type == 122 || type == 153 || type == 170 || type >= 200;
    }
    if (types != RenderingStartTypes::runnerStateTypes) return false;
    if ((type >= 11 && type <= 20) || (type >= 22 && type <= 27) || type == 31 || type == 45 ||
        (type >= 51 && type <= 54) || type == 98 || type == 99 || type == 103 || (type >= 114 && type <= 118) ||
        type == 153 || (type >= 200 && type <= 205) || (type >= 207 && type <= 216) || type == 218 || type == 219 ||
        type == 220 || (type >= 222 && type <= 226) || (type >= 228 && type <= 233) || type == 235 || type == 237 ||
        type == 239 || (type >= 241 && type <= 246)) {
        return true;
    }
    if (ownTypes) return type == 94 || type == 132 || type == 140;
    return type == 106 || type == 119 || type == 122 || type == 170 || type == 217 || type == 221 || type == 234 ||
           type == 238;
}
}  // namespace

// The flags a scene has of its own, reset as it is entered (see changeScene): game V01's 110 to 114, game 1's 44 to 53,
// 63 to 73 and 75 to 84, game 2's 0 to 30, the later engines' sceneFlagCount from sceneFlagFirst (as 1000 and on).
std::vector<int16_t> Engine::sceneOwnFlags() const {
    std::vector<int16_t> out;
    if (has(Feature::sceneSetsFlags110To114)) {
        for (int16_t f = 110; f <= 114; ++f) out.push_back(f);
        return out;
    }
    if (has(Feature::sceneSummaryWithPalettes)) return out;
    if (has(Feature::sceneSetsFlags44To84)) {
        for (int16_t f = 44; f <= 84; ++f) {
            if (f <= 53 || (f >= 63 && f != 74)) out.push_back(f);
        }
    } else if (has(Feature::sceneSetsFlags0To30)) {
        for (int16_t f = 0; f <= 30; ++f) out.push_back(f);
    } else {
        for (int16_t i = 0; i < sceneFlagCount(); ++i) out.push_back(int16_t(1000 + sceneFlagFirst() + i));
    }
    return out;
}

void Engine::runRecords() {
    runRecordList(records_);
}

void Engine::swapSceneFlags(std::vector<uint8_t>& kept) {
    for (size_t i = 0; i < kept.size(); ++i) {
        const size_t at = size_t(sceneFlagFirst()) + i;
        if (at < flags_.size()) std::swap(flags_[at], kept[i]);
    }
}

// (Games 16 and 17: a record's own data is read the first frame its conditions hold, and
// the reader's data checks and then the loader's size check give the error routine's warnings then, in that order.
// A record whose reading did not take its own data exactly is marked dropped: game 17 runs it no more, that frame
// included; game 16 goes on to run it in that frame, and never again.) True if the record must not run.
bool Engine::firstRunRefused(Record& r) {
    if (r.sizeDropped) return true;
    if (r.readWarnings.empty() && !r.wrongSize) return false;
    const std::vector<ReadWarning> warnings = std::move(r.readWarnings);
    r.readWarnings.clear();
    for (const ReadWarning& w : warnings) {
        // (A text that starts with the mark 1 is a rectangle's six numbers, put in the original's form of one.)
        std::vector<std::string> texts = w.texts;
        for (std::string& t : texts) {
            if (t.empty() || t[0] != '\x01') continue;
            std::vector<int64_t> numbers;
            for (size_t at = 1; at <= t.size();) {
                const size_t end = std::min(t.find(',', at), t.size());
                numbers.push_back(int64_t(std::stoll(t.substr(at, end - at))));
                at = end + 1;
            }
            t = fillFormList(placedText("program-error", "rect"), numbers, {});
        }
        const std::string error = !w.text.empty() ? w.text
                                  : w.form.empty() ? std::string()
                                                   : fillFormList(placedText("program-error", w.form), w.numbers, texts);
        const std::string module = w.module.empty() ? std::string() : placedText("program-error", w.module);
        // (A fatal error of the reader ends the game there, as the original's error routine does.)
        if (w.fatal) {
            endProgram("record " + r.description + ": " + (error.empty() ? w.form : error), error, module);
            r.readWarnings.clear();
            r.wrongSize = false;
            r.sizeDropped = true;
            return true;
        }
        programWarning(error, module);
    }
    if (!r.wrongSize) return false;
    r.wrongSize = false;
    r.sizeDropped = true;
    // (Game 16: kept for a later run that reads the data again; see runRecordList.)
    if (has(Feature::recordWarningsReread)) r.rereadWarnings = warnings;
    return has(Feature::wrongSizeRecordStops);
}

void Engine::runRecordList(std::vector<std::unique_ptr<Record>>& list) {
    const bool wasRunning = runningRecords_;
    runningRecords_ = true;
    struct PutBack {
        bool& flag;
        bool to;
        ~PutBack() { flag = to; }
    } putBack{runningRecords_, wasRunning};
    for (size_t i = 0; i < list.size(); ++i) {
        Record& r = *list[i];
        // (Games 16 to 18: a record set to run again whose kind
        // cannot (see Record::finish) gets the record runner's warning (its words and module from the package) and is
        // done.)
        if (r.refusedAgain) {
            r.refusedAgain = false;
            programWarning(fillForm(placedText("program-error", "multi_exec"), {}, {r.description}),
                           placedText("program-error", "ar_record_module"));
        }
        if (r.done) continue;
        // (Games 16 to 18: a record of run kind 3 that has run waits before its next run a time drawn from
        // its range, at least the first number and less than the second (none when the second is 0 or the two are
        // equal), counted from the end of its run; its conditions are tested meanwhile but it does not run. The wait is
        // the first number plus the C library's rand() (see cRand) modulo the difference, unsigned, as the games
        // reckon it. Like the original, a saved game keeps no record's wait: a load enters the scene afresh.)
        if (r.waitAgain) {
            r.waitAgain = false;
            const uint32_t span = r.againToMs - r.againFromMs;
            r.againAtMs = totalTimeMs_ + r.againFromMs + uint32_t(cRand()) % span;
        }
        evaluate(r, *this, false);
        r.active = previousRecordRan_ = r.dependencies.satisfied;
        // (Game 14: the record runner puts a record of run kind 2 whose conditions do
        // not hold back to its first state, so it starts afresh the next time they hold.)
        if (has(Feature::repeatingRecordRestarts) && !r.active && r.execType == Record::kRepeating) r.state = Record::State::Begin;
        if (r.active && r.againAtMs != 0 && totalTimeMs_ < r.againAtMs) {
            r.active = previousRecordRan_ = false;
            r.hasHotspot = false;
            continue;
        }
        if (r.againAtMs != 0 && totalTimeMs_ >= r.againAtMs) r.againAtMs = 0;
        // (Games 16 and 17: the first frame its conditions hold, the record's reading gives its warnings; see
        // firstRunRefused.)
        if (r.active && firstRunRefused(r)) {
            r.done = true;
            r.hasHotspot = false;
            continue;
        }
        if (r.active) {
            typesRun_[r.type] = true;
            ran_.insert((uint32_t(r.fromScene) << 16) | r.fromIndex);
            running_ = (uint32_t(r.fromScene) << 16) | r.fromIndex;
            ++drawGroup_;
            inPuzzleRecord_ = has(Feature::puzzleLayer) && r.puzzle;
            // (Game 14: every record of the types factoryMadeType names sets the main-rendering word to 1 as it starts:
            // its run from its first state, which it is in from the scene's load and again after the runner puts it
            // back there (above).)
            // (Games 10 to 12: the types of startsMainRendering the same.)
            // (Games 1 to 9 the same: see startsMainRendering; not game V01.)
            if (r.state == Record::State::Begin && !has(Feature::sceneSummaryWithPalettes) &&
                startsMainRendering(form<RenderingStartTypes>(Layout::renderingStartTypes), has(Feature::renderingType108), has(Feature::renderingTypesOwn), r.type)) {
                mainRendering_ = true;
            }
            if (has(Feature::missingArtStopsRecord)) {
                // (game 16 names pictures it was shipped without: such a record stops by itself,
                // as the original draws nothing for it, and the game goes on.)
                try {
                    r.execute(*this);
                } catch (const Error& ex) {
                    log("record " + std::to_string(r.fromIndex) + " of scene " + std::to_string(r.fromScene) + " stopped: " + ex.what());
                    r.done = true;
                    r.hasHotspot = false;
                }
            } else {
                r.execute(*this);
            }
            // (Game 16: a record whose reading did not take its own data exactly runs in the frame it was read,
            // start and run as any record of the scene, and never again; see firstRunRefused. But one whose kind runs
            // again and that ended its run in that frame (finish) is not refused: at each later run its data is read
            // again, giving its warnings again, and it runs so once more.)
            if (r.sizeDropped && has(Feature::recordWarningsReread) && r.repeats && r.runsAgain && !r.done && !r.active) {
                r.sizeDropped = false;
                r.wrongSize = true;
                r.readWarnings = r.rereadWarnings;
            } else if (r.sizeDropped) {
                r.done = true;
                r.hasHotspot = false;
            }
            inPuzzleRecord_ = false;
            ++drawGroup_;
            running_ = kNoRecord;
        } else {
            r.hasHotspot = false;
        }
        // (The scene is changing. Up to game 15 the rest belong to the old one and wait. Games 16 to 18, as
        // their originals, run every record of the list each frame; the first change asked for is the one made, as
        // changeScene keeps it. No later game runs on this engine. Game 2 runs the rest of the list too, a change
        // asked later replacing the waiting one: see changeScene.)
        if (loading_ && !has(Feature::everyRecordEachFrame) && !has(Feature::recordsRunPastChange)) return;
    }
}

}  // namespace krol::game
