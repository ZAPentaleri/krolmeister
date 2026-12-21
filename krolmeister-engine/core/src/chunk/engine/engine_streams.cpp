// Part of the Krolmeister Project (2019-2026).
// Game 17's and 18's scene streams, side by side, as the originals run them (game 17's stream manager is game
// 18's): every stream has a scene of its own, run each frame in the list's order, drawn at its depth, and offered
// clicks in the same order (see engine.h, ParallelStream).
#include "../engine.h"
#include "engine_internal.h"
#include "../records/records.h"

#include <algorithm>
#include <cstring>

namespace krol::game {

namespace {
bool sameName(const std::string& a, const std::string& b) { return lowerAscii(a) == lowerAscii(b); }
}  // namespace

// The working scene and a stream's kept one change places: run twice, all is as before.
void Engine::swapInStream(ParallelStream& s) {
    std::swap(current_, s.current);
    std::swap(next_, s.next);
    std::swap(loading_, s.loading);
    std::swap(records_, s.records);
    std::swap(typesRun_, s.typesRun);
    std::swap(previousRecordRan_, s.previousRecordRan);
    std::swap(background_, s.background);
    std::swap(backgroundFrame_, s.backgroundFrame);
    std::swap(backgroundFrameShown_, s.backgroundFrameShown);
    std::swap(workingArt_, s.art);
    std::swap(sceneDescription_, s.description);
    std::swap(sceneArt_, s.artName);
    std::swap(sceneTimeMs_, s.sceneTimeMs);
    if (s.sceneFlags.size() != size_t(sceneFlagCount())) s.sceneFlags.assign(size_t(sceneFlagCount()), 0);
    swapSceneFlags(s.sceneFlags);
    std::swap(collectionsOfScene_, s.collectionsOfScene);
    std::swap(sceneUndos_, s.sceneUndos);
    std::swap(panelHandlers_, s.panelHandlers);
    std::swap(talking_, s.talking);
    std::swap(waitingChange_, s.waiting);
    std::swap(waitingChannel_, s.waitingChannel);
}

Engine::ParallelStream* Engine::parallelStream(const std::string& name) {
    for (const auto& s : parallelStreams_) {
        if (!s->ended && sameName(s->name, name)) return s.get();
    }
    return nullptr;
}

uint16_t Engine::streamScene(const std::string& name) {
    ParallelStream* s = lowerAscii(name) == "mainstream" ? mainStreamEntry() : parallelStream(name);
    if (!s) return kNoScene;
    // (The main stream's state is the engine's own, but for while a side stream runs, when it sits in that stream's
    // object; a side stream's is its own object's, but for while it runs.)
    if (s->main) return streamIn_ && !streamIn_->main ? streamIn_->current.scene : current_.scene;
    return s == streamIn_ ? current_.scene : s->current.scene;
}

Engine::ParallelStream* Engine::mainStreamEntry() {
    for (const auto& s : parallelStreams_) {
        if (s->main) return s.get();
    }
    return nullptr;
}

// A new game, or a game put back: the main stream alone.
void Engine::resetParallelStreams() {
    parallelStreams_.clear();
    auto main = std::make_unique<ParallelStream>();
    main->name = "MainStream";
    main->main = true;
    parallelStreams_.push_back(std::move(main));
    streamIn_ = nullptr;
    drawDepth_ = 0;
}

// (As the original begins a stream: one of the name running already is left as it is; a new one goes at the head
// of the list (or its end), keeps clicks from those after it if its settings say so, lies at its caller's depth
// and the settings' further depth, is its caller's child, and loads its scene at once.)
void Engine::beginParallelStream(const std::string& stream, const std::string& scene, uint32_t frame, const std::array<uint8_t, 8>& settings,
                           bool ofCaller) {
    if (parallelStreams_.empty()) resetParallelStreams();
    if (parallelStream(stream)) return;
    auto s = std::make_unique<ParallelStream>();
    s->name = stream;
    s->mode = settings[0];
    s->blocks = settings[1] != 0;
    s->reloadsParent = settings[3] != 0;
    const bool front = settings[2] != 0;
    int32_t offset = 0;
    std::memcpy(&offset, &settings[4], sizeof offset);
    // (A part's scenes are begun with no caller: no parent, and no depth but their own.)
    ParallelStream* caller = !ofCaller ? nullptr : streamIn_ ? streamIn_ : mainStreamEntry();
    s->parent = caller ? caller->name : std::string();
    s->depth = (caller ? caller->depth : 0) + offset;
    s->next.scene = sceneNumberFor(scene);
    s->next.frame = uint16_t(frame);
    s->loading = true;
    ParallelStream* made = s.get();
    if (front) parallelStreams_.insert(parallelStreams_.begin(), std::move(s));
    else parallelStreams_.push_back(std::move(s));
    log("stream " + stream + " begun with scene " + scene + " at depth " + std::to_string(made->depth) + (made->blocks ? " (keeping clicks from those after it)" : ""));
    // (Its first step loads its scene, within the begin.)
    ParallelStream* was = streamIn_;
    const int32_t wasDepth = drawDepth_;
    swapInStream(*made);
    streamIn_ = made;
    drawDepth_ = made->depth;
    // (Game 17: its step refuses the scene as any kept change; a stream left with no scene and
    // no change ends.)
    refuseKeptChange();
    if (has(Feature::streamEndsWithNoScene) && !loading_ && current_.scene == kNoScene) made->ended = true;
    for (int hops = 0; loading_ && hops < 32; ++hops) loadScene();
    swapInStream(*made);
    streamIn_ = was;
    drawDepth_ = wasDepth;
}

// (No stream named: the stream the record runs on. The main stream cannot be ended.)
void Engine::endParallelStream(const std::string& stream) {
    ParallelStream* s = stream.empty() ? (streamIn_ ? streamIn_ : mainStreamEntry()) : parallelStream(stream);
    if (!s) {
        if (!stream.empty()) log("stream " + stream + " ended, which is not running");
        return;
    }
    if (s->main) {
        log("the main stream cannot be ended");
        return;
    }
    s->ended = true;
    log("stream ended: " + s->name);
}

// The streams that have ended go: their scenes are left as any scene is.
void Engine::dropEndedStreams() {
    for (size_t i = 0; i < parallelStreams_.size();) {
        ParallelStream& s = *parallelStreams_[i];
        if (!s.ended || &s == streamIn_) {
            ++i;
            continue;
        }
        swapInStream(s);
        const std::vector<std::function<void()>> undos = std::move(sceneUndos_);
        sceneUndos_.clear();
        for (const std::function<void()>& undo : undos) undo();
        for (const std::string& name : collectionsOfScene_) collections_.erase(name);
        collectionsOfScene_.clear();
        for (const std::unique_ptr<Record>& r : records_) r->droppedWithScene(*this);
        records_.clear();
        swapInStream(s);
        const std::string name = s.name;
        // (A stream begun with its settings' fourth byte set, as it goes, asks its parent stream to enter the scene
        // it stands in again, at its frame: a new copy of the scene with its own flags cleared, as any change asked
        // for it, kept only if none waits.)
        if (s.reloadsParent && !s.parent.empty()) {
            if (ParallelStream* parent = lowerAscii(s.parent) == "mainstream" ? mainStreamEntry() : parallelStream(s.parent)) {
                const SceneChange& at = parent->main ? current_ : parent->current;
                SceneChange again;
                again.scene = at.scene;
                again.frame = at.frame;
                changeSceneOn(parent->name, again);
            }
        }
        parallelStreams_.erase(parallelStreams_.begin() + long(i));
        itemStreamEnded(name);
    }
}

// A change another stream's record asked for this one, made now; the tests are told which record asked it.
void Engine::takeAskedChange(ParallelStream& s) {
    const size_t noted = sceneChangers_.size();
    changeScene(*s.asked);
    if (sceneChangers_.size() > noted && sceneChangers_.back() == kNoRecord) sceneChangers_.back() = s.askedBy;
    s.asked.reset();
}

// (Game 17, in its stream step: the current scene's records run first; then a change waiting on a sound whose
// channel is now silent is taken, the stream switches, and the scene now current is stepped in the same frame, its
// records running before the frame is drawn. The original makes the new scene already as the change is
// handed over, and a scene that cannot be made drops the change (here refuseKeptChange, at the stream's first step);
// while the sound plays, that early making only tests the records' conditions and loads what they need, none of their
// work begun, so making it at the switch shows the same.)
void Engine::switchAfterSound() {
    const bool before = loading_;
    takeWaitingChange();
    if (before || !loading_) return;
    loadScene();
    if (!loading_) runRecords();
}

// Every stream's scene in the list's order: a change asked for it by another stream first, then its scene changes,
// then its records; a side stream's scene art is drawn at its depth.
void Engine::runParallelStreams(uint32_t deltaMs) {
    if (parallelStreams_.empty()) resetParallelStreams();
    std::vector<ParallelStream*> order;
    for (const auto& s : parallelStreams_) order.push_back(s.get());
    for (ParallelStream* s : order) {
        if (s->ended) continue;
        if (s->main) {
            drawDepth_ = s->depth;
            if (s->asked) {
                takeAskedChange(*s);
            }
            // (As the original's stream step: the scene it stands in is run first, even with a change waiting from
            // outside the step (a click's, another stream's); any change its records ask then is dropped, the first
            // asked being kept.)
            if (loading_ && current_.scene != kNoScene) runRecords();
            refuseKeptChange();  // (game 17: the step's refusals of the change kept)
            for (int hops = 0; loading_ && hops < 32; ++hops) {
                loadScene();
                if (!loading_) runRecords();
                refuseKeptChange();
            }
            if (!loading_) runRecords();
            refuseKeptChange();
            switchAfterSound();  // (game 17: a change waiting on a sound, made once it is silent)
            drawDepth_ = 0;
            continue;
        }
        swapInStream(*s);
        streamIn_ = s;
        drawDepth_ = s->depth;
        sceneTimeMs_ += deltaMs;
        if (s->asked) {
            takeAskedChange(*s);
        }
        if (loading_ && current_.scene != kNoScene) runRecords();
        refuseKeptChange();
        for (int hops = 0; loading_ && hops < 32; ++hops) {
            loadScene();
            if (!loading_) runRecords();
            refuseKeptChange();
        }
        if (!loading_) runRecords();
        refuseKeptChange();
        switchAfterSound();
        // (Its scene's art, as a thing drawn at the stream's depth.)
        if (background_ && backgroundFrameShown_ != current_.frame) {
            try {
                backgroundFrame_ = toSurface(background_->frame(current_.frame), false);
                workingArt_.reset();
            } catch (const Error& ex) {
                log(std::string("scene art frame could not be decoded: ") + ex.what());
            }
            backgroundFrameShown_ = current_.frame;
        }
        if (!backgroundFrame_.pixels.empty()) {
            if (!workingArt_) workingArt_ = std::make_shared<const Surface>(backgroundFrame_);
            draw({0, workingArt_, workingArt_->bounds(), 0, 0});
        }
        swapInStream(*s);
        streamIn_ = nullptr;
        drawDepth_ = 0;
    }
    dropEndedStreams();
}

// (Game 17: a stream's next scene is made as a change is handed over and kept until the
// stream takes it over; the pointer routine asks whether any stream holds one.) Here: a change asked and not yet
// loaded, one waiting on a sound, or one asked for a stream by another stream's record.
bool Engine::changePending() const {
    if (loading_ || waitingChannel_ >= 0) return true;
    for (const auto& s : parallelStreams_) {
        if (s->ended) continue;
        if (s->asked) return true;
        if (!s->main && (s->loading || s->waitingChannel >= 0)) return true;
    }
    return false;
}

}  // namespace krol::game
