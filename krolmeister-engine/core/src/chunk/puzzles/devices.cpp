// Part of the Krolmeister Project (2019-2026).

// The devices handled in the scene: a meter, an adjusting panel, alarm clocks, a camera's album, a ham radio, a sound
// mixer, a lathe, a peephole, a bomb's wires and a board of sound buttons. Each is a general mechanic driven entirely
// by its record (DD-012); what each rests on is said with it.

#include "../../game/leftover.h"
#include "puzzle.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <sstream>
#include <tuple>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr double kNoValue = 9999;  // (a value of the game's table never set, as the engine keeps it)

// A meter: one frame of a film, chosen by how far a timer has counted toward its full time (mode 0: the record's, or
// with -1 the timer's first time to act that clears it) or by a value of the game's table against the record's full
// value (any other mode; the record's own value when it names none, 255). Drawn where the record places it, and redrawn
// as the count changes. (As in games 14 and 15; its picture rectangle is handed to the film opener, but every record's
// is none or the whole film.)
class MeterRecord : public Puzzle {
public:
    void read(In& in) override {
        mode_ = in.s16();
        which_ = in.s16();
        full_ = in.s32();
        film_ = in.name();
        in.skip(2);  // the film's kind
        own_ = in.s16();
        in.skip(4);  // first and last frame: the film is used whole
        in.rect();
        dest_ = in.rect();
    }
    bool survivesNoArtScene() const override { return true; }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            state = State::Run;
            try {
                video_ = e.resources().video(film_);
            } catch (const Error& ex) {
                e.log("meter: film " + film_ + " could not be opened: " + ex.what());
            }
            if (!video_) e.log("meter: no film named " + film_);
        }
        if (!video_ || !e.drawing()) return;
        // (Games 14 and 15: game 15's meter has game 14's layout and behavior.)
        const bool fractionFrames = e.has(Feature::meterFractionFrames);
        // (Games 14 and 15: a mode other than 0, 1 or 2 makes no meter.)
        if (fractionFrames && (mode_ < 0 || mode_ > 2)) return;
        const uint32_t count = video_->frameCount();
        if (count == 0) return;
        // (Games 14 and 15: the frame is the count times the share, cut toward zero; kept to a frame the film has.)
        const int64_t frame = fractionFrames ? std::clamp<int64_t>(int64_t(std::trunc(double(count) * fraction(e))), 0, int64_t(count) - 1)
                                  : std::clamp<int64_t>(int64_t(double(count) * fraction(e) + 0.5), 0, int64_t(count) - 1);
        if (frame != shown_) {
            try {
                surface_ = std::make_shared<const Surface>(toSurface(video_->frame(uint32_t(frame)), true));
                shown_ = frame;
            } catch (const Error& ex) {
                e.log("meter: film " + film_ + " stopped decoding: " + ex.what());
                video_.reset();
                return;
            }
        }
        // (Games 14 and 15: the word read after the film's kind is the film's layer.)
        if (surface_) e.draw({fractionFrames ? int32_t(own_) : kPuzzleZ, surface_, surface_->bounds(), dest_.left, dest_.top});
    }

private:
    double fraction(Engine& e) const {
        if (mode_ == 0) {
            if (which_ < 0) return 0;
            const Timer& t = e.timer(size_t(which_));
            double whole = full_;
            if (full_ == -1) {
                // (Games 14 and 15: with -1 the divisor is the time of the timer's first alarm of the clearing kind;
                // with none, or a time not above 0, it is 1.)
                const bool fractionFrames = e.has(Feature::meterFractionFrames);
                whole = 1;
                for (const Timer::Alarm& a : t.alarms) {
                    if (!a.clears) continue;
                    if (a.atMs > 0) whole = a.atMs;
                    break;
                }
                if (!fractionFrames && t.alarms.empty() && t.targetMs > 0) whole = t.targetMs;
            }
            return whole != 0 ? double(t.elapsedMs) / whole : 0;
        }
        double v = own_;
        if (e.has(Feature::meterFractionFrames)) {
            // (In games 14 and 15: value 255 gives 0; above 99, the combined table's, cut to a whole number.)
            v = 0;
            if (which_ != 0xFF) {
                v = e.value(size_t(std::max<int16_t>(which_, 0)));
                if (v == kNoValue) v = 0;
                if (which_ > 99) v = std::trunc(v);
            }
        } else if (which_ != 0xFF) {
            v = e.value(size_t(std::max<int16_t>(which_, 0)));
            if (v == kNoValue) v = 0;  // (a value never set reads as empty)
        }
        return full_ != 0 ? v / double(full_) : 0;
    }

    int16_t mode_ = 0, which_ = 0, own_ = 0;
    int32_t full_ = 0;
    std::string film_;
    Rect dest_;
    std::unique_ptr<Video> video_;
    std::shared_ptr<const Surface> surface_;
    int64_t shown_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    std::string testText(const std::string& name) const override;
#endif
};

// The adjusting puzzle (the plotter's repair): pieces each set to a level by an up and a down arrow (level 1 is the
// scene's own picture; each level above shows a picture of the piece's own); a test control looks the levels up in the
// record's table of results (any row not matched gives the record's default). (Layout of game 14.) As in the original
// (game 14): a level is changed with the piece's sound, a level above 1 or below the most taking its arrow; the test
// plays its sound and is judged 0.2 seconds later; the perfect result wins at once (the outcome's sound, then its
// scene); another plays the record's film with its sound, if it has one, then shows that result's picture with the
// losing outcome's sound, until a click; then, if the record has a scene for losing, the losing outcome follows (its
// sound, then its scene), and otherwise the player may go on adjusting. No click is taken while the film plays.
// (Games 14 and 15, the same class: a click on an arrow draws that arrow's own picture part at its place for 200 ms; a
// click on the test control draws the record's pressed part at the test's place, from the click until the click that
// takes a result away (through the wait, the film and the result; for good once the perfect result wins); a result
// shown takes the place of both. The pointer: none while the film plays; over a result, the record's word for it in the
// view's top 300 rows; over the test control or an arrow that can act, the test's shape.)
class AdjustPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        testShape_ = in.u16();
        pieces_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Piece& p : pieces_) {
            for (Rect& r : p.rects) r = in.rect();
            p.levels.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : p.levels) r = in.rect();
            p.start = in.u8();
            p.at = in.rect();
        }
        pieceSound_.read(in);
        pressedArt_ = in.rect();  // the test control's pressed picture, a part of the record's picture
        test_ = in.rect();
        testSound_.read(in);
        filmName_ = in.name();
        if (!filmName_.empty()) {
            filmPlace_ = in.rect();
            filmSound_.read(in);
        }
        resultShape_ = int16_t(in.u16());  // the pointer over a result shown
        results_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::string& n : results_) n = in.name();
        table_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Row& row : table_) {
            row.levels.resize(pieces_.size());
            for (int16_t& v : row.levels) v = in.s16();
            row.result = in.u8();
        }
        otherwise_ = in.u8();
        perfect_ = in.u8();
        for (SoundedEnding* o : {&won_, &lost_}) {
            readSceneFrameFlag(in, *o);
            o->sound.read(in);
        }
        readFirstWayOut(in, way_);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    // (its shapes are the record's, passed on as they are)
    bool partShapeUntranslated() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || ending_ || film_) return -1;
        if (resultShown_) return y < kResultPointerRows ? int32_t(resultShape_) : -1;
        int d = 0;
        const int i = arrowAt(x, y, d);
        if (i >= 0) {
            const int level = pieces_[size_t(i)].level;
            return (d < 0 ? level > 1 : level < 1 + int(pieces_[size_t(i)].levels.size())) ? int32_t(testShape_) : -1;
        }
        return !test_.empty() && test_.contains(x, y) ? int32_t(testShape_) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_ || film_) return false;
        if (resultShown_) {  // (a click takes the result away, and the pressed test control with it)
            resultShown_ = false;
            testHeld_ = false;
            showing_ = -1;
            if (lost_.change.scene != kNoScene) {
                ending_ = &lost_;
                state = State::Trigger;
            }
            return true;
        }
        if (way_.area.contains(x, y)) {
            flagThenScene(e, way_);
            finish();
            return true;
        }
        int d = 0;
        const int i = arrowAt(x, y, d);
        if (i >= 0) {
            Piece& p = pieces_[size_t(i)];
            p.level = std::clamp(p.level + d, 1, 1 + int(p.levels.size()));
            showing_ = -1;
            pieceSound_.play(e);
            pressedFrom_ = d < 0 ? p.rects[0] : p.rects[2];  // (the arrow's own picture, at its place)
            pressedAt_ = d < 0 ? p.rects[1] : p.rects[3];
            pressedUntilMs_ = e.totalTimeMs() + kPressedMs;
            return true;
        }
        if (test_.empty() || !test_.contains(x, y)) return false;
        testSound_.play(e);
        pressedFrom_ = pressedArt_;
        pressedAt_ = test_;
        pressedUntilMs_ = testAtMs_ = e.totalTimeMs() + kPressedMs;
        testPending_ = testHeld_ = true;
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            for (Piece& p : pieces_) p.level = p.start;
            showing_ = -1;
            ending_ = nullptr;
            sounded_ = testPending_ = resultShown_ = testHeld_ = false;
            pressedUntilMs_ = 0;
            film_.reset();
            state = State::Run;
        }
        if (state == State::Run && testPending_ && e.totalTimeMs() >= testAtMs_) {
            testPending_ = false;
            result_ = resultNow();
            if (result_ == perfect_) {
                ending_ = &won_;
                state = State::Trigger;
            } else if (!filmName_.empty() && startFilm(e)) {
                filmSound_.play(e);
            } else {
                showResult(e);
            }
        }
        if (state == State::Run && film_ && !stepFilm(e)) {
            e.stopSound(filmSound_.channel);
            showResult(e);
        }
        if (state == State::Trigger && ending_) {
            if (!sounded_) {
                ending_->sound.play(e);
                sounded_ = true;
            } else if (!ending_->sound.playing(e)) {
                e.changeScene(ending_->change);
                e.setFlag(ending_->flag);
                finish();
                return;
            }
        }
        draw(e);
    }

