// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// (Game 13) The marks the random films' control leaves for every random film (see Engine::randomFilmMarks).
constexpr uint8_t kStopMark = 1, kHoldMark = 2, kGoMark = 4;

// ── films ────────────────────────────────────────────────────────────────

// The films' sound channel, outside the game's own 32 channels.
constexpr int kFilmSoundChannel = 100;

// Where a film is drawn from a frame of the scene on: that frame, the part of the film shown and its place in the view.
struct FilmPlacement {
    uint16_t frame = 0;
    Rect source, dest;

    void read(In& in) {
        frame = in.u16();
        source = in.rect();
        dest = in.rect();
    }
};
// A flag a film sets at a frame: the frame, the flag's label and its value.
struct FilmFrameFlag {
    int16_t frame = -1;
    Flag flag;

    void read(In& in) {
        frame = in.s16();
        flag.label = in.s16();
        flag.value = uint8_t(in.u16());
    }
};
// Reads `count` placements into `list`.
void readPlacements(In& in, std::vector<FilmPlacement>& list, size_t count) {
    list.resize(count);
    for (FilmPlacement& p : list) p.read(in);
}

// (Games 13 to 15: the record types their runner starts as films,
// which turn a record set to run again into one that runs once (see Movie::execute): game 13's 41, 42, 43, 45, 47 and
// 53, game 14's 41 to 45 and 47, game 15's 42, 43, 44 and 47. Only the Movie class does so here: no record of the
// other classes of these types (the random films, the interactive films) in the three games' data is set to run
// again, so their rule is never reached in released play.)
static bool filmMadeOnce(MadeOnceTypes version, uint8_t type) {
    switch (version) {
        case MadeOnceTypes::withType53: return type == 41 || type == 42 || type == 43 || type == 45 || type == 47 || type == 53;
        case MadeOnceTypes::types41To45: return (type >= 41 && type <= 45) || type == 47;
        case MadeOnceTypes::types42To44: return (type >= 42 && type <= 44) || type == 47;
        default: return false;
    }
}

