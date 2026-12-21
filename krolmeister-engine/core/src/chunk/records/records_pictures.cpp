// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── pictures over the background ────────────────────────────────────────

// (Games 3 to 14: an overlay's transparency word of 1 copies its
// part plain, the key color drawn as it is; any other value copies it keyed. Game 2 (the
// overlay's drawing puts the word into its render entry's copy form, any value but 2 as 1; the render step copies form
// 1 plain, 2 keyed): 2 keyed, any other value plain.)
std::shared_ptr<const Surface> overlayPicture(Engine& e, const std::string& name, uint16_t transparency) {
    const bool plain = e.has(Feature::overlayKeyedOn2) ? transparency != 2 : transparency == 1 && e.has(Feature::overlayPlainOn1);
    return plain ? e.resources().image(name, false) : e.resources().image(name);
}

// A part of a picture drawn over the view, keyed or plain by its word, at a depth of its own, for as long as its
// conditions hold.
class StaticOverlay : public Record {
public:
    void read(In& in) override {
        image_ = in.name();
        transparency_ = in.u16();
        z_ = in.u16();
        dest_ = in.rect();
        const Rect src = in.rect();
        source_ = {src.left, src.top, src.left + dest_.width(), src.top + dest_.height()};
    }
    bool survivesNoArtScene() const override { return true; }
    void execute(Engine& e) override {
        if (!surface_) surface_ = overlayPicture(e, image_, transparency_);
        state = State::Run;
        e.draw({z_, surface_, source_, dest_.left, dest_.top});
    }

private:
    std::string image_;
    uint16_t transparency_ = 0;
    int32_t z_ = 0;
    Rect dest_, source_;
    std::shared_ptr<const Surface> surface_;
};

// Game 15: a part of a picture drawn over a turning view, with its own part and place for each of
// the facings it is seen on.
class MultiframeOverlay : public Record {
public:
    // randomColor: game 18's type 54, as the original runs it: after the layer, a list of colors each with
    // a flag, one pair picked by chance as the record is read; the pair's flag is set as the overlay begins, and its
    // color is kept but used for nothing (game 18's microscope slides).
    // showItem: game 6's show-item (122): an item lying in the view, the item's number before
    // the picture and no layer; on the first listed frame that is the view's, the picture's part drawn at its place,
    // which is the record's live place (the plain hotspot pointer); clicked, channel 23's click is played, the item is
    // added (news) and the picture taken away, and the record is done. (The click is played as the sound last begun on
    // channel 23.) Games 3 and 4 the same; game 1 the same in its
    // units, the click on channel 24 (clickChannel).
    explicit MultiframeOverlay(bool randomColor = false, bool showItem = false, int clickChannel = 23)
        : randomColor_(randomColor), showItem_(showItem), clickChannel_(clickChannel) {}
    void read(In& in) override { readWith(in, nullptr); }
    void readWith(In& in, Engine& e) override { readWith(in, &e); }
    void readWith(In& in, Engine* e) {
        if (showItem_) item_ = in.s16();
        image_ = in.name();
        if (!showItem_) z_ = in.u16();
        if (randomColor_) {
            std::vector<std::pair<uint32_t, int16_t>> choices(size_t(std::max<int16_t>(in.s16(), 0)));
            for (auto& [color, flag] : choices) {
                color = 0;
                for (int i = 0; i < 4; ++i) color = (color << 8) | in.u8();
                flag = in.s16();
            }
            if (!choices.empty()) {
                const size_t pick = e ? krol::UniformInt<size_t>(0, choices.size() - 1)(e->random()) : 0;
                pickFlag_ = choices[pick].second;
            }
        }
        blits_.resize(in.u16());
        for (Blit& b : blits_) {
            b.frame = in.u16();
            const Rect src = in.rect();
            b.dest = in.rect();
            b.source = {src.left, src.top, src.left + b.dest.width(), src.top + b.dest.height()};
        }
    }
    bool clickable() const override { return showItem_; }
    bool survivesNoArtScene() const override { return true; }
    void execute(Engine& e) override {
        if (showItem_ && state == State::Trigger) {
            e.replayChannel(clickChannel_);
            e.addItem(item_);
            hasHotspot = false;
            done = true;
            return;
        }
        // (Game 18: a picture its data lacks is left empty, the record running on and
        // drawing nothing.)
        if (!surface_ && !missing_) {
            if (e.has(Feature::missingPictureSkipped) && !e.resources().has(image_)) {
                missing_ = true;
                e.log("overlay: the game data has no picture named " + image_ + "; nothing is drawn, as in the original");
            } else {
                surface_ = e.resources().image(image_);
            }
        }
        if (state == State::Begin && randomColor_ && pickFlag_ != kNoFlag) e.setFlag(pickFlag_, 1);
        state = State::Run;
        if (showItem_) hasHotspot = false;
        for (const Blit& b : blits_) {
            if (b.frame != e.currentScene().frame) continue;
            if (showItem_) {
                hasHotspot = true;
                hotspot = b.dest;
            }
            if (surface_) e.draw({z_, surface_, b.source, b.dest.left, b.dest.top});
            if (showItem_) break;
        }
    }

private:
    struct Blit {
        uint16_t frame = 0;
        Rect source, dest;
    };
    bool randomColor_ = false, missing_ = false, showItem_ = false;
    int clickChannel_ = 23;
    int16_t pickFlag_ = kNoFlag, item_ = 0;
    std::string image_;
    int32_t z_ = 0;
    std::vector<Blit> blits_;
    std::shared_ptr<const Surface> surface_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_pictures.inc).
    void facts(std::vector<Fact>& out) const override;
    void places(std::vector<Place>& out) const override;
#endif
};