private:
    struct Piece {
        std::array<Rect, 4> rects{};  // the down arrow's art and place, the up arrow's art and place
        std::vector<Rect> levels;
        uint8_t start = 1;
        Rect at;
        int level = 1;
    };
    struct Row {
        std::vector<int16_t> levels;
        uint8_t result = 0;
    };
    int arrowAt(int32_t x, int32_t y, int& delta) const {
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            if (!p.rects[3].empty() && p.rects[3].contains(x, y)) {
                delta = 1;
                return int(i);
            }
            if (!p.rects[1].empty() && p.rects[1].contains(x, y)) {
                delta = -1;
                return int(i);
            }
        }
        return -1;
    }
    int resultNow() const {
        for (const Row& row : table_) {
            bool same = true;
            for (size_t j = 0; same && j < pieces_.size() && j < row.levels.size(); ++j) same = row.levels[j] == pieces_[j].level;
            if (same) return row.result;
        }
        return otherwise_;
    }
    void showResult(Engine& e) {
        showing_ = result_;
        resultShown_ = true;
        lost_.sound.play(e);
    }
    bool startFilm(Engine& e) {
        try {
            film_ = e.resources().video(filmName_);
        } catch (const Error&) {
            film_.reset();
        }
        if (!film_ || film_->frameCount() == 0) {
            film_.reset();
            return false;
        }
        filmStartMs_ = e.totalTimeMs();
        filmShown_ = -1;
        // (Game 14: the film, opened as the record begins, is played from its start at each test that fails, its own
        // track with it, at Bink's opening word: the puzzle never sets the film's volume. See
        // Engine::playPuzzleFilmTrack.)
        e.playPuzzleFilmTrack(filmName_);
        return true;
    }
    bool stepFilm(Engine& e) {
        return stepFilmOnce(e, film_, filmPicture_, filmStartMs_, filmShown_);
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (film_ && filmPicture_) {
            e.draw({kPuzzleZ + 1, filmPicture_, filmPicture_->bounds(), filmPlace_.left, filmPlace_.top});
        }
        if (showing_ >= 1 && showing_ != perfect_ && size_t(showing_ - 1) < results_.size()) {
            // The result's picture, over the whole view.
            const std::string& name = results_[size_t(showing_ - 1)];
            if (!name.empty() && e.resources().has(name)) {
                const auto picture = e.resources().image(name);
                e.draw({kPuzzleZ, picture, picture->bounds(), 0, 0});
            }
            return;
        }
        if (!picture_) picture_ = e.resources().image(image_);
        if (testHeld_ || e.totalTimeMs() < pressedUntilMs_) e.draw({kPuzzleZ, picture_, pressedFrom_, pressedAt_.left, pressedAt_.top});
        for (const Piece& p : pieces_) {
            const int k = p.level - 2;
            if (k < 0 || size_t(k) >= p.levels.size()) continue;
            e.draw({kPuzzleZ, picture_, p.levels[size_t(k)], p.at.left, p.at.top});
        }
    }

    std::string image_;
    uint16_t testShape_ = 0;
    std::vector<Piece> pieces_;
    SpokenSoundBlock pieceSound_, testSound_;
    Rect test_;
    std::vector<std::string> results_;
    std::vector<Row> table_;
    uint8_t otherwise_ = 0;
    int perfect_ = 0;
    SoundedEnding won_, lost_;
    WayOut way_;
    int showing_ = -1, result_ = -1;
    const SoundedEnding* ending_ = nullptr;
    bool sounded_ = false, testPending_ = false, resultShown_ = false;
    uint32_t testAtMs_ = 0, filmStartMs_ = 0;
    static constexpr uint32_t kPressedMs = 200;
    static constexpr int32_t kResultPointerRows = 300;
    Rect pressedArt_, pressedFrom_, pressedAt_;  // the record's pressed test part; the part drawn pressed, and where
    uint32_t pressedUntilMs_ = 0;                 // an arrow's part shown until then
    bool testHeld_ = false;                       // the test control drawn pressed until a result is taken away
    int16_t resultShape_ = -1;                    // the pointer over a result shown
    std::string filmName_;
    Rect filmPlace_;
    SpokenSoundBlock filmSound_;
    std::unique_ptr<Video> film_;
    std::shared_ptr<const Surface> filmPicture_;
    int64_t filmShown_ = -1;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// The camera's album (game 14), shown when the camera is looked at: the newest picture on the roll, with buttons to
// take a picture (back to the scene the camera was looked at from, with the viewfinder up), to delete the one shown (a
// plate asks; Previous then means yes and Next no; the plate says when it is deleted), and to go to the previous or
// next picture. A button shows pressed for a moment before it acts. With the roll full, "take" shows a plate saying so.
// Plates go after a second and a half (the question after fifteen).
class CameraAlbum : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        shape_ = in.u16();
        for (Button& b : buttons_) {
            b.at = in.rect();
            b.art = in.rect();
        }
        pictureAt_ = in.rect();
        fullPlate_ = in.rect();
        askPlate_ = in.rect();
        deletedPlate_ = in.rect();
        buttonSound_.read(in);
        readFirstWayOut(in, way_);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || engine_ == nullptr) return -1;
        return buttonAt(*engine_, x, y) >= 0 ? int32_t(shape_) : -1;
    }
    // (In game 14: the record's pointer number, passed on as it is.)
    bool partShapeFromData() const override { return true; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || taking_) return false;
        // (In game 14: a button under the pointer with no press waiting takes the click; else the way out, which sets
        // its flag and changes the scene (none in the game's record) and leaves the album as it is, for the scene's own
        // records to take it away.)
        const int b = buttonAt(e, x, y);
        if (b >= 0 && pressed_ < 0) {
            buttonSound_.play(e);
            pressed_ = b;
            pressedUntilMs_ = e.totalTimeMs() + 200;
            return true;
        }
        if (way_.area.contains(x, y)) {
            flagThenScene(e, way_);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            pressed_ = -1;
            taking_ = false;
            browse(e);
            state = State::Run;
        }
        if (taking_) {
            // Back to the scene the camera was looked at from, with the viewfinder up. (In game 14: the change carries
            // the word 2, so the main-rendering word is set; see Engine::popScene.)
            const int16_t item = e.viewedItem();
            e.popScene(e.has(Feature::changeWritesRendering) ? 2 : -1);
            e.openCamera(item);
            finish();
            return;
        }
        // (In game 14: the step a plate goes does nothing more.)
        if (!plate_.empty() && now > plateUntilMs_) {
            browse(e);
            draw(e);
            return;
        }
        if (pressed_ >= 0 && now > pressedUntilMs_) {
            const int b = pressed_;
            pressed_ = -1;
            press(e, b);
        }
        draw(e);
    }

private:
    enum Screen { kEmpty, kFull, kViewing, kAsking, kDeleted };
    enum { kTake = 0, kDelete = 1, kPrevious = 2, kNext = 3 };
    struct Button {
        Rect at, art;
    };
    void browse(Engine& e) {
        plate_ = {};
        const size_t n = e.phone().pictures().size();
        shown_ = n ? int(n) - 1 : -1;
        screen_ = n ? kViewing : kEmpty;
    }
    void showPlate(Engine& e, Screen s) {
        screen_ = s;
        plate_ = s == kFull ? fullPlate_ : s == kAsking ? askPlate_ : deletedPlate_;
        plateUntilMs_ = e.totalTimeMs() + (s == kAsking ? 15000 : 1500);
    }
    bool enabled(Engine& e, int b) const {
        if (screen_ == kDeleted) return false;
        if (b != kTake && screen_ == kEmpty) return false;  // (an empty roll can only take a picture)
        if (b == kDelete) return screen_ != kAsking;
        if (b == kPrevious) return screen_ != kViewing || shown_ > 0;
        if (b == kNext) return screen_ != kViewing || shown_ + 1 < int(e.phone().pictures().size());
        return true;
    }
    int buttonAt(Engine& e, int32_t x, int32_t y) const {
        for (int i = 0; i < 4; ++i) {
            if (!buttons_[size_t(i)].at.empty() && buttons_[size_t(i)].at.contains(x, y)) return enabled(e, i) ? i : -1;
        }
        return -1;
    }
    void press(Engine& e, int b) {
        if (b == kTake) {
            // (In game 14: a picture is taken only while the roll holds fewer than its most.)
            if (e.phone().pictures().size() >= e.boot().camera.most) showPlate(e, kFull);
            else taking_ = true;
        } else if (b == kDelete) {
            showPlate(e, kAsking);
        } else if (b == kPrevious) {
            if (screen_ == kAsking) {
                if (shown_ >= 0) e.deleteCameraPicture(size_t(shown_));
                showPlate(e, kDeleted);
            } else if (screen_ == kViewing) {
                --shown_;
            }
        } else if (b == kNext) {
            if (screen_ == kAsking) browse(e);
            else if (screen_ == kViewing) ++shown_;
        }
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (!picture_) picture_ = e.resources().image(image_);
        if (pressed_ >= 0) {
            const Button& b = buttons_[size_t(pressed_)];
            e.draw({kPuzzleZ + 1, picture_, b.art, b.at.left, b.at.top});
        }
        if (!plate_.empty()) {
            e.draw({kPuzzleZ, picture_, plate_, pictureAt_.left, pictureAt_.top});
        } else if (screen_ == kViewing && shown_ >= 0 && size_t(shown_) < e.phone().pictures().size()) {
            const auto& shot = e.phone().pictures()[size_t(shown_)].image;
            if (shot) {
                // (In game 14: the part drawn is the camera's viewfinder size from its boot data, the whole shot, put
                // at the picture place's corner and not cut to the place.)
                const Rect& view = e.boot().camera.view;
                const Rect part{0, 0, std::min(shot->width, view.width()), std::min(shot->height, view.height())};
                e.draw({kPuzzleZ, shot, part, pictureAt_.left, pictureAt_.top});
            }
        }
    }

    std::string image_;
    uint16_t shape_ = 0;
    std::array<Button, 4> buttons_{};
    Rect pictureAt_, fullPlate_, askPlate_, deletedPlate_, plate_;
    SpokenSoundBlock buttonSound_;
    WayOut way_;
    Screen screen_ = kEmpty;
    int shown_ = -1, pressed_ = -1;
    bool taking_ = false;
    uint32_t pressedUntilMs_ = 0, plateUntilMs_ = 0;
    Engine* engine_ = nullptr;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// The alarm clock (type 196), as in the original: the game value that keeps the