// A video played inside the viewport, with its own sound track.
//
// Game 13's form (`secondary-video:movie/phone-camera`) (laid out as in game 13: the name, the layer, the
// film's kind, the pointer word, the plays, the first and last frames, the scene and its frame, the frame flags and
// the placements) has a depth, a number of plays (none: it plays on for as long as the scene lasts) and frame numbers
// that may be the film's own first (65535) or last (65534); a scene change is asked for by naming a scene.
class Movie : public Record {
public:
    // layered: the later record. endHide: game 14's, laid out anew, with a volume of its own if withVolume.
    Movie& playStyled() {
        playStyled_ = true;
        return *this;
    }
    // Game 16's film with a volume: as playRange's with a byte after the flags (as in the original;
    // what it is for is not).
    Movie& byteAfterFlags() {
        byteAfterFlags_ = true;
        return *this;
    }
    // Game 17's film (as in the original): no film kind; the layer, the pointer's mode, whether it hides at the end
    // and the play style, then the plays (or two between which they are drawn), a byte (0 in all of game 17's; its
    // other values take another way of drawing, not known), and the rest as game 15's with its volume; no scene to go
    // to is 32767.
    Movie& withoutKindWord() {
        noKindWord_ = true;
        return *this;
    }
    // Games 1 to 9's secondary movie (53), as fitted to every record of games 1 to 9: the film's name,
    // an overlay picture's name, a film-kind word in games 7 to 9 only (withKind), then the source, format,
    // has-overlay, rendering, scene-change kind (5 a change, 6 none), pointer-allowed and direction words, the first
    // and last frames, 15 frame flags (frame, label, value), 10 flags set at the end (label, value), a sound, the
    // scene change and the placements. Games 1 and 2 in their units (a head of 210 bytes).
    Movie& withEndFlags(bool withKind) {
        withEndFlags_ = true;
        kindWord_ = withKind;
        return *this;
    }
    // Game V01's secondary movie (53, `movie/loose-files`): 139 bytes and
    // entries of 66: the film's name, its palette's name, a table's name, a word kept and never read, the drawing kind
    // (1 the film drawn doubled, 2 as it is), the palette's first entry and count (put into the palette in force as the
    // film starts), the table kind (2: the table's picture drawn over the film; 1 in every record, so none), a word
    // the game keeps for after the change, the scene-change kind (5 a change), the pointer word, the direction (1
    // forward), the first and last frames, 10 flags set at the end (label and value words), the 34-byte sound, the
    // 11-byte change (see readPaletteSceneChange), the count and the entries (the scene's frame, the film's source and
    // the view's destination rectangles, and the table's two). No frame flags. Run as game 1's.
    Movie& palettedFilm() {
        withEndFlags_ = true;
        palettedFilm_ = true;
        return *this;
    }
    // playRange: game 15's, as endHide's with a play style (for a film with a volume, or interactive) and a
    // number of plays that may be drawn between two given ones.
    explicit Movie(bool layered = false, bool endHide = false, bool withVolume = false, bool playRange = false)
        : layered_(layered || endHide || playRange), endHide_(endHide || playRange), playRange_(playRange), withVolume_(withVolume) {}
    // (The film's track word is taken as the record is read: see Engine::filmTrackWord.)
    void readWith(In& in, Engine& e) override {
        read(in);
        // (Games 1 to 6: the film's end writes the record's rendering
        // word with its change; games 7 to 9 write none. See SceneChange::rendering.)
        if (withEndFlags_ && !palettedFilm_ && e.has(Feature::filmEndWritesRendering)) change_.rendering = renderingWord_;
        takeTrackWord(e);
    }
    void read(In& in) override {
        if (withEndFlags_) {
            readWithEndFlags(in);
            return;
        }
        if (noKindWord_) {
            readWithoutKind(in);
            return;
        }
        if (endHide_) {
            readWithEndHide(in);
            return;
        }
        if (layered_) {
            readLayered(in);
            return;
        }
        name_ = in.name();
        in.skip(4);  // container kind, size class
        hasSceneChange_ = in.u16() == 5;
        pointerWord_ = in.u16();  // whether the pointer stays usable (see execute)
        reverse_ = in.u16() == 2;
        first_ = in.u16();
        last_ = in.u16();
        change_.scene = uint16_t(in.s16());
        change_.frame = in.u16();
        change_.verticalOffset = in.u16();
        change_.continueSound = in.u16() != 0;
        startFlag_.label = in.s16();
        startFlag_.value = uint8_t(in.u16());
        frameFlags_.resize(in.u16());
        for (FrameFlag& f : frameFlags_) f.read(in);
        readPlacements(in, placements_, in.u16());
    }
    // (Games 1 to 9: see early. Frame flags of label -1 are empty slots. Games 1 to 5: the
    // record's sound is played on its channel as the film starts; at the end frame the film is held until that sound is
    // over (game 1 then stops the channel); then the 10 flags set at the end (label -1 skipped), then the scene change
    // when the kind is 5. Games 6 to 9: the record's sound is replaced by no sound as the record
    // starts, so it is never played and nothing is held; the 10 flags, then the change.)
    // (Game V01: see palettedFilm; no frame flags, and the direction 1 forward.)
    void readWithEndFlags(In& in) {
        name_ = in.name();
        if (palettedFilm_) {
            palette_ = in.name();
            in.name();  // (the table's name)
            in.skip(2);
            doubled_ = in.u16() == 1;
            paletteFirst_ = in.u16();
            paletteCount_ = in.u16();
            in.skip(2 + 2);  // (the table kind; the word kept for after the change)
        } else {
            in.name();  // the overlay picture
            if (kindWord_) in.skip(2);
            in.skip(2 + 2 + 2);  // source, format, has-overlay
            renderingWord_ = in.u16();
        }
        hasSceneChange_ = in.u16() == 5;
        pointerWord_ = in.u16();  // whether the pointer stays usable (see execute)
        const uint16_t direction = in.u16();
        reverse_ = palettedFilm_ ? direction != 1 : direction == 2;
        first_ = in.u16();
        last_ = in.u16();
        frameFlags_.clear();
        for (int i = 0; i < (palettedFilm_ ? 0 : 15); ++i) {
            FrameFlag f;
            f.read(in);
            if (f.flag.label != kNoFlag) frameFlags_.push_back(f);
        }
        endFlags_.clear();
        for (int i = 0; i < 10; ++i) {
            Flag f;
            f.label = in.s16();
            f.value = uint8_t(in.u16());
            if (f.label != kNoFlag) endFlags_.push_back(f);
        }
        ownSound_.readNormal(in);
        change_ = palettedFilm_ ? readPaletteSceneChange(in) : readSceneChange(in);
        placements_.resize(in.u16());
        for (Placement& p : placements_) {
            p.read(in);
            in.skip(32);  // (the overlay picture's, or one game's table's, source and destination rectangles)
        }
    }
    void readLayered(In& in) {
        name_ = in.name();
        layerWord_ = in.u16();  // its layer (see show)
        in.skip(2);  // the film's kind
        pointerWord_ = in.u16();  // whether the pointer stays usable (see execute)
        plays_ = in.u16();
        readFromFrames(in);
    }
    void readWithEndHide(In& in) {
        name_ = in.name();
        in.skip(2);  // the film's kind
        // The film's layer (games 14 to 16; see show). In game 16 the films of a scene number
        // theirs in order, under the puzzles drawn over them, so it is drawn there.
        const uint16_t layer = in.u16();
        if (byteAfterFlags_) drawZ_ = layer;
        layerWord_ = layer;
        pointerWord_ = in.u16();  // whether the pointer stays usable (14, 15) or is hidden (16, 2); see execute
        hideAtEnd_ = in.u16() != 0;
        // (playRange: the play style, in game 15: 1 lets the film go when its record stops, 2 leaves it
        // with the films' manager (see droppedWithScene), 3 is handed to the film's player (in no record).)
        if (playRange_ && playStyled_) playStyle_ = in.u16();
        plays_ = in.u16();
        if (playRange_ && plays_ == 0xFFFF) {
            fewestPlays_ = in.u16();
            mostPlays_ = in.u16();
            plays_ = fewestPlays_;
        }
        readFromFrames(in, withVolume_ || (playRange_ && playStyled_));
    }
    void readWithoutKind(In& in) {
        name_ = in.name();
        drawZ_ = in.u16();
        pointerWord_ = in.u16();  // the pointer's mode while it plays (2 hides it; see execute)
        hideAtEnd_ = in.u16() != 0;
        in.skip(2);  // the play style
        plays_ = in.u16();
        if (plays_ == 0xFFFF) {
            fewestPlays_ = in.u16();
            mostPlays_ = in.u16();
            plays_ = fewestPlays_;
        }
        drawWay_ = in.u8();
        readFromFrames(in, true);
        if (change_.scene == 0x7FFF) {
            change_.scene = kNoScene;
            hasSceneChange_ = false;
        }
    }
    void readFromFrames(In& in, bool volume = false) {
        const uint16_t first = in.u16(), last = in.u16();
        const auto order = [](uint16_t f) { return f == 0xFFFF ? -1L : f == 0xFFFE ? 0x7FFFFFFFL : long(f); };
        reverse_ = order(last) < order(first);
        firstSentinel_ = first == 0xFFFF;
        lastSentinel_ = last == 0xFFFE || last == 0xFFFF;
        first_ = firstSentinel_ ? 0 : first;
        last_ = lastSentinel_ ? 0xFFFF : last;
        change_.scene = uint16_t(in.s16());
        change_.frame = in.u16();
        hasSceneChange_ = change_.scene != kNoScene;
        if (volume) volume_ = std::min<uint8_t>(in.u8(), 100);
        volumeGiven_ = volume;
        frameFlags_.resize(in.u16());
        for (FrameFlag& f : frameFlags_) f.read(in);
        if (byteAfterFlags_) placeKind_ = in.u8();
        readPlacements(in, placements_, in.u16());
    }
    bool survivesNoArtScene() const override { return true; }
    // (Game 15: a film record of play style 2 torn down with its scene leaves its film, on the
    // frame it is on, held or playing, its sound going on, with the films' manager; see Engine::keepLooseFilm.)
    void droppedWithScene(Engine& e) override {
        if (!playRange_ || playStyle_ != 2 || !e.has(Feature::looseFilms) || done || state == State::Begin || !video_) return;
        e.keepLooseFilm(name_, std::move(video_), track_, uint32_t(std::max<int64_t>(shown_, 0)), held_, atEnd_, volume_, liveWord_);
    }
    std::string videoName() const override { return name_; }
    bool keepsPointerHidden() const override { return hidesPointer_; }
    void filmVolume(Engine& e, const std::string& name, uint8_t volume) override {
        if (lowerAscii(name) != lowerAscii(name_)) return;
        volume_ = volume;
        // (Games 14 to 18: the open film's track only, until the record starts it anew with its own word.)
        liveWord_ = e.filmVolumeWord(volume);
        if (liveWord_ < 0 || (video_ && !held_)) e.setFilmTrack(kChannel, volume, liveWord_);
    }
    bool namedMovieControl(Engine& e, const std::string& name, int command) override {
        // (Only a film already open is found, in game 15.)
        if (state == State::Begin || lowerAscii(name) != lowerAscii(name_)) return false;
        if (command == 0) {
            e.mixer().stop(kChannel);
            video_.reset();
            givePointerStepBack(e);
            finish();
        } else if (command == 1 && !held_) {
            held_ = true;
            heldAtMs_ = e.totalTimeMs();
            e.mixer().setVolume(kChannel, 0);
        } else if (command == 2 && held_) {
            held_ = false;
            startMs_ += e.totalTimeMs() - heldAtMs_;
            takenAtMs_ += e.totalTimeMs() - heldAtMs_;
            e.setFilmTrack(kChannel, volume_, liveWord_);
        } else if ((command == 3 || command == 4) && e.has(Feature::looseFilms)) {
            atEnd_ = command;  // (acted on at the last frame: see execute)
        } else if (command == 3) {
            plays_ = uint16_t(played_ + 1);  // this play is the last
        } else if (command == 4) {
            e.log("not run yet: a film held once its play ends (" + name_ + ")");
        }
        return true;
    }
    bool clipShowing(std::string& name, uint32_t& frame, Rect& area) const override {
        if (!video_ || shown_ < 0 || !placed_) return false;
        name = name_;
        frame = uint32_t(shown_);
        area = shownAt_;
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            // (playRange, in game 15: a number of plays drawn from the fewest up to, not including, the
            // most.)
            if (playRange_ && mostPlays_ > fewestPlays_) plays_ = krol::UniformInt<uint16_t>(fewestPlays_, uint16_t(mostPlays_ - 1))(e.random());
            // (Game 15: a film of this name the films' manager already holds, playing or paused,
            // is taken over on the frame it is on, a paused one staying paused, its sound going on as it was; it takes
            // this record's end frame, direction and count of plays, counted from 0. Only a film stopped or ended goes
            // to this record's start frame. See takeLooseFrame.)
            bool paused = false;
            const int64_t takenAt = playRange_ && e.has(Feature::looseFilms) ? e.looseFrame(name_, paused) : -1;
            try {
                Resources::ReadyVideo ready = e.resources().readyVideo(name_);
                video_ = std::move(ready.video);
                track_ = ready.sound;
                if (video_ && takenAt < 0) e.playFilmTrack(kChannel, ready.sound, volume_, liveWord_ = trackWord_);
            } catch (const Error& ex) {
                e.log("movie " + name_ + " could not be opened: " + ex.what());
                video_.reset();
            }
            if (!video_) e.log("movie " + name_ + " is not playable; skipping it");
            // (Games 13 to 15: a film record set to run again (kind 2)
            // is, once its film has started, made to run once, and its film's count of plays is set to none, so the
            // film plays round and round until something stops it. Games 14 and 15 then, only with the game INI's
            // hidden DebugOutput setting on (0 as shipped), show the film records' warning (its words from the
            // package) in the original's plain message box over the game, which goes on once it is closed: a warning
            // for the makers' data. The box is the framework's, with OK alone: its caption the application's title
            // (the one the condition loader's box takes, "conditions"/"caption"), its mark the exclamation mark the
            // framework gives such a box. Krolmeister's hidden DebugOutput setting logs it and shows it in the
            // platform's box (Engine::showProgramBox); with it off, nothing, as in the original.)
            if (video_ && repeats && filmMadeOnce(e.form<MadeOnceTypes>(Layout::madeOnceTypes), type)) {
                repeats = false;
                plays_ = 0;
                loopAlways_ = true;
                const std::string warning = e.placedText("program-error", "movie_multi_exec");
                if (e.debugOutput() && !warning.empty()) {
                    e.log("DebugOutput: the film records' warning box: " + warning);
                    e.showProgramBox(warning, e.placedText("conditions", "caption"), BoxShower::Mark::Warning);
                }
            }
            // (Game V01: the film's palette part put in force as it starts; see palettedFilm.)
            if (palettedFilm_ && paletteCount_ != 0) e.resources().applyPalette(palette_, paletteFirst_, paletteCount_);
            // (Game V01: the film's 8-bit surface is keyed by the boot's key index and drawn
            // keyed over the scene, as 51's and 50's are.)
            if (palettedFilm_ && video_) video_->setKeyIndex(e.boot().keyColorIndex);
            if (ownSoundPlays(e) && !silentName(ownSound_.name)) ownSound_.play(e);
            // (Game 1: as the film starts, the word that leaves the pointer's step out is kept
            // and set, cleared when the record's pointer word is 1, else set; it is put back as the film ends.)
            if (withEndFlags_ && !palettedFilm_ && e.has(Feature::filmPointerStepWord)) {
                pointerStepWas_ = e.pointerTravelLimitOff();
                pointerStepTaken_ = true;
                e.setPointerTravelLimitOff(pointerWord_ != 1);
            }
            // (Games 10 to 15: likewise with the mark that leaves their
            // pointer's step out; see Engine::filmPointerOff.)
            if (!withEndFlags_ && e.has(Feature::filmPointerMark)) {
                pointerStepWas_ = e.filmPointerOff();
                pointerStepTaken_ = true;
                e.setFilmPointerOff(pointerWord_ != 1);
            }
            // (Games 16 to 18: a film of pointer mode 2 raises the pointer's hide count
            // as it starts, lowered only when the record is torn down; see Record::keepsPointerHidden.)
            if (!withEndFlags_ && e.has(Feature::filmHidesPointer) && pointerWord_ == 2) hidesPointer_ = true;
            // (Games 1 to 9: the film's start sets the mark that takes the frame's menu
            // and help buttons off, and its end clears it; see Engine::setSecondaryFilmUp.)
            if (withEndFlags_ && !palettedFilm_ && e.has(Feature::secondaryFilmMark)) {
                e.setSecondaryFilmUp(true);
                pointerStepTaken_ = true;
            }
            e.setFlag(startFlag_);
            startMs_ = e.totalTimeMs();
            takenFrom_ = -1;
            if (takenAt >= 0 && video_) takeLooseFrame(e, uint32_t(takenAt), paused);
            state = State::Run;
            // If this clip leads to a scene that plays another, that one is made ready meanwhile.
            if (video_ && hasSceneChange_) e.prepareSceneVideo(change_.scene);
        }
        if (video_) video_->setHeld(held_);
        if (held_) {
            show(e);
            return;
        }
        const uint32_t count = video_ ? video_->frameCount() : 0;
        const uint32_t first = std::min<uint32_t>(first_, count ? count - 1 : 0);
        const uint32_t last = last_ > first && last_ < count ? last_ : (count ? count - 1 : 0);
        // (Game 15: a film taken over steps on from the frame it was on, a frame each frame
        // time, forward wrapping from the film's last frame to its first, backward one frame back, until it is on the
        // record's end frame; from there the record's own play goes on as at its end. Backward nothing wraps: the step
        // asks the player for the frame before, which takes the frame before the first as the first, so the film stops
        // on its first frame and stays there, its end frame never met unless it is the first.)
        if (video_ && takenFrom_ >= 0 && count > 0) {
            const uint32_t frameMs = std::max<uint32_t>(video_->frameTimeMs(), 1);
            const uint32_t from = uint32_t(takenFrom_) % count, end = reverse_ ? first : last;
            const bool never = reverse_ && end > from;
            const uint32_t toEnd = never ? UINT32_MAX : reverse_ ? from - end : (end + count - from) % count;
            const uint32_t moved = (e.totalTimeMs() - takenAtMs_) / frameMs;
            if (moved < toEnd) {
                const uint32_t at = reverse_ ? (moved < from ? from - moved : 0u) : (from + moved) % count;
                if (int64_t(at) != shown_) {
                    try {
                        if (e.drawing()) surface_ = std::make_shared<const Surface>(toSurface(video_->frame(at), false));
                    } catch (const Error& ex) {
                        e.log("movie " + name_ + " stopped decoding: " + ex.what());
                        video_.reset();
                        return;
                    }
                    shown_ = at;
                }
                show(e);
                return;
            }
            startMs_ = takenAtMs_ + toEnd * frameMs - (last - first) * frameMs;
            takenFrom_ = -1;
        }
        uint32_t step = video_ ? (e.totalTimeMs() - startMs_) / std::max<uint32_t>(video_->frameTimeMs(), 1) : 0;
        // (Game 15: a control's 3 or 4 is acted on once the film reaches its last frame: 3 stops
        // it there, as 0 does, and 4 holds it there, as 1 does.)
        int endCommand = 0;
        if (video_ && atEnd_ != 0 && first + step >= last) {
            endCommand = atEnd_;
            atEnd_ = 0;
            step = last - first;
        }
        if (video_ && (layered_ || loopAlways_) && endCommand == 0 && first + step > last && (plays_ == 0 || played_ + 1 < plays_)) {
            ++played_;  // (played again, from the start)
            startMs_ = e.totalTimeMs();
            if (placeKind_ == 2) randomPlaced_ = false;  // (see show: a new place each time round)
            // (The first frame is shown at once: a frame without the film let the picture behind show through
            // at each turn of a loop, as the beach's sea did in game 15.)
            step = 0;
        }
        if (!video_ || first + step > last) {
            if (ownSoundPlays(e) && !silentName(ownSound_.name)) {
                if (e.soundPlaying(ownSound_.channel)) {
                    show(e);  // (held at its end frame until the sound is over)
                    return;
                }
                e.stopSound(ownSound_.channel);
            }
            e.mixer().stop(kChannel);
            givePointerStepBack(e);
            for (const FrameFlag& f : frameFlags_) e.setFlag(f.flag);
            for (const Flag& f : endFlags_) e.setFlag(f);
            if (hasSceneChange_) {
                // The last frame stays up until the next scene has drawn, so that clips
                // that follow one another join without the picture behind showing through.
                show(e);
                e.changeScene(change_);
            }
            if (!hideAtEnd_) show(e, true);  // the last frame stays on screen, unless the record says it goes
            video_.reset();
            finish();
            return;
        }
        const uint32_t at = reverse_ ? last - step : first + step;
        if (int64_t(at) != shown_) {
            try {
                // (Game V01: a film of drawing kind 1 is drawn doubled; see palettedFilm.)
                if (e.drawing() && doubled_) surface_ = std::make_shared<const Surface>(doubledSurface(toSurface(video_->frame(at), false)));
                else if (e.drawing()) surface_ = std::make_shared<const Surface>(toSurface(video_->frame(at), false));
            } catch (const Error& ex) {
                e.log("movie " + name_ + " stopped decoding: " + ex.what());
                video_.reset();
                return;
            }
            shown_ = at;
        }
        for (const FrameFlag& f : frameFlags_) {
            if (f.frame >= 0 && uint32_t(f.frame) <= at) e.setFlag(f.flag);
        }
        show(e);
        if (endCommand == 3) {
            e.mixer().stop(kChannel);
            video_.reset();
            finish();
        } else if (endCommand == 4) {
            held_ = true;
            heldAtMs_ = e.totalTimeMs();
            e.mixer().setVolume(kChannel, 0);
        }
    }

protected:
    // (The film's track word, taken as the record is read: see Engine::filmTrackWord.)
    void takeTrackWord(Engine& e) { trackWord_ = e.filmTrackWord(volume_, volumeGiven_); }