// Game 14: a picture shown only while the pointer is over its place, with a sound and a flag when the pointer
// comes onto it (the sound once only, if the record says so), and a flag, a sound and a scene when it is clicked.
// (Laid out as game 14 lays it out; the record lengths agree for all of the game's records.)
class RolloverOverlay : public Record {
public:
    // wideLayer: game 16's (as in the original): a layer of four bytes and no transparency field
    // before the pointer, no spare byte after the flag over it, and a byte for whether the sound over it plays once.
    explicit RolloverOverlay(bool wideLayer = false) : wideLayer_(wideLayer) {}
    void read(In& in) override {
        image_ = in.name();
        if (wideLayer_) {
            z_ = in.s32();
        } else {
            in.skip(2);  // transparency: every overlay is drawn keyed
            z_ = in.u16();
        }
        cursor = in.u16();
        hotspot = in.rect();
        hasHotspot = true;
        source_ = in.rect();
        dest_ = in.rect();
        overFlag_.label = in.s16();
        overFlag_.value = in.u8();
        if (!wideLayer_) in.skip(1);
        overSound_ = readSounds(in);
        overSoundOnce_ = (wideLayer_ ? in.u8() : in.u16()) != 0;
        change_.scene = in.u16();
        change_.frame = in.u16();
        change_.continueSound = true;
        clickFlag_.label = in.s16();
        clickFlag_.value = in.u8();
        clickSound_ = readSounds(in);
    }
    bool survivesNoArtScene() const override { return true; }
    void execute(Engine& e) override {
        // (Game 14: a click plays the click sound first, and only once it has ended is the
        // flag set and the scene changed. The pending click is one word shared by every rollover overlay: while it is
        // set, none of them, in any scene, gives its pointer, shows its picture, plays its sound, sets its flag or
        // takes a click. It is cleared only as a click's scene change is made; with no scene to go to it is never
        // cleared, so every rollover stays dead for the rest of the run.)
        if (e.has(Feature::rolloverClickHeld) && (state == State::Trigger || clicking_)) {
            if (!clicking_) {
                clicking_ = true;
                hasHotspot = false;
                e.holdRolloverClick(true);
                clickChannel_ = play(e, clickSound_);
            } else if (clickChannel_ < 0 || !e.soundPlaying(clickChannel_)) {
                if (!holding_) {
                    holding_ = true;
                    e.setFlag(clickFlag_);
                    if (change_.scene != kNoScene) {
                        e.holdRolloverClick(false);
                        e.changeScene(change_);
                        finish();
                        return;
                    }
                }
            }
            state = State::Run;
            return;
        }
        if (e.has(Feature::rolloverClickHeld) && e.rolloverClickHeld()) {
            state = State::Run;
            hasHotspot = false;
            over_ = false;
            return;
        }
        if (e.has(Feature::rolloverClickHeld)) hasHotspot = true;
        if (state == State::Trigger) {
            e.setFlag(clickFlag_);
            const int channel = play(e, clickSound_);
            if (change_.scene != kNoScene) {
                // (Game 17: the click ends by its outcome as the puzzles do: the change of
                // scene handed to the scene at once, made once the click sound's channel is silent.)
                if (e.has(Feature::changeWaitsForSound)) e.changeSceneAfterSound(change_, channel >= 0 && e.soundPlaying(channel) ? channel : -1);
                else e.changeScene(change_);
                finish();
                return;
            }
            state = State::Run;
        }
        state = State::Run;
        int32_t x = 0, y = 0;
        const bool over = e.pointerInView(x, y) && hotspot.contains(x, y);
        if (over && !over_) {
            if (!overSoundOnce_ || !overSoundPlayed_) play(e, overSound_);
            overSoundPlayed_ = true;
            e.setFlag(overFlag_);
        }
        over_ = over;
        if (!over) return;
        if (!surface_) surface_ = e.resources().image(image_);
        e.draw({z_, surface_, source_, dest_.left, dest_.top});
    }

private:
    struct Sounds {
        std::vector<std::string> names;
        int16_t channel = 0;
        int32_t loops = 1;
        int16_t volume = 100;
    };
    static Sounds readSounds(In& in) {
        Sounds s;
        const int16_t count = in.s16();
        if (count <= 0) return s;
        s.names.resize(size_t(count));
        for (std::string& name : s.names) name = in.name();
        s.channel = in.s16();
        s.loops = in.s32();
        s.volume = in.s16();
        return s;
    }
    // One of the sounds, picked at random if there are several. The channel it plays on, or -1 if none plays.
    static int play(Engine& e, const Sounds& s) {
        if (s.names.empty()) return -1;
        const size_t pick = s.names.size() == 1 ? 0 : krol::UniformInt<size_t>(0, s.names.size() - 1)(e.random());
        const std::string& name = s.names[pick];
        if (name.empty() || name == "NO SOUND") return -1;
        e.playSound(name, s.channel, uint32_t(std::max<int32_t>(s.loops, 1)), uint32_t(std::max<int16_t>(s.volume, 0)));
        return s.channel;
    }