// alarm's hour (-4: no alarm hand), the hour, minute and alarm hands (each a film whose frames are its positions, and
// where it is drawn), a pointer, the knob's and the tick's sounds, the button's pressed picture and place, a pointer,
// and the outcome of pressing it. The hands show the player's clock (the hour hand moving on within its hour), a tick
// sounding as the minute hand steps; the alarm hand shows the alarm's hour. A click on the alarm hand turns the alarm
// on an hour (round twelve); a click on the button sleeps until the alarm: the player's clock goes on to the next time
// the hour is the alarm's (the next twelve hours' if it is now), the button shows pressed, and the outcome follows.
class AnalogClockPuzzle : public Puzzle {
public:
    void read(In& in) override {
        alarmValue_ = in.s16();
        for (Hand& h : hands_) {
            h.place = in.rect();
            h.film = in.name();
        }
        // (In game 16: an alarm hand's film without the value, or the value without the film, gives the error routine's
        // warning, its module the original's remark on how to leave the alarm out and no error (see ReadWarning);
        // either way the alarm is then left out.)
        if (hands_[2].film.empty() != (alarmValue_ == -4)) in.warn("", "alarm_clock");
        if (hands_[2].film.empty()) alarmValue_ = -4;
        knobShape_ = in.u16();
        knobSound_.read(in);
        tickSound_.read(in);
        buttonImage_ = in.name();
        buttonArt_ = in.rect();
        button_ = in.rect();
        buttonShape_ = in.u16();
        readSceneFrameFlag(in, slept_);
        sleptSound_.read(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || alarmValue_ == -4) return -1;
        if (hands_[2].place.contains(x, y)) return knobShape_;
        if (button_.contains(x, y)) return buttonShape_;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || pressed_) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        if (alarmValue_ == -4) return false;
        if (hands_[2].place.contains(x, y)) {
            knobSound_.play(e);
            alarm_ = (alarm_ + 1) % 12;
            e.setValue(size_t(alarmValue_), alarm_);
            return true;
        }
        if (button_.contains(x, y)) {
            sleep(e);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            for (Hand& h : hands_) {
                h.video.reset();
                if (!h.film.empty()) {
                    try {
                        h.video = e.resources().video(h.film);
                    } catch (const Error& ex) {
                        e.log("alarm clock: film " + h.film + " could not be opened: " + ex.what());
                    }
                }
                h.shown = -1;
            }
            if (!buttonImage_.empty() && e.resources().has(buttonImage_)) buttonPicture_ = e.resources().image(buttonImage_);
            const double v = alarmValue_ >= 0 ? e.value(size_t(alarmValue_)) : 0;
            alarm_ = v >= 0 && v < 12 ? int(v) : 0;
            pressed_ = false;
            lastMinuteFrame_ = -1;
            state = State::Run;
        }
        if (state != State::Run) return;
        // (The hands as the original sets them: of their films' frames, the share the time is of the turn.)
        const uint32_t minutes = e.playerMinutesInAll();
        const double hour = double(minutes % 60) / 60.0 + double((minutes / 60) % 12);
        show(e, hands_[0], hour / 12.0);
        const int minuteFrame = show(e, hands_[1], double(minutes % 60) / 60.0);
        if (lastMinuteFrame_ >= 0 && minuteFrame != lastMinuteFrame_) tickSound_.play(e);
        lastMinuteFrame_ = minuteFrame;
        if (alarmValue_ != -4) showFrame(e, hands_[2], alarm_);
        if (pressed_ && buttonPicture_) e.draw({kPuzzleZ + 3, buttonPicture_, buttonArt_, button_.left, button_.top});
    }

private:
    struct Hand {
        Rect place;
        std::string film;
        std::unique_ptr<Video> video;
        std::shared_ptr<const Surface> picture;
        int shown = -1;
    };
    int show(Engine& e, Hand& h, double share) {
        if (!h.video || h.video->frameCount() == 0) return -1;
        const int frame = int(share * double(h.video->frameCount()));
        showFrame(e, h, frame);
        return frame;
    }
    void showFrame(Engine& e, Hand& h, int frame) {
        if (!h.video || h.video->frameCount() == 0) return;
        frame = std::clamp(frame, 0, int(h.video->frameCount()) - 1);
        if (frame != h.shown && e.drawing()) {
            try {
                h.picture = std::make_shared<const Surface>(toSurface(h.video->frame(uint32_t(frame)), true));
                h.shown = frame;
            } catch (const Error&) {
                return;
            }
        }
        if (h.picture) e.draw({kPuzzleZ + int32_t(&h - hands_.data()), h.picture, h.picture->bounds(), h.place.left, h.place.top});
    }
    // Sleep until the alarm (as in the original): on to the next time the hour is the alarm's.
    void sleep(Engine& e) {
        const uint32_t minutes = e.playerMinutesInAll();
        const int32_t hour = int32_t(minutes / 60), minute = int32_t(minutes % 60);
        int32_t alarm = alarm_;
        if (alarm <= hour) alarm += (hour - alarm) / 12 * 12 + 12;
        const int32_t ahead = (alarm - hour) * 60 - minute;
        e.setPlayerMinutes(minutes + uint32_t(std::max(ahead, 0)));
        pressed_ = true;
        e.setFlag(slept_.flag);
        sleptSound_.play(e);
        e.changeScene(slept_.change);
        finish();
    }

    int16_t alarmValue_ = -4;
    std::array<Hand, 3> hands_;
    int32_t knobShape_ = 0, buttonShape_ = 0;
    SpokenSoundBlock knobSound_, tickSound_, sleptSound_;
    std::string buttonImage_;
    Rect buttonArt_, button_;
    SceneAndFlag slept_;
    ExitZones exits_;
    std::shared_ptr<const Surface> buttonPicture_;
    int alarm_ = 0, lastMinuteFrame_ = -1;
    bool pressed_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// A clock with an alarm: it shows the player's time, and in alarm mode lets the
// hour be changed and set, which moves the player's clock to that hour.
//
// This emulates what the original of the first game on this engine
// version does, step for step, including where that is odd:
// - The time shown is taken once, when the clock is opened. Minutes show as a
//   quarter: up to 15 past is the first, up to 30 the second, and so on.
// - The alarm starts at the hour shown, or at the next hour if it is past the
//   first quarter.
// - The hour steps round a 12-hour dial; morning and afternoon swap on reaching
//   12 going up and on reaching 11 going down.
// - A button shows pressed for the record's press time (a millisecond in the
//   game looked at, so a single frame) while its sound starts.
// - The button under the pointer is noted as the pointer moves, and a click
//   anywhere in the area of the buttons acts on the one noted last, even if the
//   click is not on a button.
// - While the cancel button is pressed the time is shown, whichever mode it was in.
class SetClockPuzzle : public Puzzle {
public:
    // (In game 11: the shape the record names, lit, only inside a box with no top bound, from the time button's left to
    // the up button's right and down to the cancel button's bottom, its edges included, and there only over the other
    // mode's button, up, down, set and cancel; none over the dials or the light.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        const bool inArea = x <= buttonDest_[kUpButton].right && y <= buttonDest_[kCancelButton].bottom && x >= buttonDest_[kTimeButton].left;
        if (!inArea) return -1;
        const Button otherMode = stage_ == kAlarmMode ? kTimeButton : kAlarmButton;
        for (Button b : {otherMode, kUpButton, kDownButton, kSetButton, kCancelButton}) {
            if (buttonDest_[b].contains(x, y)) return int32_t(buttonShape_);
        }
        return -1;
    }
    void read(In& in) override {
        image_ = in.name();
        minutesDest_ = in.rect();
        hoursDest_ = in.rect();
        halfDest_ = in.rect();
        for (Rect& r : buttonDest_) r = in.rect();  // time, alarm, set, cancel, up, down
        lightDest_ = in.rect();
        for (Rect& r : minutesSource_) r = in.rect();
        for (Rect& r : hoursSource_) r = in.rect();
        morningSource_ = in.rect();
        afternoonSource_ = in.rect();
        for (Rect& r : buttonSource_) r = in.rect();
        timeLight_ = in.rect();
        alarmLight_ = in.rect();
        pressMs_ = in.u16();
        // (`set-clock/title-strings`, games 3 to 9: no pointer word, the hand (1) over
        // the buttons, and the press time in tenths of a second.)
        if (pressInTenths_) {
            buttonShape_ = 1;
            pressMs_ = uint16_t(pressMs_ * 100);
        } else {
            buttonShape_ = in.u16();  // the pointer shape over the buttons
        }
        buttonSound_.readNormal(in);
        solved_.read(in);
        solveDelaySeconds_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        point(x, y);
        if (leaving_ || !inArea_) return false;
        if (buttonSound_.name != "NO SOUND" && !e.soundPlaying(buttonSound_.channel)) buttonSound_.play(e);
        stage_ = kPressed;
        pressedUntilMs_ = e.totalTimeMs() + pressMs_;
        return true;
    }


    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            takeTime(e);
            stage_ = kTimeMode;
            next_ = kTimeMode;
            leaving_ = setting_ = inArea_ = false;
            state = State::Run;
            draw(e);
            return;
        }
        if (state == State::Trigger) {
            e.stopSound(buttonSound_.channel);
            if (leaving_) {
                exit_.apply(e);
            } else if (setting_) {
                // The alarm's hour becomes the time, on the hour.
                const uint32_t hour = alarmMorning_ ? (alarmHour_ == 11 ? 0u : alarmHour_ + 1u)
                                                    : (alarmHour_ == 11 ? 12u : alarmHour_ + 13u);
                // As in the original, only the hour and the minutes change: the day stays as it is, even
                // when the hour set has already gone by.
                e.setPlayerMinutes(e.playerMinutesInAll() / (24 * 60) * (24 * 60) + hour * 60);
                solved_.apply(e);
            }
            // (Games 3 to 9: the puzzle's end ends the frame's clock's wait.)
            e.endClockWait();
            finish();
            return;
        }
        switch (stage_) {
            case kTimeMode:
            case kAlarmMode: {
                // The button under the pointer is noted as the pointer moves, not only on a click.
                int32_t x = 0, y = 0;
                if (e.pointerInViewport(x, y)) point(x, y);
                break;
            }
            case kPressed:
                if (now >= pressedUntilMs_) stage_ = next_;
                break;
            case kHourUp:
                step(true);
                stage_ = kAlarmMode;
                break;
            case kHourDown:
                step(false);
                stage_ = kAlarmMode;
                break;
            case kSet:
                solveAtMs_ = now + uint32_t(solveDelaySeconds_) * 1000;
                setting_ = true;
                stage_ = kBeforeSound;
                break;
            case kBeforeSound:
                if (now < solveAtMs_) break;
                if (solveSound_.name != "NO SOUND") {
                    solveSound_.play(e);
                    stage_ = kSound;
                } else {
                    state = State::Trigger;
                }
                break;
            case kSound:
                if (!e.soundPlaying(solveSound_.channel)) {
                    e.stopSound(solveSound_.channel);
                    state = State::Trigger;
                }
                break;
            case kCancel:
                leaving_ = true;
                state = State::Trigger;
                break;
        }
        draw(e);
    }