private:
    // (Game 1: see execute.) The word that leaves the pointer's step out, put back as it was when the film started.
    void givePointerStepBack(Engine& e) {
        if (!pointerStepTaken_) return;
        pointerStepTaken_ = false;
        if (e.has(Feature::filmPointerStepWord)) e.setPointerTravelLimitOff(pointerStepWas_);
        if (e.has(Feature::filmPointerMark)) e.setFilmPointerOff(pointerStepWas_);
        e.setSecondaryFilmUp(false);  // (games 1 and 2: the film's end clears the mark; see execute)
    }
    // (Game 15: see execute.) The film's frame kept, with no clamp to this record's range: it steps on from there (see
    // execute); a paused film stays paused on it, its pause the control's (Krolmeister's hold).
    void takeLooseFrame(Engine& e, uint32_t frame, bool paused) {
        const uint32_t count = video_->frameCount();
        const uint32_t at = count ? std::min(frame, count - 1) : 0;
        takenFrom_ = int64_t(at);
        takenAtMs_ = e.totalTimeMs();
        played_ = 0;
        e.log("film " + name_ + " taken over from the films' manager on frame " + std::to_string(at) + (paused ? ", held" : ""));
        if (paused) {
            held_ = true;
            heldAtMs_ = e.totalTimeMs();
        }
        try {
            if (e.drawing()) surface_ = std::make_shared<const Surface>(toSurface(video_->frame(at), false));
            shown_ = at;
        } catch (const Error& ex) {
            e.log("movie " + name_ + " stopped decoding: " + ex.what());
            video_.reset();
        }
    }
    void show(Engine& e, bool hold = false) {
        placed_ = false;
        // (Games 13 to 16: a film, and an interactive film, is drawn at its record's layer:
        // the word after the name in game 13's record, the second in games 14's to 16's (game 15's film registers its
        // drawing with that word as its depth, game 16's film reports it as its layer); game 13's museum counter is
        // then drawn in front of the mascot. A later film the engine gives no layer of its record's is drawn at 8.)
        int32_t z = drawZ_ == kMovieZ && e.has(Feature::filmLayer8) ? kFilmLayer : drawZ_;
        if (e.has(Feature::filmLayerWord) && layerWord_ >= 0) z = layerWord_;
        for (const Placement& p : placements_) {
            if (p.frame != e.currentScene().frame) continue;
            if (!surface_) {  // nothing is being drawn; the clip still has its place
                shownAt_ = p.dest;
                placed_ = true;
                continue;
            }
            const Rect src = p.source.empty() ? surface_->bounds() : p.source;
            // (Game 16's film with a volume: with its byte 1 the film goes at a place chosen
            // at random within the frame's area, once; with 2, a new one each time it comes round to its end.)
            Rect dest = p.dest;
            if (byteAfterFlags_ && e.has(Feature::filmRandomPlace) && (placeKind_ == 1 || placeKind_ == 2)) {
                if (!randomPlaced_) {
                    randomPlaced_ = true;
                    const int32_t roomX = std::max(p.dest.width() - src.width(), 0), roomY = std::max(p.dest.height() - src.height(), 0);
                    randomX_ = roomX > 0 ? krol::UniformInt<int32_t>(0, roomX - 1)(e.random()) : 0;
                    randomY_ = roomY > 0 ? krol::UniformInt<int32_t>(0, roomY - 1)(e.random()) : 0;
                }
                dest = Rect{p.dest.left + randomX_, p.dest.top + randomY_, p.dest.left + randomX_ + src.width(), p.dest.top + randomY_ + src.height()};
            }
            if (hold) {
                // (Held from the next frame on, and drawn in this one too: held pictures are laid down before the
                // records run, so without it the frame the film ends in showed what is behind it, a placeholder
                // test card in one of game 15's close-ups.)
                e.holdPicture({z, surface_, src, dest.left, dest.top});
                e.draw({z, surface_, src, dest.left, dest.top});
            } else {
                e.releaseHeld();  // this film has a frame up: one held from the scene before can go
                e.draw({z, surface_, src, dest.left, dest.top});
            }
            shownAt_ = Rect{dest.left, dest.top, dest.left + src.width(), dest.top + src.height()};
            placed_ = true;
        }
    }

    static constexpr int kChannel = kFilmSoundChannel;
    static constexpr int32_t kMovieZ = 1000, kFilmLayer = 8;
    int32_t drawZ_ = kMovieZ;
    int32_t layerWord_ = -1;  // (games 13 to 15) the layer word of the record, -1 for none
    using FrameFlag = FilmFrameFlag;
    using Placement = FilmPlacement;

    std::string name_;
    bool layered_ = false, endHide_ = false, playRange_ = false, withVolume_ = false, hideAtEnd_ = false;
    bool playStyled_ = false;  // playRange: a film with a volume, or interactive, which has a play style
    uint16_t playStyle_ = 1;   // (playRange: 1 the film let go as the record stops, 2 left with the films' manager)
    std::shared_ptr<const Sound> track_;  // (playRange: the film's track, for a film left with the films' manager)
    bool withEndFlags_ = false, kindWord_ = false;  // games 1 to 9 (see early)
    uint16_t renderingWord_ = 0;              // (games 1 to 9) the rendering word (see readWith)
    bool palettedFilm_ = false, doubled_ = false;      // (game V01: see palettedFilm)
    std::string palette_;
    uint16_t paletteFirst_ = 0, paletteCount_ = 0;
    std::vector<Flag> endFlags_;              // (games 1 to 9) the flags set at the end (see readWithEndFlags)
    SoundRef ownSound_;                     // (games 1 to 9) the record's sound (see readWithEndFlags)
    uint16_t pointerWord_ = 1;                // whether the pointer stays usable (1), or (16 to 18) its mode
    bool pointerStepWas_ = false, pointerStepTaken_ = false;  // (games 1, 10 to 15: see givePointerStepBack)
    bool hidesPointer_ = false;               // (games 16 to 18: see keepsPointerHidden)
    // (Games 1 to 5: the record's own sound plays; see readWithEndFlags.)
    bool ownSoundPlays(const Engine& e) const { return withEndFlags_ && e.has(Feature::filmRecordOwnSound); }
    bool noKindWord_ = false;
    uint8_t drawWay_ = 0;  // (game 17's byte after the plays; see withoutKindWord)
    bool byteAfterFlags_ = false;  // game 16's: see byteAfterFlags
    uint8_t placeKind_ = 0;        // (game 16) that byte: where the film is placed (see show)
    bool randomPlaced_ = false;
    int32_t randomX_ = 0, randomY_ = 0;
    uint16_t fewestPlays_ = 0, mostPlays_ = 0;  // playRange: when the number of plays is drawn
    bool firstSentinel_ = false, lastSentinel_ = false;
    uint8_t volume_ = 100;
    bool volumeGiven_ = false;  // (whether the record has a volume byte)
    int32_t trackWord_ = -1, liveWord_ = -1;  // (the track's Bink word: the record's, and the open film's)
    uint16_t plays_ = 1, played_ = 0;
    bool loopAlways_ = false;  // (games 13 to 15) a film record set to run again: its film plays round (see execute)
    int atEnd_ = 0;  // (game 15) a control's 3 or 4, waiting for the last frame
    bool hasSceneChange_ = false, reverse_ = false;
    uint16_t first_ = 0, last_ = 0;
    SceneChange change_;
    Flag startFlag_;
    std::vector<FrameFlag> frameFlags_;
    std::vector<Placement> placements_;
    std::unique_ptr<Video> video_;
    std::shared_ptr<const Surface> surface_;
    int64_t shown_ = -1;
    uint32_t startMs_ = 0;
    bool held_ = false;  // held by a control record naming the film
    uint32_t heldAtMs_ = 0;
    int64_t takenFrom_ = -1;  // (game 15) the frame a film taken over was on, while it steps on to the end frame
    uint32_t takenAtMs_ = 0;
    Rect shownAt_;
    bool placed_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_movies.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Places to click that follow a clip as it plays, emulating the original's behavior. A file
// beside the scripts lists, for frames of one clip, the places on that frame and optionally the
// whole picture as a "missed" place; the record gives the flags they set and the pointer shapes
// they show. It attaches itself to that clip when the scene's movie record plays it, and is done
// when the clip is.
class InteractiveVideo : public Record {
public:
    void read(In& in) override { throw Error("interactive video read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        file_ = in.name();
        in.skip(2);  // switches on the developers' own display of the places
        for (auto& [flag, value] : flags_) {
            flag = in.s16();
            value = in.s16();
        }
        for (uint16_t& c : cursors_) c = in.u16();
        readFile(e);
    }
    // Game 13's form, which follows a film record of its own (see InteractiveMovie): the file's name, a switch
    // for the developers' display of the places, and sets of places, each with the flag a click sets and the pointer
    // shape shown. A place in the file names its set; the rest of the picture is never a place.
    void readNumberedSets(In& in, Engine& e) {
        partOfMovie_ = true;
        file_ = in.name();
        in.skip(1);
        const uint16_t sets = in.u16();
        for (uint16_t i = 0; i < sets; ++i) {
            const int16_t id = in.s16();
            const int16_t label = in.s16();
            const uint8_t value = in.u8();
            const int16_t shape = in.s16();
            // (Game 13: the sets are kept by their number with no upper limit.)
            if (id < 0) {
                e.log("interactive video: set " + std::to_string(id) + " is out of range; left out");
                continue;
            }
            if (size_t(id) >= flags_.size()) {
                flags_.resize(size_t(id) + 1, {kNoFlag, int16_t(0)});
                setCursors_.resize(size_t(id) + 1, int16_t(-1));
            }
            flags_[size_t(id)] = {label, value};
            setCursors_[size_t(id)] = shape;
        }
        readFile(e);
    }
    // Game 14's form: the sets are named, not numbered, and the places are in a file of a newer kind kept
    // in the archive under the bare name (a loose file with the .iv ending is taken first), for the film `clip`.
    void readNamedSets(In& in, Engine& e, const std::string& clip) {
        partOfMovie_ = true;
        sceneAreas_ = true;
        file_ = in.name();
        in.skip(1);
        const uint16_t sets = in.u16();
        for (uint16_t i = 0; i < sets; ++i) {
            const std::string name = in.name();
            const int16_t label = in.s16();
            const uint8_t value = in.u8();
            const int16_t shape = in.s16();
            if (i >= flags_.size()) {
                e.log("interactive video: more sets than places for them; " + name + " left out");
                continue;
            }
            setNames_.push_back(lowerAscii(name));
            flags_[i] = {label, value};
            setCursors_[i] = shape;
        }
        clip_ = clip;
        readNamedSetFile(e);
    }
    void execute(Engine& e) override {
        // (Games 11 and 13: the item in hand as the record starts is remembered, for the
        // pointer shape 200, which shows that item's own pointer.)
        if (!remembered_) {
            remembered_ = true;
            startItem_ = e.heldItem();
        }
        state = State::Run;
        hasHotspot = false;
        cursorItem = -1;
        cursorPlain = false;
        now_ = nullptr;
        boundToClipArea_ = !partOfMovie_ && e.has(Feature::filmClipArea);
        std::string name;
        uint32_t frame = 0;
        if (!e.clipShowing(name, frame, clipArea_) || lowerAscii(name) != lowerAscii(clip_)) {
            if (attached_) finish();  // the clip is over
            return;
        }
        attached_ = true;
        // (Games 10 and 11: while the film plays, with the record's first pointer 200 the
        // remembered item is taken out of the inventory and put back in hand whenever it is not there.)
        if (!partOfMovie_ && e.has(Feature::filmKeepsItemInHand) && cursors_[0] == kItemPointer && startItem_ != -1 && e.heldItem() != startItem_ &&
            e.hasItem(startItem_)) {
            e.setHeldItem(startItem_);
        }
        for (const Frame& f : frames_) {
            if (f.frame == frame) now_ = &f;
        }
        if (!now_ || now_->places.empty()) return;
        // The pointer shows the first place's shape while over it. (Game 13 on, games 13 and
        // 14: the place under the pointer, the first of the frame's that holds it, gives its own set's shape.)
        // (Games 10 and 11: the same, each place giving its set's shape, lit.)
        const Place* p = &now_->places.front();
        int32_t px = 0, py = 0;
        if ((partOfMovie_ || boundToClipArea_) && e.pointerInView(px, py)) {
            for (const Place& q : now_->places) {
                if (moved(q.area).contains(px, py)) {
                    p = &q;
                    break;
                }
            }
        }
        hasHotspot = true;
        hotspot = moved(p->area);
        cursor = p->cursor >= 0 && size_t(p->cursor) < cursors_.size() ? cursors_[size_t(p->cursor)] : uint16_t(kCursorHotspot);
        if (partOfMovie_ && p->flag >= 0 && size_t(p->flag) < setCursors_.size() && setCursors_[size_t(p->flag)] >= 0)
            cursor = uint16_t(setCursors_[size_t(p->flag)]);
        if (cursor == kItemPointer && startItem_ != -1) cursorItem = startItem_;
        // (Games 10 and 11: a place whose set is -1 writes no shape, so the frame's own pointer
        // stays, the plain arrow or the held item's pointer, unlit; the place still counts as under the pointer.)
        if (boundToClipArea_ && p->cursor < 0) cursorPlain = true;
    }
    // (Games 10 and 11: outside every place but inside the clip, a frame with a whole entry
    // gives that entry's set's shape as it is, in the plain look, 200 too (no item is looked at there: it is the
    // pointer table's entry 200); a set of -1 gives none.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (!boundToClipArea_ || !attached_ || !now_ || !now_->hasWhole || !clipArea_.contains(x, y)) return -1;
        for (const Place& q : now_->places) {
            if (moved(q.area).contains(x, y)) return -1;
        }
        if (now_->wholeCursor < 0 || size_t(now_->wholeCursor) >= cursors_.size()) return -1;
        return int32_t(cursors_[size_t(now_->wholeCursor)]);
    }
    bool partLit(int32_t x, int32_t y) const override {
        (void)x, (void)y;
        return false;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (!attached_ || !now_) return false;
        for (const Place& p : now_->places) {
            if (!moved(p.area).contains(x, y)) continue;
            set(e, p.flag, "a place");
            return true;
        }
        if (!now_->hasWhole || !clipArea_.contains(x, y)) return false;
        set(e, now_->wholeFlag, "the rest of the picture");
        return true;
    }

private:
    struct Place {
        Rect area;  // within the clip's picture
        int16_t flag = -1, cursor = -1;
    };
    struct Frame {
        uint16_t frame = 0;
        bool hasWhole = false;
        int16_t wholeFlag = -1, wholeCursor = -1;
        std::vector<Place> places;
    };