    bool wideLayer_;
    std::string image_;
    int32_t z_ = 0;
    Rect source_, dest_;
    Flag overFlag_, clickFlag_;
    Sounds overSound_, clickSound_;
    bool overSoundOnce_ = false, overSoundPlayed_ = false, over_ = false;
    bool clicking_ = false, holding_ = false;  // (game 14) a click being played out; and held, its flag set
    int clickChannel_ = -1;
    SceneChange change_;
    std::shared_ptr<const Surface> surface_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_pictures.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// A run of parts of a picture drawn over the view one after another, fifteen a second, forward or backward, once or
// round and round; once through, it sets a flag and may go to a scene.
class AnimatedOverlay : public Record {
public:
    void read(In& in) override {
        image_ = in.name();
        rendering_ = in.u16();  // the main-rendering word its change writes (see SceneChange::rendering)
        transparency_ = in.u16();
        hasSceneChange_ = in.u16() == 1;
        z_ = in.u16();
        reverse_ = in.u16() == 2;
        loop_ = in.u16() == 2;
        change_.scene = in.u16();
        change_.continueSound = true;
        change_.rendering = rendering_;
        flag_.label = in.s16();
        flag_.value = uint8_t(in.u16());
        const uint16_t first = in.u16();
        const uint16_t last = in.u16();
        dest_ = in.rect();
        const size_t count = last >= first ? size_t(last - first) + 1 : 0;
        for (size_t i = 0; i < count; ++i) frames_.push_back(in.rect());
    }
    bool survivesNoArtScene() const override { return true; }
    void execute(Engine& e) override {
        if (frames_.empty()) {
            done = true;
            return;
        }
        if (state == State::Begin) {
            surface_ = overlayPicture(e, image_, transparency_);
            startMs_ = e.totalTimeMs();
            state = State::Run;
        }
        // 15 pictures a second.
        size_t step = size_t(uint64_t(e.totalTimeMs() - startMs_) * 15 / 1000);
        if (!loop_ && step >= frames_.size()) {
            e.setFlag(flag_);
            if (hasSceneChange_) e.changeScene(change_);
            finish();
            step = frames_.size() - 1;
        }
        step %= frames_.size();
        const Rect& src = frames_[reverse_ ? frames_.size() - 1 - step : step];
        e.draw({z_, surface_, src, dest_.left, dest_.top});
    }

private:
    std::string image_;
    uint16_t transparency_ = 0, rendering_ = 0;
    bool hasSceneChange_ = false, reverse_ = false, loop_ = false;
    int32_t z_ = 0;
    SceneChange change_;
    Flag flag_;
    Rect dest_;
    std::vector<Rect> frames_;
    std::shared_ptr<const Surface> surface_;
    uint32_t startMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_pictures.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// The full form: per-background-frame placement, optional hotspot, sound,
// flags and scene change.
class Overlay : public Record {
public:
    // placesSwitch: game 2's (54): in its units, a word after the
    // has-scene-change word that turns the places on, view frames of 36 bytes (frame, source index, source, dest), the
    // static picture its entry's source, and the animated frames counted from the first frame, wrapping to the loop's
    // first (forward) or last (back). The scene sound mark word is the main-rendering word the end's change writes, as
    // in every form (see SceneChange::rendering). The places-on word, in game 2's drawing: at 1 each drawn view frame's
    // destination is the record's live place; any other value draws it with none.
    // bitmapAnimation: game 1's static bitmap animations (54 = 1; 55 = 2, with a stop flag): game 2's drawing
    // and ending in a layout of their own (see readBitmapAnimation), the animation stepped as runBitmapAnimation says.
    // tableIndex: game 6's table-index overlay (65): a table index word, then a plain overlay
    // (54) whose every placement takes the source rect of the value the table holds at that index (with a table).
    explicit Overlay(bool placesSwitch = false, int bitmapAnimation = 0, bool tableIndex = false) : placesSwitch_(placesSwitch || bitmapAnimation != 0), bitmapAnimation_(bitmapAnimation), tableIndex_(tableIndex) {}
    void read(In& in) override {
        if (bitmapAnimation_ != 0) {
            readBitmapAnimation(in);
            return;
        }
        if (tableIndex_) index_ = in.u16();
        image_ = in.name();
        const uint16_t rendering = in.u16();  // the main-rendering word its change writes (see SceneChange::rendering)
        transparency_ = in.u16();
        hasSceneChange_ = in.u16() == 1;
        if (placesSwitch_) placesOn_ = in.u16() == 1;
        z_ = in.u16();
        animated_ = in.u16() == 2;
        uint16_t sources = in.u16();
        reverse_ = in.u16() == 2;
        loop_ = in.u16() == 2;
        first_ = in.u16();
        loopFirst_ = in.u16();
        loopLast_ = in.u16();
        const uint16_t fps = in.u16();
        frameMs_ = fps ? 1000 / fps : 66;
        interrupt_.label = in.s16();
        interrupt_.value = uint8_t(in.u16());
        change_ = readSceneChange(in);
        change_.rendering = rendering;
        for (Flag& f : flags_) {
            f.label = in.s16();
            f.value = uint8_t(in.u16());
        }
        sound_.readNormal(in);
        const uint16_t placements = in.u16();
        if (animated_) sources = loopLast_ >= first_ ? uint16_t(loopLast_ - first_ + 1) : 0;
        for (uint16_t i = 0; i < sources; ++i) sources_.push_back(in.rect());
        placements_.resize(placements);
        for (Placement& p : placements_) {
            p.frame = in.u16();
            p.source = in.u16();
            p.hotspot = placesSwitch_ ? placesOn_ : in.u16() == 1;
            p.within = in.rect();
            p.dest = in.rect();
        }
    }
    // Game 1's 54 and 55 (2696 and 2700 bytes of their own): the picture (10), the scene sound
    // mark word, the copy form (2 keyed, anything else opaque), has-scene-change (1), the direction (2 back), the loop
    // (1 once), the start frame, the loop's first and last, the frames a second, the draw layer (7 in all of game 1's);
    // 55's stop flag (a label and a word); the scene change, the 10 flags, the sound (34), the view frame count, the
    // source rectangles, and view frames of 34 bytes (the frame, the rectangle within the picture, the destination). No
    // places. The copy form is read nowhere else: every record is stepped as runBitmapAnimation says. (The game's
    // structure holds 30 source rectangles and runs to 2696 and 2700 bytes. Its loader copies the fixed part, then one
    // source rectangle for each frame from the loop's first to its last (last - first + 1, as a signed word), then the
    // view frames into their own place after the 30: so every 54 and 55 of game 1 ends, by the load check. A count
    // past 30 runs over into the view frames' place, which their copy then overwrites; no record of game 1 has one.)
    void readBitmapAnimation(In& in) {
        image_ = in.name();
        const uint16_t rendering = in.u16();  // the main-rendering word its change writes (see SceneChange::rendering)
        keyedCopy_ = in.u16() == 2;
        animated_ = true;
        hasSceneChange_ = in.u16() == 1;
        reverse_ = in.u16() == 2;
        loop_ = in.u16() == 2;
        first_ = in.u16();
        loopFirst_ = in.u16();
        loopLast_ = in.u16();
        const uint16_t fps = in.u16();
        frameMs_ = fps ? 1000 / fps : 66;
        // (Game 1 draws its render list layer by layer: the scene's film 6, these and the puzzles 7, the
        // conversation's film and the secondary films and movie 8, the inventory's picture 9, the pointer 11; within a
        // layer by the list's order, the puzzles' fixed entries before these records' (S51's and S56's 55 is drawn over
        // their ordering puzzle). Here the layer is put above the puzzles' drawing order (100 and 101) and below the
        // conversations' (500) and the films' (1000), which keeps that order.)
        z_ = 100 + in.u16();
        if (bitmapAnimation_ == 2) {
            interrupt_.label = in.s16();
            interrupt_.value = uint8_t(in.u16());
        }
        change_ = readSceneChange(in);
        change_.rendering = rendering;
        for (Flag& f : flags_) {
            f.label = in.s16();
            f.value = uint8_t(in.u16());
        }
        sound_.readNormal(in);
        const uint16_t placements = in.u16();
        const int16_t count = int16_t(loopLast_ - loopFirst_ + 1);
        const size_t sources = count > 0 ? size_t(count) : 0;
        for (size_t i = 0; i < sources; ++i) sources_.push_back(in.rect());
        if (sources_.size() > 30) sources_.resize(30);
        placements_.resize(placements);
        for (Placement& p : placements_) {
            p.frame = in.u16();
            p.within = in.rect();
            p.dest = in.rect();
        }
    }
    bool survivesNoArtScene() const override { return true; }
    bool clickable() const override { return true; }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            // (Game 6: a picture named for an autotext surface is that surface, as the
            // autotext panels last wrote it; see Engine::autotextPicture.)
            autotext_ = e.has(Feature::autotextSurfaces) && !e.resources().has(image_) && !e.placedText("autotext", "text1").empty();
            // (Game 1: copied opaque unless the record's copy form is 2.)
            surface_ = autotext_ ? e.autotextPicture(image_)
                       : bitmapAnimation_ != 0 ? e.resources().image(image_, keyedCopy_)
                                  : overlayPicture(e, image_, transparency_);
            sound_.play(e);
            startMs_ = e.totalTimeMs();
            state = State::Run;
            animFrame_ = animShown_ = long(first_);
            animDueMs_ = startMs_;
        }
        if (state == State::Trigger) {
            trigger(e);
            return;
        }
        if (autotext_) {
            surface_ = e.autotextPicture(image_);
            if (!surface_) {
                hasHotspot = false;
                return;
            }
        }
        hasHotspot = false;
        size_t picture = 0;
        if (animated_) {
            const size_t count = sources_.size();
            if (count == 0) {
                done = true;
                return;
            }
            if (bitmapAnimation_ != 0) {
                runBitmapAnimation(e);
                return;
            }
            size_t step = size_t((e.totalTimeMs() - startMs_) / std::max<uint32_t>(frameMs_, 1));
            if (placesSwitch_) {
                const long period = std::max<long>(long(loopLast_) - long(loopFirst_) + 1, 1);
                long f = reverse_ ? long(first_) - long(step) : long(first_) + long(step);
                const bool reached = reverse_ ? f <= long(loopFirst_) : f >= long(loopLast_);
                if (!reverse_ && f > long(loopLast_)) f = loop_ ? long(loopFirst_) + (f - long(loopLast_) - 1) % period : long(loopLast_);
                if (reverse_ && f < long(loopFirst_)) f = loop_ ? long(loopLast_) - (long(loopFirst_) - 1 - f) % period : long(loopFirst_);
                const bool over = !loop_ && reached && (silentName(sound_.name) || !e.soundPlaying(sound_.channel));
                if (over || e.flag(interrupt_.label, interrupt_.value)) {
                    trigger(e);
                    return;
                }
                picture = size_t(std::clamp<long>(f - long(first_), 0, long(count) - 1));
            }
            const bool ended = !placesSwitch_ && !loop_ && step >= count && !e.soundPlaying(sound_.channel);
            if (ended || e.flag(interrupt_.label, interrupt_.value)) {
                trigger(e);
                return;
            }
            if (!placesSwitch_) {
                step = loop_ ? step % count : std::min(step, count - 1);
                picture = reverse_ ? count - 1 - step : step;
            }
        }
        for (const Placement& p : placements_) {
            if (p.frame != e.currentScene().frame) continue;
            Rect src;
            if (animated_) {
                src = sources_[picture];
            } else if (placesSwitch_) {
                src = p.within;
            } else {
                src = p.source < sources_.size() ? sources_[p.source] : Rect{};
                src = src.moved(p.within.left, p.within.top);
                if (src.empty()) {
                    src = {src.left, src.top, src.left + p.within.width(), src.top + p.within.height()};
                } else {
                    src.right = src.left + std::min(src.width(), p.within.width());
                    src.bottom = src.top + std::min(src.height(), p.within.height());
                }
            }
            if (tableIndex_ && e.hasPuzzleTable()) src = e.puzzleTableSource(e.puzzleTableValue(int32_t(index_)));
            e.draw({z_, surface_, src, p.dest.left, p.dest.top});
            if (p.hotspot) {
                hasHotspot = true;
                hotspot = p.dest;
            }
        }
    }


private:
    struct Placement {
        uint16_t frame = 0, source = 0;
        bool hotspot = false;
        Rect within, dest;
    };