private:
    // The steps, numbered as the original numbers them.
    enum Stage { kTimeMode, kAlarmMode, kPressed, kHourUp, kHourDown, kBeforeSound, kSet, kSound, kCancel };
    enum Button { kTimeButton, kAlarmButton, kSetButton, kCancelButton, kUpButton, kDownButton, kButtons };
    static constexpr int32_t kPuzzleZ = 100;

    // Reads the player's clock into the dial's terms and works out where the alarm starts.
    void takeTime(Engine& e) {
        const uint32_t hour = e.playerMinutes() / 60, minute = e.playerMinutes() % 60;
        timeMorning_ = true;
        if (hour == 0) {
            timeHour_ = 11;
        } else if (hour == 12) {
            timeHour_ = 11;
            timeMorning_ = false;
        } else if (hour < 12) {
            timeHour_ = uint16_t(hour - 1);
        } else {
            timeHour_ = uint16_t(hour - 13);
            timeMorning_ = false;
        }
        timeQuarter_ = minute <= 15 ? 0 : minute <= 30 ? 1 : minute <= 45 ? 2 : 3;
        alarmMorning_ = timeMorning_;
        alarmHour_ = timeHour_;
        if (timeQuarter_ > 0) {
            alarmHour_ = uint16_t((timeHour_ + 1) % 12);
            if (alarmHour_ == 11) alarmMorning_ = !timeMorning_;
        }
    }

    void step(bool up) {
        if (up) {
            alarmHour_ = uint16_t((alarmHour_ + 1) % 12);
            if (alarmHour_ == 11) alarmMorning_ = !alarmMorning_;
        } else {
            alarmHour_ = alarmHour_ == 0 ? 11 : uint16_t(alarmHour_ - 1);
            if (alarmHour_ == 10) alarmMorning_ = !alarmMorning_;
        }
    }

    // Notes which button the pointer is on, as the original does while the pointer moves.
    void point(int32_t x, int32_t y) {
        inArea_ = x < buttonDest_[kUpButton].right && y < buttonDest_[kCancelButton].bottom && x >= buttonDest_[kTimeButton].left;
        if (!inArea_) return;
        if (stage_ == kTimeMode && buttonDest_[kAlarmButton].contains(x, y)) {
            next_ = kAlarmMode;
        } else if (stage_ == kAlarmMode && buttonDest_[kTimeButton].contains(x, y)) {
            next_ = kTimeMode;
        } else if (stage_ == kAlarmMode && buttonDest_[kUpButton].contains(x, y)) {
            next_ = kHourUp;
        } else if (stage_ == kAlarmMode && buttonDest_[kDownButton].contains(x, y)) {
            next_ = kHourDown;
        } else if (stage_ == kAlarmMode && buttonDest_[kSetButton].contains(x, y)) {
            next_ = kSet;
        } else if (buttonDest_[kCancelButton].contains(x, y)) {
            next_ = kCancel;
        }
    }

    void put(Engine& e, const Rect& source, const Rect& dest) {
        e.draw({kPuzzleZ, picture_, source, dest.left, dest.top});
    }

    void draw(Engine& e) {
        if (!picture_) return;
        const bool showsTime = stage_ == kTimeMode || stage_ == kCancel || (stage_ == kPressed && next_ == kCancel);
        const bool morning = showsTime ? timeMorning_ : alarmMorning_;
        put(e, morning ? morningSource_ : afternoonSource_, halfDest_);
        put(e, showsTime ? timeLight_ : alarmLight_, lightDest_);
        put(e, hoursSource_[(showsTime ? timeHour_ : alarmHour_) % 12], hoursDest_);
        put(e, minutesSource_[showsTime ? timeQuarter_ : 0], minutesDest_);
        if (stage_ != kPressed) return;
        int button = -1;
        switch (next_) {
            case kTimeMode: button = kTimeButton; break;
            case kAlarmMode: button = kAlarmButton; break;
            case kHourUp: button = kUpButton; break;
            case kHourDown: button = kDownButton; break;
            case kSet: button = kSetButton; break;
            case kCancel: button = kCancelButton; break;
            default: break;
        }
        if (button >= 0) put(e, buttonSource_[button], buttonDest_[button]);
    }

    std::string image_;
    Rect minutesDest_, hoursDest_, halfDest_, lightDest_;
    std::array<Rect, kButtons> buttonDest_{}, buttonSource_{};
    std::array<Rect, 4> minutesSource_{};
    std::array<Rect, 12> hoursSource_{};
    Rect morningSource_, afternoonSource_, timeLight_, alarmLight_;
    uint16_t pressMs_ = 0, solveDelaySeconds_ = 0;
    SoundRef buttonSound_, solveSound_;
    Outcome solved_, exit_;

    std::shared_ptr<const Surface> picture_;
    Stage stage_ = kTimeMode, next_ = kTimeMode;
    uint16_t timeHour_ = 0, timeQuarter_ = 0, alarmHour_ = 0;  // hours count from 1 o'clock: 11 is twelve
    bool timeMorning_ = true, alarmMorning_ = true;
    bool leaving_ = false, setting_ = false, inArea_ = false;
    uint32_t pressedUntilMs_ = 0, solveAtMs_ = 0;
    uint16_t buttonShape_ = 0;

public:
    explicit SetClockPuzzle(bool pressInTenths = false) : pressInTenths_(pressInTenths) {}

private:
    bool pressInTenths_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 6's ham radio (`ham-radio`, 3985 bytes and 168 for each other station); no class tunes a radio or takes Morse,
// so it is a class of its own. Wheels show the frequency, each rolling a frame at a time toward its digit (300, 200,
// 100 or 50 ms a frame by the distance left; the roll sound each frame). Sixteen buttons, each pressed 250 ms with its
// sound (on a quiet channel) and acting then, none taken while a wheel rolls: ten digit keys (the digits move left, the
// new one enters at the right), connect (the right frequency, the start one, another station, else one of three
// no-station remarks: each with its words and flag), dot and dash (four at most; a fifth says the bad-letter remark),
// send (the Morse decoded to a letter, else the bad-letter remark; the text grows: ten letters say one remark, as many
// as the password's word another while connected; connected, the password, then the code word, solve it), and two that
// clear. The off switch rolls every wheel to 1 and ends the puzzle: solved, the solved outcome; else the way out's. The
// hand (1) over the buttons and the switch. The Morse entry's words: see showMorse.
class HamRadioPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        digits_ = std::min<uint16_t>(in.u16(), 8);
        readStation(in, start_);
        readStation(in, correct_);
        passwordLength_ = in.u16();
        password_ = in.name();
        passwordFlag_.label = in.s16();
        passwordFlag_.value = in.u8();
        codeWord_ = in.name();
        in.skip(2);
        for (Rect& r : digitDest_) r = in.rect();
        for (Rect& r : buttonDest_) r = in.rect();
        for (Rect& r : digitSource_) r = in.rect();
        for (Rect& r : buttonDown_) r = in.rect();
        rollSound_.readNormal(in);
        for (Said& s : said_) readSaid(in, s);
        for (Said& s : noStation_) readSaid(in, s);
        solved_.read(in);
        in.skip(2);  // the solve delay: never used by the game
        readSaid(in, solveSaid_);
        switchDest_ = in.rect();
        switchSource_ = in.rect();
        exit_.read(in);
        in.skip(2 + 49);  // the exit delay and sound: never used by the game
        others_.resize(in.u16());
        for (Station& s : others_) readStation(in, s);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Open || rolling_) return -1;
        if (anyContains(buttonDest_, x, y)) return 1;
        return switchDest_.contains(x, y) ? 1 : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Open || rolling_ || pressed_ >= 0) return false;
        for (size_t i = 0; i < buttonDest_.size(); ++i) {
            if (!buttonDest_[i].contains(x, y)) continue;
            pressed_ = int(i);
            pressedUntilMs_ = e.totalTimeMs() + 250;
            const SoundRef& s = said_[i < 10 ? 0 : i - 9].sound;
            if (!e.soundPlaying(s.channel)) s.play(e);
            return true;
        }
        if (switchDest_.contains(x, y)) {
            // (Off: every wheel to 1, then the end.)
            for (uint16_t& d : shown_) d = 1;
            for (size_t i = 0; i < digits_; ++i) target_[i] = frameOf(1);
            rolling_ = true;
            stage_ = Stage::TurningOff;
            e.showCaption("");
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (size_t i = 0; i < digits_; ++i) {
                shown_[i] = start_.digits[i];
                target_[i] = frameOf(shown_[i]);
                frame_[i] = 1;
                nextMs_[i] = now;
            }
            rolling_ = true;
            connected_ = passwordTaken_ = solved_once_ = false;
            entry_.clear();
            text_.clear();
            pressed_ = -1;
            stage_ = Stage::Open;
            state = State::Run;
            say(e, start_.said);
        }
        if (state == State::Run) {
            roll(e, now);
            if (stage_ == Stage::TurningOff && !rolling_) state = State::Trigger;
            if (pressed_ >= 0 && now >= pressedUntilMs_) {
                const int button = pressed_;
                pressed_ = -1;
                act(e, button);
            }
        }
        if (state == State::Trigger) {
            e.stopSound(rollSound_.channel);
            if (solved_once_) solved_.apply(e); else exit_.apply(e);
            finish();
            return;
        }
        if (!picture_) return;
        for (size_t i = 0; i < digits_; ++i) {
            if (frame_[i] < digitSource_.size()) e.draw({kPuzzleZ, picture_, digitSource_[frame_[i]], digitDest_[i].left, digitDest_[i].top});
        }
        if (pressed_ >= 0) e.draw({kPuzzleZ, picture_, buttonDown_[size_t(pressed_)], buttonDest_[size_t(pressed_)].left, buttonDest_[size_t(pressed_)].top});
        if (stage_ == Stage::TurningOff) e.draw({kPuzzleZ, picture_, switchSource_, switchDest_.left, switchDest_.top});
    }