    void readFile(Engine& e) {
        const Bytes listed = e.resources().looseFile(file_ + ".iv");
        if (listed.empty()) {
            e.log("interactive video: no file named " + file_ + ".iv");
            return;
        }
        In iv(listed);
        clip_ = iv.name();
        frames_.resize(iv.u32());
        for (Frame& f : frames_) {
            f.frame = iv.u16();
            f.places.resize(iv.u16());
            f.hasWhole = iv.u8() != 0 && !partOfMovie_;
            f.wholeFlag = iv.s16();
            f.wholeCursor = iv.s16();
            for (Place& p : f.places) {
                const int32_t set = iv.s32();  // (the place's set, in game 13)
                p.area = iv.rect();
                p.flag = iv.s16();
                p.cursor = iv.s16();
                if (partOfMovie_) {
                    p.flag = set >= 0 && size_t(set) < flags_.size() ? int16_t(set) : int16_t(-1);
                    p.cursor = -1;
                }
            }
        }
    }
    // The newer file, in games 14 to 16: a tag, a version (1, 1), the sets, each a name and a
    // four-byte word not used in play (a color, as the files' values go), kept in the file's order and given the flag
    // and pointer of the record's set of the same name; then, unless the last frame is -1, frames up to that last one,
    // each with its places (a set by its place in that order, and a rectangle). Strings are written with their length
    // first, seven bits to a byte.
    void readNamedSetFile(Engine& e) {
        Bytes data = e.resources().looseFile(file_ + ".iv");
        if (data.empty() && e.resources().has(file_)) data = e.resources().data(file_);
        if (data.empty()) {
            e.log("interactive video: no file named " + file_);
            return;
        }
        In iv(data);
        const auto text = [&iv]() {
            uint32_t length = 0;
            for (int shift = 0; shift < 35; shift += 7) {
                const uint8_t b = iv.u8();
                length |= uint32_t(b & 0x7F) << shift;
                if (!(b & 0x80)) break;
            }
            std::string out;
            for (uint32_t i = 0; i < length && iv.remaining() > 0; ++i) out.push_back(char(iv.u8()));
            return out;
        };
        if (text() != "IVDataHI" || iv.s32() != 1 || iv.s32() != 1) {
            e.log("interactive video: " + file_ + " is not of the kind known");
            return;
        }
        // Each set of the file, as the record's own number for it.
        std::vector<int16_t> toRecord(size_t(std::max<int32_t>(iv.s32(), 0)), int16_t(-1));
        for (int16_t& which : toRecord) {
            const std::string name = lowerAscii(text());
            iv.s32();  // (the word not used in play)
            for (size_t i = 0; i < setNames_.size(); ++i) {
                if (setNames_[i] == name) which = int16_t(i);
            }
            if (which < 0) KROL_FALLBACK("chunk.ivideo.set_unmatched", file_ + " " + name);
        }
        const int32_t lastFrame = iv.s32();
        while (lastFrame >= 0 && iv.remaining() >= 8) {
            Frame f;
            const int32_t frame = iv.s32();
            f.frame = uint16_t(frame);
            f.places.resize(size_t(std::max<int32_t>(iv.s32(), 0)));
            for (Place& p : f.places) {
                const int32_t set = iv.s32();
                p.area = iv.rect();
                p.flag = set >= 0 && size_t(set) < toRecord.size() ? toRecord[size_t(set)] : int16_t(-1);
                p.cursor = -1;
            }
            frames_.push_back(std::move(f));
            if (frame >= lastFrame) break;
        }
    }
    // A place's area where the game draws: in game 14's file the areas are the scene's own already (the
    // roach film's places lie within its picture only so); before, they are the film's, moved with it. (Game 13
    // tests its places as game 14 does, at the pointer's own place with nothing added for the film.)
    Rect moved(const Rect& r) const {
        if (sceneAreas_ || partOfMovie_) return r;
        return Rect{r.left + clipArea_.left, r.top + clipArea_.top, r.right + clipArea_.left, r.bottom + clipArea_.top};
    }
    void set(Engine& e, int16_t which, const char* what) {
        if (which < 0 || size_t(which) >= flags_.size() || flags_[size_t(which)].first == kNoFlag) return;
        e.setFlag(flags_[size_t(which)].first, uint8_t(flags_[size_t(which)].second));
        e.log(std::string("interactive video: ") + what + " was clicked");
    }

    static constexpr uint16_t kItemPointer = 200;  // the pointer shape that shows the remembered item's own pointer
    std::string file_, clip_;
    std::vector<std::pair<int16_t, int16_t>> flags_ = std::vector<std::pair<int16_t, int16_t>>(15, {int16_t(0), int16_t(0)});
    std::array<uint16_t, 5> cursors_{};
    bool partOfMovie_ = false, sceneAreas_ = false;
    bool remembered_ = false;
    int16_t startItem_ = -1;
    std::vector<int16_t> setCursors_ = std::vector<int16_t>(15, int16_t(-1));
    std::vector<std::string> setNames_;
    std::vector<Frame> frames_;
    const Frame* now_ = nullptr;
    Rect clipArea_;
    bool attached_ = false;
    bool boundToClipArea_ = false;  // games 10 and 11's form
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_movies.inc).
    void facts(std::vector<Fact>& out) const override;
    std::string testText(const std::string& name) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 13's interactive film: a film record with the places to click that follow it in the same record.