    void trigger(Engine& e) {
        e.stopSound(sound_.channel);
        for (const Flag& f : flags_) e.setFlag(f);
        if (hasSceneChange_) e.changeScene(change_);
        hasHotspot = false;
        finish();
    }
    // Game 1's animated run: a once-only animation standing at its end frame (the loop's last
    // going forward, its first going back) ends once its sound is "no sound" or over; 55 also ends when its stop flag
    // holds its value. Otherwise, only while a view frame names the scene's current frame: at each due step (the frames
    // a second) that entry is drawn with the animation's frame, which then steps (forward past the loop's last to its
    // first, back below its first to its last).
    void runBitmapAnimation(Engine& e) {
        const bool atEnd = reverse_ ? animFrame_ <= long(loopFirst_) : animFrame_ >= long(loopLast_);
        const bool stop = bitmapAnimation_ == 2 && interrupt_.label != kNoFlag && e.flag(interrupt_.label, interrupt_.value);
        if (stop || (!loop_ && atEnd && (silentName(sound_.name) || !e.soundPlaying(sound_.channel)))) {
            trigger(e);
            return;
        }
        const Placement* at = nullptr;
        for (const Placement& p : placements_) {
            if (p.frame == e.currentScene().frame) {
                at = &p;
                break;
            }
        }
        if (!at) return;
        const uint32_t now = e.totalTimeMs();
        if (now >= animDueMs_) {
            animDueMs_ = now + std::max<uint32_t>(frameMs_, 1);
            animShown_ = animFrame_;
            if (loop_ || !atEnd) {
                animFrame_ += reverse_ ? -1 : 1;
                if (!reverse_ && animFrame_ > long(loopLast_)) animFrame_ = long(loopFirst_);
                if (reverse_ && animFrame_ < long(loopFirst_)) animFrame_ = long(loopLast_);
            }
        }
        const size_t picture = size_t(std::clamp<long>(animShown_ - long(first_), 0, long(sources_.size()) - 1));
        e.draw({z_, surface_, sources_[picture], at->dest.left, at->dest.top});
    }

