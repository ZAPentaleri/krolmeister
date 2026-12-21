// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── scene changes ───────────────────────────────────────────────────────

// Goes to another scene as soon as it runs.
class SceneChangeRecord : public Record {
public:
    void read(In& in) override { change_ = readSceneChange(in); }
    void execute(Engine& e) override {
        e.changeScene(change_);
        done = true;
    }

protected:
    SceneChange change_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// (Game 17) Begins a stream: a scene, by number ("s3319") or by name, on a stream named. Then eight bytes of the
// stream's settings (a byte, three yes-or-nos and a number), handed to the stream (Engine::beginStream; see
// below).
class BeginStream : public Record {
public:
    void read(In& in) override {
        scene_ = in.name();
        frame_ = in.u32();
        stream_ = in.name();
        for (uint8_t& b : settings_) b = in.u8();
    }
    void execute(Engine& e) override {
        // (The second of the settings' bytes keeps clicks from the streams under this one, as the game takes them;
        // game 18 takes them all.)
        e.beginStream(stream_, scene_, frame_, settings_);
        done = true;
    }

private:
    std::string scene_, stream_;
    uint32_t frame_ = 0;
    std::array<uint8_t, 8> settings_{};
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void facts(std::vector<Fact>& out) const override;
    std::vector<std::pair<std::string, std::string>> namedScenes() const override;
#endif
};

// (Game 17) Ends a stream; none named, the one the scene runs on.
class EndStream : public Record {
public:
    void read(In& in) override { stream_ = in.name(); }
    void execute(Engine& e) override {
        e.endStream(stream_);
        done = true;
    }

private:
    std::string stream_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// (Games 17 and 18) Sets a flag when the named stream's scene next changes ("MainStream" in every one of game 17's).
class WatchStream : public Record {
public:
    void read(In& in) override {
        stream_ = in.name();
        flag_.label = in.s16();
        flag_.value = in.u8();
    }
    void execute(Engine& e) override {
        if (e.streamsSideBySide()) {
            // (Games 17 and 18: each frame the watched stream's scene is looked at; the first
            // seen is kept, and once it is another the flag is set, in the scenes' flags of the watching record's own
            // stream, and the record is done, whatever other streams run. Game 17's watches sit on the parts' sound
            // streams, watching the main stream.)
            const uint16_t now = e.streamScene(stream_);
            if (!seen_) {
                seen_ = true;
                first_ = now;
                return;
            }
            if (now != first_) {
                e.setFlag(flag_);
                done = true;
            }
            return;
        }
        e.watchMainStream(flag_.label, flag_.value);
        done = true;
    }

private:
    std::string stream_;
    Flag flag_;
    bool seen_ = false;
    uint16_t first_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// A place that leads to another scene when clicked. Its forms, by how the record lays it out:
// - kTerse: the pointer shape, the scene, its frame and whether the sound carries over (words), then one place, live
//   on the view's frame 0;
// - kSameView: a kind word (the place's pointer when 14 to 25), the scene, then one place, live on every frame; the
//   view direction and the sound carry over. The kind names one of the one-frame types, whose pointer the place
//   shows when the package's `record_pointers` gives one;
// - kOneFrame: a whole scene change, the frame the place is on and its rectangle; the place is live only while the
//   view shows that frame, its pointer the record type's (`record_pointers`);
// - kTerseFrames, kFrames: kTerse's change or a whole one, then places by frame.
class PlaceSceneChange : public SceneChangeRecord {
public:
    enum Form : uint8_t { kTerse, kSameView, kOneFrame, kTerseFrames, kFrames };
    explicit PlaceSceneChange(Form form) : form_(form) {}
    void read(In& in) override {
        if (form_ == kSameView) {
            const uint16_t kind = in.u16();
            cursor = kind >= 14 && kind <= 25 ? kind : uint16_t(kCursorHotspot);
            change_.scene = in.u16();
            change_.continueSound = true;
            frame_ = -1;
        } else if (form_ == kTerse || form_ == kTerseFrames) {
            cursor = in.u16();
            change_.scene = in.u16();
            change_.frame = in.u16();
            change_.continueSound = in.u16() != 0;
        } else {
            change_ = readSceneChange(in);
        }
        if (form_ == kOneFrame) {
            Hotspot h;
            h.frame = in.u16();
            h.area = in.rect();
            hotspots_.push_back(h);
        } else if (form_ == kTerseFrames || form_ == kFrames) {
            hotspots_ = readHotspots(in);
        } else {
            hotspot = in.rect();
        }
    }
    void readWith(In& in, Engine& e) override {
        const size_t at = in.pos();
        read(in);
        if (form_ != kSameView) return;
        In kindIn(in);
        kindIn.seek(at);
        if (const int32_t pointer = e.recordPointer(uint8_t(kindIn.u16())); pointer >= 0) cursor = uint16_t(pointer);
    }
    bool clickable() const override { return true; }
    void execute(Engine& e) override {
        if (state == State::Trigger) {
            SceneChangeRecord::execute(e);
            return;
        }
        state = State::Run;
        if (form_ == kOneFrame) {
            hasHotspot = e.currentScene().frame == hotspots_[0].frame;
            hotspot = hotspots_[0].area;
        } else if (form_ == kTerseFrames || form_ == kFrames) {
            pickHotspot(*this, hotspots_, e);
        } else {
            hasHotspot = frame_ < 0 || frame_ == e.currentScene().frame;
        }
    }

private:
    Form form_;
    int32_t frame_ = 0;  // -1: on every frame
    std::vector<Hotspot> hotspots_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void places(std::vector<Place>& out) const override;
#endif
};

// A place that leads to one of two scenes by whether a condition holds: kind 1, an event flag has the value; kind 2,
// an item's state is the value; kind 3, the item in hand is the value. Its forms, by how the record lays it out:
// - kScenes: two whole scene changes, the condition (a kind byte, a word, a value byte), then places by frame. An
//   item's state is 2 while the item is in the inventory box, 1 otherwise (taken into the hand it leaves the box);
//   any other kind ends the game;
// - kOutcomes: two outcomes (scene, frame, vertical offset, sound word, flag and value, then where the listener
//   faces: 23 bytes each), the condition and the places. An item's state is 1 in the inventory, 0 out of it, so a
//   value of 2 or more never holds; any other kind ends the game; a scene of 9999 changes nothing; the outcome's flag
//   is set after the change;
// - kWays: the pointer shape, then two ways laid out as kOutcomes' but whose sound word says only whether the sound
//   carries over, the condition and the places. Kind 2 holds when the item is had and the value is not 0, or is not
//   had and the value is 0; any other kind does not hold; the way's flag is set before the change.
class ConditionSceneChange : public Record {
public:
    enum Form : uint8_t { kScenes, kOutcomes, kWays };
    explicit ConditionSceneChange(Form form) : form_(form) {}
    void read(In& in) override {
        if (form_ == kWays) cursor = in.u16();
        for (Way& way : ways_) {
            if (form_ == kScenes) {
                way.change = readSceneChange(in);
                continue;
            }
            way.change.scene = in.u16();
            way.change.frame = in.u16();
            way.change.verticalOffset = in.u16();
            const uint16_t sound = in.u16();
            if (form_ == kOutcomes) way.change.soundWord = sound;
            way.change.continueSound = sound != 0;
            way.flag.label = in.s16();
            way.flag.value = in.u8();
            in.skip(12);  // where the listener faces, for sounds placed around them
        }
        kind_ = in.u8();
        what_ = in.s16();
        value_ = in.u8();
        hotspots_ = readHotspots(in);
    }
    bool clickable() const override { return true; }
    void execute(Engine& e) override {
        if (state != State::Trigger) {
            state = State::Run;
            pickHotspot(*this, hotspots_, e);
            return;
        }
        bool holds = false;
        if (kind_ == 1) {
            holds = e.flag(what_, value_);
        } else if (kind_ == 2) {
            const bool had = e.hasItem(what_);
            holds = form_ == kWays ? had == (value_ != 0) : (had ? 1 : 0) + (form_ == kScenes ? 1 : 0) == value_;
        } else if (kind_ == 3) {
            holds = e.heldItem() == int16_t(value_);
        } else if (form_ == kScenes) {
            e.endProgram("unrecognized test kind " + std::to_string(kind_));
            return;
        } else if (form_ == kOutcomes) {
            e.endProgram("scene change record with a condition of an unknown kind " + std::to_string(kind_));
        } else if (kind_ != 1 && kind_ != 2) {
            KROL_FALLBACK("chunk.scene.ways_kind", std::to_string(kind_));
        }
        const Way& way = ways_[holds ? 0 : 1];
        if (form_ == kWays) e.setFlag(way.flag);
        if (form_ == kScenes || way.change.scene != kNoScene) e.changeScene(way.change);
        if (form_ == kOutcomes) e.setFlag(way.flag);
        done = true;
    }

private:
    struct Way {
        SceneChange change;
        Flag flag;
    };
    Form form_;
    std::array<Way, 2> ways_;
    uint8_t kind_ = 0, value_ = 0;
    int16_t what_ = kNoFlag;
    std::vector<Hotspot> hotspots_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void places(std::vector<Place>& out) const override;
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Game 16: the original takes the scene changes by their type, each with only
// the parts it needs: a scene; a facing (four bytes); flags set on the way (one, or a counted list); a pointer
// shape (four bytes) with one place, or a counted list of places by facing. With no facing the view keeps its
// own; the sound never carries over.
class SceneChangeByParts : public SceneChangeRecord {
public:
    // (kStream: game 17's, the stream the scene is changed on named after the frame. A name
    // given sends the change to that stream, none to the stream the record runs on; see Engine::changeSceneOn.)
    enum Parts : uint8_t { kFrame = 1, kFlag = 2, kFlags = 4, kSpot = 8, kSpots = 16, kStream = 32 };
    explicit SceneChangeByParts(uint8_t parts) : parts_(parts) {}
    void read(In& in) override {
        change_.scene = in.u16();
        if (parts_ & kFrame) {
            wholeFrame_ = in.u32();
            change_.frame = uint16_t(wholeFrame_);
        }
        if (parts_ & kStream) stream_ = in.name();
        if (parts_ & kFlag) {
            Flag f;
            f.label = in.s16();
            f.value = uint8_t(in.u16());
            flags_.push_back(f);
        }
        if (parts_ & kFlags) {
            flags_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Flag& f : flags_) {
                f.label = in.s16();
                f.value = uint8_t(in.u16());
            }
        }
        if (parts_ & (kSpot | kSpots)) cursor = uint16_t(in.u32());
        if (parts_ & kSpot) {
            hotspot = in.rect();
            spots_.push_back({0, hotspot});
        }
        if (parts_ & kSpots) {
            spots_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Hotspot& h : spots_) {
                h.frame = in.u16();
                h.area = in.rect();
            }
        }
    }
    bool clickable() const override { return (parts_ & (kSpot | kSpots)) != 0; }
    void execute(Engine& e) override {
        if (!clickable() || state == State::Trigger) {
            for (const Flag& f : flags_) e.setFlag(f);
            // (Game 16: a change with no frame goes to frame 0, the scene being entered
            // keeping the old frame only when it has no picture of its own (as loadScene does); a frame above 20 is
            // refused, its number taken whole, with the scene manager's warning (Engine::sceneFrameRefused), and no
            // change is made.)
            if (e.has(Feature::sceneFrameRefusedByRecord)) {
                if (!(parts_ & kFrame)) change_.frame = 0, wholeFrame_ = 0;
                if (change_.scene != kNoScene && e.sceneFrameRefused(wholeFrame_, change_.scene)) {
                    finish();
                    return;
                }
            } else if (!(parts_ & kFrame)) {
                change_.frame = e.currentScene().frame;
            }
            if (parts_ & kStream) {
                e.changeSceneOn(stream_, change_);
                done = true;
                return;
            }
            SceneChangeRecord::execute(e);
            return;
        }
        state = State::Run;
        if (parts_ & kSpot) {
            hasHotspot = true;
        } else {
            pickHotspot(*this, spots_, e);
        }
    }

private:
    std::string stream_;
    uint32_t wholeFrame_ = 0;  // (the frame as stored, whole)
    uint8_t parts_;
    std::vector<Flag> flags_;
    std::vector<Hotspot> spots_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void places(std::vector<Place>& out) const override;
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Leads to a different scene depending on the item in hand.
class ItemSceneChange : public Record {
public:
    void read(In& in) override {
        const uint16_t n = in.u16();
        for (uint16_t i = 0; i < n; ++i) {
            const int16_t item = in.s16();
            choices_.emplace_back(item, readSceneChange(in));
        }
        in.skip(2);
        fallback_ = readSceneChange(in);
        hotspots_ = readHotspots(in);
    }
    bool clickable() const override { return true; }
    void execute(Engine& e) override {
        if (state != State::Trigger) {
            state = State::Run;
            pickHotspot(*this, hotspots_, e);
            return;
        }
        SceneChange to = fallback_;
        for (const auto& [item, change] : choices_) {
            if (item == e.heldItem()) {
                to = change;
                break;
            }
        }
        e.changeScene(to);
        done = true;
    }

private:
    std::vector<std::pair<int16_t, SceneChange>> choices_;
    SceneChange fallback_;
    std::vector<Hotspot> hotspots_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void places(std::vector<Place>& out) const override;
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Game 13's form: each item that can be used on the place has a remark, a scene, flags to set, and whether it is
// used up (otherwise it goes back to the inventory). Any other item gets the last entry's remark and scene and stays
// in the hand. The scene changes once the remark has been heard out.
class ItemUseSceneChange : public Record {
public:
    void read(In& in) override {
        uses_.resize(in.u16() + 1u);  // (the last is the one for any other item)
        for (Use& u : uses_) {
            u.item = in.s16();
            u.usedUp = in.u8() != 0;
            u.sound.read(in);
            u.scene = in.u16();
            u.flags.resize(in.u16());
            for (Flag& f : u.flags) {
                f.label = in.s16();
                f.value = uint8_t(in.s16());
            }
        }
        hotspots_ = readHotspots(in);
    }
    bool clickable() const override { return true; }
    void execute(Engine& e) override {
        if (state != State::Trigger) {
            state = State::Run;
            using_ = nullptr;
            pickHotspot(*this, hotspots_, e);
            return;
        }
        if (!using_) {
            using_ = &uses_.back();
            for (size_t i = 0; i + 1 < uses_.size(); ++i) {
                if (uses_[i].item == e.heldItem()) using_ = &uses_[i];
            }
            if (using_ != &uses_.back()) {
                if (using_->usedUp) {
                    e.removeItem(using_->item);
                } else {
                    e.setHeldItem(-1);
                }
            }
            using_->sound.play(e);
            for (const Flag& f : using_->flags) e.setFlag(f);
            return;
        }
        if (using_->sound.playing(e)) return;
        if (using_->scene != kNoScene) {
            SceneChange to;
            to.scene = using_->scene;
            to.continueSound = true;
            e.changeScene(to);
        }
        using_ = nullptr;
        finish();
    }

private:
    struct Use {
        int16_t item = -1;
        bool usedUp = false;
        SpokenSoundBlock sound;
        uint16_t scene = kNoScene;
        std::vector<Flag> flags;
    };
    std::vector<Use> uses_;
    std::vector<Hotspot> hotspots_;
    const Use* using_ = nullptr;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void places(std::vector<Place>& out) const override;
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Keeps the scene now showing, for a pop record to come back to.
class PushScene : public Record {
public:
    // (game 16's has no data of its own, as in the original.)
    explicit PushScene(bool noData = false) : noData_(noData) {}
    void read(In& in) override {
        if (!noData_) in.skip(1);
    }
    void execute(Engine& e) override {
        e.pushScene();
        done = true;
    }

private:
    bool noData_;
};

// Goes back to the scene a push record kept (or, from an item's close-up, to the scene the close-up was opened from).
class PopScene : public Record {
public:
    // (game 16's has no data of its own, as in the original.)
    explicit PopScene(bool noData = false) : noData_(noData) {}
    void read(In& in) override {
        if (!noData_) in.skip(1);
    }
    void execute(Engine& e) override {
        // (Game 14: the word kept with the scene, 2; see Engine::popScene.)
        e.popScene(e.has(Feature::changeWritesRendering) ? 2 : -1);
        done = true;
    }

private:
    bool noData_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_scene.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

}  // namespace

void addSceneChangeRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"scene-change", made<SceneChangeRecord>},
        {"scene-change:hotspot", made<PlaceSceneChange, PlaceSceneChange::kTerse>},
        {"scene-change:hotspot-same-view", made<PlaceSceneChange, PlaceSceneChange::kSameView>},
        {"scene-change:frames", made<PlaceSceneChange, PlaceSceneChange::kFrames>},
        {"scene-change:two-way", made<ConditionSceneChange, ConditionSceneChange::kWays>},
        {"scene-change:frames-short", made<PlaceSceneChange, PlaceSceneChange::kTerseFrames>},
        {"scene-change:frames-scenes", made<ConditionSceneChange, ConditionSceneChange::kScenes>},
        {"scene-change:by-item", made<ItemSceneChange>},
        {"scene-change:by-item/phone-camera", made<ItemUseSceneChange>},
        {"scene-change/interface-panels", made<SceneChangeByParts, 0>},
        {"scene-change:frame/interface-panels", made<SceneChangeByParts, SceneChangeByParts::kFrame>},
        {"scene-change:flag/interface-panels", made<SceneChangeByParts, SceneChangeByParts::kFrame | SceneChangeByParts::kFlag>},
        {"scene-change:flags/interface-panels", made<SceneChangeByParts, SceneChangeByParts::kFrame | SceneChangeByParts::kFlags>},
        {"scene-change:hotspot/interface-panels", made<SceneChangeByParts, SceneChangeByParts::kFrame | SceneChangeByParts::kSpot>},
        {"scene-change:spots/interface-panels", made<SceneChangeByParts, SceneChangeByParts::kFrame | SceneChangeByParts::kSpots>},
        {"scene-change:flags-spots/interface-panels", made<SceneChangeByParts, SceneChangeByParts::kFrame | SceneChangeByParts::kFlags | SceneChangeByParts::kSpots>},
        {"scene-change:stream/character-boot-files", made<SceneChangeByParts, SceneChangeByParts::kFrame | SceneChangeByParts::kStream>},
        {"begin-stream", made<BeginStream>},
        {"end-stream", made<EndStream>},
        {"watch-stream", made<WatchStream>},
        {"scene-change:flags-spots/character-boot-files", made<SceneChangeByParts, SceneChangeByParts::kFrame | SceneChangeByParts::kStream | SceneChangeByParts::kFlags | SceneChangeByParts::kSpots>},
        {"push-scene", made<PushScene>},
        {"pop-scene", made<PopScene>},
        {"push-scene/interface-panels", made<PushScene, true>},
        {"pop-scene/interface-panels", made<PopScene, true>},
        {"scene-change:1fr", made<PlaceSceneChange, PlaceSceneChange::kOneFrame>},
        {"scene-change:condition", made<ConditionSceneChange, ConditionSceneChange::kOutcomes>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_scene.inc"
#endif