private:
    enum class Stage { Open, TurningOff };
    static constexpr int32_t kPuzzleZ = 100;
    struct Said {
        std::string words;
        SoundRef sound;
    };
    struct Station {
        std::array<uint16_t, 8> digits{};
        Said said;
        Flag flag;
    };
    static void readSaid(In& in, Said& s) {
        s.words = in.name(100);
        s.sound.readNormal(in);
    }
    static void readStation(In& in, Station& s) {
        for (uint16_t& d : s.digits) d = in.u16();
        readSaid(in, s.said);
        s.flag.label = in.s16();
        s.flag.value = in.u8();
    }
    static void say(Engine& e, const Said& s) {
        s.sound.play(e);
        if (!s.words.empty()) e.showSpoken(s.words);
    }
    // A digit's frame among the wheel's 30: 0 at 27, d at 3 (d - 1).
    static uint32_t frameOf(uint16_t digit) { return digit == 0 ? 27u : 3u * uint32_t(digit - 1); }
    void roll(Engine& e, uint32_t now) {
        if (!rolling_) return;
        bool any = false;
        for (size_t i = 0; i < digits_; ++i) {
            if (frame_[i] == target_[i]) continue;
            any = true;
            if (now < nextMs_[i]) continue;
            if (++frame_[i] == 29) frame_[i] = 0;  // (frame 29 is never shown)
            rollSound_.play(e);
            const int32_t distance = (int32_t(target_[i]) - int32_t(frame_[i]) + 30) % 30;
            nextMs_[i] = now + (distance <= 1 ? 300 : distance <= 3 ? 200 : distance <= 5 ? 100 : 50);
        }
        rolling_ = any;
    }
    bool tuned(const Station& s) const {
        for (size_t i = 0; i < digits_; ++i) {
            if (shown_[i] != s.digits[i]) return false;
        }
        return true;
    }
    // (In game 6: the Morse entry's words are the font code the original holds, then for each symbol the words of the
    // record's dot or dash sound (said 2 and 3) less their own closing code, then the original's closing code; the two
    // codes are the game's own text, from the package.)
    void showMorse(Engine& e) const {
        const std::string cut = e.programText("ham_radio", "morse_cut");
        std::string words = e.programText("ham_radio", "morse_start");
        for (uint8_t s : entry_) {
            std::string one = said_[s == 1 ? 2 : 3].words;
            if (!cut.empty() && one.size() >= cut.size() && one.compare(one.size() - cut.size(), cut.size(), cut) == 0) {
                one.resize(one.size() - cut.size());
            }
            words += one;
        }
        e.showCaption(words + e.programText("ham_radio", "morse_end"));
    }
    // Standard Morse: dot 1, dash 2, up to four symbols, to a lowercase letter; 0 when none.
    static char decode(const std::vector<uint8_t>& entry) {
        static const char* const kCodes[26] = {"12",   "2111", "2121", "211", "1",    "1121", "221", "1111", "11",
                                               "1222", "212",  "1211", "22",  "21",   "222",  "1221", "2212", "121",
                                               "111",  "2",    "112",  "1112", "122", "2112", "2122", "2211"};
        std::string code;
        for (uint8_t s : entry) code.push_back(char('0' + s));
        for (int i = 0; i < 26; ++i) {
            if (code == kCodes[i]) return char('a' + i);
        }
        return 0;
    }
    void act(Engine& e, int button) {
        if (button < 10) {
            for (size_t i = 0; i + 1 < digits_; ++i) shown_[i] = shown_[i + 1];
            if (digits_ > 0) shown_[digits_ - 1] = uint16_t(button == 9 ? 0 : button + 1);
            for (size_t i = 0; i < digits_; ++i) target_[i] = frameOf(shown_[i]);
            rolling_ = true;
            return;
        }
        switch (button) {
            case 10: {  // connect
                entry_.clear();
                text_.clear();
                e.showCaption("");
                connected_ = tuned(correct_);
                const Station* found = connected_ ? &correct_ : tuned(start_) ? &start_ : nullptr;
                for (size_t i = 0; !found && i < others_.size(); ++i) {
                    if (tuned(others_[i])) found = &others_[i];
                }
                if (found) {
                    e.setFlag(found->flag);
                    say(e, found->said);
                } else {
                    say(e, noStation_[size_t(krol::UniformInt<int>(0, 2)(e.random()))]);
                }
                break;
            }
            case 11:
            case 12:
                if (entry_.size() >= 4) {
                    say(e, said_[7]);
                    entry_.clear();
                } else {
                    entry_.push_back(uint8_t(button - 10));
                    showMorse(e);
                }
                break;
            case 13: {  // send
                const char letter = decode(entry_);
                entry_.clear();
                if (!letter) {
                    say(e, said_[7]);
                    break;
                }
                text_.push_back(letter);
                e.showCaption(text_);
                if (text_.size() >= 10) {
                    text_.clear();
                    say(e, said_[10]);
                } else if (connected_ && text_.size() >= passwordLength_) {
                    text_.clear();
                    say(e, said_[8]);
                } else if (connected_ && !passwordTaken_ && text_ == password_) {
                    passwordTaken_ = true;
                    text_.clear();
                    e.setFlag(passwordFlag_);
                    say(e, said_[9]);
                } else if (connected_ && passwordTaken_ && text_ == codeWord_) {
                    solved_once_ = true;
                    text_.clear();
                    say(e, solveSaid_);
                }
                break;
            }
            case 14:
                entry_.clear();
                e.showCaption(text_);
                break;
            case 15:
                entry_.clear();
                text_.clear();
                e.showCaption("");
                break;
            default:
                break;
        }
    }

    std::string image_, password_, codeWord_;
    uint16_t digits_ = 0, passwordLength_ = 0;
    Station start_, correct_;
    std::vector<Station> others_;
    Flag passwordFlag_;
    std::array<Rect, 8> digitDest_{};
    std::array<Rect, 16> buttonDest_{}, buttonDown_{};
    std::array<Rect, 30> digitSource_{};
    SoundRef rollSound_;
    std::array<Said, 11> said_{};
    std::array<Said, 3> noStation_{};
    Said solveSaid_;
    Outcome solved_, exit_;
    Rect switchDest_, switchSource_;

    std::shared_ptr<const Surface> picture_;
    Stage stage_ = Stage::Open;
    std::array<uint16_t, 8> shown_{};
    std::array<uint32_t, 8> frame_{}, target_{}, nextMs_{};
    bool rolling_ = false, connected_ = false, passwordTaken_ = false, solved_once_ = false;
    std::vector<uint8_t> entry_;
    std::string text_;
    int pressed_ = -1;
    uint32_t pressedUntilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Game 2's sound equalizer (`sound-equalizer`); no
// other class mixes sounds by sliders, so it is a class of its own. Three sounds play looped; sliders 0 to 2 set each
// one's rate (min + int((max - min) x fraction)), sliders 3 to 5 its volume (min + fraction x (max - min)), by the
// difficulty's ranges. The fractions start from the record's percents for the difficulty, once a game, and are kept
// with the saved game. A slider is dragged: its fraction moves by the vertical move over its height (up is more), held
// to 0..1. Moving a slider clears the mark of its kind; for the solve sound, a value inside the difficulty's target
// window (inclusive) sets the mark and takes the slider range's maximum. Both marks set: the solved flag (nothing
// else). As released no rate can reach the target window, so the flag is never set; the button always leaves: the
// sounds stop, the exit sound is heard out, then the exit scene change.
class EqualizerPuzzle : public Puzzle {
public:
    void read(In& in) override {
        smallUnits_ = in.units.smallSizes();
        image_ = in.name();
        buttonSource_ = in.rect();
        buttonDest_ = in.rect();
        sliderSource_ = in.rect();
        for (Slider& s : sliders_) {
            s.x = in.u16();
            s.bottom = in.u16();
            s.top = in.u16();
        }
        lightSource_ = in.rect();
        for (auto& slider : lights_) {
            for (Rect& r : slider) r = in.rect();
        }
        for (auto& d : starts_) {
            for (uint16_t& v : d) v = in.u16();
        }
        for (SoundRef& s : sounds_) s.readNormal(in);
        for (auto& d : ranges_) {
            for (Window& w : d) w = readWindow(in);
        }
        solveIndex_ = std::min<uint16_t>(in.u16(), 2);
        for (Window& w : targets_) w = readWindow(in);
        exit_ = readSceneChange(in);
        exit_.soundWord = in.u16();
        exit_.rendering = exit_.soundWord;
        exitSound_.readNormal(in);
        solvedFlag_.label = in.s16();
        solvedFlag_.value = in.u8();
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || leaving_) return -1;
        if (buttonDest_.contains(x, y) || sliderAt(x, y) >= 0) return smallUnits_ ? kCursorHotspot : 1;
        return -1;
    }
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || leaving_) return false;
        if (buttonDest_.contains(x, y)) {
            for (const SoundRef& s : sounds_) e.stopSound(s.channel);
            leaving_ = true;
            if (silentName(exitSound_.name)) state = State::Trigger; else exitSound_.play(e);
            return true;
        }
        dragging_ = sliderAt(x, y);
        lastY_ = y;
        return dragging_ >= 0;
    }
    void moved(Engine& e, int32_t, int32_t y) override {
        if (dragging_ < 0 || leaving_) return;
        const Slider& s = sliders_[size_t(dragging_)];
        const int32_t height = std::max<int32_t>(int32_t(s.bottom) - int32_t(s.top), 1);
        double& f = fraction(e, size_t(dragging_));
        f = std::clamp(f + double(lastY_ - y) / double(height), 0.0, 1.0);
        lastY_ = y;
        apply(e, size_t(dragging_));
        if (rateMark_ && volumeMark_ && solvedFlag_.label != kNoFlag) e.setFlag(solvedFlag_);
    }
    void released(Engine&, int32_t, int32_t) override { dragging_ = -1; }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            difficulty_ = int(e.difficultyLevel());
            if (difficulty_ < 0 || difficulty_ > 2) difficulty_ = 0;
            // (In game 2: the fractions and their "set" mark are in the game state the saved game keeps, the mark
            // cleared by a new game: kept here with the saved game, which a new game empties.)
            std::string& kept = e.keptText("equalizer");
            if (kept.empty()) {
                for (size_t i = 0; i < 6; ++i) fractions_[i] = double(float(starts_[size_t(difficulty_)][i]) * 0.01f);
            } else {
                std::istringstream values(kept);
                for (double& f : fractions_) values >> f;
            }
            keepFractions(e);
            for (const SoundRef& s : sounds_) e.playSound(s.name, s.channel, 0, s.volume);
            for (size_t i = 0; i < 6; ++i) apply(e, i);
            picture_ = e.resources().image(image_);
            leaving_ = false;
            dragging_ = -1;
            state = State::Run;
        }
        if (state == State::Run && leaving_ && !e.soundPlaying(exitSound_.channel)) state = State::Trigger;
        if (state == State::Trigger) {
            e.changeScene(exit_);
            finish();
            return;
        }
        if (!picture_) return;
        // (In game 2: the power button drawn lit at its place from the start until it is clicked; each slider's knob
        // centered at its fraction of the way up, the travel's product cut toward zero, and as many of its ten lights
        // as whole tenths of the fraction.)
        if (!leaving_) e.draw({kPuzzleZ, picture_, buttonSource_, buttonDest_.left, buttonDest_.top});
        for (size_t i = 0; i < 6; ++i) {
            const Slider& s = sliders_[i];
            const int32_t y = int32_t(s.bottom) - int32_t(fractions_[i] * double(int32_t(s.bottom) - int32_t(s.top)));
            e.draw({kPuzzleZ, picture_, sliderSource_, int32_t(s.x) - sliderSource_.width() / 2, y - sliderSource_.height() / 2});
            const int lit = int(fractions_[i] * 10.0);
            for (int l = 0; l < lit && l < 10; ++l) e.draw({kPuzzleZ, picture_, lightSource_, lights_[i][size_t(l)].left, lights_[i][size_t(l)].top});
        }
    }