    bool placesSwitch_ = false, placesOn_ = false;
    int bitmapAnimation_ = 0;
    bool tableIndex_ = false;  // (game 6's 65) see the constructor
    uint16_t index_ = 0;
    bool keyedCopy_ = false;  // (game 1) the copy form: 2 keyed, else opaque
    long animFrame_ = 0, animShown_ = 0;  // (game 1) the animation's frame, and the one last drawn
    uint32_t animDueMs_ = 0;
    std::string image_;
    uint16_t transparency_ = 0;
    bool hasSceneChange_ = false, animated_ = false, reverse_ = false, loop_ = false;
    int32_t z_ = 0;
    uint16_t first_ = 0, loopFirst_ = 0, loopLast_ = 0;
    uint32_t frameMs_ = 66;
    Flag interrupt_;
    SceneChange change_;
    std::array<Flag, 10> flags_{};
    SoundRef sound_;
    std::vector<Rect> sources_;
    std::vector<Placement> placements_;
    std::shared_ptr<const Surface> surface_;
    bool autotext_ = false;  // (game 6) the picture is an autotext surface
    uint32_t startMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_pictures.inc).
    void facts(std::vector<Fact>& out) const override;
    void places(std::vector<Place>& out) const override;
#endif
};

// (One game's palette records; no other engine has a palette, so a class of its own.) Six
// bytes: the index into the scene's palette list (a byte), how the change is made (a byte), the first entry and the
// count of entries (words). 20 (this scene) makes the index the current one and the next scene's, and for a way of 1,
// 2 or 3 puts the entries of the list's palette of that index into the palette in force at once: 1 after clearing the
// screen to the summary's color, 2 after drawing the scene's frame again, 3 with no drawing first; another way changes
// no entry. 21 (next scene) only makes the index the one the next scene load takes. Either is then done as its run
// kind says. The clear of way 1: the whole screen filled with the boot summary's color entry and shown (see
// Engine::blankScreen); the frame of way 2 is drawn again by Krolmeister in every frame.
class SetPalette : public Record {
public:
    explicit SetPalette(bool now) : now_(now) {}
    void read(In& in) override {
        index_ = in.u8();
        way_ = in.u8();
        first_ = in.u16();
        count_ = in.u16();
    }
    void execute(Engine& e) override {
        e.setPaletteIndex(index_, now_);
        if (now_ && way_ == 1) e.blankScreen();
        if (now_ && way_ >= 1 && way_ <= 3) e.applyScenePalette(index_, first_, count_);
        done = true;
    }

private:
    bool now_;
    uint8_t index_ = 0, way_ = 0;
    uint16_t first_ = 0, count_ = 0;
};

// (One game's lightning (40, `lightning`); no other engine has a
// palette, so a class of its own.) Ten bytes: the storm's distance, the pulse frequency, the most light (in hundredths
// over the color), the first palette entry and the count. As it starts: the brightening's range from the most light
// less the distance x 5 (d), d less and more 4 tenths of d (at least 0, at most the most light); the gap between
// flashes from 13000 ms less the frequency x 500, it less and more half as much again (500 to 13000 ms); a flash's
// length from 5 x the frequency, 0 to twice that (at least 5 ms); the thunder's delay from the distance / 2.5 seconds,
// 4 tenths less and more (at least 250 ms). Then, over and over: the entries kept; for a length drawn from its range,
// each entry's red, green and blue each raised by itself x a drawn brightening / 100 (at most 255), then the kept
// entries put back; a thunder clap's start drawn (on the first of channels 25 and 26 free), at 100 less the delay x 90
// / 4000 loudness; a gap drawn from its range. Each draw is the C library's rand() % (top - bottom) + bottom. The
// thunder channels hold no sound in this title's data (nothing loads 25 or 26), so the claps are heard as nothing, and
// Krolmeister plays none. The off record (41) is in no scene. The run itself is shared with the map's and the storm's
// lightning (LightningRun, below).
class Lightning : public Record {
public:
    void read(In& in) override {
        distance_ = in.s16();
        frequency_ = in.s16();
        most_ = in.s16();
        first_ = in.u16();
        count_ = in.u16();
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            run_ = LightningRun{};
            run_.set(distance_, frequency_, most_, first_, count_);
            state = State::Run;
        }
        if (!run_.run(e, e.totalTimeMs())) done = true;
    }

private:
    int16_t distance_ = 0, frequency_ = 0, most_ = 0;
    uint16_t first_ = 0, count_ = 0;
    LightningRun run_;
};

// (The C library's rand() % (high - low) + low, the remainder taking the dividend's sign.)
int32_t lightningDraw(Engine& e, int32_t low, int32_t high) {
    const int32_t r = krol::UniformInt<int32_t>(0, 32767)(e.random());
    const int32_t span = high - low;
    return span == 0 ? low : r % span + low;
}

// The kept entries of the run's range put back over the palette in force (the game's SetEntries of its range).
void putLightningBack(Engine& e, const LightningRun& r) {
    Palette now = e.resources().palette();
    for (unsigned i = r.first; i < 256u && i < unsigned(r.first) + r.count; ++i) {
        for (size_t c = 0; c < 3; ++c) now.rgb[i][c] = r.kept.rgb[i][c];
    }
    e.setPaletteInForce(now);
}