class InteractiveMovie : public Movie {
public:
    // namedSets: game 14's, whose film part is that version's film record and whose places are in its newer file.
    // noKindWord: game 17's, whose film part is game 17's film record.
    explicit InteractiveMovie(bool namedSets = false, bool playRange = false, bool noKindWord = false)
        : Movie(!namedSets && !playRange && !noKindWord, namedSets, false, playRange || noKindWord), namedSets_(namedSets || playRange || noKindWord) {
        if (playRange) playStyled();
        if (noKindWord) withoutKindWord();
    }
    void read(In& in) override { throw Error("interactive video read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        Movie::read(in);
        takeTrackWord(e);
        if (namedSets_) places_.readNamedSets(in, e, videoName());
        else places_.readNumberedSets(in, e);
    }
    void execute(Engine& e) override {
        Movie::execute(e);
        if (done || state == State::Begin) {  // (the film is over)
            hasHotspot = false;
            return;
        }
        places_.execute(e);
        hasHotspot = places_.hasHotspot;
        hotspot = places_.hotspot;
        cursor = places_.cursor;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override { return places_.tap(e, x, y); }

private:
    bool namedSets_ = false;
    InteractiveVideo places_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_movies.inc).
    void facts(std::vector<Fact>& out) const override;
    std::string testText(const std::string& name) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// A character who idles in a scene, emulating the original's behavior: one clip in three parts.
// The first part loops. When the pointer comes over the character the second part plays and
// rests on its last frame (the character turns to look); when the pointer leaves, the clip runs
// backward from where it is to the start of the loop. A click on the character leads to another
// scene, usually the conversation.
class SecondaryVideo : public Record {
public:
    // early: games 1 to 9's, with no frame-flag count after the byte (games 1 and 2 in their units);
    // the byte is the later games' push-scene byte, in games 1 to 9.
    // palettedFilm: game V01's 51 and 52 (`secondary-video/loose-files`): game 1's form with a third name after
    // the palette's (a table's), the first palette entry and the count of entries the film's palette sets after the
    // first two words (the film starting puts them into the palette in force), and the 10-byte change (see
    // readPaletteSceneChange). Of the two words: the first is kept and never read;
    // the second is the drawing kind (1 the film drawn doubled, 2 as it is). The word after the palette's count is the
    // table kind: with 2 the table's picture (a loose BMP of the art folder, keyed by the boot's key color index) is
    // drawn over each frame of the film, from the entry's third rectangle to its fourth (in the scene's space).
    explicit SecondaryVideo(bool noFrameFlagCount = false, bool palettedFilm = false) : noFrameFlagCount_(noFrameFlagCount), palettedFilm_(palettedFilm) {}
    void read(In& in) override {
        name_ = in.name();
        palette_ = in.name();  // a palette, for the older picture kind
        if (palettedFilm_) {
            table_ = in.name();
            in.skip(2);
            doubled_ = in.u16() == 1;
            paletteFirst_ = in.u16();
            paletteCount_ = in.u16();
            tableShown_ = in.u16() == 2;
        } else {
            in.skip(6);
        }
        startsAtEnd_ = in.u16() == 2;
        clickable_ = in.u16() == 2;
        loopFirst_ = in.u16();
        loopLast_ = in.u16();
        hoverFirst_ = in.u16();
        hoverLast_ = in.u16();
        endFirst_ = in.u16();
        endLast_ = in.u16();
        change_ = palettedFilm_ ? readPaletteSceneChange(in, false) : readSceneChange(in);
        pushScene_ = in.u8() == 1;
        frameFlags_.resize(noFrameFlagCount_ ? 0 : in.u16());
        placements_.resize(in.u16());
        for (FrameFlag& f : frameFlags_) f.read(in);
        for (Placement& p : placements_) {
            p.frame = in.u16();
            p.source = in.rect();
            p.dest = in.rect();
            p.tableSource = in.rect();
            p.tableDest = in.rect();
        }
    }
    std::string character() const override { return name_; }
    void execute(Engine& e) override {
        if (state == State::Trigger) {
            if (pushScene_) e.pushScene();
            e.changeScene(change_);
            finish();
            return;
        }
        if (state == State::Begin) {
            state = State::Run;
            try {
                video_ = e.resources().readyVideo(name_).video;
            } catch (const Error& ex) {
                e.log("idle clip " + name_ + " could not be opened: " + ex.what());
            }
            if (!video_) {
                e.log("idle clip " + name_ + " is not playable; skipping it");
                finish();
                return;
            }
            // (Game V01: put in force and kept, as the way back from its map puts it in again; see
            // Engine::putFilmPaletteInForce.)
            if (palettedFilm_ && paletteCount_ != 0) e.putFilmPaletteInForce(this, palette_, paletteFirst_, paletteCount_);
            // (Game V01: the film's 8-bit surface is keyed by the boot's key index itself, so
            // only pixels of that index are dropped, whatever color other entries share.)
            if (palettedFilm_) video_->setKeyIndex(e.boot().keyColorIndex);
            // (Game V01: the table's picture loaded as the film starts, after its palette; see the constructor.)
            if (palettedFilm_ && tableShown_) {
                try {
                    tablePicture_ = e.resources().imageKeyedByIndex(table_, e.boot().keyColorIndex);
                } catch (const Error& ex) {
                    e.log("idle clip " + name_ + "'s table " + table_ + " could not be loaded: " + ex.what());
                }
            }
            at_ = startsAtEnd_ ? endFirst_ : loopFirst_;
            part_ = startsAtEnd_ ? Part::End : Part::Loop;
            lastStepMs_ = e.totalTimeMs();
        }
        // Where the character is drawn on this background frame, which is also where it is clicked.
        const Placement* placed = nullptr;
        for (const Placement& p : placements_) {
            if (p.frame == e.currentScene().frame) placed = &p;
        }
        hasHotspot = placed != nullptr;
        if (!placed) return;
        // (Games 1 to 9: each run that finds a placement for the frame
        // shown writes 1 into the main-rendering word as it draws it.)
        if (e.rendersByRecordWordsKeepScreen()) e.setMainRendering(true);
        hotspot = placed->dest;
        // (Games 10 and 11: only a record whose fifth header number is 2 takes the frame's
        // placement as its click place; any other leaves the clip with no place to click or hover.)
        if (e.has(Feature::clipPlaceByHeader) && !clickable_) hasHotspot = false;
        int32_t x = 0, y = 0;
        const bool over = hasHotspot && e.pointerInView(x, y) && hotspot.contains(x, y);
        if (over && part_ == Part::Loop) {
            part_ = Part::Hover;
            at_ = hoverFirst_;
            lastStepMs_ = e.totalTimeMs();
        }
        const uint32_t frameMs = std::max<uint32_t>(video_->frameTimeMs(), 1);
        while (e.totalTimeMs() - lastStepMs_ >= frameMs) {
            lastStepMs_ += frameMs;
            step(over);
            for (const FrameFlag& f : frameFlags_) {
                if (f.frame == int32_t(at_)) e.setFlag(f.flag);
            }
        }
        const uint32_t frame = std::min<uint32_t>(at_, video_->frameCount() ? video_->frameCount() - 1 : 0);
        if (int64_t(frame) != shown_) {
            try {
                // The character stands on the key color, which lets the scene show around it.
                if (e.drawing()) {
                    const CharacterFilmKey key = e.form<CharacterFilmKey>(Layout::characterFilmKey);
                    Surface keyed = toSurface(video_->frame(frame), key != CharacterFilmKey::pixelWord565);
                    // (Game V01: the film comes keyed by its index (see Begin above). A film of drawing kind 1 is
                    // drawn doubled.)
                    if (palettedFilm_) {
                        if (doubled_) keyed = doubledSurface(keyed);
                    } else
                    // (Games 11 and 12: their keyed copy of the clip drops only the pixels
                    // exactly equal to the key, in 16-bit color, and cuts no rim; so games 10 to 12 show the fringe.
                    // Games 2 to 9: the same exact-key copy, no rim. Game 1:
                    // a pixel is dropped when either byte of its 16-bit form equals the same byte
                    // of the key's, no rim. The 16-bit form is the game's own: the film's 5-5-5 pixels and the
                    // summary's key put into the display's layout, each 5-bit channel shifted to its place and a 6-bit
                    // one taking the 5-bit value doubled; the display's layout is 5-6-5 on current Windows. Game 13
                    // to 15 map no record to this class: their idle people are random films and films, see RandomMovie
                    // and Movie.)
                    if (key == CharacterFilmKey::pixelWord565) {
                        const auto word565 = [](uint32_t p) {
                            const uint32_t r5 = (p & 0xFFu) >> 3, g5 = ((p >> 8) & 0xFFu) >> 3, b5 = ((p >> 16) & 0xFFu) >> 3;
                            return uint16_t((r5 << 11) | ((g5 << 1) << 5) | b5);
                        };
                        const uint16_t key = word565(kKeyColor);
                        for (uint32_t& p : keyed.pixels) {
                            const uint16_t w = word565(p);
                            if ((w & 0xFF00u) == (key & 0xFF00u) || (w & 0x00FFu) == (key & 0x00FFu)) p = 0;
                        }
                    } else if (key == CharacterFilmKey::none) {
                        clearKeyRim(keyed);
                    }
                    surface_ = std::make_shared<const Surface>(std::move(keyed));
                }
                shown_ = frame;
            } catch (const Error& ex) {
                e.log("idle clip " + name_ + " stopped decoding: " + ex.what());
                finish();
                return;
            }
        }
        if (surface_) {
            const Rect src = placed->source.empty() ? surface_->bounds() : placed->source;
            const int32_t z = depth(e);
            const Drawable d{z, surface_, src, placed->dest.left, placed->dest.top};
            // (Games 1 to 12 and game V01: the clip's own entry of the screen table, at its
            // depth (see depth) and before every record's entry there (the records take the entries after it: from 27
            // in game 1, 29 in games 2 to 9, 23 in game 10, 24 in game 11; game V01's records have no entries),
            // first puts the scene's background back over the placement's destination rectangle (clipped to the
            // view), then draws the clip keyed. So inside that rectangle the overlays of lesser depth are wiped while
            // the clip shows; overlays at its depth and more lie over the character. Every record keeps its own depth.)
            Drawable restore{z, nullptr, placed->dest, placed->dest.left, placed->dest.top};
            restore.background = true;
            restore.sub = -1;
            e.drawFirstInLayer(restore);
            e.drawFirstInLayer(d);
        }
        // (Game V01: the table's picture over the film, see the constructor; the same entry draws it after the clip.)
        if (palettedFilm_ && tablePicture_ && !placed->tableSource.empty()) {
            e.draw({depth(e), tablePicture_, placed->tableSource, placed->tableDest.left, placed->tableDest.top});
        }
    }

private:
    enum class Part { Loop, Hover, Back, End };
    using FrameFlag = FilmFrameFlag;
    struct Placement {
        uint16_t frame = 0;
        Rect source, dest;
        Rect tableSource, tableDest;  // (game V01: the table's, see the constructor)
    };

    void step(bool over) {
        switch (part_) {
            case Part::Loop:
                if (++at_ > loopLast_) at_ = loopFirst_;
                break;
            case Part::Hover:
                if (++at_ > hoverLast_) at_ = hoverLast_;
                if (!over) part_ = Part::Back;
                break;
            case Part::Back:
                if (at_ <= loopFirst_) {
                    at_ = loopFirst_;
                    part_ = Part::Loop;
                } else {
                    --at_;
                }
                break;
            case Part::End:
                if (++at_ > endLast_) at_ = endLast_;
                break;
        }
    }

    // The clip's depth: under an overlay whose record gives a greater one (a desk's front that hides the
    // character's legs is such an overlay, at depth 11 where the scene's other overlays have 10). The record
    // has no depth of its own. (Games 2 to 12: the idle clip is drawn by its own entry of
    // the screen table, at depth 11, before any record's entry at 11, with the background put back under its
    // rectangle first; see execute. Game 1: the same at depth 8, where its films' entries
    // lie; game V01: the same at depth 9, its films' depth. Games 13 to 15 map no record
    // to this class.)
    static int32_t depth(const Engine& e) {
        return e.layout(Layout::characterFilmDepth);
    }

    bool noFrameFlagCount_ = false;
    bool palettedFilm_ = false;
    std::string name_, palette_;
    uint16_t paletteFirst_ = 0, paletteCount_ = 0;  // (game V01)
    std::string table_;                             // (game V01: see the constructor)
    bool tableShown_ = false, doubled_ = false;
    std::shared_ptr<const Surface> tablePicture_;
    bool startsAtEnd_ = false, pushScene_ = false, clickable_ = false;
    uint16_t loopFirst_ = 0, loopLast_ = 0, hoverFirst_ = 0, hoverLast_ = 0, endFirst_ = 0, endLast_ = 0;
    SceneChange change_;
    std::vector<FrameFlag> frameFlags_;
    std::vector<Placement> placements_;
    std::unique_ptr<Video> video_;
    std::shared_ptr<const Surface> surface_;
    Part part_ = Part::Loop;
    uint32_t at_ = 0, lastStepMs_ = 0;
    int64_t shown_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_movies.inc).
    void places(std::vector<Place>& out) const override;
    void facts(std::vector<Fact>& out) const override;
    std::string testText(const std::string& name) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Short clips strung together by chance, emulating the original's behavior: each clip names the
// clips that may follow it, each with a weight, and a weight for resting on its last frame for a
// random time before choosing again. A character that shifts about while it waits is made this way.
class RandomMovie : public Record {
public:
    explicit RandomMovie(bool layered = false, bool hasVolume = false, bool namedLists = false, bool noKindWord = false, bool clipFlags = false)
        : layered_(layered || hasVolume || namedLists || noKindWord || clipFlags), hasVolume_(hasVolume || namedLists || noKindWord || clipFlags), namedLists_(namedLists || noKindWord || clipFlags), noKindWord_(noKindWord || clipFlags),
          clipFlags_(clipFlags) {}
    // (The clips' track word is taken as the record is read: see Engine::filmTrackWord.)
    void readWith(In& in, Engine& e) override {
        read(in);
        trackWord_ = e.filmTrackWord(volume_, hasVolume_);
    }
    void read(In& in) override {
        if (layered_) {
            readLayered(in);
            return;
        }
        start_ = in.name();
        pointerWord_ = in.u16();  // (games 10 and 11: the pointer word; see execute)
        clips_.resize(in.u16());
        placements_.resize(in.u16());
        for (Clip& c : clips_) {
            c.name = in.name();
            c.first = in.u16();
            c.last = in.u16();
            c.restMinMs = in.u32();
            c.restMaxMs = in.u32();
            c.restWeight = in.s16();
            c.next.resize(in.u16());
            for (Next& n : c.next) {
                n.name = in.name();
                n.weight = in.s16();
            }
        }
        for (Placement& p : placements_) {
            p.read(in);
        }
    }
    // Game 13's form (`movie:random/phone-camera`, and `secondary-video:fidget/phone-camera` for a person idling). A
    // clip's chance of resting is a percentage; a following clip's weight of -1 gives each an equal share (game 13
    // has no other codes below zero: the pointer is answered by the turn clip). A person's record
    // adds a clip of turning to the player, played while the pointer is over them, and the scene their
    // conversation opens in (9999 for none). After the layer, a word and a sound channel (-1 for none): in
    // game 13, once a clip and its rest are over (and the pointer is not over the person), the next clip is
    // chosen only while that channel plays; the clip waits on its last frame meanwhile.
    // Game 14's form: the film's kind before the layer; no clip of turning to the player; a sound channel (-1: none)
    // that must be playing before a clip may give way to another (games 14, 15 and 16: the word is passed to their "is
    // this channel playing" test), a person's pointer shape and conversation scene, a volume, and after the placements
    // a picture laid over the film where the record places it on each background frame (the scene's foreground, in
    // front of the person).
    // Game 16's: first the name under which other records leave it lists of clips to play next; then no picture laid
    // over the film.
    // Game 17's: as game 16's with no film's kind, a sound channel (none: 65535) while which alone a new clip is
    // picked, the pointer's shape and conversation scene (none: 32767) and a volume; the counts of clips, of following
    // clips and of placements as signed words. The clip to start with "random_movie" picks one.
    // Game 18's: as game 17's, each clip with a flag before its two frames, set while the clip plays and cleared as it
    // ends (-1 for none).
    void readLayered(In& in) {
        if (namedLists_) listName_ = in.name();
        start_ = in.name();
        if (hasVolume_ && !noKindWord_) in.skip(2);  // the film's kind
        layerWord_ = in.u16();          // (its layer; see show)
        in.skip(2);                     // the pointer's mode (a random film's is never read)
        if (hasVolume_ && !noKindWord_) gateFlag_ = in.s16(); else soundGate_ = in.u16();
        if (hasVolume_) {
            talkCursor_ = in.s16();
            talk_.scene = in.u16();
            talk_.frame = in.u16();
            if (noKindWord_ && talk_.scene == 0x7FFF) talk_.scene = kNoScene;
            volume_ = std::min<uint8_t>(in.u8(), 100);
        }
        const auto count = [&] { return noKindWord_ ? size_t(std::max<int16_t>(in.s16(), 0)) : size_t(in.u16()); };
        clips_.resize(count());
        for (Clip& c : clips_) {
            c.name = in.name();
            if (clipFlags_) c.flag = int16_t(in.u16());
            c.first = in.u16();
            c.last = in.u16();
            c.restMinMs = uint32_t(std::max<int32_t>(in.s32(), 0));
            c.restMaxMs = uint32_t(std::max<int32_t>(in.s32(), 0));
            c.restWeight = in.u8();  // (a percentage here)
            c.next.resize(count());
            for (Next& n : c.next) {
                n.name = in.name();
                n.weight = in.s16();
            }
        }
        if (!hasVolume_) {
            turn_.name = in.name();
            turn_.first = in.u16();
            turn_.last = in.u16();
            talkCursor_ = in.s16();
            talk_.scene = in.u16();
            in.u16();
            turnNext_.resize(in.u16());
            for (Next& n : turnNext_) {
                n.name = in.name();
                n.weight = in.s16();
            }
        }
        readPlacements(in, placements_, count());
        if (hasVolume_ && !namedLists_) {
            mask_ = in.name();
            readPlacements(in, maskPlacements_, in.u16());
        }
        if (talkable() && talkCursor_ >= 0) cursor = uint16_t(talkCursor_);
    }
    bool talkable() const {
        return layered_ && talk_.scene != kNoScene && (hasVolume_ ? talkCursor_ >= 0 : !turn_.name.empty());
    }
    std::string character() const override { return talkable() ? start_ : ""; }
    // (A film of a place plays on through a conversation, which is a scene without a picture of its own: game 13's
    // museum mascot is talked to as soon as its scene is entered.)
    bool survivesNoArtScene() const override { return true; }
    void execute(Engine& e) override {
        if (state == State::Trigger) {
            e.changeScene(talk_);
            // (Game 18: the film is held where it is, not stopped, and the scene is left.)
            if (e.has(Feature::filmHeldAtTalk)) {
                held_ = true;
                if (video_) video_->setHeld(true);
                if (turnVideo_) turnVideo_->setHeld(true);
                state = State::Run;
                return;
            }
            stop(e);
            return;
        }
        if (state == State::Begin) {
            state = State::Run;
            // (Games 10 to 12: the word after the first clip's name is the film's
            // pointer word, as a film's: as the random film starts, the mark that leaves the pointer's step out is
            // kept, cleared when the word is 1 and set otherwise, and put back as the film ends; see
            // Engine::filmPointerOff. Game 10 has no random film; game 11's three records hold 1.)
            if (!layered_ && e.has(Feature::randomFilmPointerWord)) {
                pointerStepWas_ = e.filmPointerOff();
                pointerStepTaken_ = true;
                e.setFilmPointerOff(pointerWord_ != 1);
            }
            // (Game 13: with the stop mark of the random films' control set, a film is over
            // as soon as it runs.)
            if (e.has(Feature::randomFilmMarks) && (e.randomFilmMarks() & kStopMark)) {
                stop(e);
                return;
            }
            // The record names the clip to begin with, or asks for any of them.
            const int first = anyClip() ? int(chance(e, uint32_t(clips_.size()))) : find(start_);
            if (first < 0 || !open(e, size_t(first))) {
                stop(e);
                return;
            }
        }
        // (Games 17 and 18, as their film's command handler takes them: a command left under the film's name (see
        // RandomMovieControl) is taken, which removes it, and carried out; 5 adds its clips to those waiting. Taken
        // at the very start of the film's step, before its clip or gate channel is looked at.)
        const bool commanded = noKindWord_ && e.has(Feature::filmCommands);
        if (commanded && !listName_.empty()) {
            std::vector<std::string> left;
            if (e.takeList(listName_, left) && !left.empty()) {
                const int command = std::atoi(left.front().c_str());
                if (command == 5) queued_.insert(queued_.end(), left.begin() + 1, left.end());
                else randomMovieControl(e, command);
                if (done) return;
            }
        }
        // (Game 13: the random films' control leaves marks for every random film, which
        // each looks at every step until the next scene clears them: stop (the film is over), else hold, else go on
        // (a held film taken up again).)
        if (e.has(Feature::randomFilmMarks)) {
            const uint8_t marks = e.randomFilmMarks();
            if (marks & kStopMark) {
                randomMovieControl(e, 0);
                if (done) return;
            } else if ((marks & kHoldMark) && !held_) {
                randomMovieControl(e, 1);
            } else if (!(marks & kHoldMark) && (marks & kGoMark) && held_) {
                randomMovieControl(e, 2);
            }
        }
        // (Its films told whether they are held still: for game 18's makers' figures. A rest between clips is not
        // a hold, in game 18.)
        if (video_) video_->setHeld(held_);
        if (turnVideo_) turnVideo_->setHeld(held_);
        if (held_) return;
        // (A list left under the record's name is taken at once, its clips played in turn, each as the one before
        // ends: as in the original.)
        if (!listName_.empty() && !commanded) {
            std::vector<std::string> list;
            if (e.takeList(listName_, list)) queued_.insert(queued_.end(), list.begin(), list.end());
        }
        if (talkable()) {
            // Where the person is on this background frame, which is also where they are clicked. With the
            // pointer there they turn to the player at once, and turn away again when it leaves.
            const Placement* placed = nullptr;
            for (const Placement& p : placements_) {
                if (p.frame == e.currentScene().frame) placed = &p;
            }
            // (Game 13: the place tested is the one found when the clip's film was made, the
            // first placement when none names the scene's frame then.)
            if (e.has(Feature::randomFilmMarks)) {
                if (!hasFixedPlace_) fixPlace(e);
                placed = hasFixedPlace_ ? &fixedPlace_ : nullptr;
            }
            hasHotspot = placed != nullptr;
            if (placed) hotspot = placed->dest;
            int32_t x = 0, y = 0;
            const bool over = placed && e.pointerInView(x, y) && placed->dest.contains(x, y);
            pointerOverNow_ = over;
            // (Game 13: the pointer is looked at only once the clip playing and its rest are
            // over, its rest rolled; the person turns then if it is over them, and on each step after while the clip
            // waits for its sound channel.)
            const bool mayTurn = !e.has(Feature::randomFilmMarks) || (phase_ == Phase::Ended && rolledOnce_);
            if (over && !turning_ && !turn_.name.empty() && mayTurn) {
                turning_ = true;
                backward_ = false;
                openTurn(e);
            } else if (over && backward_) {
                backward_ = false;
                turnFrom_ = shown_ >= 0 ? uint32_t(shown_) : 0;
                startMs_ = e.totalTimeMs();
            } else if (!over && turning_ && !backward_) {
                backward_ = true;
                turnFrom_ = shown_ >= 0 ? uint32_t(shown_) : 0;
                startMs_ = e.totalTimeMs();
            }
            if (turning_) {
                stepTurn(e);
                show(e);
                return;
            }
        }
        // (Game 18, as it steps the film: with a move commanded and a film waiting, the clip playing ends at
        // once, its pause skipped.)
        if (clipFlags_ && !idleSincePick_ && !queued_.empty() && (phase_ == Phase::Playing || phase_ == Phase::Resting)) {
            phase_ = Phase::Ended;
            rested_ = true;
        }
        const Clip& clip = clips_[now_];
        if (phase_ == Phase::Playing) {
            const uint32_t count = video_ ? video_->frameCount() : 0;
            const uint32_t last = std::min<uint32_t>(clip.last, count ? count - 1 : 0);
            const uint32_t at = firstOf(clip) + (e.totalTimeMs() - startMs_) / std::max<uint32_t>(video_ ? video_->frameTimeMs() : 1, 1);
            if (!video_ || at >= last) phase_ = Phase::Ended;
            decode(e, std::min(at, last));
        } else if (phase_ == Phase::Ended && atEnd_ == 3) {
            e.mixer().stop(kChannel);
            stop(e);
            return;
        } else if (phase_ == Phase::Ended && atEnd_ == 4) {
            atEnd_ = 0;
            held_ = true;
        } else if (phase_ == Phase::Ended &&
                   // (Games 14 to 16: the word is a sound channel, and an ended clip
                   // gives way only while that channel plays; -1 is no gate.)
                   ((hasVolume_ && gateFlag_ != kNoFlag && !e.soundPlaying(uint16_t(gateFlag_))) ||
                    (noKindWord_ && soundGate_ != 0xFFFF && !e.soundPlaying(soundGate_)))) {
            restUntilMs_ = e.totalTimeMs() + 100;  // (the clip waits on its last frame and asks again)
            phase_ = Phase::Resting;
            rested_ = true;
        } else if (phase_ == Phase::Ended && !queued_.empty() && !clipFlags_) {
            const std::string next = queued_.front();
            queued_.pop_front();
            const int at = find(next);
            if (at < 0 || !open(e, size_t(at))) e.log("random movie: " + next + " was left to play but cannot be");
        } else if (phase_ == Phase::Ended && layered_) {
            // (Game 18, as it runs a clip: the pause is rolled once as the clip ends; once it is over the next
            // clip is picked, never a second pause.)
            // (A film waiting skips the pause, as the original's clip step is told.)
            const bool waitsOnChannel = !hasVolume_ && soundGate_ != 0xFFFF;
            // (Game 13: the rest is rolled once, as the clip's film is done; the clip is over
            // when that rest is (at once with none), and then the person turns if the pointer is over them, else the
            // sound channel's wait, else the next clip.)
            const bool withMarks = e.has(Feature::randomFilmMarks);
            if (withMarks && !rolledOnce_) {
                rolledOnce_ = true;
                if (clip.restWeight > 0 && int32_t(chance(e, 100)) < clip.restWeight) {
                    rest(e, clip);
                    show(e);
                    return;
                }
                if (talkable() && pointerOverNow_ && !turn_.name.empty()) {
                    turning_ = true;
                    backward_ = false;
                    openTurn(e);
                    stepTurn(e);
                    show(e);
                    return;
                }
            }
            if (withMarks) {
                if (waitsOnChannel && !e.soundPlaying(soundGate_)) {
                    gateWait_ = true;  // (the clip waits on its last frame, asked again each tick)
                } else {
                    gateWait_ = false;
                    if (!pickNextClip(e, clip)) return;
                }
            } else if (!gateWait_ && !(clipFlags_ && (rested_ || !queued_.empty())) && clip.restWeight > 0 && int32_t(chance(e, 100)) < clip.restWeight) {
                rest(e, clip);
            } else if (waitsOnChannel && !e.soundPlaying(soundGate_)) {
                gateWait_ = true;  // (game 13: the clip waits on its last frame, asked again each tick)
            } else {
                gateWait_ = false;
                if (!pickNextClip(e, clip)) return;
            }
        } else if (phase_ == Phase::Ended) {
            // Rest on the last frame, or go on to one of the clips that may follow.
            int32_t total = std::max<int32_t>(clip.restWeight, 0);
            for (const Next& n : clip.next) total += std::max<int32_t>(n.weight, 0);
            int32_t pick = total > 0 ? int32_t(chance(e, uint32_t(total))) : 0;
            if (total <= 0 || pick < clip.restWeight) {
                const uint32_t rest = clip.restMinMs >= clip.restMaxMs ? clip.restMinMs
                                                                       : clip.restMinMs + chance(e, clip.restMaxMs - clip.restMinMs);
                restUntilMs_ = e.totalTimeMs() + rest;
                phase_ = Phase::Resting;
                rested_ = true;
            } else {
                pick -= std::max<int32_t>(clip.restWeight, 0);
                for (const Next& n : clip.next) {
                    if (n.weight <= 0) continue;
                    if (pick < n.weight) {
                        const int next = find(n.name);
                        if (next < 0 || !open(e, size_t(next))) {
                            e.log("random movie: " + n.name + " cannot follow; stopping");
                            stop(e);
                            return;
                        }
                        break;
                    }
                    pick -= n.weight;
                }
            }
        } else if (e.totalTimeMs() >= restUntilMs_ || !queued_.empty()) {
            phase_ = Phase::Ended;
        }
        show(e);
    }
    // (Game 17's are addressed by the name other records leave them lists under, as in the original.)
    bool namedMovieControl(Engine& e, const std::string& name, int command) override {
        if (!noKindWord_ || listName_.empty() || lowerAscii(name) != lowerAscii(listName_) || state == State::Begin) return false;
        randomMovieControl(e, command);
        return true;
    }
    void randomMovieControl(Engine& e, int command) override {
        if (state == State::Begin) return;
        if (command == 0) {
            e.mixer().stop(kChannel);
            video_.reset();
            surface_.reset();
            e.log("random movie: stopped");
            stop(e);
        } else if (command == 1) {
            held_ = true;
            e.mixer().stop(kChannel);
        } else if ((command == 3 || command == 4) && noKindWord_ && !clipFlags_) {
            // (Game 17: 3 and 4 are 0 and 1 taken only when the clip playing is at its end as
            // the film takes the command, the test its step makes to go on to another clip; otherwise the command is
            // dropped, not kept for the clip's end.)
            if (phase_ != Phase::Playing) randomMovieControl(e, command == 3 ? 0 : 1);
        } else if (command == 3 || command == 4) {
            atEnd_ = command;
        } else if (command == 6 && clipFlags_) {
            // (Game 18, as its film takes the dance's commands: a move (6) and the root (5) each come with their film,
            // left as a list under the record's name and so added to those waiting; a move also lets the next step cut
            // the clip playing short.)
            idleSincePick_ = false;
        } else if (command == 2 && held_) {
            // Going on: a rest that had begun is over; a clip takes up where it was.
            held_ = false;
            if (rested_) {
                phase_ = Phase::Ended;
                rested_ = false;
            } else if (video_) {
                phase_ = Phase::Playing;
                startMs_ = e.totalTimeMs() - uint32_t(std::max<int64_t>(shown_ - firstOf(clips_[now_]), 0)) * video_->frameTimeMs();
            }
        }
    }
    void filmVolume(Engine& e, const std::string& name, uint8_t volume) override {
        if (find(name) < 0) return;
        volume_ = volume;
        // (Games 14 to 18: the open clip's track only; the next clip starts with the record's own word.)
        liveWord_ = e.filmVolumeWord(volume);
        if (liveWord_ < 0 || (video_ && !held_)) e.setFilmTrack(kChannel, volume, liveWord_);
    }

private:
    enum class Phase { Playing, Ended, Resting };
    struct Next {
        std::string name;
        int16_t weight = 0;
    };
    struct Clip {
        std::string name;
        uint16_t first = 0, last = 0;
        uint32_t restMinMs = 0, restMaxMs = 0;
        int16_t restWeight = 0;
        std::vector<Next> next;
        int16_t flag = -1;  // (game 18) set while the clip plays
    };
    // (Game 18) The flag of the clip now playing, cleared as another begins or the record stops.
    int16_t flagOn_ = -1;
    void clipFlag(Engine& e, int16_t flag) {
        if (flagOn_ == flag) return;
        if (flagOn_ >= 0) {
            e.setFlag(flagOn_, 0);
            e.log("random movie: clip flag " + std::to_string(flagOn_) + " cleared");
        }
        flagOn_ = flag;
        if (flagOn_ >= 0) {
            e.setFlag(flagOn_, 1);
            e.log("random movie: clip flag " + std::to_string(flagOn_) + " set");
        }
    }
    void stop(Engine& e) {
        clipFlag(e, -1);
        if (pointerStepTaken_) e.setFilmPointerOff(pointerStepWas_);  // (games 10 and 11: see execute)
        pointerStepTaken_ = false;
        finish();
    }
    using Placement = FilmPlacement;
    // (Game 13: as a clip's film is made, the placement for the scene's frame is looked up,
    // the list's first taken when none names it; that place is kept until the next clip, tested by the hover and the
    // click, and the film drawn there.)
    Placement fixedPlace_;
    bool hasFixedPlace_ = false;
    // (Game 13) whether the clip's rest has been rolled, and whether the pointer was over the person this step.
    bool rolledOnce_ = false, pointerOverNow_ = false;
    void fixPlace(const Engine& e) {
        hasFixedPlace_ = !placements_.empty();
        if (!hasFixedPlace_) return;
        fixedPlace_ = placements_.front();
        for (const Placement& p : placements_) {
            if (p.frame == e.currentScene().frame) fixedPlace_ = p;
        }
    }

    // A clip's first frame; game 13 writes 0xFFFF for the film's first (and 0xFFFE for its last, which the
    // limit to the film's length already covers).
    static uint32_t firstOf(const Clip& clip) { return clip.first == 0xFFFF ? 0 : clip.first; }
    void rest(Engine& e, const Clip& clip) {
        const uint32_t rest = clip.restMinMs >= clip.restMaxMs ? clip.restMinMs : clip.restMinMs + chance(e, clip.restMaxMs - clip.restMinMs);
        restUntilMs_ = e.totalTimeMs() + rest;
        phase_ = Phase::Resting;
        rested_ = true;
    }
    // The next clip by game 13's rules: a pointer condition that holds comes first; then a pick among the
    // weighted ones by percentage, or an equal share each. With none to pick, the clip waits and asks again.
    // False if the record has stopped.
    bool pickNextClip(Engine& e, const Clip& clip) {
        // (Game 18: a pick made with nothing waiting leaves the next move command to cut in again.)
        if (clipFlags_ && queued_.empty()) idleSincePick_ = true;
        int32_t x = 0, y = 0;
        const bool over = hasHotspot && e.pointerInView(x, y) && hotspot.contains(x, y);
        const Next* chosen = nullptr;
        for (const Next& n : clip.next) {
            // (Game 18: the special mark -6 is taken whenever a commanded film waits: the dancer's "commanded_movie".)
            // (Game 13 has no codes -2 and -3, and none of its records holds them.)
            const bool pointerCodes = hasVolume_ || !layered_;
            if ((pointerCodes && n.weight == -2 && over) || (pointerCodes && n.weight == -3 && !over) || (clipFlags_ && n.weight == -6 && !queued_.empty())) {
                chosen = &n;
                break;
            }
        }
        if (!chosen) {
            std::vector<const Next*> weighted;
            bool equal = false;
            for (const Next& n : clip.next) {
                if (n.weight >= 0 || n.weight == -1) weighted.push_back(&n);
                equal = equal || n.weight == -1;
            }
            if (weighted.empty() && clipFlags_) return openAnyClip(e);
            if (weighted.empty() && e.has(Feature::randomFilmMarks) && !clips_.empty()) {
                // (Game 13: a clip with no followers goes at once to any of the clips, all
                // alike.)
                const size_t any = chance(e, uint32_t(clips_.size()));
                if (!open(e, any)) {
                    stop(e);
                    return false;
                }
                return true;
            }
            if (weighted.empty()) {
                restUntilMs_ = e.totalTimeMs() + 100;
                phase_ = Phase::Resting;
                rested_ = true;
                return true;
            }
            const int32_t roll = int32_t(chance(e, 100));
            int32_t sum = 0;
            for (size_t i = 0; i < weighted.size() && !chosen; ++i) {
                sum = i + 1 == weighted.size() ? 100 : sum + (equal ? 100 / int32_t(weighted.size()) : weighted[i]->weight);
                if (roll < sum) chosen = weighted[i];
            }
        }
        if (!chosen) return true;
        std::string name = chosen->name;
        // (Game 18: "commanded_movie" is the film commanded, the first waiting; it is taken off the list as it plays.
        // With none waiting the pick falls to any clip by chance, as the original's does.)
        if (clipFlags_ && name == "commanded_movie") {
            if (queued_.empty()) return openAnyClip(e);
            name = queued_.front();
            queued_.pop_front();
        }
        const int next = find(name);
        if (next < 0 || !open(e, size_t(next))) {
            e.log("random movie: " + name + " cannot follow; stopping");
            stop(e);
            return false;
        }
        return true;
    }
    // (Game 18) Any clip by chance: the clips as the original keeps them, ordered by name, one drawn.
    bool openAnyClip(Engine& e) {
        std::vector<size_t> order(clips_.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return clips_[a].name < clips_[b].name; });
        if (order.empty()) return true;
        const size_t at = order[chance(e, uint32_t(order.size()))];
        if (!open(e, at)) {
            e.log("random movie: " + clips_[at].name + " cannot follow; stopping");
            stop(e);
            return false;
        }
        return true;
    }
    bool idleSincePick_ = true;  // (game 18: no move command since the last pick with nothing waiting)
    void openTurn(Engine& e) {
        try {
            Resources::ReadyVideo ready = e.resources().readyVideo(turn_.name);
            turnVideo_ = std::move(ready.video);
            if (turnVideo_) e.playFilmTrack(kChannel, ready.sound, 100, liveWord_ = trackWord_);
        } catch (const Error& ex) {
            e.log("random movie " + turn_.name + " could not be opened: " + ex.what());
            turnVideo_.reset();
        }
        turnFrom_ = firstOf(turn_);
        startMs_ = e.totalTimeMs();
    }
    // The turn played on (to its last frame, where it holds) or back (to its first, after which the idle clips
    // begin again).
    void stepTurn(Engine& e) {
        if (!turnVideo_) {
            turning_ = false;
            return;
        }
        const uint32_t count = turnVideo_->frameCount();
        const uint32_t first = std::min<uint32_t>(firstOf(turn_), count ? count - 1 : 0);
        const uint32_t last = std::min<uint32_t>(turn_.last, count ? count - 1 : 0);
        const uint32_t step = (e.totalTimeMs() - startMs_) / std::max<uint32_t>(turnVideo_->frameTimeMs(), 1);
        uint32_t at = 0;
        if (backward_) {
            if (turnFrom_ < first + step) {
                turning_ = backward_ = false;
                turnVideo_.reset();
                shown_ = -1;
                if (e.has(Feature::randomFilmMarks)) {
                    // (Game 13: the next clip is the turn again when the pointer is over the
                    // person as the playback ends; else one of the turn clip's own followers, or any of the clips by
                    // chance where they give none.)
                    if (pointerOverNow_ && !turn_.name.empty()) {
                        turning_ = true;
                        openTurn(e);
                        return;
                    }
                    Clip from;
                    from.next = turnNext_;
                    pickNextClip(e, from);
                    return;
                }
                const int idle = anyClip() ? 0 : find(start_);
                if (idle < 0 || !open(e, size_t(idle))) stop(e);
                return;
            }
            at = turnFrom_ - step;
        } else {
            at = std::min(turnFrom_ + step, last);
        }
        if (int64_t(at) == shown_ || at >= count) return;
        try {
            if (e.drawing()) surface_ = std::make_shared<const Surface>(toSurface(turnVideo_->frame(at), false));
            shown_ = at;
        } catch (const Error& ex) {
            e.log("random movie " + turn_.name + " stopped decoding: " + ex.what());
            turning_ = false;
        }
    }
    static uint32_t chance(Engine& e, uint32_t below) {
        return below > 1 ? krol::UniformInt<uint32_t>(0, below - 1)(e.random()) : 0;
    }
    int find(const std::string& name) const {
        for (size_t i = 0; i < clips_.size(); ++i) {
            if (lowerAscii(clips_[i].name) == lowerAscii(name)) return int(i);
        }
        return -1;
    }
    bool open(Engine& e, size_t clip) {
        now_ = clip;
        try {
            Resources::ReadyVideo ready = e.resources().readyVideo(clips_[clip].name);
            video_ = std::move(ready.video);
            if (video_) e.playFilmTrack(kChannel, ready.sound, volume_, liveWord_ = trackWord_);
        } catch (const Error& ex) {
            e.log("random movie " + clips_[clip].name + " could not be opened: " + ex.what());
            video_.reset();
        }
        if (!video_) return false;
        if (e.has(Feature::randomFilmMarks)) fixPlace(e);
        rolledOnce_ = false;
        e.log("random movie: " + clips_[clip].name);
        clipFlag(e, clips_[clip].flag);
        startMs_ = e.totalTimeMs();
        phase_ = Phase::Playing;
        rested_ = false;
        gateWait_ = false;
        shown_ = -1;
        decode(e, firstOf(clips_[clip]));
        return true;
    }
    void decode(Engine& e, uint32_t at) {
        if (!video_ || int64_t(at) == shown_ || at >= video_->frameCount()) return;
        try {
            if (e.drawing()) surface_ = std::make_shared<const Surface>(toSurface(video_->frame(at), false));
            shown_ = at;
        } catch (const Error& ex) {
            e.log("random movie " + clips_[now_].name + " stopped decoding: " + ex.what());
            phase_ = Phase::Ended;
        }
    }
    void show(Engine& e) {
        // (From game 13 at layer 8, as the other films without one: see Movie::show. Games 13, 14, 17
        // and 18 at the record's own layer; the mask just in front of the film, as built.)
        int32_t z = e.has(Feature::filmLayer8) ? 8 : kMovieZ;
        const bool ownLayer = e.has(Feature::randomFilmOwnLayer);
        if (ownLayer && layerWord_ >= 0) z = layerWord_;
        // (Game 13: the film is drawn at the placement taken as its clip began, kept until the
        // next clip, not at the scene's frame's.)
        if (e.has(Feature::randomFilmMarks)) {
            if (hasFixedPlace_ && surface_) {
                const Rect src = fixedPlace_.source.empty() ? surface_->bounds() : fixedPlace_.source;
                e.draw({z, surface_, src, fixedPlace_.dest.left, fixedPlace_.dest.top});
            }
        }
        for (const Placement& p : placements_) {
            if (e.has(Feature::randomFilmMarks)) break;
            if (p.frame != e.currentScene().frame || !surface_) continue;
            const Rect src = p.source.empty() ? surface_->bounds() : p.source;
            e.draw({z, surface_, src, p.dest.left, p.dest.top});
        }
        if (mask_.empty() || maskPlacements_.empty() || !e.drawing() || !e.resources().has(mask_)) return;
        if (!maskImage_) maskImage_ = e.resources().image(mask_);
        for (const Placement& p : maskPlacements_) {
            if (p.frame != e.currentScene().frame) continue;
            const Rect src = p.source.empty() ? maskImage_->bounds() : p.source;
            e.draw({z + 1, maskImage_, src, p.dest.left, p.dest.top});
        }
    }

    static constexpr const char* kAnyClip = "RandomMovie";
    // Whether the record asks for any clip to begin with. (Game 16 on, as their originals: a start named
    // "random_movie" in any case.)
    bool anyClip() const { return start_ == kAnyClip || (namedLists_ && lowerAscii(start_) == "random_movie"); }
    static constexpr int kChannel = 99;  // outside the game's own 32 channels
    static constexpr int32_t kMovieZ = 1000;

    bool layered_ = false, hasVolume_ = false, namedLists_ = false;
    bool noKindWord_ = false, clipFlags_ = false;
    uint16_t soundGate_ = 0xFFFF;  // (layered, noKindWord) the channel a new clip waits on
    bool gateWait_ = false;        // (layered) waiting on it
    int16_t gateFlag_ = kNoFlag;   // (hasVolume: games 14's to 16's sound channel; -1 none)
    uint8_t volume_ = 100;
    int32_t trackWord_ = -1, liveWord_ = -1;  // (the clips' Bink word: the record's, and the open clip's)
    std::string mask_;
    std::string listName_;               // (namedLists) the name lists of clips are left under
    std::deque<std::string> queued_;     // clips left to play next, in order
    std::vector<Placement> maskPlacements_;
    std::shared_ptr<const Surface> maskImage_;
    int atEnd_ = 0;  // 3 or 4: stop or hold when the clip playing ends
    Clip turn_;
    std::vector<Next> turnNext_;  // (game 13) the clips that may follow the turn clip
    int16_t talkCursor_ = -1;
    SceneChange talk_;
    std::unique_ptr<Video> turnVideo_;
    bool turning_ = false, backward_ = false;
    uint32_t turnFrom_ = 0;
    std::string start_;
    uint16_t pointerWord_ = 1;  // (games 10 and 11) the film's pointer word; see execute
    bool pointerStepWas_ = false, pointerStepTaken_ = false;  // (games 10 and 11) the mark as it was; see execute
    int32_t layerWord_ = -1;  // (games 13, 14, 17, 18) the record's layer, -1 for none
    std::vector<Clip> clips_;
    std::vector<Placement> placements_;
    size_t now_ = 0;
    Phase phase_ = Phase::Playing;
    bool held_ = false, rested_ = false;
    uint32_t startMs_ = 0, restUntilMs_ = 0;
    std::unique_ptr<Video> video_;
    std::shared_ptr<const Surface> surface_;
    int64_t shown_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_movies.inc).
    void facts(std::vector<Fact>& out) const override;
    void places(std::vector<Place>& out) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Stops a random movie, holds it or lets it go on; when stopping or holding it may also set a
// flag and lead to another scene.
class RandomMovieControl : public Record {
public:
    // Game 13's record is the command alone: 0 stop, 1 hold, 2 go on, 3 stop and 4 hold once the clip playing
    // has ended.
    explicit RandomMovieControl(bool commandOnly = false, bool namesFilm = false, bool clipList = false) : commandOnly_(commandOnly || namesFilm || clipList), namesFilm_(namesFilm || clipList), clipList_(clipList) {}
    void droppedWithScene(Engine& e) override {
        if (clipList_ && state == State::Run && !done) e.dropList(movie_);
    }
    void read(In& in) override {
        // (game 15's names the film first: the name, then the command's byte and nothing
        // more; the random films' own name (any capitals) for the scene's random films, as
        // before, or a film of its own.)
        if (namesFilm_) movie_ = in.name();
        command_ = in.u8();
        // (game 17's: then a list of clips, given only with command 5, which adds them to the random film's list;
        // its film is the random film that goes by that name, as in the original.)
        if (clipList_) {
            const int16_t count = in.s16();
            for (int16_t i = 0; i < count; ++i) {
                std::string clip = in.name();
                if (!clip.empty()) clips_.push_back(std::move(clip));
            }
            // (Game 17: clips given with a command other than 5 give the error routine's warning
            // (see ReadWarning); the record is kept.)
            if (!clips_.empty() && command_ != 5 && in.warningsGame() == WarningsForm::moduleForEachList) in.warn("movie_list", "movie_list_module");
        }
        if (commandOnly_) {
            change_.scene = kNoChange;
            return;
        }
        change_.scene = in.u16();
        change_.frame = in.u16();
        change_.verticalOffset = in.u16();
        change_.continueSound = in.u16() != 0;
        flag_.label = in.s16();
        flag_.value = uint8_t(in.u16());
        rendering_ = in.u16();  // the main-rendering word the change writes: 1 off, anything else on
    }
    void execute(Engine& e) override {
        if (clipList_ && e.has(Feature::filmCommands)) {
            // (Games 17 and 18: as the record begins, the command, with its clips, is left
            // in the saved store under the film's name, replacing one left there and not yet taken, unless the name
            // is the key of one of the saved game's own parts. On the record's next run (the next frame) whatever is
            // still left under the name is taken back and thrown away, and the record is done; so a command lives
            // until then. The record moves its own command into the store at once, so no two records' commands meet
            // before that move: a later command replaces one not yet taken.)
            // (The record's teardown before that next run takes back the same way: see droppedWithScene.)
            if (state == State::Begin) {
                if (!Engine::savedPartKey(movie_)) {
                    std::vector<std::string> command{std::to_string(command_)};
                    command.insert(command.end(), clips_.begin(), clips_.end());
                    e.leaveList(movie_, std::move(command));
                }
                state = State::Run;
                return;
            }
            e.dropList(movie_);
            finish();
            return;
        }
        if (clipList_) {
            if (command_ == 5) e.addToList(movie_, clips_);
            else if (!e.controlMovieByName(movie_, command_)) e.log("a control record named a film not running: " + movie_);
            finish();
            return;
        }
        if (namesFilm_ && lowerAscii(movie_) != "randommovie") {
            // (Game 15: a 2 naming a film not running makes that film and starts it with no
            // place to draw it: its sound plays, its picture is drawn nowhere, over and over, until a later record of
            // that name takes it over with its own place. The films' manager keeps it, so it outlives this record:
            // see Engine::startLooseFilm.)
            if (!e.controlMovieByName(movie_, command_) && command_ == 2 && e.has(Feature::looseFilms)) e.startLooseFilm(movie_);
            finish();
            return;
        }
        // (Game 13: only 0, 1 and 2 are commands; any other number does nothing. Each
        // sets a mark for every random film, 0 clearing the others, until the next scene; see RandomMovie.)
        if (e.has(Feature::randomFilmMarks) && commandOnly_ && !namesFilm_) {
            if (command_ == 0) e.randomFilmMarks() = kStopMark;
            else if (command_ == 1) e.randomFilmMarks() |= kHoldMark;
            else if (command_ == 2) e.randomFilmMarks() |= kGoMark;
        }
        if (!(e.has(Feature::randomFilmMarks) && commandOnly_ && !namesFilm_ && command_ > 2)) e.controlRandomMovies(command_);
        if (command_ == 0 || command_ == 1) {
            e.setFlag(flag_);
            if (change_.scene != kNoChange) e.changeScene(change_);
            // (Games 10 to 12: then, change or none, the record's last word
            // writes the main-rendering word, off for 1 and on for anything else; see Engine::mainRendering.)
            if (!commandOnly_ && e.has(Feature::controlWritesRendering)) e.setMainRendering(rendering_ != 1);
        }
        finish();
    }

private:
    static constexpr uint16_t kNoChange = 9999;
    uint16_t rendering_ = 0;
    bool commandOnly_ = false, namesFilm_ = false, clipList_ = false;
    std::string movie_;
    std::vector<std::string> clips_;
    uint8_t command_ = 0;
    SceneChange change_;
    Flag flag_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_movies.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

}  // namespace

void addMovieRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"movie", made<Movie>},
        {"movie/index-table", [] { return std::unique_ptr<Record>(&(new Movie())->withEndFlags(false)); }},
        {"movie:end-kind/index-table", [] { return std::unique_ptr<Record>(&(new Movie())->withEndFlags(true)); }},
        {"movie/loose-files", [] { return std::unique_ptr<Record>(&(new Movie())->palettedFilm()); }},
        {"secondary-video:movie/phone-camera", made<Movie, true>},
        {"secondary-video:movie/standalone-camera", made<Movie, false, true>},
        {"secondary-video:volume/standalone-camera", made<Movie, false, true, true>},
        {"secondary-video:volume/two-characters", [] {
             auto m = std::make_unique<Movie>(false, false, true, true);
             m->playStyled();
             return std::unique_ptr<Record>(std::move(m));
         }},
        {"secondary-video/character-boot-files", [] {
             auto m = std::make_unique<Movie>(false, false, true, true);
             m->withoutKindWord();
             return std::unique_ptr<Record>(std::move(m));
         }},
        {"secondary-video:volume/interface-panels", [] {
             auto m = std::make_unique<Movie>(false, false, true, true);
             m->playStyled().byteAfterFlags();
             return std::unique_ptr<Record>(std::move(m));
         }},
        {"interactive-video", made<InteractiveVideo>},
        {"interactive-video/phone-camera", made<InteractiveMovie>},
        {"interactive-video/standalone-camera", made<InteractiveMovie, true>},
        {"interactive-video/two-characters", made<InteractiveMovie, false, true>},
        {"interactive-video/character-boot-files", made<InteractiveMovie, false, false, true>},
        {"secondary-video", made<SecondaryVideo>},
        {"secondary-video/index-table", made<SecondaryVideo, true>},
        {"secondary-video/loose-files", made<SecondaryVideo, true, true>},
        {"movie:random", made<RandomMovie>},
        {"movie:random/phone-camera", made<RandomMovie, true>},
        {"secondary-video:fidget/phone-camera", made<RandomMovie, true>},
        {"movie:random/standalone-camera", made<RandomMovie, false, true>},
        {"movie:random/interface-panels", made<RandomMovie, false, false, true>},
        {"movie:random/character-boot-files", made<RandomMovie, false, false, false, true>},
        {"movie:random/flat-archive", made<RandomMovie, false, false, false, true, true>},
        {"movie-random-control", made<RandomMovieControl>},
        {"movie-random-control/phone-camera", made<RandomMovieControl, true>},
        {"movie-random-control/two-characters", made<RandomMovieControl, false, true>},
        {"movie-random-control/character-boot-files", made<RandomMovieControl, false, false, true>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_movies.inc"
#endif