private:
    struct Slider {
        uint16_t x = 0, bottom = 0, top = 0;
    };
    struct Window {
        int16_t volumeMin = 0, volumeMax = 0;
        uint32_t rateMin = 0, rateMax = 0;
    };
    static constexpr int32_t kPuzzleZ = 100;
    static Window readWindow(In& in) {
        Window w;
        w.volumeMin = in.s16();
        w.volumeMax = in.s16();
        w.rateMin = in.u32();
        w.rateMax = in.u32();
        return w;
    }
    int sliderAt(int32_t x, int32_t y) const {
        for (size_t i = 0; i < sliders_.size(); ++i) {
            const Slider& s = sliders_[i];
            if (x >= int32_t(s.x) - 6 && x <= int32_t(s.x) + 10 && y >= int32_t(s.top) - 5 && y <= int32_t(s.bottom) + 5) return int(i);
        }
        return -1;
    }
    void keepFractions(Engine& e) const {
        std::string out;
        char one[32];
        for (double f : fractions_) {
            std::snprintf(one, sizeof one, "%.17g ", f);
            out += one;
        }
        e.keptText("equalizer") = out;
    }
    double& fraction(Engine& e, size_t i) {
        (void)e;
        return fractions_[i];
    }
    // A slider's value to its sound. (In game 2: the rate, the range's maximum when the mark is set, goes to the
    // sound's channel as a 16-bit word of samples a second, while sound is on.)
    void apply(Engine& e, size_t i) {
        keepFractions(e);
        const size_t sound = i % 3;
        const Window& range = ranges_[size_t(difficulty_)][sound];
        const Window& target = targets_[size_t(difficulty_)];
        if (i < 3) {
            uint32_t rate = range.rateMin + uint32_t(int64_t(double(range.rateMax - range.rateMin) * fractions_[i]));
            rateMark_ = sound == solveIndex_ && rate >= target.rateMin && rate <= target.rateMax;
            if (rateMark_) rate = range.rateMax;
            e.mixer().setRate(sounds_[sound].channel, uint32_t(uint16_t(rate)));
            return;
        }
        const double low = range.volumeMin * 0.01, high = range.volumeMax * 0.01;
        double volume = low + fractions_[i] * (high - low);
        volumeMark_ = sound == solveIndex_ && volume >= target.volumeMin * 0.01 && volume <= target.volumeMax * 0.01;
        if (volumeMark_) volume = high;
        e.mixer().setVolume(sounds_[sound].channel, uint32_t(std::lround(std::clamp(volume, 0.0, 1.0) * 100.0)));
    }

    bool smallUnits_ = false, leaving_ = false, rateMark_ = false, volumeMark_ = false;
    std::string image_;
    Rect buttonSource_, buttonDest_, sliderSource_, lightSource_;
    std::array<Slider, 6> sliders_{};
    std::array<std::array<Rect, 10>, 6> lights_{};
    std::array<std::array<uint16_t, 6>, 3> starts_{};
    std::array<SoundRef, 3> sounds_;
    std::array<std::array<Window, 3>, 3> ranges_{};
    std::array<Window, 3> targets_{};
    uint16_t solveIndex_ = 0;
    SceneChange exit_;
    SoundRef exitSound_;
    Flag solvedFlag_;
    std::array<double, 6> fractions_{};
    int difficulty_ = 0, dragging_ = -1;
    int32_t lastY_ = 0;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Game 8's lathe (`cutting`, 1375 bytes); no class cuts by
// a carriage, a lever and a motor, so it is a class of its own. The carriage moves a position left or right (only with
// the lever up: pointers 6 and 7, the base-moving sound), the switch turns the motor on or off (1, the switch sound),
// the lever goes a notch deeper (4; at its last notch 5, and a click brings it back up; the lever sound). With the
// motor on its picture runs a frame each frame time; at each turn round the spinning sound (on a quiet channel), turns
// 2 to 11 the cutting sound (on a quiet channel) while the lever is down, 12 and 13 that sound stopped, and turn 14
// stops the motor and cuts the position to the lever's depth (never shallower). A cut made without the record's item
// in hand or kept takes the unsafe scene change; otherwise the lever comes back up. With the motor off, every depth
// its wanted one: the record's seconds, the solve sound heard out, the solved outcome. The way out sets its flag only
// once something has been cut. Nothing kept between visits.
class CuttingPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        animationImage_ = in.name();
        positions_ = std::clamp<uint16_t>(in.u16(), 1, kMost);
        in.skip(4);
        noAnimDest_ = in.rect();
        leverSpot_ = in.rect();
        switchSpot_ = in.rect();
        for (Rect& r : markDest_) r = in.rect();
        for (Rect& r : positionRect_) r = in.rect();
        for (Rect& r : bladeDest_) r = in.rect();
        animationDest_ = in.rect();
        noAnimSource_ = in.rect();
        for (Rect& r : leverSource_) r = in.rect();
        switchOnSource_ = in.rect();
        for (Rect& r : markSource_) r = in.rect();
        for (Rect& r : bladeSource_) r = in.rect();
        baseSource_ = in.rect();
        animationFrames_ = std::min<uint16_t>(in.u16(), 12);
        for (Rect& r : animationSource_) r = in.rect();
        frameMs_ = std::max<uint16_t>(in.u16(), 1);
        for (uint16_t& d : wanted_) d = in.u16();
        spinningSound_.readNormal(in);
        baseSound_.readNormal(in);
        switchSound_.readNormal(in);
        leverSound_.readNormal(in);
        cuttingSound_.readNormal(in);
        solved_.read(in);
        solveSeconds_ = in.u16();
        solveSound_.readNormal(in);
        checksItem_ = in.u8() != 0;
        item_ = in.s16();
        unsafe_ = readSceneChange(in);
        unsafe_.rendering = in.u16();  // its stop-rendering word (see SceneChange::rendering)
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && stage_ != Stage::Solving ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ == Stage::Solving) return -1;
        switch (hit(x, y)) {
            case Hit::Left: return 6;
            case Hit::Right: return 7;
            case Hit::Switch: return 1;
            case Hit::Lever: return lever_ == 3 ? 5 : 4;
            default: return -1;
        }
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ == Stage::Solving) return false;
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        switch (hit(x, y)) {
            case Hit::Left:
                --position_;
                baseSound_.play(e);
                return true;
            case Hit::Right:
                ++position_;
                baseSound_.play(e);
                return true;
            case Hit::Switch:
                motorOn_ = !motorOn_;
                if (motorOn_) {
                    turns_ = 0;
                    frame_ = 0;
                    nextMs_ = e.totalTimeMs() + frameMs_;
                }
                switchSound_.play(e);
                return true;
            case Hit::Lever:
                lever_ = lever_ == 3 ? 0 : lever_ + 1;
                leverSound_.play(e);
                return true;
            default:
                return false;
        }
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            animation_ = e.resources().has(animationImage_) ? e.resources().image(animationImage_) : picture_;
            // (In game 8: a record that needs an item drops, as it starts, a thing in hand that is not that item; a cut
            // then needs the item in the inventory's row or in hand.)
            if (checksItem_ && e.heldItem() >= 0 && e.heldItem() != item_) e.setHeldItem(-1);
            depth_.fill(0);
            position_ = 0;
            lever_ = 0;
            motorOn_ = leaving_ = false;
            stage_ = Stage::Open;
            state = State::Run;
        }
        if (state == State::Run && stage_ == Stage::Open && motorOn_ && now >= nextMs_) {
            nextMs_ = now + frameMs_;
            if (++frame_ >= std::max<uint16_t>(animationFrames_, 1)) {
                frame_ = 0;
                if (!e.soundPlaying(spinningSound_.channel)) spinningSound_.play(e);
                ++turns_;
                if (turns_ >= 2 && turns_ <= 11 && lever_ > 0 && !e.soundPlaying(cuttingSound_.channel)) cuttingSound_.play(e);
                if (turns_ == 12 || turns_ == 13) e.stopSound(cuttingSound_.channel);
                if (turns_ == 14) {
                    motorOn_ = false;
                    depth_[size_t(position_)] = std::max(depth_[size_t(position_)], uint16_t(lever_));
                    // (A cut at this position deeper than nothing.)
                    if (depth_[size_t(position_)] > 0 && checksItem_ && e.heldItem() != item_ && !e.hasItem(item_)) {
                        stage_ = Stage::Unsafe;
                    } else {
                        lever_ = 0;
                    }
                }
            }
        }
        if (state == State::Run && stage_ == Stage::Open && !motorOn_) {
            bool right = true;
            for (size_t i = 0; i < positions_; ++i) right = right && depth_[i] == wanted_[i];
            if (right) {
                stage_ = Stage::Solving;
                untilMs_ = now + uint32_t(solveSeconds_) * 1000;
                soundStarted_ = false;
            }
        }
        if (state == State::Run && stage_ == Stage::Solving) {
            if (!soundStarted_ && now >= untilMs_) {
                soundStarted_ = true;
                solveSound_.play(e);
            } else if (soundStarted_ && !e.soundPlaying(solveSound_.channel)) {
                state = State::Trigger;
            }
        }
        if (state == State::Run && stage_ == Stage::Unsafe) {
            for (const SoundRef* s : {&spinningSound_, &cuttingSound_}) e.stopSound(s->channel);
            e.changeScene(unsafe_);
            finish();
            return;
        }
        if (state == State::Trigger) {
            for (const SoundRef* s : {&spinningSound_, &cuttingSound_, &baseSound_, &switchSound_, &leverSound_}) e.stopSound(s->channel);
            if (leaving_) {
                e.changeScene(exit_.change);
                const bool cut = std::any_of(depth_.begin(), depth_.end(), [](uint16_t d) { return d > 0; });
                if (cut) e.setFlag(exit_.flag);
            } else {
                solved_.apply(e);
            }
            finish();
            return;
        }
        draw(e);
    }