// A dark scene lit only around the pointer: the record's picture is the lit
// view, and a circle of it is shown over the dark background where the
// pointer is. On a touch screen the light stays where the finger last was.
class PointerLight : public Record {
public:
    void read(In& in) override {
        image_ = in.name();
        radius_ = in.u8();
        smooth_ = in.u8() != 0;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            lit_ = e.resources().image(image_);
            const int32_t r = radius_;
            mask_.assign(size_t(4 * r * r), 0);
            for (int32_t y = -r; y < r; ++y) {
                for (int32_t x = -r; x < r; ++x) {
                    const double d2 = double(x * x + y * y);
                    uint8_t a;
                    if (smooth_) {
                        // Full at the center, falling away quickly near the edge.
                        a = uint8_t(std::exp(-(d2 * d2) / (double(r) * r * r * r / 4.0)) * 255.0);
                    } else {
                        a = std::sqrt(d2) < r ? 255 : 0;
                    }
                    mask_[size_t(y + r) * size_t(2 * r) + size_t(x + r)] = a;
                }
            }
            state = State::Run;
        }
        int32_t px = 0, py = 0;
        if (!lit_ || radius_ == 0 || !e.pointerInViewport(px, py)) return;
        const int32_t r = radius_, side = 2 * r;
        if (px != lastX_ || py != lastY_ || !spot_) {
            Surface spot(side, side, 0);
            for (int32_t y = 0; y < side; ++y) {
                const int32_t sy = py - r + y;
                if (sy < 0 || sy >= lit_->height) continue;
                for (int32_t x = 0; x < side; ++x) {
                    const int32_t sx = px - r + x;
                    if (sx < 0 || sx >= lit_->width) continue;
                    const uint32_t a = mask_[size_t(y) * size_t(side) + size_t(x)];
                    spot.pixels[size_t(y) * size_t(side) + size_t(x)] =
                        (lit_->pixels[size_t(sy) * size_t(lit_->width) + size_t(sx)] & 0x00FFFFFFu) | (a << 24);
                }
            }
            spot_ = std::make_shared<const Surface>(std::move(spot));
            lastX_ = px;
            lastY_ = py;
        }
        e.draw({kLightZ, spot_, spot_->bounds(), px - r, py - r});
    }

private:
    static constexpr int32_t kLightZ = 1;
    std::string image_;
    uint8_t radius_ = 0;
    bool smooth_ = false;
    std::shared_ptr<const Surface> lit_, spot_;
    std::vector<uint8_t> mask_;
    int32_t lastX_ = -1, lastY_ = -1;
};

// (Game 17) Rain over the scene: drops cut from a picture, in the areas given for the background's frames, as
// game 17 does it: nothing while there is no area; every interval (the record's seconds) all the drops are
// made anew, each a drop picture picked by chance, a value d drawn evenly between the record's two numbers and
// s = d ^ (1 - 0.85 x (most - least)): its alpha (1 - 0.75 s) of full, its height the picture's times (1 - s), at
// least one point, placed by chance in the area and cut to it. Drawn at the record's own layer. (The power
// routine takes d as the base and the exponent as the power; 0.85 and 0.75 are the record's own constants, set as
// it is made.)
class Rain : public Record {
public:
    void read(In& in) override {
        picture_ = in.name();
        drops_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : drops_) r = in.rect();
        const int16_t areas = in.s16();
        for (int16_t i = 0; i < areas; ++i) {
            const int16_t frame = in.s16();
            areas_[frame] = in.rect();
        }
        layer_ = int32_t(in.u32());
        least_ = in.f32();
        most_ = in.f32();
        count_ = std::min<uint32_t>(in.u32(), 2000);
        periodMs_ = std::max<uint32_t>(uint32_t(std::lround(in.f32() * 1000)), 1);
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (e.resources().has(picture_)) sheet_ = e.resources().image(picture_);
            state = State::Run;
        }
        if (!sheet_ || drops_.empty()) return;
        const auto area = areas_.find(int16_t(e.currentScene().frame));
        const Rect where = area != areas_.end() ? area->second : areas_.empty() ? Rect{} : areas_.begin()->second;
        if (where.empty()) return;
        const uint32_t now = e.totalTimeMs();
        if (placed_.empty() || now - lastMs_ >= periodMs_) {
            lastMs_ = now;
            placed_.clear();
            const double exponent = 1.0 - 0.85 * (double(most_) - double(least_));
            for (uint32_t i = 0; i < count_; ++i) {
                const Rect& drop = drops_[krol::UniformInt<size_t>(0, drops_.size() - 1)(e.random())];
                const double d = double(least_) + (double(most_) - double(least_)) * krol::UniformInt<int32_t>(0, 32767)(e.random()) / 32767.0;
                const double s = std::pow(std::max(d, 0.0), exponent);
                const int32_t height = std::max<int32_t>(1, int32_t(double(drop.height()) * (1.0 - s)));
                const uint32_t alpha = uint32_t(std::clamp((1.0 - 0.75 * s) * 255.0, 0.0, 255.0));
                const int32_t x = krol::UniformInt<int32_t>(where.left, std::max(where.left, where.right - 1))(e.random());
                const int32_t y = krol::UniformInt<int32_t>(where.top, std::max(where.top, where.bottom - 1))(e.random());
                // (The drop squeezed to its height and made fainter, then cut to the area.)
                const auto shaped = fadedPiece(*sheet_, drop, alpha, height);
                const Rect cut = Rect{x, y, x + shaped->width, y + height}.clipped(where);
                if (cut.empty()) continue;
                placed_.push_back({shaped, Rect{cut.left - x, cut.top - y, cut.right - x, cut.bottom - y}, cut.left, cut.top});
            }
        }
        for (const Placed& p : placed_) e.draw({layer_, p.picture, p.source, p.x, p.y});
    }

private:
    struct Placed {
        std::shared_ptr<const Surface> picture;
        Rect source;
        int32_t x = 0, y = 0;
    };
    int32_t layer_ = 11;
    float least_ = 0, most_ = 0;
    std::string picture_;
    std::vector<Rect> drops_;
    std::map<int16_t, Rect> areas_;
    uint32_t count_ = 0, periodMs_ = 33, lastMs_ = 0;
    std::shared_ptr<const Surface> sheet_;
    std::vector<Placed> placed_;
};