private:
    enum class Stage { Open, Solving, Unsafe };
    enum class Hit { None, Left, Right, Switch, Lever };
    static constexpr uint16_t kMost = 8;
    static constexpr int32_t kPuzzleZ = 100;
    Hit hit(int32_t x, int32_t y) const {
        const Rect& at = positionRect_[size_t(position_)];
        if (at.contains(x, y)) {
            const bool left = x < (at.left + at.right) / 2;
            if (left && lever_ == 0 && position_ > 0) return Hit::Left;
            if (!left && lever_ == 0 && position_ + 1 < int32_t(positions_)) return Hit::Right;
        }
        if (switchSpot_.contains(x, y)) return Hit::Switch;
        if (leverSpot_.contains(x, y)) return Hit::Lever;
        return Hit::None;
    }
    // (In game 8, in its order: with the motor on, the lit switch and the motor's running picture (its own picture),
    // else the still one; the base at the carriage's position; the lever's notch (none up); each cut position's mark:
    // depth 1 the first, 2 the second, 3 by its neighbors cut to 3 (the first position: the fifth if the next is, else
    // the third; a middle one: the sixth if both, the fourth if the one before, the fifth if the next, else the third;
    // the last: the fourth if the one before, else the third); then the blade by the lever over the carriage's
    // position.)
    void draw(Engine& e) {
        if (!picture_) return;
        if (motorOn_ && frame_ < animationSource_.size()) {
            e.draw({kPuzzleZ, picture_, switchOnSource_, switchSpot_.left, switchSpot_.top});
            e.draw({kPuzzleZ, animation_, animationSource_[frame_], animationDest_.left, animationDest_.top});
        } else {
            e.draw({kPuzzleZ, picture_, noAnimSource_, noAnimDest_.left, noAnimDest_.top});
        }
        const Rect& at = positionRect_[size_t(position_)];
        e.draw({kPuzzleZ + 1, picture_, baseSource_, at.left, at.top});
        if (lever_ > 0) e.draw({kPuzzleZ + 1, picture_, leverSource_[size_t(lever_ - 1)], leverSpot_.left, leverSpot_.top});
        for (size_t i = 0; i < positions_; ++i) {
            const uint16_t d = depth_[i];
            if (d == 0) continue;
            size_t mark = d == 1 ? 0 : 1;
            if (d >= 3) {
                const bool before = i > 0 && depth_[i - 1] == 3, next = i + 1 < positions_ && depth_[i + 1] == 3;
                mark = before && next ? 5 : before ? 3 : next ? 4 : 2;
            }
            e.draw({kPuzzleZ + 1, picture_, markSource_[mark], markDest_[i].left, markDest_[i].top});
        }
        e.draw({kPuzzleZ + 2, picture_, bladeSource_[size_t(lever_)], bladeDest_[size_t(position_)].left, bladeDest_[size_t(position_)].top});
    }

    std::string image_, animationImage_;
    uint16_t positions_ = 1, animationFrames_ = 0, frameMs_ = 1, solveSeconds_ = 0;
    Rect noAnimDest_, leverSpot_, switchSpot_, animationDest_, noAnimSource_, switchOnSource_, baseSource_, exitSpot_;
    std::array<Rect, kMost> markDest_{}, positionRect_{}, bladeDest_{};
    std::array<Rect, 3> leverSource_{};
    std::array<Rect, 6> markSource_{};
    std::array<Rect, 4> bladeSource_{};
    std::array<Rect, 12> animationSource_{};
    std::array<uint16_t, kMost> wanted_{};
    SoundRef spinningSound_, baseSound_, switchSound_, leverSound_, cuttingSound_, solveSound_;
    Outcome solved_, exit_;
    bool checksItem_ = false;
    int16_t item_ = -1;
    SceneChange unsafe_;

    std::shared_ptr<const Surface> picture_, animation_;
    std::array<uint16_t, kMost> depth_{};
    int32_t position_ = 0, lever_ = 0;
    bool motorOn_ = false, leaving_ = false, soundStarted_ = false;
    uint16_t frame_ = 0;
    uint32_t turns_ = 0, nextMs_ = 0, untilMs_ = 0;
    Stage stage_ = Stage::Open;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Games 6's and 7's peephole (`peephole`, 350 bytes): a part of a picture
// shown in a frame and panned by four buttons held down (up, down, left, right), between limits the record's inner
// bounds set; the offset starts at nothing on every visit. A held button moves the view, whenever 1000 / speed ms
// (whole) have gone by since the last step, by the time gone over that (the rest dropped); a limit reached disables
// that button (drawn from its disabled picture) and leaving one enables it again; a pressed button is drawn from its
// down picture. The way out (9) is the only way to leave. A class of its own: the text scroll is laid out text with no
// way out, this a picture with an outcome. The pictures named for the autotext surfaces show them in game 6
// (Engine::autotextPicture), and game 7's; game 7's scroll down stops at the surface's written text (see execute).
class PeepholePuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        buttonsImage_ = in.name();
        seeThrough_ = uint8_t(in.u16() & 0xff);  // the see-through byte (see execute)
        inner_ = in.rect();
        start_ = in.rect();
        dest_ = in.rect();
        for (Rect& r : buttonDest_) r = in.rect();
        for (Rect& r : buttonDown_) r = in.rect();
        for (Rect& r : buttonOff_) r = in.rect();
        speed_ = in.u8();
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (anyContains(buttonDest_, x, y)) return 1;
        return -1;
    }
    bool tap(Engine&, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // (Game 9: a list page's entries that lead to a scene, each where its text lies on the page, put at the
        // window's place (edges inside), the first that holds the click; it leaves by the way out, to that scene.)
        for (const auto& [r, scene] : links_) {
            if (x < r.left + dest_.left || x > r.right + dest_.left || y < r.top + dest_.top || y > r.bottom + dest_.top) continue;
            exit_.change.scene = scene;
            state = State::Trigger;
            return true;
        }
        if (!exitSpot_.contains(x, y)) return false;
        state = State::Trigger;
        return true;
    }
    void takeSceneLinks(const std::vector<std::pair<Rect, uint16_t>>& links) override { links_ = links; }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            // (Game 6: a picture named for an autotext surface is that surface; see Engine::autotextPicture.)
            picture_ = e.resources().has(image_) ? e.resources().image(image_) : e.autotextPicture(image_);
            if (!picture_) e.log("peephole: no picture " + image_);
            buttons_ = !buttonsImage_.empty() && buttonsImage_ != image_ && e.resources().has(buttonsImage_) ? e.resources().image(buttonsImage_) : picture_;
            // (Limits: x from inner.left - start.left to inner.right - start.right, y likewise.)
            least_ = {inner_.left - start_.left, inner_.top - start_.top};
            most_ = {inner_.right - start_.right, inner_.bottom - start_.bottom};
            // (Game 7: for a picture named for an autotext surface the lowest limit is the surface's written height
            // (where its last line begins, -1 if never written) less the start source's bottom as stored (edges in), so
            // the view stops at the end of the text, not at the record's bounds.)
            if (e.has(Feature::textScrollStopsAtEnd) && !e.resources().has(image_)) {
                const int32_t storedBottom = start_.bottom - (start_.right > start_.left && start_.bottom > start_.top ? 1 : 0);
                most_.second = e.autotextTextHeight(image_) - storedBottom;
            }
            offset_ = {std::clamp<int32_t>(0, least_.first, std::max(least_.first, most_.first)),
                       std::clamp<int32_t>(0, least_.second, std::max(least_.second, most_.second))};
            held_ = -1;
            state = State::Run;
        }
        if (state == State::Trigger) {
            exit_.apply(e);
            finish();
            return;
        }
        int32_t px = 0, py = 0;
        int held = -1;
        if (e.pointerPressed() && e.pointerInViewport(px, py)) {
            for (int i = 0; i < 4; ++i) {
                if (buttonDest_[size_t(i)].contains(px, py) && !atLimit(i)) held = i;
            }
        }
        if (held != held_) {
            held_ = held;
            lastStepMs_ = now;
        } else if (held >= 0 && speed_ > 0) {
            const uint32_t per = 1000u / speed_;
            if (per > 0 && now - lastStepMs_ >= per) {
                const int32_t move = int32_t((now - lastStepMs_) / per);
                lastStepMs_ = now;
                int32_t& v = held < 2 ? offset_.second : offset_.first;
                v += held % 2 == 0 ? -move : move;
                v = std::clamp(v, held < 2 ? least_.second : least_.first, std::max(held < 2 ? least_.second : least_.first, held < 2 ? most_.second : most_.first));
            }
        }
        if (picture_) {
            // (In games 6 and 7: with the record's byte at +0x42 2 (every record of both) the scene's own picture is
            // first put back under the window and the window then drawn keyed, the exact key skipped, so an autotext
            // surface's key-colored fill shows the scene; other values draw it plain, as here.)
            const Rect from = start_.moved(offset_.first, offset_.second);
            if (seeThrough_ == 2) {
                const Rect under{dest_.left, dest_.top, dest_.left + from.width(), dest_.top + from.height()};
                Drawable restore{kPuzzleZ, nullptr, under, under.left, under.top};
                restore.background = true;
                e.draw(restore);
            }
            e.draw({kPuzzleZ, picture_, from, dest_.left, dest_.top});
        }
        if (!buttons_) return;
        for (int i = 0; i < 4; ++i) {
            const Rect* src = nullptr;
            if (atLimit(i) && !buttonOff_[size_t(i)].empty()) src = &buttonOff_[size_t(i)];
            else if (held_ == i && !buttonDown_[size_t(i)].empty()) src = &buttonDown_[size_t(i)];
            if (src) e.draw({kPuzzleZ + 1, buttons_, *src, buttonDest_[size_t(i)].left, buttonDest_[size_t(i)].top});
        }
    }

private:
    static constexpr int32_t kPuzzleZ = 100;
    // Buttons: 0 up (y less), 1 down, 2 left (x less), 3 right.
    bool atLimit(int i) const {
        if (i == 0) return offset_.second <= least_.second;
        if (i == 1) return offset_.second >= most_.second;
        if (i == 2) return offset_.first <= least_.first;
        return offset_.first >= most_.first;
    }

    std::string image_, buttonsImage_;
    Rect inner_, start_, dest_, exitSpot_;
    std::array<Rect, 4> buttonDest_{}, buttonDown_{}, buttonOff_{};
    uint8_t speed_ = 0, seeThrough_ = 0;
    Outcome exit_;
    std::vector<std::pair<Rect, uint16_t>> links_;  // (game 9) a list page's entries that lead to a scene

    std::shared_ptr<const Surface> picture_, buttons_;
    std::pair<int32_t, int32_t> least_{}, most_{}, offset_{};
    int held_ = -1;
    uint32_t lastStepMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 2's bomb (`bomb`); no other class cuts wires in an order, so it is a
// class of its own. Four wires to cut in the record's order; a wire is cut with the record's tool in hand (255: none
// needed; 254: an empty hand passes too), else the no-tool sound. Every frame the cuts so far are held against the
// order: one wrong, failed; all four right, solved (each: its flag at once, its delay in seconds, its sound heard
// out, its scene change). The readout is not the puzzle's own clock: it shows the difficulty's limit (30, 25, 20 s)
// less the seconds of the game's timer while that runs, as M:SS, blinking every 300 ms from 20, 15, 10 s on; running
// out is left to the scene's other records. There is no way out.
class BombPuzzle : public Puzzle {
public:
    void read(In& in) override {
        smallUnits_ = in.units.smallSizes();
        image_ = in.name();
        for (Rect& r : wireSources_) r = in.rect();
        for (Rect& r : wireDests_) r = in.rect();
        for (Rect& r : digitSources_) r = in.rect();
        for (Rect& r : digitDests_) r = in.rect();
        colonSource_ = in.rect();
        colonDest_ = in.rect();
        readout_ = in.rect();  // the readout's bounds: the picture's blank readout, at its own place
        for (uint8_t& w : order_) w = in.u8();
        snipSound_.readNormal(in);
        noToolSound_.readNormal(in);
        tool_ = in.u16();
        solved_.read(in);
        solvedDelay_ = in.u16();
        solveSound_.readNormal(in);
        failed_.read(in);
        failedDelay_ = in.u16();
        failSound_.readNormal(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || ending_ != Ending::None) return -1;
        for (size_t i = 0; i < wireDests_.size(); ++i) {
            if (!cut_[i] && wireDests_[i].contains(x, y)) return smallUnits_ ? kCursorHotspot : 1;
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_ != Ending::None) return false;
        for (size_t i = 0; i < wireDests_.size(); ++i) {
            if (cut_[i] || !wireDests_[i].contains(x, y)) continue;
            const int16_t held = e.heldItem();
            const bool can = tool_ == 0xff || held == int16_t(tool_) || (tool_ == 0xfe && held == -1);
            if (!can) {
                noToolSound_.play(e);
                return true;
            }
            cut_[i] = true;
            if (cuts_.size() < 4) cuts_.push_back(uint8_t(i));
            snipSound_.play(e);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            cut_.fill(false);
            cuts_.clear();
            ending_ = Ending::None;
            stage_ = 0;
            picture_ = e.resources().image(image_);
            state = State::Run;
        }
        if (state == State::Run && ending_ == Ending::None) {
            // (Wire numbers in the order from 0.)
            bool wrong = false;
            for (size_t i = 0; i < cuts_.size(); ++i) wrong = wrong || cuts_[i] != order_[i];
            if (wrong || cuts_.size() == 4) {
                ending_ = wrong ? Ending::Failed : Ending::Solved;
                const Outcome& o = wrong ? failed_ : solved_;
                e.setFlag(o.flag);
                soundAtMs_ = now + uint32_t(wrong ? failedDelay_ : solvedDelay_) * 1000;
            }
        }
        if (state == State::Run && ending_ != Ending::None) {
            const SoundRef& sound = ending_ == Ending::Failed ? failSound_ : solveSound_;
            if (stage_ == 0 && now >= soundAtMs_) {
                stage_ = 1;
                if (silentName(sound.name)) state = State::Trigger; else sound.play(e);
            } else if (stage_ == 1 && !e.soundPlaying(sound.channel)) {
                state = State::Trigger;
            }
        }
        if (state == State::Trigger) {
            e.changeScene(ending_ == Ending::Failed ? failed_.change : solved_.change);
            finish();
            return;
        }
        draw(e, now);
    }

private:
    enum class Ending { None, Solved, Failed };
    static constexpr int32_t kPuzzleZ = 100;
    void draw(Engine& e, uint32_t now) {
        if (!picture_) return;
        // (A cut wire drawn from its source at its place.)
        for (size_t i = 0; i < wireDests_.size(); ++i) {
            if (cut_[i]) e.draw({kPuzzleZ, picture_, wireSources_[i], wireDests_[i].left, wireDests_[i].top});
        }
        // (The game's timer, its one timer, here 0; the digits as minutes' tens and ones and seconds' tens and ones, as
        // in game 2.)
        const Timer& t = e.timer(0);
        if (!t.counting()) return;
        int difficulty = int(e.difficultyLevel());
        if (difficulty < 0 || difficulty > 2) difficulty = 0;
        static const int kLimit[3] = {30, 25, 20}, kBlinkFrom[3] = {20, 15, 10};
        const int elapsed = int(t.elapsedMs / 1000);
        // (In game 2: below the blinking time the digits show and the next turn is put 300 ms ahead; from it on, each
        // time that turn has passed the readout turns and the next is put 300 ms ahead, beginning with the dark half,
        // in which the record's blank readout (the picture's part at the readout's bounds) is drawn at its place
        // instead of the digits. The half is one the game keeps for as long as it runs, outside the saved game, never
        // set back: a later bomb begins where the last one's left it.)
        if (elapsed < kBlinkFrom[difficulty]) {
            nextTurnMs_ = now + 300;
        } else {
            if (nextTurnMs_ < now) {
                nextTurnMs_ = now + 300;
                int32_t& lit = e.remembered("bomb readout lit");
                lit = lit ? 0 : 1;
            }
            if (!e.remembered("bomb readout lit")) {
                e.draw({kPuzzleZ, picture_, readout_, readout_.left, readout_.top});
                return;
            }
        }
        const int left = std::max(kLimit[difficulty] - elapsed, 0);
        const int digits[4] = {left / 600, (left / 60) % 10, (left % 60) / 10, left % 10};
        for (size_t i = 0; i < 4; ++i) {
            e.draw({kPuzzleZ, picture_, digitSources_[size_t(digits[i])], digitDests_[i].left, digitDests_[i].top});
        }
        e.draw({kPuzzleZ, picture_, colonSource_, colonDest_.left, colonDest_.top});
    }

    bool smallUnits_ = false;
    std::string image_;
    std::array<Rect, 4> wireSources_{}, wireDests_{}, digitDests_{};
    std::array<Rect, 10> digitSources_{};
    Rect colonSource_, colonDest_, readout_;
    std::array<uint8_t, 4> order_{};
    uint32_t nextTurnMs_ = 0;
    SoundRef snipSound_, noToolSound_, solveSound_, failSound_;
    uint16_t tool_ = 0xff, solvedDelay_ = 0, failedDelay_ = 0;
    Outcome solved_, failed_;
    std::array<bool, 4> cut_{};
    std::vector<uint8_t> cuts_;
    Ending ending_ = Ending::None;
    int stage_ = 0;
    uint32_t soundAtMs_ = 0;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 9's sound match (`sound-match`, 249 bytes and 348 for each item); no class pairs sounds with buttons, so it is a
// class of its own. A sound button plays its item's sound with its words (by key, else the record's own; with captions
// on), shown pressed while it is heard out, and remembers its item's value (0 before any); a match button whose value
// is the one remembered, not yet matched, is matched with the right sound, any other with the wrong sound (every match
// undone where the record says so). When the right sound ends with every item matched: the solve sound heard out, then
// the solved outcome. The hand (1) over the buttons; nothing kept between visits.
class SoundMatchPuzzle : public Puzzle {
public:
    void readWith(In& in, Engine& e) override {
        image_ = in.name();
        wrongSound_.readNormal(in);
        rightSound_.readNormal(in);
        resetOnWrong_ = in.u8() != 0;
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        items_.resize(std::min<uint16_t>(in.u16(), 20));
        for (Item& it : items_) {
            it.matchDown = in.rect();
            it.matchDest = in.rect();
            it.sound.readNormal(in);
            const std::string key = in.name();
            const std::string text = in.name(200);
            it.words = key.empty() ? "" : e.text(key);
            if (it.words.empty()) it.words = text;
            it.value = in.u16();
            it.soundDown = in.rect();
            it.soundDest = in.rect();
        }
    }
    void read(In& in) override { throw Error("sound match read without an engine"); (void)in; }
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Open ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Open) return -1;
        for (const Item& it : items_) {
            if (it.soundDest.contains(x, y) || it.matchDest.contains(x, y)) return 1;
        }
        return -1;
    }
    // (In game 9: a sound button is taken whenever no sound button's own sound plays, so also while a match's right or
    // wrong sound plays; a match button only once a sound button's sound has been heard to its end since the last match
    // click, and only one not matched yet.)
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        const bool idle = stage_ == Stage::Open;
        const bool soundTaken = idle || ((stage_ == Stage::Listening || stage_ == Stage::Right) && matched_ < items_.size());
        if (!soundTaken) return false;
        if (idle && exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        for (size_t i = 0; i < items_.size(); ++i) {
            Item& it = items_[i];
            if (it.soundDest.contains(x, y)) {
                remembered_ = it.value;
                it.sound.play(e);
                if (!it.words.empty()) e.showSpoken(it.words);
                playing_ = int(i);
                waitChannel_ = it.sound.channel;
                stage_ = Stage::Sounding;
                return true;
            }
            if (it.matchDest.contains(x, y) && idle && heard_ && !it.matched) {
                heard_ = false;
                if (it.value == remembered_) {
                    it.matched = true;
                    ++matched_;
                    rightSound_.play(e);
                    waitChannel_ = rightSound_.channel;
                    stage_ = Stage::Right;
                } else {
                    wrongSound_.play(e);
                    if (resetOnWrong_) {
                        for (Item& o : items_) o.matched = false;
                        matched_ = 0;
                    }
                    waitChannel_ = wrongSound_.channel;
                    stage_ = Stage::Listening;
                }
                return true;
            }
        }
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (Item& it : items_) it.matched = false;
            matched_ = 0;
            remembered_ = 0;
            playing_ = -1;
            leaving_ = heard_ = false;
            stage_ = Stage::Open;
            state = State::Run;
        }
        if (state == State::Run) {
            if ((stage_ == Stage::Listening || stage_ == Stage::Right || stage_ == Stage::Sounding) && !e.soundPlaying(waitChannel_)) {
                if (stage_ == Stage::Sounding) heard_ = true;
                playing_ = -1;
                if (stage_ == Stage::Right && matched_ >= items_.size()) {
                    stage_ = Stage::Solving;
                    solveSound_.play(e);
                } else {
                    stage_ = Stage::Open;
                }
            } else if (stage_ == Stage::Solving && !e.soundPlaying(solveSound_.channel)) {
                state = State::Trigger;
            }
        }
        if (state == State::Trigger) {
            for (const Item& it : items_) e.stopSound(it.sound.channel);
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (!picture_) return;
        // (In game 9: every matched button is drawn from its down picture, and the sound button being played from its
        // own while its sound plays.)
        for (size_t i = 0; i < items_.size(); ++i) {
            const Item& it = items_[i];
            if (it.matched) e.draw({kPuzzleZ, picture_, it.matchDown, it.matchDest.left, it.matchDest.top});
            if (int(i) == playing_) e.draw({kPuzzleZ, picture_, it.soundDown, it.soundDest.left, it.soundDest.top});
        }
    }

private:
    // Sounding: a sound button's own sound plays; Listening: the wrong sound; Right: the right sound.
    enum class Stage { Open, Sounding, Listening, Right, Solving };
    static constexpr int32_t kPuzzleZ = 100;
    struct Item {
        Rect matchDown, matchDest, soundDown, soundDest;
        SoundRef sound;
        std::string words;
        uint16_t value = 0;
        bool matched = false;
    };
    std::string image_;
    SoundRef wrongSound_, rightSound_, solveSound_;
    bool resetOnWrong_ = false;
    Outcome solved_, exit_;
    Rect exitSpot_;
    std::vector<Item> items_;

    std::shared_ptr<const Surface> picture_;
    Stage stage_ = Stage::Open;
    size_t matched_ = 0;
    uint16_t remembered_ = 0;
    int playing_ = -1;
    uint16_t waitChannel_ = 0;
    bool leaving_ = false;
    bool heard_ = false;  // a sound button's sound was heard to its end since the last match click
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/devices.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

}  // namespace

void detail::addDevicePuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"meter", made<MeterRecord>},
        {"adjust", made<AdjustPuzzle>},
        {"camera", made<CameraAlbum>},
        {"analog-clock", made<AnalogClockPuzzle>},
        {"set-clock", made<SetClockPuzzle>},
        {"set-clock/title-strings", made<SetClockPuzzle, true>},
        {"ham-radio", made<HamRadioPuzzle>},
        {"sound-equalizer", made<EqualizerPuzzle>},
        {"cutting", made<CuttingPuzzle>},
        {"peephole", made<PeepholePuzzle>},
        {"bomb", made<BombPuzzle>},
        {"sound-match", made<SoundMatchPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/devices.inc"
#endif