// Keeps a part of the screen as a picture of a name of its own (game 14's award). (Game 14:
// the name and the part, the picture written as a JPEG; the byte after the part is never read; from the record's
// first run until the picture is taken the game's effect word is set, which hides the pointer and lets the mouse
// do nothing.)
class ScreenFile : public Record {
public:
    void read(In& in) override {
        name_ = in.name();
        area_ = in.rect();
        in.skip(1);
    }
    bool holdsPointer() const override { return holdsPointer_ && step_ == 1; }
    void execute(Engine& e) override {
        holdsPointer_ = e.has(Feature::screenFileHoldsPointer);
        // (Games 9 to 15: its first run asks for a frame to be drawn (9 to 12 with the
        // pointer hidden), the next once one is takes the picture, and it ends on the run after, so the picture is of
        // the scene's own drawn frame. Games 9 to 12 try a refused rectangle again on each run.)
        if (step_ < 2) {
            if (step_ == 0) {
                drawnAt_ = e.framesDrawn();
                step_ = 1;
            } else if (e.framesDrawn() > drawnAt_ && e.keepScreenPicture(name_, area_)) {
                step_ = 2;
            }
            return;
        }
        done = true;
    }

private:
    bool holdsPointer_ = false;
    std::string name_;
    Rect area_;
    int step_ = 0;           // 0 not yet run, 1 a frame asked for, 2 the picture taken
    uint64_t drawnAt_ = 0;   // the frames drawn when it was asked for
};

// ── fades and effects ───────────────────────────────────────────────────

// A special effect with no rectangle (games 2 to 6): its kind and two words. In game 6 (games 3 to 5
// by the same effect object, game 2 by its SPEC chunk), the record only arms the game's one effect, unless it is armed
// already, and is done; the effect acts as the scene is left. Kind 1: the picture left cross-faded to the next scene's
// first picture in the boot's SPEC cross-fade steps, the second word's ms apart (the first word unused): the built
// cross-fade. Kind 0 (two of game 3's records): the picture faded to black in SPEC's fade steps, SPEC's step ms apart,
// black held for the first word's ms, then the next scene with no fade-in: the built fade to black, run as the scene
// is left. Either is drawn in whole steps, each a fixed part of the way (Engine::drawEffectStep).
class SpecialEffectShort : public Record {
public:
    void read(In& in) override {
        kind_ = in.u8();
        wordA_ = in.u16();
        wordB_ = in.u16();
    }
    void execute(Engine& e) override {
        const BootData& boot = e.boot();
        if (kind_ == 1) e.startEffect(2, uint32_t(boot.crossFadeSteps) * wordB_, 0, Rect{}, std::max<uint8_t>(boot.crossFadeSteps, 1));
        else if (kind_ == 0) e.startEffect(1, uint32_t(boot.fadeSteps) * boot.fadeStepMs, wordA_, Rect{}, std::max<uint8_t>(boot.fadeSteps, 1));
        finish();
    }

private:
    uint8_t kind_ = 0;
    uint16_t wordA_ = 0, wordB_ = 0;
};

// A fade of the picture: its kind, how long the fade takes, how long a fade to black rests there,
// and the part of the view it covers (all of it if none is given).
class SpecialEffect : public Record {
public:
    // (game 16's: a kind of four bytes that is never read, a time of four bytes, the time the
    // veil rests on its color in ms, and a color of four bytes read first byte highest, the first byte's alpha replaced
    // by opaque: red the second byte, green the third, blue the fourth; no area. It arms the game's one fade for the
    // next change of scene, and waits while that fade is armed or under way.)
    explicit SpecialEffect(bool armsFade = false) : armsFade_(armsFade) {}
    void read(In& in) override {
        if (armsFade_) {
            in.skip(4);
            veilHoldMs_ = in.u32();
            in.skip(1);
            for (uint8_t& c : veilColor_) c = in.u8();
            return;
        }
        kind_ = in.u8();
        fadeMs_ = in.u16();
        holdMs_ = in.u16();
        area_ = in.rect();
    }
    void execute(Engine& e) override {
        if (armsFade_) {
            if (e.armColorFade(veilColor_[0], veilColor_[1], veilColor_[2], veilHoldMs_)) finish();
            return;
        }
        e.startEffect(kind_, fadeMs_, holdMs_, area_);
        finish();
    }

private:
    bool armsFade_;
    uint32_t veilHoldMs_ = 0;
    uint8_t veilColor_[3] = {0, 0, 0};
    uint8_t kind_ = 0;
    uint16_t fadeMs_ = 0, holdMs_ = 0;
    Rect area_;
};

// (Game 17) A colored veil over an area, going from one color to another over a time, then a flag set: game 17's
// fade, which has no kind of its own (as in the original). The veil stays at the last color while the record runs.
class FadeOverlay : public Record {
public:
    void read(In& in) override {
        seconds_ = in.f32();
        layer_ = int32_t(in.u32());
        for (uint32_t* c : {&from_, &to_}) {
            *c = 0;
            for (int i = 0; i < 4; ++i) *c = (*c << 8) | in.u8();  // (alpha, red, green, blue)
        }
        area_ = in.rect();
        flag_.label = in.s16();
        flag_.value = in.u8();
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            startMs_ = now;
            state = State::Run;
        }
        // (Games 17 and 18: eased by a sine, s = sin((t - 1/2) pi) / 2 + 1/2 of the time's
        // fraction t; once the time is past, the flag is set on that frame and every frame after; the record is never
        // done and the veil stays at the last color for the rest of the scene. Earlier engines have no such record.)
        const bool eased = e.has(Feature::fadeEasedBySine);
        const double elapsed = double(now - startMs_);
        const double t = seconds_ > 0 ? std::clamp(elapsed / (seconds_ * 1000.0), 0.0, 1.0) : 1.0;
        const double f = eased ? std::clamp(std::sin((t - 0.5) * 3.14159265358979323846) * 0.5 + 0.5, 0.0, 1.0) : t;
        uint32_t color = 0;
        for (int shift = 24; shift >= 0; shift -= 8) {
            const double a = (from_ >> shift) & 0xFF, b = (to_ >> shift) & 0xFF;
            color |= uint32_t(std::lround(a + (b - a) * f)) << shift;
        }
        const int32_t w = std::max(area_.width(), 1), h = std::max(area_.height(), 1);
        if (!veil_ || color != color_ || veil_->width != w || veil_->height != h) {
            veil_ = std::make_shared<Surface>(w, h, color);
            color_ = color;
        }
        e.draw({layer_, veil_, {0, 0, w, h}, area_.left, area_.top});
        if (eased) {
            if (elapsed > double(seconds_) * 1000.0) {
                flagSet_ = true;
                if (flag_.label != kNoFlag) e.setFlag(flag_);
            }
        } else if (t >= 1 && !flagSet_) {
            flagSet_ = true;
            if (flag_.label != kNoFlag) e.setFlag(flag_);
            done = true;
        }
    }
    // (Games 17 and 18: a record torn down before its flag was set, begun or not, sets it then.)
    void droppedWithScene(Engine& e) override {
        if (flagSet_ || !e.has(Feature::fadeEasedBySine)) return;
        flagSet_ = true;
        if (flag_.label != kNoFlag) e.setFlag(flag_);
    }

private:
    float seconds_ = 0;
    int32_t layer_ = 0;
    uint32_t from_ = 0, to_ = 0, color_ = 0, startMs_ = 0;
    Rect area_;
    Flag flag_;
    bool flagSet_ = false;
    std::shared_ptr<Surface> veil_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_pictures.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

}  // namespace

// (See LightningRun in engine.h and the class Lightning above.) Each call is one step of the game's lightning:
// worked out on the first, then its phase; after the phase the two thunder slots step (a clap at its time is played
// on its channel, which holds nothing, and the slot is free again once that channel is quiet).
bool LightningRun::run(Engine& e, uint32_t now) {
    if (!started) {
        if (e.soundPlaying(25) || e.soundPlaying(26)) return true;  // (it waits while a thunder channel plays)
        thunderSlot.fill(0);
        const int32_t m = int32_t(distance) * 5;
        if (most <= m) {
            e.log("lightning: the most light is not above the distance x 5 (the game stops there)");
            return false;
        }
        const int32_t d = int16_t(most - m);
        const int32_t spread = int32_t(d * 0.4);
        brightLow = std::max(int16_t(d - spread), int16_t(0));
        brightHigh = std::min(int16_t(d + spread), most);
        const int32_t thunder = int32_t(double(distance) / 2.5 * 1000.0);
        const int32_t thunderSpread = int32_t(thunder * 0.4);
        thunderLow = std::max(thunder - thunderSpread, 250);
        thunderHigh = thunder + thunderSpread;
        const int32_t base = 13000 - int32_t(frequency) * 500;
        if (base < 500 || base > 13000) {
            e.log("lightning: the frequency is out of range (the game stops there)");
            return false;
        }
        const int32_t gap = int32_t(base * 1.5);
        gapLow = std::max(base - gap, 500);
        gapHigh = std::min(base + gap, 13000);
        const int32_t flash = int32_t(frequency) * 5;
        flashLow = std::max(flash - flash, 5);
        flashHigh = flash + flash;
        started = true;
        phase = 0;
    }
    switch (phase) {
        case 0: {
            kept = e.resources().palette();
            flashEndMs = now + uint32_t(lightningDraw(e, flashLow, flashHigh));
            const float b = float(lightningDraw(e, brightLow, brightHigh)) / 100.0f;
            Palette lit = kept;
            for (unsigned i = first; i < 256u && i < unsigned(first) + count; ++i) {
                for (size_t c = 0; c < 3; ++c) {
                    const uint8_t was = kept.rgb[i][c];
                    lit.rgb[i][c] = uint8_t(std::min(int32_t(int16_t(int32_t(was * b))) + was, 255));
                }
            }
            e.setPaletteInForce(lit);
            phase = 1;
            break;
        }
        case 1:
            if (now < flashEndMs) break;
            putLightningBack(e, *this);
            nextMs = now + uint32_t(lightningDraw(e, gapLow, gapHigh));
            phase = 2;
            for (size_t s = 0; s < thunderSlot.size(); ++s) {
                if (thunderSlot[s] != 0) continue;
                thunderAt[s] = now + uint32_t(lightningDraw(e, thunderLow, thunderHigh));
                thunderSlot[s] = 1;
                break;
            }
            break;
        case 2:
            if (now >= nextMs) phase = 0;
            break;
        case 3:
            putLightningBack(e, *this);
            break;
        default:
            break;
    }
    for (size_t s = 0; s < thunderSlot.size(); ++s) {
        const int channel = s == 0 ? 25 : 26;
        if (thunderSlot[s] == 1 && now >= thunderAt[s]) thunderSlot[s] = 2;
        else if (thunderSlot[s] == 2) thunderSlot[s] = 3;  // (the channel's sound played: it holds none)
        else if (thunderSlot[s] == 3 && !e.soundPlaying(channel)) thunderSlot[s] = 0;
    }
    return true;
}

void addPictureRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"overlay", made<Overlay>},
        {"table-index:overlay", made<Overlay, false, 0, true>},
        {"overlay/clicking-clock", made<Overlay, true>},
        {"overlay:multiframe-terse", made<MultiframeOverlay>},
        {"overlay:random-color", made<MultiframeOverlay, true>},
        {"show-item/index-table", made<MultiframeOverlay, false, true>},
        {"show-item/map-screen", made<MultiframeOverlay, false, true, 24>},
        {"bitmap-animation/map-screen", made<Overlay, true, 1>},
        {"bitmap-animation:interruptible/map-screen", made<Overlay, true, 2>},
        {"overlay:rollover", made<RolloverOverlay>},
        {"overlay:rollover/interface-panels", made<RolloverOverlay, true>},
        {"overlay:static-short", made<StaticOverlay>},
        {"overlay:animated-short", made<AnimatedOverlay>},
        {"palette:this-scene", made<SetPalette, true>},
        {"palette:next-scene", made<SetPalette, false>},
        {"lightning", made<Lightning>},
        {"pointer-light", made<PointerLight>},
        {"rain", made<Rain>},
        {"screen-file", made<ScreenFile>},
        {"special-effect", made<SpecialEffect>},
        {"special-effect/interface-panels", made<SpecialEffect, true>},
        {"fade-overlay", made<FadeOverlay>},
        {"special-effect:short", made<SpecialEffectShort>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_pictures.inc"
#endif
