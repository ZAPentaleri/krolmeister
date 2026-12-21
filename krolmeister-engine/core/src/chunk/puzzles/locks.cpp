// Part of the Krolmeister Project (2019-2026).

// The locks: safe dials, rows of dials, levers, keypads, and buttons or piano keys pressed in a secret order, and
// letter wheels turned by spigots. Each is a general mechanic driven entirely by its record (DD-012); what each rests
// on is said with it.

#include "../records/records_internal.h"
#include "puzzle.h"
#include "../ndui.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <unordered_set>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr int32_t kPuzzleLayer10Z = 10;  // (the layer some of these puzzles draw at: see Feature::puzzleLayer10)

// A film of frames run forward or back at so many a second, in the puzzles' ticks of a fiftieth of a second, as the
// original's film counters go: the time left over kept, the frame held at the film's ends.
struct FilmCounter {
    uint32_t length = 1;
    double fps = 25;
    int32_t frame = 0, direction = 0;
    double remainderMs = 0;
    bool stopped = true;
    void advance(uint32_t ticks) {
        const double each = 1000.0 / std::max(fps, 1.0);
        const double q = (double(ticks) * 20 + remainderMs) / each;
        const double steps = std::trunc(q);
        remainderMs = std::trunc((q - steps) * each);
        frame = int32_t(std::trunc(frame + steps * direction));
        frame = std::clamp(frame, 0, int32_t(std::max<uint32_t>(length, 1)) - 1);
        stopped = direction == 0 || (direction == 1 && frame >= int32_t(length) - 1) || (direction == -1 && frame == 0);
    }
};

// A dial turned a step at a time, either way, with an arrow that enters the position showing. Solved
// when the positions last entered, as many as the answer is long, are the answer.
//
// As the original does: the left-hand area steps the position up and the right-hand
// one down; a step shows the picture half way and then the new position; a turn takes 300 ms and an
// entry 500 ms, during which nothing else is taken; earlier entries fall off the front, so a mistake
// needs no reset; the wait before the solved sound is in units of 300 ms. As in game 13's original (and game
// 12's): the half-way picture shows for the whole 300 ms of a turn, the arrow's picture for
// the 500 ms of an entry, and the spin when the dial is reset is 100 ms a picture.
// From game 13 on (games 13 and 15 the same) also, as in the original: the record's swap changes only the
// pointers, not which area steps which way; the half-way pictures are the dial's own picture's; no click is taken,
// the way out's included, while the dial turns, enters or resets; a reset plays the button's sound and shows the
// button pressed for 500 ms, then spins with the reset sound; what has been entered starts as the first position
// over and over (so is checked whenever the dial is still); a sound is not started while its channel still plays.
class SafeDialPuzzle : public Puzzle {
public:
    // form 4 (`safe-dial/title-strings`, 983 bytes: games 4 to 9) and form 3 (`safe-dial:ten-positions/title-strings`,
    // 979: game 3, no positions, wrap or move-arrows bytes, 10 positions): a reset picture after the half-way one, 20
    // sources and 10 spin pictures; game 13's rules (no swap of the areas, no click while busy, the reset pressed
    // 500 ms, the row of entries checked while still, sounds on a quiet channel) with these: the first area's pointer 5
    // (7 with the move arrows) and the second's 4 (6), the arrow and reset 1, the way out 9; the wait in seconds;
    // position p drawn as source (2P - 2p) mod 2P, the half-way of a step up 2P - 2p - 1 and of a step down
    // 2P - 2p + 1, sources of P and more from the second picture; the spin one picture a frame for 2 x 10 x the
    // record's turns.
    explicit SafeDialPuzzle(int form = 0) : form_(form) {}
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    void readWith(In& in, Engine& e) override {
        waitsWhileBusy_ = e.has(Feature::safeDialWaitsWhileBusy);
        ownPointerNumbers_ = e.has(Feature::safeDialOwnPointerNumbers);
        slowTurns_ = e.has(Feature::safeDialSlowTurns);
        read(in);
    }
    void read(In& in) override {
        const bool hasResetImage = form_ != 0;
        image_ = in.name();
        betweenImage_ = in.name();
        if (hasResetImage) resetImage_ = in.name();
        if (form_ == 3) {
            // (Game 3's record has no positions or wrap word: 10 positions, which the game wraps both ways.)
            positions_ = 10;
            wraps_ = true;
        } else {
            positions_ = std::max<uint16_t>(in.u16(), 1);
            wraps_ = in.u8() != 0;
        }
        dialPlace_ = in.rect();
        for (size_t i = 0; i < frames_.size(); ++i) frames_[i] = hasResetImage && i >= 20 ? Rect{} : in.rect();
        resetPlace_ = in.rect();
        resetSource_ = in.rect();
        arrowPlace_ = in.rect();
        arrowSource_ = in.rect();
        std::array<Rect, 12> spin;
        for (size_t i = 0; i < spin.size(); ++i) spin[i] = hasResetImage && i >= 10 ? Rect{} : in.rect();
        for (size_t i = 0; i < spin.size(); ++i) {
            if (hasResetImage ? i < 10 : !spin[i].empty()) spin_.push_back(spin[i]);
        }
        spinTimes_ = in.u16();
        const uint16_t length = std::min<uint16_t>(in.u16(), 10);
        for (uint16_t i = 0; i < 10; ++i) {
            const uint16_t v = in.u16();
            if (i < length) answer_.push_back(v);
        }
        upArea_ = in.rect();
        downArea_ = in.rect();
        areaA_ = upArea_;
        areaB_ = downArea_;
        swapped_ = form_ == 3 ? false : in.u8() != 0;
        if (swapped_ && !waitsWhileBusy_ && !hasResetImage) std::swap(upArea_, downArea_);
        turnSound_.readNormal(in);
        enterSound_.readNormal(in);
        resetSound_.readNormal(in);
        solved_.read(in);
        solveWaitMs_ = uint32_t(in.u16()) * (hasResetImage ? 1000 : 300);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }

    // The pointer, as the original sets it, while the dial is still: over the record's first area, the turning
    // pointer (21) if the hand can go on that way, over the second the other one (20) if it can go back (the move
    // arrows, 26 and 25, where the record swaps the areas); over the arrow and the reset button the blue arrow (22);
    // all lit. Elsewhere, and while the dial moves, the scene's own.
    // Game 13's table of pointers is laid out otherwise, and the game gives the numbers of that table itself: 26 over
    // the first area (33 with the areas swapped), 25 over the second (32 swapped), 29 over the arrow and the reset
    // button, 10 over the way out; all lit. Game 15 sets the same numbers.
    int32_t partShape(int32_t x, int32_t y) const override {
        // (Games 3, 4, 7 and 8: the pointers stay while a turn runs, the position tested the one the turn started from;
        // only the arrow's and the reset's busy time and the spin take them away.)
        const bool turning = form_ != 0 && turnedAtMs_ != 0 && lastNow_ < turnedAtMs_ + turnMs();
        if (state != State::Run || stage_ != Stage::Idle || (lastNow_ < busyUntilMs_ && !turning)) return -1;
        const bool ownPointerTable = ownPointerNumbers_;
        if (form_ != 0) {
            const int32_t at = turning ? fromPosition_ : position_;
            if (areaA_.contains(x, y) && (wraps_ || at < positions_ - 1)) return swapped_ ? 7 : 5;
            if (areaB_.contains(x, y) && (wraps_ || at > 0)) return swapped_ ? 6 : 4;
            if (arrowPlace_.contains(x, y) || resetPlace_.contains(x, y)) return 1;
            return -1;
        }
        if (areaA_.contains(x, y) && (wraps_ || position_ < positions_ - 1)) return ownPointerTable ? (swapped_ ? 33 : 26) : swapped_ ? 26 : 21;
        if (areaB_.contains(x, y) && (wraps_ || position_ > 0)) return ownPointerTable ? (swapped_ ? 32 : 25) : swapped_ ? 25 : 20;
        if (arrowPlace_.contains(x, y) || resetPlace_.contains(x, y)) return ownPointerTable ? 29 : 22;
        return -1;
    }
    bool partShapeUntranslated() const override { return ownPointerNumbers_; }
    int32_t exitShape() const override { return ownPointerNumbers_ ? 10 : 9; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ == Stage::Solved) return false;
        const uint32_t now = e.totalTimeMs();
        if (waitsWhileBusy() && (now < busyUntilMs_ || stage_ != Stage::Idle)) return exitSpot_.contains(x, y);
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        const bool up = upArea_.contains(x, y), down = downArea_.contains(x, y);
        const bool enters = arrowPlace_.contains(x, y), resets = resetPlace_.contains(x, y);
        if (!up && !down && !enters && !resets) return false;
        if (now < busyUntilMs_ || stage_ != Stage::Idle) return true;
        if (resets && waitsWhileBusy()) {
            playFree(e, enterSound_);
            stage_ = Stage::ResetPress;
            stageStartMs_ = now;
        } else if (resets) {
            entered_.clear();
            resetSound_.play(e);
            stage_ = Stage::Spinning;
            stageStartMs_ = now;
        } else if (enters) {
            entered_.push_back(uint16_t(position_));
            if (entered_.size() > answer_.size()) entered_.erase(entered_.begin());
            playFree(e, enterSound_);
            enteredAtMs_ = now;
            busyUntilMs_ = now + kEnterMs;
            if (!waitsWhileBusy() && entered_ == answer_) {
                stage_ = Stage::Solved;
                stageStartMs_ = now;
                soundStarted_ = false;
            }
        } else {
            int32_t to = position_ + (up ? 1 : -1);
            if (to >= positions_) to = wraps_ ? 0 : positions_ - 1;
            if (to < 0) to = wraps_ ? positions_ - 1 : 0;
            if (to == position_) return true;
            between_ = (up ? position_ : to) * 2 + 1;
            if (form_ != 0) {
                // (Games 3 to 9: the half-way source of a step up 2P - 2p - 1, of a step down 2P - 2p + 1, counted
                // round the 2P sources; a step down shows 20 for 2P, the same for every record (P = 10).)
                const int32_t all = 2 * positions_;
                between_ = ((up ? all - 2 * position_ - 1 : all - 2 * position_ + 1) % all + all) % all;
                // (Games 4, 7 and 8 with no second picture: both steps show source p + 1 up (at most P - 1) or p - 1
                // down (at least 0), from the first picture, and that source stays shown.)
                shownSource_ = up ? std::min(position_ + 1, positions_ - 1) : std::max(position_ - 1, 0);
            }
            fromPosition_ = position_;
            position_ = to;
            playFree(e, turnSound_);
            turnedAtMs_ = now;
            busyUntilMs_ = now + turnMs();
        }
        return true;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        lastNow_ = now;
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            betweenPicture_ = e.resources().has(betweenImage_) ? e.resources().image(betweenImage_) : picture_;
            hasSecond_ = betweenPicture_ != picture_;
            // (Games 3 to 9: the spin taken from the record's reset picture. Games 3, 4, 7 and 8: the reset button
            // pressed drawn from the dial's first picture; with no reset picture, no spin (game 3's own rule kept).)
            hasResetPicture_ = form_ != 0 && !resetImage_.empty() && e.resources().has(resetImage_);
            resetPicture_ = hasResetPicture_ ? e.resources().image(resetImage_) : picture_;
            position_ = 0;
            shownSource_ = 0;
            clearEntered();
            stage_ = Stage::Idle;
            leaving_ = false;
            busyUntilMs_ = 0;
            turnedAtMs_ = enteredAtMs_ = 0;
            hasTurned_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (stage_ == Stage::Solved) {
            // As the original does: the arrow shows its time out, the dial is then seen without it for the
            // record's wait, and only then is the solved sound heard.
            if (!soundStarted_ && now >= stageStartMs_ + (waitsWhileBusy() ? 0 : kEnterMs) + solveWaitMs_) {
                solveSound_.play(e);
                soundStarted_ = true;
            } else if (soundStarted_ && !e.soundPlaying(solveSound_.channel)) {
                state = State::Trigger;
            }
        }
        if (waitsWhileBusy() && stage_ == Stage::Idle && now >= busyUntilMs_ && !answer_.empty() && entered_ == answer_) {
            stage_ = Stage::Solved;
            stageStartMs_ = now;
            soundStarted_ = false;
        }
        if (stage_ == Stage::ResetPress && now >= stageStartMs_ + kEnterMs) {
            // (Games 3, 4, 7 and 8: the reset sound is played whether or not its channel is quiet.)
            if (form_ != 0) resetSound_.play(e); else playFree(e, resetSound_);
            stage_ = Stage::Spinning;
            stageStartMs_ = now;
            spinFrames_ = 0;
        }
        if (stage_ == Stage::Spinning) {
            // (Games 3 to 9: one spin picture a frame, the frame count's tenth, for 2 x 10 x the record's turns, from
            // the reset picture; game 4, and games 7 and 8, with no reset picture: none.)
            const size_t all = form_ != 0 && (form_ == 4 || !slowDialRules()) && !hasResetPicture_ ? 0
                               : form_ != 0                             ? size_t(20) * spinTimes_
                                                                        : spin_.size() * std::max<uint16_t>(spinTimes_, 1);
            const size_t at = form_ != 0 ? spinFrames_++ : size_t((now - stageStartMs_) / kSpinMs);
            if (at >= all || spin_.empty()) {
                stage_ = Stage::Idle;
                position_ = 0;
                shownSource_ = 0;
                if (waitsWhileBusy()) clearEntered();
            } else {
                const Rect& src = spin_[at % spin_.size()];
                e.draw({kPuzzleZ, form_ != 0 ? resetPicture_ : betweenPicture_, src, dialPlace_.left, dialPlace_.top});
                return;
            }
        }
        if (form_ != 0) {
            drawBySourceIndex(e, turnedAtMs_ != 0 && now < turnedAtMs_ + turnMs());
        } else if (turnedAtMs_ != 0 && now < turnedAtMs_ + turnMs() && size_t(between_) < frames_.size()) {
            e.draw({kPuzzleZ, waitsWhileBusy_ ? picture_ : betweenPicture_, frames_[size_t(between_)], dialPlace_.left, dialPlace_.top});
        } else if (size_t(position_) * 2 < frames_.size()) {
            e.draw({kPuzzleZ, picture_, frames_[size_t(position_) * 2], dialPlace_.left, dialPlace_.top});
        }
        if (enteredAtMs_ != 0 && now < enteredAtMs_ + kEnterMs && !arrowSource_.empty()) {
            e.draw({kPuzzleZ + 1, picture_, arrowSource_, arrowPlace_.left, arrowPlace_.top});
        }
        // (Game 4: a dial that does not wrap draws no pressed reset button at positions 3, 4 and 5.)
        const bool resetHidden = form_ == 4 && slowDialRules() && !wraps_ && position_ >= 3 && position_ <= 5;
        // (Games 3 to 9: the reset button pressed is drawn from the dial's first picture, as the set arrow is;
        // idle, both show the scene.)
        if (!resetSource_.empty() && !resetHidden && (!waitsWhileBusy_ && form_ == 0 ? true : stage_ == Stage::ResetPress)) {
            e.draw({kPuzzleZ + 1, picture_, resetSource_, resetPlace_.left, resetPlace_.top});
        }
    }

private:
    enum class Stage { Idle, ResetPress, Spinning, Solved };
    bool waitsWhileBusy() const { return waitsWhileBusy_ || form_ != 0; }
    void playFree(Engine& e, const SoundRef& s) const {
        if (!waitsWhileBusy() || !e.soundPlaying(s.channel)) s.play(e);
    }
    // (Game 13 keeps a row as long as the answer, at first the first position over and over; games 3 to 9 a row of
    // zeros.)
    void clearEntered() {
        entered_.clear();
        if (waitsWhileBusy()) entered_.assign(answer_.size(), 0);
    }
    // (Games 3 to 9: the dial's source, read from the second picture at P and above when the record names one; with
    // none, the source the last step showed (games 4, 7 and 8; see tap).)
    void drawBySourceIndex(Engine& e, bool turning) {
        const int32_t all = 2 * positions_;
        int32_t index = 0;
        if (hasSecond_) {
            index = turning ? between_ : (all - 2 * position_) % all;
        } else {
            index = shownSource_;
        }
        if (index < 0 || size_t(index) >= 20) return;
        const auto& from = hasSecond_ && index >= positions_ ? betweenPicture_ : picture_;
        e.draw({kPuzzleZ, from, frames_[size_t(index)], dialPlace_.left, dialPlace_.top});
    }
    // (Games 3 and 4: a turn takes 250 ms in game 3's form and 500 in game 4's; 300 in the others.)
    bool slowDialRules() const { return form_ != 0 && slowTurns_; }
    uint32_t turnMs() const { return !slowDialRules() ? 300 : form_ == 3 ? 250 : 500; }
    static constexpr uint32_t kEnterMs = 500, kSpinMs = 100;
    std::string image_, betweenImage_;
    int32_t positions_ = 12;
    bool wraps_ = true;
    Rect dialPlace_, resetPlace_, resetSource_, arrowPlace_, arrowSource_, upArea_, downArea_, exitSpot_;
    std::array<Rect, 24> frames_;
    std::vector<Rect> spin_;
    uint16_t spinTimes_ = 1;
    std::vector<uint16_t> answer_, entered_;
    SoundRef turnSound_, enterSound_, resetSound_, solveSound_;
    Outcome solved_, exit_;
    uint32_t solveWaitMs_ = 0;
    std::shared_ptr<const Surface> picture_, betweenPicture_;
    int32_t position_ = 0, between_ = 0;
    Stage stage_ = Stage::Idle;
    bool leaving_ = false, soundStarted_ = false, hasTurned_ = false;
    uint32_t busyUntilMs_ = 0, turnedAtMs_ = 0, enteredAtMs_ = 0, stageStartMs_ = 0, lastNow_ = 0;
    Rect areaA_, areaB_;  // (the two turning areas as the record gives them, before any swap)
    bool swapped_ = false;
    bool waitsWhileBusy_ = false, ownPointerNumbers_ = false, slowTurns_ = false;
    int form_ = 0;     // (3 or 4: games 3 to 9's forms)
    std::string resetImage_;
    std::shared_ptr<const Surface> resetPicture_;
    bool hasSecond_ = false, hasResetPicture_ = false;
    size_t spinFrames_ = 0;
    int32_t shownSource_ = 0, fromPosition_ = 0;  // (forms 3 and 4: the source shown with no second
                                                  // picture; a turn's start)
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Buttons to be pressed in an order of the puzzle's own, chosen at random each time: a pressed button goes down (and
// comes up again if the record says so) and lights one more light; a press out of turn puts every light out and the
// buttons up, with the wrong sound. When every button has been pressed in turn: the solved sound, then the outcome.
// A button already pressed this time takes no click, nor does any while one is going down.
//
// The layout is the earlier games' form, kept in game 13 (the record kept whole, its
// fields at the original's offsets); both of the game's records read to the byte. As in the original (game 13):
// the order at random each time; the lights in their own order unless the record's mode is 3, otherwise in an order at
// random too; a press counted, lit and checked when the button's time down is over; a click taken while
// the press sound still plays.
class OverrideLockPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && !isSolved_ ? exitSpot_ : Rect{}; }
    void read(In& in) override {
        image_ = in.name();
        count_ = std::min<uint8_t>(in.u8(), kMost);
        popsUp_ = in.u8() == kPopsUp;
        lightsAtRandom_ = in.u8() != kLightsInOrder;
        for (auto* list : {&buttonSources_, &buttonPlaces_, &hotspots_, &lightSources_, &lightPlaces_}) {
            for (Rect& r : *list) r = in.rect();
        }
        pressSound_.readNormal(in);
        wrongSound_.readNormal(in);
        downMs_ = in.u16();
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        // (Game 13: over a button not down, while no press is in progress, the hand of its own table (29), lit; the
        // shape is a constant there, not the record's.)
        // (Games 2 to 9: the same while a press is in progress; the hand (1), game 2's
        // plain hotspot pointer.)
        if ((ownPointerNumbers_ || hotspotPointer_) && pressedAtMs_ != 0) return -1;
        for (size_t i = 0; i < count_; ++i) {
            if (isPressed(i) || !hotspots_[i].contains(x, y)) continue;
            if (hotspotPointer_) return cursorHotspot_ ? kCursorHotspot : 1;
            return ownPointerNumbers_ ? kOwnTableHand : kArrowShape;
        }
        return -1;
    }
    bool partShapeUntranslated() const override { return ownPointerNumbers_; }
    // (Game 13: over the way out, its own table's way back (10), lit, whatever the record says.)
    int32_t exitShape() const override { return ownPointerNumbers_ ? kOwnTableWayOut : Record::exitShape(); }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        if (exitSpot_.contains(x, y)) {
            state = State::Trigger;
            return true;
        }
        for (size_t i = 0; i < count_; ++i) {
            if (isPressed(i) || !hotspots_[i].contains(x, y)) continue;
            if (pressedAtMs_ != 0) return true;
            pressed_.push_back(i);
            last_ = int(i);
            pressedAtMs_ = std::max<uint32_t>(e.totalTimeMs(), 1);
            pressSound_.play(e);
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            ownPointerNumbers_ = e.has(Feature::overrideLockOwnPointerNumbers);
            hotspotPointer_ = e.has(Feature::overrideLockHotspotPointer);
            cursorHotspot_ = e.has(Feature::overrideLockCursorHotspot);
            picture_ = e.resources().image(image_);
            std::vector<size_t> buttons, lights;
            for (size_t i = 0; i < count_; ++i) buttons.push_back(i), lights.push_back(i);
            order_.clear();
            lightOrder_.clear();
            while (!buttons.empty()) {
                const size_t k = krol::UniformInt<size_t>(0, buttons.size() - 1)(e.random());
                order_.push_back(buttons[k]);
                buttons.erase(buttons.begin() + long(k));
                if (lightsAtRandom_) {
                    const size_t m = krol::UniformInt<size_t>(0, lights.size() - 1)(e.random());
                    lightOrder_.push_back(lights[m]);
                    lights.erase(lights.begin() + long(m));
                } else {
                    lightOrder_.push_back(order_.size() - 1);
                }
            }
            pressed_.clear();
            last_ = -1;
            pressedAtMs_ = 0;
            isSolved_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            e.stopSound(pressSound_.channel);
            e.stopSound(wrongSound_.channel);
            if (isSolved_) solved_.apply(e); else exit_.apply(e);
            finish();
            return;
        }
        if (pressedAtMs_ != 0 && now >= pressedAtMs_ + downMs_) {
            pressedAtMs_ = 0;
            last_ = -1;
            bool right = true;
            for (size_t i = 0; i < pressed_.size(); ++i) right = right && pressed_[i] == order_[i];
            if (!right) {
                pressed_.clear();
                wrongSound_.play(e);
            } else if (pressed_.size() == order_.size()) {
                isSolved_ = true;
                solveSound_.play(e);
            }
        }
        if (isSolved_ && !e.soundPlaying(solveSound_.channel)) state = State::Trigger;
        for (size_t i : pressed_) {
            if (popsUp_ && int(i) != last_) continue;
            e.draw({kPuzzleZ, picture_, buttonSources_[i], buttonPlaces_[i].left, buttonPlaces_[i].top});
        }
        const size_t lit = pressedAtMs_ != 0 ? pressed_.size() - 1 : pressed_.size();
        for (size_t i = 0; i < lit && i < lightOrder_.size(); ++i) {
            const size_t l = lightOrder_[i];
            e.draw({kPuzzleZ, picture_, lightSources_[l], lightPlaces_[l].left, lightPlaces_[l].top});
        }
    }

private:
    static constexpr size_t kMost = 10;
    static constexpr uint8_t kPopsUp = 2, kLightsInOrder = 3;
    static constexpr int32_t kArrowShape = 22;
    static constexpr int32_t kOwnTableHand = 29, kOwnTableWayOut = 10;  // (game 13's own table of pointers)
    bool isPressed(size_t i) const { return std::find(pressed_.begin(), pressed_.end(), i) != pressed_.end(); }
    bool ownPointerNumbers_ = false, hotspotPointer_ = false, cursorHotspot_ = false;  // (from the first step)
    std::string image_;
    uint8_t count_ = 0;
    bool popsUp_ = false, lightsAtRandom_ = false;
    std::array<Rect, kMost> buttonSources_, buttonPlaces_, hotspots_, lightSources_, lightPlaces_;
    SoundRef pressSound_, wrongSound_, solveSound_;
    uint16_t downMs_ = 0;
    Outcome solved_, exit_;
    Rect exitSpot_;
    std::shared_ptr<const Surface> picture_;
    std::vector<size_t> order_, lightOrder_, pressed_;
    int last_ = -1;
    uint32_t pressedAtMs_ = 0;
    bool isSolved_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Up to eight dials of pictures in a row, each stepped by a click on the area above it (on to the next picture) or
// below it (back to the one before), round and round. Solved when every dial shows its picture of the answer: after
// the record's wait the solved sound plays, and when it is over the solved outcome follows.
//
// The layout is game 13's (the record kept whole and its fields used at the original's offsets); all six of
// the game's records read to the byte. As in the original (game 13): each dial starts at a picture chosen at random,
// never its answer's; a click steps it round either way with the click sound; when solved, the record's wait, then
// the solved sound, then the outcome. As in game 13: clicks are taken as fast
// as they come; the pointers over the areas are the record's own, or else 30 and 31, the puzzle's up and down arrows,
// not lit.
class RotatingLockPuzzle : public Puzzle {
public:
    // startPictures: game 14's, which gives each dial a picture to start at (99: one by chance), before the answer.
    // (In game 14: the start bytes come before the answers, and a start of 99 is drawn at random among the
    // pictures, drawn again while it is the answer's.)
    // countedDials: game 16's (as in the original): counted pictures and dials, the answer before the
    // starts, sounds as lists of names, and a flag that must hold for the lock to open; the lock is tried on each
    // click, and opening sets the solved flag, plays the solved sound and changes the scene at once; the ways out are
    // the shared ones of the game's puzzles.
    // litArrows: game 17's (as in the original): game 16's with a time a pressed arrow is lit (in seconds), and the
    // pictures lit over the up and down areas before each list of them, drawn over the last dial pressed for that
    // time; the solved scene follows once the solved sound has played; no scene to go to: 32767.
    explicit RotatingLockPuzzle(bool startPictures = false, bool countedDials = false, bool litArrows = false) : startPictures_(startPictures), countedDials_(countedDials || litArrows), litArrows_(litArrows) {}
    Rect exitArea() const override {
        if (state != State::Run || isSolved_) return {};
        return countedDials_ ? (exits_.empty() ? Rect{} : exits_[0].area) : exitSpot_;
    }
    int32_t exitShape() const override { return countedDials_ && !exits_.empty() ? exits_[0].shape : Record::exitShape(); }
    // (Games 14 and 15: the way out sets 10, unlit; see Engine::choosePointerKind.)
    bool exitLit() const override { return !exitUnlit_; }
    // The form of games 1 to 9 (`rotating-lock/title-strings`, `rotating-lock/map-screen`): 10 icons and no icon-count
    // word, no pointer words (games 6 to 9's up and down arrows 10 and 11; games 1 and 2 the plain hotspot pointer),
    // the solved flag set at the moment of solving.
    RotatingLockPuzzle& tenIcons() {
        tenIcons_ = true;
        return *this;
    }
    void read(In& in) override {
        if (countedDials_) return readCounted(in);
        image_ = in.name();
        const uint16_t dials = std::min<uint16_t>(in.u16(), kDials);
        if (tenIcons_) {
            pictures_ = 10;
            for (size_t i = 0; i < 10; ++i) sources_[i] = in.rect();
            std::array<Rect, kDials> places, ups, downs;
            for (Rect& r : places) r = in.rect();
            for (Rect& r : ups) r = in.rect();
            for (Rect& r : downs) r = in.rect();
            dials_.resize(dials);
            for (size_t i = 0; i < kDials; ++i) {
                const uint8_t answer = in.u8();
                if (i < dials) dials_[i] = {places[i], ups[i], downs[i], answer, 0, kByChance};
            }
            upShape_ = in.units.smallSizes() ? kCursorHotspot : 10;
            downShape_ = in.units.smallSizes() ? kCursorHotspot : 11;
            clickSound_.readNormal(in);
            solved_.read(in);
            solveWaitMs_ = uint32_t(in.u16()) * 1000;
            solveSound_.readNormal(in);
            exit_.read(in);
            exitSpot_ = in.rect();
            return;
        }
        pictures_ = std::max<uint16_t>(in.u16(), 1);
        for (Rect& r : sources_) r = in.rect();
        std::array<Rect, kDials> places, ups, downs;
        for (Rect& r : places) r = in.rect();
        for (Rect& r : ups) r = in.rect();
        for (Rect& r : downs) r = in.rect();
        std::array<uint8_t, kDials> begins{}, answer{};
        begins.fill(kByChance);
        if (startPictures_) {
            for (uint8_t& v : begins) v = in.u8();
        }
        for (uint8_t& v : answer) v = in.u8();
        dials_.resize(dials);
        for (size_t i = 0; i < dials; ++i) dials_[i] = {places[i], ups[i], downs[i], answer[i], 0, begins[i]};
        upShape_ = in.s16();
        downShape_ = in.s16();
        if (upShape_ == 0) upShape_ = kUpShape;
        if (downShape_ == 0) downShape_ = kDownShape;
        clickSound_.readNormal(in);
        solved_.read(in);
        solveWaitMs_ = uint32_t(in.u16()) * 1000;
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        for (const Dial& d : dials_) {
            if (d.up.contains(x, y)) return upShape_;
            if (d.down.contains(x, y)) return downShape_;
        }
        return -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t, int32_t) const override { return false; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        if (exitArea().contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        for (Dial& d : dials_) {
            const bool up = d.up.contains(x, y), down = d.down.contains(x, y);
            if (!up && !down) continue;
            // (Game 14: a ring's turn plays the turn sound only while the main-rendering word is set.)
            if (countedDials_) clickSoundList_.play(e);
            else if (!e.has(Feature::soundsNeedRendering) || e.mainRendering()) clickSound_.play(e);
            d.showing = uint8_t(up ? (d.showing + 1) % pictures_ : (d.showing + pictures_ - 1) % pictures_);
            // (litArrows: the arrow pressed is lit for a time, the last dial pressed only.)
            litDial_ = int(&d - dials_.data());
            litUp_ = up;
            litAtMs_ = e.totalTimeMs();
            // (Game 16, as in the original: the lock is tried on each click; it opens if every dial shows its answer
            // and the record's flag holds.)
            if (countedDials_ && std::all_of(dials_.begin(), dials_.end(), [](const Dial& one) { return one.showing == one.answer; }) &&
                e.flag(needed_.label, needed_.value)) {
                e.setFlag(solved_.flag);
                solveSoundList_.play(e);
                isSolved_ = true;
                // (litArrows: the scene changes once the solved sound has played, as the original's shared outcome
                // does. Game 17: the change is handed to the scene at once, made once that sound's channel is silent,
                // as the other puzzles ending by an outcome do; with no sound begun it is a plain change.)
                if (litArrows_ && e.has(Feature::changeWaitsForSound)) {
                    const int channel = solveSoundList_.waitChannel(e);
                    e.changeSceneAfterSound(solved_.change, channel);
                    waitingForSound_ = channel >= 0;
                    if (!waitingForSound_) finish();
                } else if (litArrows_ && solveSoundList_.playing(e)) {
                    waitingForSound_ = true;
                } else {
                    e.changeScene(solved_.change);
                    finish();
                }
            }
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        exitUnlit_ = e.has(Feature::rotatingLockExitUnlit);
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (Dial& d : dials_) {
                if (d.begin != kByChance) {
                    d.showing = d.begin;
                    continue;
                }
                uint8_t v = uint8_t(krol::UniformInt<int>(0, pictures_ - 1)(e.random()));
                for (int tries = 0; v == d.answer && pictures_ > 1 && tries < 64; ++tries) {
                    v = uint8_t(krol::UniformInt<int>(0, pictures_ - 1)(e.random()));
                }
                d.showing = v;
            }
            isSolved_ = leaving_ = soundStarted_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (countedDials_) {
                if (leaving_) exits_.apply(e);
                finish();
                return;
            }
            e.stopSound(clickSound_.channel);
            // (Game 14: the lock's end first sets the main-rendering word to 1, then its change writes the word from
            // its own; a solved change to no scene (9999) is skipped, word and all, so the 1 stands.)
            if (e.has(Feature::lockEndSetsRendering)) {
                e.setMainRendering(true);
                if (leaving_) exit_.apply(e);
                else if (solved_.change.scene != kNoScene) solved_.apply(e);
                else e.setFlag(solved_.flag);
            } else if (leaving_) {
                exit_.apply(e);
            } else {
                solved_.apply(e);
            }
            finish();
            return;
        }
        if (countedDials_) {
            if (waitingForSound_) {
                if (solveSoundList_.playing(e)) return;
                waitingForSound_ = false;
                if (!e.has(Feature::changeWaitsForSound)) e.changeScene(solved_.change);
                finish();
                return;
            }
            for (const Dial& d : dials_) {
                if (d.showing < sourceList_.size()) e.draw({kPuzzleZ, picture_, sourceList_[d.showing], d.place.left, d.place.top});
            }
            if (litArrows_ && litDial_ >= 0 && size_t(litDial_) < dials_.size() && e.totalTimeMs() <= litAtMs_ + litMs_) {
                const Dial& d = dials_[size_t(litDial_)];
                const Rect& art = litUp_ ? upLit_ : downLit_;
                const Rect& at = litUp_ ? d.up : d.down;
                if (!art.empty()) e.draw({kPuzzleZ + 1, picture_, art, at.left, at.top});
            }
            return;
        }
        if (!isSolved_ && !dials_.empty() &&
            std::all_of(dials_.begin(), dials_.end(), [](const Dial& d) { return d.showing == d.answer; })) {
            isSolved_ = true;
            solvedAtMs_ = now;
            if (tenIcons_) e.setFlag(solved_.flag);
            // (Game 14: the end state begins by setting the main-rendering word to 1, before the solved sound.)
            if (e.has(Feature::lockEndSetsRendering)) e.setMainRendering(true);
        }
        if (isSolved_) {
            if (!soundStarted_ && now >= solvedAtMs_ + solveWaitMs_) {
                solveSound_.play(e);
                soundStarted_ = true;
            } else if (soundStarted_ && !e.soundPlaying(solveSound_.channel)) {
                state = State::Trigger;
            }
        }
        for (const Dial& d : dials_) {
            if (d.showing < sources_.size()) e.draw({kPuzzleZ, picture_, sources_[d.showing], d.place.left, d.place.top});
        }
    }

private:
    void readCounted(In& in) {
        image_ = in.name();
        sourceList_.resize(in.u16());
        for (Rect& r : sourceList_) r = in.rect();
        pictures_ = uint16_t(std::max<size_t>(sourceList_.size(), 1));
        dials_.resize(in.u16());
        for (Dial& d : dials_) d.place = in.rect();
        if (litArrows_) {
            litMs_ = uint32_t(std::lround(readDouble(in) * 1000));
            upLit_ = in.rect();
        }
        for (Dial& d : dials_) d.up = in.rect();
        if (litArrows_) downLit_ = in.rect();
        for (Dial& d : dials_) d.down = in.rect();
        for (Dial& d : dials_) d.answer = in.u8();
        for (Dial& d : dials_) d.begin = in.u8();
        upShape_ = in.s16();
        downShape_ = in.s16();
        clickSoundList_.read(in);
        // The flag that must hold, then the solved outcome (a scene, its frame, a flag and its value, and a sound) and
        // the ways out. (One of the game's records, never reached, lacks the flag. Game 16 reads the flag all the same
        // and so reads on past the record's end into its scene file (In::readOn); the loader's size check then gives
        // its warning and the record runs once (Engine::firstRunRefused). Game 17's is read without the flag.)
        In probe = in;
        if (!readCountedTail(probe, true)) {
            if (!litArrows_) throw Error("the record is not of the size its kind has (the original drops it too)");
            readCountedTail(in, false);
            return;
        }
        readCountedTail(in, true);
    }
    bool readCountedTail(In& in, bool withFlag) {
        try {
            needed_ = Flag{};
            if (withFlag) {
                needed_.label = in.s16();
                needed_.value = in.u8();
            }
            solved_ = Outcome{};
            readSceneFrameFlag(in, solved_);
            solveSoundList_.read(in);
            if (litArrows_ && solved_.change.scene == 0x7FFF) solved_.change.scene = kNoScene;
            exits_.read(in);
            return in.remaining() == 0;
        } catch (const Error&) {
            return false;
        }
    }
    static constexpr size_t kDials = 8;
    static constexpr int32_t kUpShape = 30, kDownShape = 31;
    static constexpr uint8_t kByChance = 99;
    struct Dial {
        Rect place, up, down;
        uint8_t answer = 0, showing = 0, begin = kByChance;
    };
    bool litArrows_ = false, tenIcons_ = false;
    int litDial_ = -1;
    bool litUp_ = false, waitingForSound_ = false;
    uint32_t litAtMs_ = 0;
    uint32_t litMs_ = 0;   // (litArrows) how long a pressed arrow is lit
    Rect upLit_, downLit_;  // (litArrows) the lit pictures' source rectangles
    bool startPictures_ = false, countedDials_ = false, exitUnlit_ = false;
    std::vector<Rect> sourceList_;
    SpokenSoundBlock clickSoundList_, solveSoundList_;
    Flag needed_;
    ExitZones exits_;
    std::string image_;
    uint16_t pictures_ = 10;
    std::array<Rect, 12> sources_;
    std::vector<Dial> dials_;
    int32_t upShape_ = kUpShape, downShape_ = kDownShape;
    SoundRef clickSound_, solveSound_;
    Outcome solved_, exit_;
    uint32_t solveWaitMs_ = 0, solvedAtMs_ = 0;
    Rect exitSpot_;
    std::shared_ptr<const Surface> picture_;
    bool isSolved_ = false, leaving_ = false, soundStarted_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Two dials, each stepped one position by a click. The record lists settings of the pair, each leading
// to a scene of its own and each good only while a flag has a given value. When the dials have rested on
// a setting for the record's time, the solved sound plays and that setting's scene follows.
//
// The test of the settings follows the original's behavior. As in game 12:
// a dial marked as turning clockwise steps down through its
// pictures and one not so marked steps up, and no click is taken while either dial's sound plays.
class TwoDialPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return exitShape_; }
    // Over either dial, a turning pointer, lit, as the original sets it: its way is the first dial's (one way for
    // a dial marked clockwise, the other for one not so marked), for both dials.
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        for (const Dial& d : dials_) {
            // (Games 6 and 9: each dial's own mark picks a turning pointer, 4 for the marked dial, which steps down,
            // and 5 for the other.)
            if (d.area.contains(x, y)) return form_ != 0 ? (d.clockwise ? 4 : 5) : dials_[0].clockwise ? 20 : 21;
        }
        return -1;
    }
    // Games 6 and 9 (`two-dial/index-table`, `two-dial:solved-flag/index-table`): the
    // record holds one right setting (a place for each dial after the pictures) leading to the solved outcome, its
    // delay never used; the setting is looked for only while neither dial's sound plays. Game 6 never sets the solved
    // flag; game 9 sets it, and never looks for the setting when the solved scene is 9999.
    explicit TwoDialPuzzle(int form = 0) : form_(form) {}
    void read(In& in) override {
        image_ = in.name();
        for (Dial& d : dials_) d.positions = std::min<uint16_t>(in.u16(), kMost);
        for (Dial& d : dials_) d.clockwise = in.u8() != 0;
        for (Dial& d : dials_) d.start = in.u16();
        for (Dial& d : dials_) d.area = in.rect();
        for (Dial& d : dials_) d.place = in.rect();
        for (Dial& d : dials_) {
            for (Rect& r : d.source) r = in.rect();
        }
        if (form_ != 0) {
            Setting right;
            for (uint16_t& at : right.at) at = in.u16();
            for (Dial& d : dials_) d.sound.readNormal(in);
            solved_.read(in);
            in.skip(2);  // the solve delay (never used by the games)
            solveSound_.readNormal(in);
            exit_.read(in);
            exitSpot_ = in.rect();
            right.scene = solved_.change.scene;
            if (form_ == 6) solved_.flag.label = kNoFlag;
            if (!(form_ == 9 && right.scene == kNoScene)) settings_.push_back(right);
            return;
        }
        for (Dial& d : dials_) d.sound.readNormal(in);
        // What a solved outcome holds after its scene: the scene is the setting's own.
        solved_.change.frame = in.u16();
        solved_.change.verticalOffset = in.u16();
        solved_.change.continueSound = in.u16() != 0;
        in.skip(12 + 2);
        solved_.flag.label = in.s16();
        solved_.flag.value = in.u8();
        restMs_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
        exitShape_ = in.s16();
        exitSpot_ = in.rect();
        settings_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Setting& one : settings_) {
            one.at[0] = in.u16();
            one.at[1] = in.u16();
            one.scene = in.u16();
            one.flag.label = in.s16();
            one.flag.value = in.u8();
        }
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || found_ >= 0) return false;
        const bool busy = e.soundPlaying(dials_[0].sound.channel) || e.soundPlaying(dials_[1].sound.channel);
        if (exitSpot_.contains(x, y)) {
            if (!busy) {
                leaving_ = true;
                state = State::Trigger;
            }
            return true;
        }
        for (Dial& d : dials_) {
            if (!d.area.contains(x, y)) continue;
            if (busy || d.positions == 0) return true;
            d.at = uint16_t((d.at + (d.clockwise ? d.positions - 1 : 1)) % d.positions);
            d.sound.play(e);
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (Dial& d : dials_) d.at = d.positions ? uint16_t(d.start % d.positions) : 0;
            found_ = resting_ = -1;
            leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                exit_.apply(e);
            } else {
                Outcome to = solved_;
                to.change.scene = settings_[size_t(found_)].scene;
                to.apply(e);
            }
            finish();
            return;
        }
        if (found_ >= 0) {
            if (!e.soundPlaying(solveSound_.channel)) state = State::Trigger;
        } else {
            // The settings in order: the first that is good now and that the dials are on.
            int match = -1;
            wanted_ = -1;
            for (size_t i = 0; i < settings_.size(); ++i) {
                const Setting& one = settings_[i];
                if (one.scene == kNoScene || (one.flag.label != kNoFlag && !e.flag(one.flag.label, one.flag.value))) continue;
                if (wanted_ < 0) wanted_ = int(i);
                if (one.at[0] == dials_[0].at && one.at[1] == dials_[1].at) {
                    match = int(i);
                    break;
                }
            }
            if (form_ != 0 && (e.soundPlaying(dials_[0].sound.channel) || e.soundPlaying(dials_[1].sound.channel))) match = -1;
            if (match < 0) {
                resting_ = -1;
            } else if (match != resting_) {
                resting_ = match;
                restUntilMs_ = now + restMs_;
            } else if (now > restUntilMs_) {
                found_ = match;
                solveSound_.play(e);
            }
        }
        for (const Dial& d : dials_) {
            if (d.at < d.positions) e.draw({kPuzzleZ, picture_, d.source[d.at], d.place.left, d.place.top});
        }
    }

private:
    static constexpr uint16_t kMost = 20;
    struct Dial {
        uint16_t positions = 0, start = 0, at = 0;
        bool clockwise = false;
        Rect area, place;
        std::array<Rect, kMost> source;
        SoundRef sound;
    };
    struct Setting {
        std::array<uint16_t, 2> at{};
        uint16_t scene = kNoScene;
        Flag flag;
    };
    std::string image_;
    std::array<Dial, 2> dials_;
    Outcome solved_, exit_;
    uint16_t restMs_ = 0;
    SoundRef solveSound_;
    int32_t exitShape_ = 9;
    Rect exitSpot_;
    std::vector<Setting> settings_;
    std::shared_ptr<const Surface> picture_;
    int found_ = -1, resting_ = -1, wanted_ = -1;
    uint32_t restUntilMs_ = 0;
    bool leaving_ = false;
    int form_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    std::string testText(const std::string& name) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// The safe dial (type 187), game 17's: a clock face of dials, each with its pictures, drawn one over another in the
// one place, and two areas, the first stepping it on and the second back (round past its ends only if it wraps).
// The set button records each dial's place among its last entries, as many as an answer has, and tries every
// answer: one whose flag condition holds (none: 65535) and whose every dial's last entries are its answer, place
// by place, ends the puzzle by its outcome. The button's film plays and its sound after (the button waiting on the
// film). Nothing is kept between visits. The ways out are the shared ones.
class MultiDialSafePuzzle : public Puzzle {
public:
    void read(In& in) override {
        setShape_ = in.u16();
        stepOnShape_ = in.u16();
        stepBackShape_ = in.u16();
        image_ = in.name();
        dials_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Dial& d : dials_) {
            d.name = in.name();
            d.wraps = in.u8() != 0;
            d.on = rectAsWritten(in);
            d.back = rectAsWritten(in);
            d.pictures.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : d.pictures) r = rectAsWritten(in);
        }
        place_ = rectAsWritten(in);
        film_ = in.name();
        button_ = rectAsWritten(in);
        setSound_.read(in);
        stepSound_.read(in);
        answers_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Answer& a : answers_) {
            a.needed.label = in.s16();
            a.needed.value = in.u8();
            const int16_t strings = in.s16();
            for (int16_t i = 0; i + 1 < strings; i += 2) {
                const std::string dial = in.name();
                a.places[dial] = split(in.name());
            }
            a.outcome.read(in);
        }
        exits_.read(in);
        for (const Answer& a : answers_) {
            for (const auto& [dial, places] : a.places) entries_ = std::max(entries_, places.size());
        }
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (button_.contains(x, y)) return setShape_;
        for (const Dial& d : dials_) {
            if (d.on.contains(x, y)) return stepOnShape_;
            if (d.back.contains(x, y)) return stepBackShape_;
        }
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_) return false;
        if (button_.contains(x, y)) {
            // (As in the original: while the button's film plays the button takes no press; each press plays the film
            // from its first frame to its last, in the button's place, after the answers are tried.)
            if (filmPlaying_) return false;
            set(e);
            startFilm(e);
            return true;
        }
        for (Dial& d : dials_) {
            const bool on = d.on.contains(x, y), back = d.back.contains(x, y);
            if (!on && !back) continue;
            const int count = int(d.pictures.size());
            int at = int(d.at) + (on ? 1 : -1);
            if (d.wraps) at = (at + count) % std::max(count, 1);
            else at = std::clamp(at, 0, std::max(count - 1, 0));
            if (size_t(at) != d.at) {
                d.at = size_t(at);
                stepSound_.play(e);
            }
            return true;
        }
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            for (Dial& d : dials_) {
                d.at = 0;
                d.entries.clear();
            }
            ending_ = nullptr;
            filmVideo_.reset();
            filmFrame_.reset();
            filmShown_ = -1;
            filmPlaying_ = false;
            openFilm(e);
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (ending_->outcome.sound.playing(e)) return;
            makeEnding(e, ending_->outcome.change);
            finish();
            return;
        }
        // (The button's film, drawn before the dials, as the puzzle's drawing does: the frame it stands at is always
        // shown, its first from the start and its last once it has played through.)
        if (filmVideo_ && filmPlaying_) {
            const uint32_t count = filmVideo_->frameCount();
            uint32_t at = (e.totalTimeMs() - filmStartMs_) / std::max<uint32_t>(filmVideo_->frameTimeMs(), 1);
            if (count == 0 || at + 1 >= count) {
                at = count > 0 ? count - 1 : 0;
                filmPlaying_ = false;
            }
            showFilmFrame(e, at);
        }
        if (filmFrame_) e.draw({puzzleZ(e), filmFrame_, filmFrame_->bounds(), button_.left, button_.top});
        if (!picture_) return;
        for (const Dial& d : dials_) {
            if (d.at < d.pictures.size()) e.draw({puzzleZ(e), picture_, d.pictures[d.at], place_.left, place_.top});
        }
    }

private:
    struct Dial {
        std::string name;
        bool wraps = false;
        Rect on, back;
        std::vector<Rect> pictures;
        size_t at = 0;
        std::vector<std::string> entries;
    };
    struct Answer {
        Flag needed;
        std::map<std::string, std::vector<std::string>> places;  // (by dial: its places in order)
        SoundedOutcome outcome;
    };
    static std::vector<std::string> split(const std::string& text) {
        std::vector<std::string> out;
        std::stringstream in(text);
        for (std::string part; std::getline(in, part, ',');) out.push_back(part);
        return out;
    }
    static bool holds(const Engine& e, const Flag& f) { return f.label == kNoFlag || e.flag(f.label, f.value); }
    void set(Engine& e) {
        for (Dial& d : dials_) {
            d.entries.push_back(std::to_string(d.at));
            while (d.entries.size() > entries_) d.entries.erase(d.entries.begin());
        }
        for (const Answer& a : answers_) {
            if (!holds(e, a.needed)) continue;
            bool right = true;
            for (const auto& [dial, places] : a.places) {
                const Dial* d = find(dial);
                right = right && d && d->entries == places;
            }
            if (!right) continue;
            // (Every answer is tried in order, as in the original, each one met ending the puzzle by its outcome: its
            // flag set, its sound begun and its change of scene handed to the scene, which keeps the first only. So
            // the first answer met gives the scene.)
            if (a.outcome.flag.label != kNoFlag) e.setFlag(a.outcome.flag);
            a.outcome.sound.play(e);
            handOverEnding(e, a.outcome.change, a.outcome.sound);
            if (!ending_) ending_ = &a;
        }
        setSound_.play(e);
    }
    const Dial* find(const std::string& name) const {
        for (const Dial& d : dials_) {
            if (d.name == name) return &d;
        }
        return nullptr;
    }
    uint16_t setShape_ = 0, stepOnShape_ = 0, stepBackShape_ = 0;
    std::string image_, film_;
    std::vector<Dial> dials_;
    Rect place_, button_;
    SpokenSoundBlock setSound_, stepSound_;
    std::vector<Answer> answers_;
    ExitZones exits_;
    size_t entries_ = 1;
    std::shared_ptr<const Surface> picture_;
    const Answer* ending_ = nullptr;
    const Engine* engine_ = nullptr;
    // The button's film, as the original has it: opened with the puzzle and paused at its first frame, which shows at
    // the button from the start; each press plays it from its first frame to its last, where it stays. (Game 17's one
    // such film has no sound track.)
    std::unique_ptr<Video> filmVideo_;
    std::shared_ptr<const Surface> filmFrame_;
    uint32_t filmStartMs_ = 0;
    int64_t filmShown_ = -1;
    bool filmPlaying_ = false;
    void openFilm(Engine& e) {
        if (film_.empty() || filmVideo_) return;
        try {
            filmVideo_ = e.resources().readyVideo(film_).video;
        } catch (const Error& ex) {
            e.log("safe dial film " + film_ + " could not be opened: " + ex.what());
        }
        if (filmVideo_) showFilmFrame(e, 0);
    }
    void showFilmFrame(Engine& e, uint32_t at) {
        if (!filmVideo_ || int64_t(at) == filmShown_) return;
        try {
            if (e.drawing()) filmFrame_ = std::make_shared<const Surface>(toSurface(filmVideo_->frame(at), false));
            filmShown_ = at;
        } catch (const Error& ex) {
            e.log("safe dial film " + film_ + " stopped decoding: " + ex.what());
            filmVideo_.reset();
            filmFrame_.reset();
            filmShown_ = -1;
            filmPlaying_ = false;
        }
    }
    void startFilm(Engine& e) {
        openFilm(e);
        if (!filmVideo_) return;
        filmStartMs_ = e.totalTimeMs();
        filmPlaying_ = true;
        showFilmFrame(e, 0);
    }
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    const Rect* nextClick(const Engine& e) const;
#endif
};

// ── the override lock (type 190) ──
// As in the original: a row of levers, each drawn from one shared film (its frames' places in the sheet, so many a
// second) centered on its place, and an order in which they are to be pulled, drawn by chance each time the scene is
// read. A click on a lever at rest (at its first frame) pulls it: its film runs forward and the ratchet sound plays.
// The lever next in the order is right; any other is a mistake, after which no lever is taken until, once that lever's
// film has passed the record's frame, every lever runs back to its first frame, the wind-up sound plays and the count
// begins again. With every lever pulled in order and all films still, the outcome follows. Nothing is kept between
// visits; there is no losing.
class LeverOverrideLock : public Puzzle {
public:
    void read(In& in) override { readWith(in, nullptr); }
    void readWith(In& in, Engine& e) override { readWith(in, &e); }
    void readWith(In& in, Engine* e) {
        image_ = in.name();
        shape_ = in.u16();
        const std::vector<Rect> places = rectListAsWritten(in);
        hotspots_ = rectListAsWritten(in);
        threshold_ = int32_t(in.u32());
        film_.fps = double(in.u32());
        frames_ = rectListAsWritten(in);
        film_.length = uint32_t(std::max<size_t>(frames_.size(), 1));
        ratchet_.read(in);
        windUp_.read(in);
        solved_.read(in);
        exits_.read(in);
        levers_.clear();
        for (const Rect& p : places) {
            Lever l;
            l.cx = int32_t(std::trunc(p.left + (p.right - p.left) * 0.5));
            l.cy = int32_t(std::trunc(p.top + (p.bottom - p.top) * 0.5));
            l.film = film_;
            l.film.direction = 0;
            l.film.stopped = true;
            levers_.push_back(l);
        }
        // (The order, as the original draws it: for each place, a lever drawn by chance until one not yet taken.)
        order_.clear();
        std::vector<bool> used(levers_.size(), false);
        for (size_t k = 0; k < levers_.size(); ++k) {
            size_t r = 0;
            do {
                r = e ? krol::UniformInt<size_t>(0, levers_.size() - 1)(e->random()) : k;
            } while (used[r] && e);
            used[r] = true;
            order_.push_back(r);
        }
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (hovered(x, y) >= 0) return shape_;
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        const int lever = hovered(x, y);
        if (lever >= 0) {
            ++clicks_;
            levers_[size_t(lever)].film.direction = 1;
            levers_[size_t(lever)].film.stopped = false;
            ratchet_.play(e);
            if (order_[clicks_ - 1] != size_t(lever)) mistake_ = lever;
            return true;
        }
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            state = State::Run;
        }
        if (state != State::Run) return;
        const uint32_t ticks = clock_.take(e.totalTimeMs());
        if (ticks > 0) {
            bool allStill = true, reset = false;
            for (size_t i = 0; i < levers_.size(); ++i) {
                FilmCounter& f = levers_[i].film;
                f.advance(ticks);
                if (f.stopped && f.direction != 0) f.direction = 0;
                if (!f.stopped) allStill = false;
                if (mistake_ == int(i) && f.frame > threshold_) reset = true;
            }
            if (reset) {
                for (Lever& l : levers_) {
                    l.film.direction = -1;
                    l.film.stopped = false;
                }
                windUp_.play(e);
                mistake_ = -1;
                clicks_ = 0;
            } else if (clicks_ == levers_.size() && allStill && mistake_ < 0) {
                solved_.apply(e);
                finish();
                return;
            }
        }
        if (!picture_) return;
        for (size_t i = 0; i < levers_.size(); ++i) {
            const Lever& l = levers_[i];
            if (size_t(l.film.frame) >= frames_.size()) continue;
            const Rect& s = frames_[size_t(l.film.frame)];
            const int32_t sx = int32_t(std::trunc(s.left + (s.right - s.left) * 0.5)), sy = int32_t(std::trunc(s.top + (s.bottom - s.top) * 0.5));
            const int32_t x = s.left + (l.cx - sx), y = s.top + (l.cy - sy);
            e.draw({kPuzzleLayer10Z, picture_, s, x, y});
            // (In game 18: with the makers' figures on (cheat mode's D), each lever, as it is drawn, has written over
            // it its place in the order, counted from 1: the interface's typeface 6 in its heavier weight, text color
            // 0, one line centered across the lever's frame as drawn, from its top.)
            if (e.cheatFigures()) drawOrderFigure(e, i, Rect{x, y, x + s.width(), y + s.height()});
        }
    }

private:
    struct Lever {
        int32_t cx = 0, cy = 0;
        FilmCounter film;
    };
    void drawOrderFigure(Engine& e, size_t lever, const Rect& at) {
        const size_t place = size_t(std::find(order_.begin(), order_.end(), lever) - order_.begin());
        const std::string text = std::to_string(place + 1);
        auto& kept = figures_[lever];
        if (!kept.second || kept.first != text) {
            kept.first = text;
            const Typefaces::Narrow narrow(e.panelTypefaces(), true);  // (the original's narrow
                                                                       // text: see Typefaces::Narrow)
            kept.second = std::make_shared<Surface>(e.typesetText(text, 6, std::max(at.width(), 1), 0, true, 0));
        }
        const auto& f = kept.second;
        e.draw({kPuzzleLayer10Z, f, Rect{0, 0, f->width, std::min(f->height, std::max(at.height(), 1))}, at.left, at.top});
    }
    // (A lever counts under the pointer only at rest at its first frame, and not while a mistake is pending.)
    int hovered(int32_t x, int32_t y) const {
        if (mistake_ >= 0) return -1;
        for (size_t i = 0; i < hotspots_.size() && i < levers_.size(); ++i) {
            const Rect& r = hotspots_[i];
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return levers_[i].film.frame == 0 ? int(i) : -1;
        }
        return -1;
    }
    std::string image_;
    uint16_t shape_ = 0;
    std::vector<Rect> hotspots_, frames_;
    int32_t threshold_ = 5;
    FilmCounter film_;
    SpokenSoundBlock ratchet_, windUp_;
    ImmediateOutcome solved_;
    ExitZones exits_;
    std::vector<Lever> levers_;
    std::vector<size_t> order_;
    size_t clicks_ = 0;
    int mistake_ = -1;
    PuzzleTicks clock_;
    std::shared_ptr<const Surface> picture_;
    // (each lever's figure as last set)
    std::map<size_t, std::pair<std::string, std::shared_ptr<const Surface>>> figures_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    bool testSolve(Engine& e) override;
#endif
};

// Game 1's boiler levers (`lever`, games 1 and 2 in their units); no
// later class has levers that step back and forth through four places, so it is a class of its own. Three levers,
// each at one of four places, drawn from its source for that place. Lever 0 always moves; lever 1 only while lever 0
// is at place 1, lever 2 only while it is at place 2; otherwise the no-move sound. A move steps the lever one place on
// in its direction and turns it at the ends (0, 1, 2, 3, 2, 1, 0, 1, ...), with the move sound. Every visit starts
// from the record's places. Solved when all three are at their correct places: the solved flag at once, the record's
// delay in seconds, the solve sound heard out, then the solved scene change. The way out leaves at once.
class LeverPuzzle : public Puzzle {
public:
    void read(In& in) override {
        smallUnits_ = in.units.smallSizes();
        image_ = in.name();
        for (Rect& r : sources_) r = in.rect();
        for (Rect& r : dests_) r = in.rect();
        for (uint8_t& p : start_) p = in.u8();
        for (uint8_t& p : correct_) p = in.u8();
        moveSound_.readNormal(in);
        noMoveSound_.readNormal(in);
        solved_.read(in);
        delaySeconds_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Open ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Open) return -1;
        if (anyContains(dests_, x, y)) return smallUnits_ ? kCursorHotspot : 1;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Open) return false;
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        for (size_t i = 0; i < dests_.size(); ++i) {
            if (!dests_[i].contains(x, y)) continue;
            const bool free = i == 0 || (i == 1 && place_[0] == 1) || (i == 2 && place_[0] == 2);
            if (!free) {
                noMoveSound_.play(e);
                return true;
            }
            if (up_[i]) {
                if (++place_[i] == 4) {
                    place_[i] = 2;
                    up_[i] = false;
                }
            } else if (place_[i]-- == 0) {
                place_[i] = 1;
                up_[i] = true;
            }
            moveSound_.play(e);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            for (size_t i = 0; i < place_.size(); ++i) place_[i] = start_[i] > 3 ? 0 : int(start_[i]);
            up_.fill(true);
            picture_ = e.resources().image(image_);
            leaving_ = false;
            stage_ = Stage::Open;
            state = State::Run;
        }
        if (state == State::Run) {
            if (stage_ == Stage::Open && place_[0] == correct_[0] && place_[1] == correct_[1] && place_[2] == correct_[2]) {
                e.setFlag(solved_.flag);
                soundAtMs_ = now + uint32_t(delaySeconds_) * 1000;
                stage_ = Stage::Wait;
            }
            if (stage_ == Stage::Wait && now >= soundAtMs_) {
                stage_ = Stage::Sound;
                if (silentName(solveSound_.name)) state = State::Trigger; else solveSound_.play(e);
            } else if (stage_ == Stage::Sound && !e.soundPlaying(solveSound_.channel)) {
                state = State::Trigger;
            }
        }
        if (state == State::Trigger) {
            e.stopSound(moveSound_.channel);
            e.stopSound(noMoveSound_.channel);
            if (leaving_) exit_.apply(e); else e.changeScene(solved_.change);
            finish();
            return;
        }
        if (!picture_) return;
        for (size_t i = 0; i < dests_.size(); ++i) {
            const size_t from = i * 4 + size_t(place_[i]);
            e.draw({kPuzzleZ, picture_, sources_[from], dests_[i].left, dests_[i].top});
        }
    }

private:
    enum class Stage { Open, Wait, Sound };
    static constexpr int32_t kPuzzleZ = 100;
    bool smallUnits_ = false, leaving_ = false;
    std::string image_;
    std::array<Rect, 12> sources_{};
    std::array<Rect, 3> dests_{};
    std::array<uint8_t, 3> start_{}, correct_{};
    std::array<int, 3> place_{};
    std::array<bool, 3> up_{};
    SoundRef moveSound_, noMoveSound_, solveSound_;
    Outcome solved_, exit_;
    uint16_t delaySeconds_ = 0;
    Rect exitSpot_;
    Stage stage_ = Stage::Open;
    uint32_t soundAtMs_ = 0;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    bool testSolve(Engine& e) override;
#endif
};

// Buttons pressed in some order: a row of symbols, a keypad with an enter
// button, or piano keys. Five record types share this mechanic.
//   Ordering: press the right buttons in order; a pressed button can be released.
//   Keypad:   the same, usually confirmed with an enter button; may run in stages.
//   Grid keypad: a keypad whose buttons are laid out by a grid description.
//   Piano:    keys that spring back; the last keys played must be the tune.
//   Order items: items that go down in order, some taking a second state with an item in hand.
// Some grid keypads carry an extra scene number for an entry that is not right (see checkEntry).
class OrderingPuzzle : public Puzzle {
public:
    // (As the original does: the blue arrow over a keypad's key or its enter button; over a piano's key, and
    // over a part of the plain ordering puzzle, the glass. The later keypad form names its own shape for its keys
    // and enter button, and while a pressed key shows down there is none.)
    int32_t partShape(int32_t x, int32_t y) const override {
        // (The plain ordering of every game but V01, and games 3 to 9's keypads and pianos: the pointers stay
        // through the wait once solved, the puzzle being active until its outcome.)
        const bool shownToTheEnd = !shortChange_ && (kind_ == kOrdering || (fifteenSlots_ && (isKeypad() || kind_ == kPiano)));
        if (state != State::Run || (stage_ != Stage::Open && !shownToTheEnd)) return -1;
        if (kind_ == kOrderItems) {
            if (anyContains(spots_, x, y)) return 1;
            return -1;
        }
        // (Game 11's piano: while a key is held no shape is set; otherwise over a key the record's first shape when the
        // key's area lies wholly inside the first of its two areas, else the second's when inside the second, else 0,
        // lit. Game 3's piano: its key pointer is set whether or not a key is down.)
        if (kind_ == kPiano && (!timedPiano_ || form_ != 0)) {
            if (keyHeld() && !(form_ == 3 && digitKeySound_)) return -1;
            for (const Rect& spot : spots_) {
                if (!spot.contains(x, y)) continue;
                for (const KeyArea& k : keyAreas_) {
                    if (form_ != 0 && (k.shape == 0 || k.shape == 1)) continue;
                    if (spot.left >= k.area.left && spot.top >= k.area.top && spot.right <= k.area.right && spot.bottom <= k.area.bottom) return k.shape;
                }
                return form_ != 0 ? 1 : 0;
            }
            return -1;
        }
        // (Game 15's piano: over a key, held or not, the record's first shape when the key's area lies wholly inside
        // the first of its two areas, else the second's when inside the second, else 27, lit; numbers of its own
        // table.)
        if (kind_ == kPiano && pianoAreaShapes_) {
            for (const Rect& spot : spots_) {
                if (!spot.contains(x, y)) continue;
                for (const KeyArea& k : keyAreas_) {
                    if (spot.left >= k.area.left && spot.top >= k.area.top && spot.right <= k.area.right && spot.bottom <= k.area.bottom) return k.shape;
                }
                return 27;
            }
            return -1;
        }
        const bool keypad = isKeypad();
        const int32_t shape = kind_ == kStagedKeypad || kind_ == kGridKeypad ? keyShape_ : keypad ? (fifteenSlots_ ? 1 : 22) : fifteenSlots_ && !smallUnits_ ? 1 : 0;
        if (kind_ == kStagedKeypad && !staysDown_ && std::find(isDown_.begin(), isDown_.end(), true) != isDown_.end()) return -1;
        // (In game 11: its keypads withhold the key shape for 300 ms after each key press. Form 5's Enter keeps its
        // pointer meanwhile.)
        if (keyShapeHeld_ && !(form_ == 5 && needsEnter_ && enterDest_.contains(x, y))) return -1;
        if (needsEnter_ && enterDest_.contains(x, y)) return shape;
        if (anyContains(spots_, x, y)) return shape;
        return -1;
    }
    bool partShapeFromData() const override { return kind_ == kStagedKeypad || kind_ == kGridKeypad || (kind_ == kPiano && timedPiano_); }
    // (Game 14's grid keypad: the way out is asked before the keys and Enter.)
    bool exitBeforePart() const override { return kind_ == kGridKeypad; }
    // (Game 11's ordering: over a part only "lit" is set, the shape kept from the frame's start (the held item's
    // pointer stays, lit); its way out sets 9 and leaves "lit" as the frame's start gave it: unlit, or with an item in
    // hand as the last frame ended (Engine::choosePointerKind).)
    bool partLightsOnly() const override { return kind_ == kOrdering && lightsOnly_; }
    // (Game 12's ordering: over a part the shape 0, lit; over the way out 9, unlit.)
    bool exitLit() const override { return !(kind_ == kOrdering && !fifteenSlots_); }
    // (Game 12's ordering sets the solved outcome's flag with its scene, at the end; games 10's and 11's, which
    // light only, set it at once.)
    bool flagWithScene() const { return kind_ == kOrdering && !fifteenSlots_ && !lightsOnly_; }
    // (Game 11's piano: the way out's shape too is set only while no key is held. Game 15's the same: then 10, lit,
    // over the way out; see Engine::choosePointerKind.)
    Rect exitArea() const override {
        if (kind_ == kPiano && (!timedPiano_ || form_ != 0 || pianoAreaShapes_) && keyHeld()) return {};
        if (kind_ == kOrderItems && pendingItem_ >= 0) return {};
        return state == State::Run ? exitSpot_ : Rect{};
    }
    // kStagedKeypad: the keypad record of the version after game 11. Its tables for further
    // stages are laid out differently and no game seen uses them, so it is read as a keypad of one stage. kOrderItems:
    // game 4's order-items puzzle (`ordering:order-items`, 1393 bytes): items of four states (up, down, and a second
    // state up and down, reached with the record's item in hand), the last presses as long as the answer kept (items
    // numbered from 1), 500 ms after a click with nothing taken, items that spring back let up then, a wrong full entry
    // with items staying down letting every item up with the wrong-code sound; solved: the record's seconds, the solve
    // sound heard out, the outcome; the overlays shown from the solve on; the hand (1) over an item, the way out only
    // while no press is pending.
    enum Kind { kOrdering, kPiano, kKeypad, kGridKeypad, kStagedKeypad, kOrderItems };
    bool isKeypad() const { return kind_ == kKeypad || kind_ == kGridKeypad || kind_ == kStagedKeypad; }
    int32_t exitShape() const override { return exitShape_; }
    explicit OrderingPuzzle(Kind kind, bool timedPiano = false) : kind_(kind), timedPiano_(timedPiano) {}
    // The plain form of games 1 to 9 (`ordering/title-strings`, `ordering/map-screen`):
    // 15 slots of each list (games 1 and 2 in their units); the buttons and the way out taken while the press sound
    // plays; the reset at the press limit silent; the pointer 1 over a button.
    OrderingPuzzle& fifteenSlots() {
        fifteenSlots_ = true;
        return *this;
    }
    // Game V01's (`ordering/loose-files`, 259 bytes): the picture's name, five
    // buttons (their down pictures' rectangles, then their places), the answer (five bytes, the buttons in order), the
    // solved outcome (the 11-byte change of readPaletteSceneChange, a word, the flag), a wait in eighths of a second,
    // the solve sound (34 bytes), the way-out outcome and the way out's rectangle. Run as the plain form with five
    // presses as its limit: a click on a button that is down lets it up (and out of the list when it was the last
    // pressed), on one that is up puts it down and in the list; each click plays the boot's BUOK sound on its channel
    // (the original plays the sound that chunk loads into channel 24) while the puzzle is not solved; at five presses
    // the list is the answer or every button comes up and the list empties, silently; solved, the flag at once, the
    // wait, the solve sound heard out (none for NO SOUND), then the change; the way out, its change and its flag.
    OrderingPuzzle& shortChange() {
        fifteenSlots_ = true;
        shortChange_ = true;
        return *this;
    }
    // The keypads and pianos of games 3 to 9: form 5 (`ordering:keypad/title-strings`, games 5
    // and 6) the key rects after the enter button and no in-order byte; form 7 (`ordering:keypad/index-table`,
    // `ordering:grid-keypad/index-table`, games 7 to 9) the in-order byte and the key rects at the end, no stages. In
    // games 5 to 7: keys and Enter show the hand (1), through the wait once solved too; no wait for the key sound; a
    // key that springs back is down 300 ms, during which no key (in form 7 no Enter either) is taken and no pointer
    // shows over them; no key is taken while the
    // entry is right; in any order an entry is right when each value of the answer is in it; keys that stay down all
    // come up, silently, once the entry reaches the answer's length and one more (or every key); the solved flag at
    // once, then the record's seconds (and 300 ms more in form 7) before the solve sound. Enter in form 7 is down
    // 300 ms like a key, then judges the entry: right, solved; else every key comes up. Enter in form 5 stays down
    // and leaves at once, right or not: the flag only when right, the record's seconds, the solve sound, then the
    // solved outcome's scene; nothing more is taken. Pianos: form 3 (`ordering:piano/title-strings`, games 3 to 7) no pointer areas and no names;
    // form 8 (`ordering:piano/index-table`) one sound name per key and no words; both with the later piano's rules
    // (500 ms a key, its sound cut, a sound started only on a quiet channel), and over a key the area's pointer unless
    // it is 0 or 1, else the hand (1); nothing while a key is down. Game 3's piano, has the same rules but for its key
    // sound (one name, its fifth character the key's digit) and the hand kept while a key is down.
    OrderingPuzzle& form(int f) {
        fifteenSlots_ = true;
        form_ = f;
        if (kind_ == kPiano) timedPiano_ = true;
        if (kind_ == kGridKeypad) keyShape_ = 1;
        return *this;
    }

    void read(In& in) override {
        if (kind_ == kOrderItems) {
            readOrderItems(in);
            return;
        }
        if (shortChange_) {
            image_ = in.name();
            readRects(in, down_, 5, 5);
            readRects(in, dest_, 5, 5);
            spots_ = dest_;
            for (int i = 0; i < 5; ++i) correct_.push_back(in.u8());
            const auto outcome = [&](Outcome& o) {
                o.change = readPaletteSceneChange(in);
                in.skip(2);  // (the word the original keeps for after the change)
                o.flag.label = in.s16();
                o.flag.value = in.u8();
            };
            outcome(solved_);
            solveSoundSeconds_ = in.u16();  // (eighths of a second here, see execute)
            solveSound_.readNormal(in);
            outcome(exit_);
            exitSpot_ = in.rect();
            staysDown_ = true;
            isDown_.assign(dest_.size(), false);
            return;
        }
        const bool keypad = isKeypad();
        const size_t recordStart = in.pos();
        image_ = in.name();
        uint16_t count = in.u16();
        size_t most = kind_ == kOrdering && !fifteenSlots_ ? 16 : 15;
        // (Games 1 and 2: the parts show the plain hotspot pointer.)
        smallUnits_ = in.units.smallSizes();
        if (keypad) {
            staysDown_ = in.u8() != 0;
            needsEnter_ = in.u8() != 0;
            enterSource_ = in.rect();
            enterDest_ = in.rect();
            most = 30;
            if (form_ == 5) {
                readRects(in, down_, count, most);
                readRects(in, dest_, count, most);
                spots_ = dest_;
            }
        } else {
            staysDown_ = kind_ != kPiano;
            readRects(in, down_, count, most);
            readRects(in, dest_, count, most);
            if (kind_ == kPiano) {
                readRects(in, spots_, count, most);
                // (The pointer shapes for two areas: a shape and its area, twice.)
                for (KeyArea& k : keyAreas_) {
                    if (form_ == 3) break;
                    k.shape = in.s16();
                    k.area = in.rect();
                }
            } else {
                spots_ = dest_;
            }
        }
        const uint16_t length = in.u16();
        if (keypad && form_ != 5) inOrder_ = in.u8() != 0;
        const size_t width = kind_ == kPiano ? 2 : 1;
        for (size_t i = 0; i < most; ++i) {
            const uint16_t v = width == 2 ? in.u16() : in.u8();
            if (i < length) correct_.push_back(v);
        }
        if (kind_ == kPiano && form_ != 0) {
            for (size_t i = 0; i < most && form_ == 8; ++i) {
                const std::string press = in.name();
                if (i < count) keySounds_.push_back(press);
            }
        } else if (kind_ == kPiano) {
            for (size_t i = 0; i < most; ++i) {
                const std::string press = in.name();
                const std::string caption = in.name();  // the key of the words shown when the key is played
                if (i < count) {
                    keySounds_.push_back(press);
                    keyCaptions_.push_back(caption);
                }
            }
        }
        pressSound_.readNormal(in);
        solved_.read(in);
        solveSoundSeconds_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        if (kind_ == kStagedKeypad) {
            keyShape_ = in.s16();  // the pointer over a key and the enter button
            exitShape_ = in.s16();
            in.seek(recordStart + kStageTables);
            readRects(in, down_, count, most);
            readRects(in, dest_, count, most);
            readRects(in, spots_, count, most);
            // (As the original does: a key whose click area has no height, as every key of game 13's
            // keypad, is clicked where it is drawn.)
            for (size_t i = 0; i < spots_.size() && i < dest_.size(); ++i) {
                if (spots_[i].bottom == spots_[i].top) spots_[i] = dest_[i];
            }
        } else if (kind_ == kKeypad && form_ == 7) {
            readRects(in, down_, count, most);
            readRects(in, dest_, count, most);
            spots_ = dest_;
        } else if (kind_ == kKeypad && form_ == 5) {
        } else if (kind_ == kKeypad) {
            stages_ = in.u16();
            for (auto* list : {&mixedSource_, &mixedDest_, &recipeSource_, &recipeDest_}) readRects(in, *list, 5, 5);
            stageBlinks_ = in.u8() != 0;
            for (int s = 0; s < 4; ++s) {
                const uint16_t n = std::min<uint16_t>(in.u16(), 30);
                stageInOrder_.push_back(in.u8() != 0);
                std::vector<uint16_t> sequence;
                for (uint16_t k = 0; k < 30; ++k) {
                    const uint8_t v = in.u8();
                    if (k < n) sequence.push_back(v);
                }
                stageSequences_.push_back(std::move(sequence));
            }
            for (int r = 0; r < 5; ++r) {
                std::vector<uint16_t> recipe;
                bool ended = false;
                for (int c = 0; c < 5; ++c) {
                    const uint8_t key = in.u8();
                    if (key == 0) ended = true;
                    if (!ended) recipe.push_back(uint16_t(key - 1));
                }
                if (!recipe.empty()) dangerous_.push_back(std::move(recipe));
            }
            danger_.read(in);
            readRects(in, down_, count, most);
            readRects(in, dest_, count, most);
            spots_ = dest_;
        } else if (kind_ == kGridKeypad) {
            // What follows is 12 numbers describing the grid, sometimes with one
            // more number before them. Dependencies, in units of 16 bytes, come after.
            // (game 14's has three before them: the pointer over a key and over the way out, and, as in the
            // original, the same scene for an entry that is not right as the earlier form's.)
            if ((in.remaining() - 24) % 16 == 2) wrongScene_ = in.u16();
            if ((in.remaining() - 24) % 16 == 6) {
                keyShape_ = in.s16();
                exitShape_ = in.s16();
                wrongScene_ = in.u16();
            }
            const uint16_t columns = std::max<uint16_t>(in.u16(), 1), rows = in.u16();
            const uint16_t w = in.u16(), h = in.u16();
            const uint16_t sx = in.u16(), sy = in.u16(), sdx = in.u16(), sdy = in.u16();
            const uint16_t dx = in.u16(), dy = in.u16(), ddx = in.u16(), ddy = in.u16();
            // (Up to kGridKeysMost keys are made here; without gridKeypadHundredKeys the puzzle keeps the first
            // `most` of them when it starts.)
            count = uint16_t(std::min<size_t>(size_t(columns) * rows, kGridKeysMost));
            for (uint16_t i = 0; i < count; ++i) {
                const int32_t x = i % columns, y = i / columns;
                const int32_t l = sx + x * sdx + w * x, t = sy + y * sdy + h * y;
                down_.push_back({l, t, l + w + 1, t + h + 1});
                const int32_t dl = dx + x * ddx + w * x, dt = dy + y * ddy + h * y;
                dest_.push_back({dl, dt, dl + w + 1, dt + h + 1});
            }
            spots_ = dest_;
        }
        isDown_.assign(dest_.size(), false);
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Open) return false;
        if (kind_ == kOrderItems) return tapOrderItems(e, x, y);
        // (Buttons, keys and the way out are taken while the press sound plays.)
        bool canPress = true;
        if (kind_ == kPiano && std::find(isDown_.begin(), isDown_.end(), true) != isDown_.end()) canPress = false;
        if (exitSpot_.contains(x, y)) {
            if (canPress) state = State::Trigger;
            return true;
        }
        // (As in the original, the later keypad takes no key or Enter while a key that springs back is still down.)
        if (kind_ == kStagedKeypad && !staysDown_ && e.totalTimeMs() < upAtMs_) canPress = false;
        // (Games 3 to 9's keypads: nothing while a key that springs back or Enter is down, 300 ms.)
        if (fifteenSlots_ && isKeypad() && keyShapeHeld_) canPress = false;
        bool used = false;
        if (needsEnter_ && enterDest_.contains(x, y)) {
            used = true;
            // (Form 5's Enter is taken even while a key that springs back is down; it leaves at once, see checkEntry.)
            if (canPress || form_ == 5) {
                enterPressed_ = true;
                playKeySound(e);
                if (fifteenSlots_ && form_ != 5) {
                    keyShapeHeld_ = true;
                    keyShapeBackMs_ = enterUpMs_ = e.totalTimeMs() + 300;
                }
            }
        }
        for (size_t i = 0; i < spots_.size(); ++i) {
            if (!spots_[i].contains(x, y)) continue;
            if (!canPress) return true;
            // (Games 5 to 9's keypads: no key is taken while the entry is right; Enter still is.)
            if (fifteenSlots_ && isKeypad() && right_) return true;
            if (kind_ == kPiano && i < keySounds_.size()) pressSound_.name = keySounds_[i];
            // (Game 3's piano: the record's one key sound name takes the digit of keys 0 to 7 as its fifth character,
            // the changed name kept; a later key leaves the name as the last key left it.)
            if (kind_ == kPiano && form_ == 3 && digitKeySound_ && i < 8 && pressSound_.name.size() > 4) pressSound_.name[4] = char('0' + i);
            // (As in the original, game 13's piano holds a key down half a second, then lets it up and cuts its
            // sound.)
            if (timedPiano_) upAtMs_ = e.totalTimeMs() + 500;
            // As in the original, a key of the piano form has words of its own, shown as it is played.
            if (kind_ == kPiano && i < keyCaptions_.size() && !keyCaptions_[i].empty()) {
                const std::string words = e.text(keyCaptions_[i]);
                if (!words.empty()) e.showSpoken(words);
            }
            // (Game 14's grid keypad: one key sound per click on a key, whatever the click does. A key that stays
            // down, clicked while down, comes up and leaves the list when it was the last entered, else every key comes
            // up and the list is emptied; a key that springs back, clicked while still down, changes nothing.)
            if (kind_ == kGridKeypad && e.has(Feature::gridKeypadPressRules) && isDown_[i]) {
                if (staysDown_ && !entered_.empty() && entered_.back() == i) {
                    isDown_[i] = false;
                    entered_.pop_back();
                } else if (staysDown_) {
                    std::fill(isDown_.begin(), isDown_.end(), false);
                    entered_.clear();
                    pressed_.clear();
                }
                playKeySound(e);
                return true;
            }
            // (As in the original, the later keypad's key that stays down comes up when clicked if it was the last
            // pressed; a click on another key that is down puts every key up.)
            if (kind_ == kStagedKeypad && staysDown_ && isDown_[i] && (entered_.empty() || entered_.back() != i)) {
                clearAll(e);
                return true;
            }
            if (kind_ != kPiano && isDown_[i] && std::find(entered_.begin(), entered_.end(), i) != entered_.end()) {
                release(e, i);
                if (entered_.back() == i) entered_.pop_back();
                return true;
            }
            const bool keypad = isKeypad();
            if (keypad && !staysDown_) {
                // As in the original, keys that spring back keep only the last presses, as many as the
                // answer has: each new one pushes the oldest out. The key shows down for 0.3 seconds.
                // (Every key pressed since Enter is kept apart, for the staged form's dangerous mixtures.)
                if (!correct_.empty() && entered_.size() >= correct_.size()) entered_.erase(entered_.begin());
                pressed_.push_back(uint16_t(i));
                upAtMs_ = e.totalTimeMs() + 300;
            }
            entered_.push_back(uint16_t(i));
            playKeySound(e);
            isDown_[i] = true;
            // (Game 14's grid keypad: a key that springs back, pressed, withholds the key and Enter pointers for 300
            // ms; the way out's is still shown.)
            const bool springGridKeypad = kind_ == kGridKeypad && e.has(Feature::gridKeypadPressRules) && !staysDown_;
            if (((kind_ == kKeypad || kind_ == kGridKeypad) && e.has(Feature::keypadPointersWithheld)) || (fifteenSlots_ && keypad && !staysDown_) || springGridKeypad) {
                keyShapeHeld_ = true;
                keyShapeBackMs_ = e.totalTimeMs() + 300;
            }
            return true;
        }
        return used;
    }


    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        lightsOnly_ = e.has(Feature::orderingLightsOnly);
        digitKeySound_ = e.has(Feature::orderingDigitKeySound);
        pianoAreaShapes_ = e.has(Feature::orderingPianoAreaShapes);
        if (keyShapeHeld_ && now >= keyShapeBackMs_) keyShapeHeld_ = false;
        if (state == State::Begin) {
            // (Game 8's piano (form 8): a record whose picture name is empty loads no picture and draws nothing
            // of its own; its keys still play. Game 8's harmonica, scenes 3550 and 6230.)
            if (form_ == 8 && kind_ == kPiano && image_.empty()) picture_.reset();
            else picture_ = e.resources().image(image_);
            // (The order-items puzzle looks at the item in hand, so it is kept.)
            if (kind_ != kOrderItems) e.setHeldItem(-1);
            state = State::Run;
            if (kind_ == kGridKeypad && !e.has(Feature::gridKeypadHundredKeys) && dest_.size() > 30) {
                down_.resize(30);
                dest_.resize(30);
                spots_.resize(30);
                isDown_.resize(30);
            }
            itemState_.assign(dest_.size(), 0);
            pendingItem_ = -1;
            if (shortChange_) {
                // (Game V01: five presses, and the BUOK chunk's sound for each click; see shortChange.)
                pressLimit_ = 5;
                const Bytes& ok = e.boot().okSound;
                if (ok.size() >= 28) {
                    In sound(ok);
                    pressSound_.name = sound.name(10);
                    pressSound_.channel = sound.u16();
                    sound.skip(8);
                    pressSound_.loops = sound.u32();
                    sound.skip(2);
                    pressSound_.volume = sound.u16();
                }
            } else {
                const int more = krol::UniformInt<int>(0, 4)(e.random());
                pressLimit_ = std::min(correct_.size() + size_t(more < 2 ? 2 : more), std::max<size_t>(spots_.size(), 1));
            }
            // As in the original, the stage reached is kept when the puzzle is left: coming back
            // carries on from it. (A new game starts it afresh.)
            // The original keeps one count of stages for every keypad, and the grid form sets it
            // back to nothing when it starts.
            if (kind_ == kGridKeypad) e.remembered(kStageReached) = 0;
            if (kind_ == kKeypad && stages_ > 1) {
                const int32_t reached = e.remembered(kStageReached);
                if (reached > 0 && reached < stages_) {
                    currentStage_ = uint16_t(reached);
                    correct_ = stageSequences_[size_t(currentStage_ - 1) % stageSequences_.size()];
                    inOrder_ = stageInOrder_[size_t(currentStage_ - 1) % stageInOrder_.size()];
                }
            }
        }
        if (state == State::Run) {
            switch (stage_) {
                case Stage::Open:
                    if (!checkEntry(e, now)) break;
                    // The keypad forms wait the record's seconds and 0.4 seconds more, as the original does.
                    solveSoundAtMs_ = now + uint32_t(solveSoundSeconds_) * (shortChange_ ? 125 : 1000) +
                                      (isKeypad() ? (fifteenSlots_ ? (form_ == 7 ? 300 : 0) : 400) : 0);
                    if (fifteenSlots_ && isKeypad() && setsFlag_) e.setFlag(solved_.flag);
                    stage_ = Stage::BeforeSound;
                    [[fallthrough]];
                case Stage::BeforeSound:
                    if (state != State::Run || stage_ != Stage::BeforeSound) break;
                    if (now <= solveSoundAtMs_) break;
                    if (skipSound_) {  // see checkEntry
                        state = State::Trigger;
                        break;
                    }
                    solveSound_.play(e);
                    stage_ = Stage::Sound;
                    break;
                case Stage::Sound:
                    if (!e.soundPlaying(solveSound_.channel)) state = State::Trigger;
                    break;
                case Stage::StageDone:
                    if (stageBlinks_ && now >= blinkToggleMs_) {
                        symbolShown_ = !symbolShown_;
                        blinkToggleMs_ = now + 100;
                    }
                    if (now < blinkEndMs_ || e.soundPlaying(solveSound_.channel)) break;
                    symbolShown_ = true;
                    if (currentStage_ + 1 < stages_) {
                        ++currentStage_;
                        e.remembered(kStageReached) = currentStage_;
                        correct_ = stageSequences_[size_t(currentStage_ - 1) % stageSequences_.size()];
                        inOrder_ = stageInOrder_[size_t(currentStage_ - 1) % stageInOrder_.size()];
                        clearAll(e);
                        stage_ = Stage::Open;
                    } else {
                        // As in the original, the count of stages stays at the last one: coming back
                        // to the puzzle finds its last stage again.
                        setsFlag_ = true;
                        state = State::Trigger;
                    }
                    break;
            }
        }
        if (state == State::Trigger) {
            e.stopSound(pressSound_.channel);
            e.stopSound(solveSound_.channel);
            if (deadly_) {
                danger_.apply(e);
            } else if (wrongEntry_) {
                // The scene for a wrong entry, reached the way the solved outcome is: that outcome's
                // flag is set here too, as the original sets it.
                SceneChange to = solved_.change;
                to.scene = wrongScene_;
                e.changeScene(to);
                e.setFlag(solved_.flag);
            } else if (stage_ == Stage::Open) {
                exit_.apply(e);
            } else {
                if (setsFlag_) solved_.apply(e); else e.changeScene(solved_.change);
            }
            finish();
            return;
        }
        draw(e);
    }


private:
    enum class Stage { Open, BeforeSound, Sound, StageDone };
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr const char* kStageReached = "keypad stage";

    static void readRects(In& in, std::vector<Rect>& out, size_t used, size_t stored) {
        out.clear();
        for (size_t i = 0; i < stored; ++i) {
            const Rect r = in.rect();
            if (i < used) out.push_back(r);
        }
    }

    void release(Engine& e, size_t i) {
        if (staysDown_) playKeySound(e);
        isDown_[i] = false;
    }
    // (Game 14's grid keypad: the key sound of a click on a key, and again for key 40, plays only while the
    // main-rendering word is set (see Engine::mainRendering), and never for "NO SOUND"; the keys let up by their timer
    // play nothing. Enter's play is held to the same word.)
    void playKeySound(Engine& e) const {
        if (kind_ == kGridKeypad && e.has(Feature::soundsNeedRendering) && (!e.mainRendering() || pressSound_.name == "NO SOUND")) return;
        if (kind_ == kPiano && form_ != 0 && e.soundPlaying(pressSound_.channel)) return;  // (games 3 to 9's pianos)
        pressSound_.play(e);
    }
    void clearAll(Engine& e) {
        for (size_t i = 0; i < isDown_.size(); ++i) release(e, i);
        entered_.clear();
        pressed_.clear();
    }

    // Whether what was entered contains each wanted value, counting repeats.
    static bool sameSet(std::vector<uint16_t> pool, const std::vector<uint16_t>& wanted) {
        if (pool.size() != wanted.size()) return false;
        for (uint16_t v : wanted) {
            auto it = std::find(pool.begin(), pool.end(), v);
            if (it == pool.end()) return false;
            pool.erase(it);
        }
        return true;
    }

    // ── the order-items form (kOrderItems) ──
    void readOrderItems(In& in) {
        image_ = in.name();
        const uint16_t count = std::min<uint16_t>(in.u16(), 15);
        hasSecond_ = in.u8() != 0;
        staysDown_ = in.u8() != 0;
        readRects(in, down_, count, 15);
        readRects(in, secondUp_, count, 15);
        readRects(in, secondDown_, count, 15);
        readRects(in, dest_, count, 15);
        spots_ = dest_;
        const uint16_t length = in.u16();
        for (size_t i = 0; i < 15; ++i) {
            const uint16_t v = in.u16();
            if (i < length) correct_.push_back(v);
        }
        secondItem_ = in.s16();
        overlays_ = std::min<uint16_t>(in.u16(), 3);
        readRects(in, overlaySource_, 3, 3);
        readRects(in, overlayDest_, 3, 3);
        pressSound_.readNormal(in);
        secondSound_.readNormal(in);
        wrongSound_.readNormal(in);
        solved_.read(in);
        solveSoundSeconds_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        isDown_.assign(dest_.size(), false);
    }
    bool tapOrderItems(Engine& e, int32_t x, int32_t y) {
        if (pendingItem_ >= 0) return true;  // (sub-state 0: the 500 ms after a click)
        if (exitSpot_.contains(x, y)) {
            state = State::Trigger;
            return true;
        }
        for (size_t i = 0; i < spots_.size(); ++i) {
            if (!spots_[i].contains(x, y)) continue;
            const bool withItem = hasSecond_ && e.heldItem() == secondItem_;
            uint8_t& s = itemState_[i];
            bool press = false, changed = false;
            if (!hasSecond_) {
                if (s != 0) return true;
                s = 1;
                press = true;
            } else if (s == 0 && withItem) {
                s = 2;
                changed = true;
            } else if (s == 0) {
                s = 1;
                press = true;
            } else if (s == 2) {
                s = 3;
                press = true;
            } else if (s == 1 && withItem) {
                s = 3;
                changed = true;
            } else {
                return true;
            }
            if (press) {
                entered_.push_back(uint16_t(i + 1));
                if (entered_.size() > correct_.size()) entered_.erase(entered_.begin());
                ++orderPresses_;
                pressSound_.play(e);
            }
            if (changed) secondSound_.play(e);
            pendingItem_ = int(i);
            pendingUntilMs_ = e.totalTimeMs() + 500;
            return true;
        }
        return false;
    }
    bool checkOrderItems(Engine& e, uint32_t now) {
        if (pendingItem_ < 0 || now < pendingUntilMs_) return false;
        uint8_t& s = itemState_[size_t(pendingItem_)];
        if (!staysDown_) {
            if (s == 1) s = 0;
            else if (s == 3) s = 2;
        }
        pendingItem_ = -1;
        if (!correct_.empty() && entered_ == correct_) {
            setsFlag_ = true;
            return true;
        }
        if (staysDown_ && orderPresses_ == correct_.size()) {
            for (uint8_t& t : itemState_) t = t == 3 ? 2 : t == 1 ? 0 : t;
            orderPresses_ = 0;
            entered_.clear();
            wrongSound_.play(e);
        }
        return false;
    }

    // One pass over what has been entered. Returns true when the puzzle is solved.
    bool checkEntry(Engine& e, uint32_t now) {
        if (kind_ == kOrderItems) return checkOrderItems(e, now);
        if (!staysDown_) {
            const bool keypad = isKeypad();
            if (keypad || timedPiano_ ? now < upAtMs_ : e.soundPlaying(pressSound_.channel)) return false;
            if (timedPiano_ && std::find(isDown_.begin(), isDown_.end(), true) != isDown_.end()) e.stopSound(pressSound_.channel);
            std::fill(isDown_.begin(), isDown_.end(), false);
        }
        if (kind_ == kKeypad && stages_ > 1) {
            if (!enterPressed_ || e.soundPlaying(pressSound_.channel)) return false;
            enterPressed_ = false;
            if (inOrder_ ? entered_ == correct_ : sameSet(entered_, correct_)) {
                solveSound_.play(e);
                blinkEndMs_ = now + 400 + uint32_t(solveSoundSeconds_) * 1000;
                blinkToggleMs_ = now + 100;
                symbolShown_ = !stageBlinks_;
                stage_ = Stage::StageDone;
                return false;
            }
            for (const std::vector<uint16_t>& recipe : dangerous_) {
                const bool all = std::all_of(recipe.begin(), recipe.end(), [&](uint16_t key) {
                    return std::find(pressed_.begin(), pressed_.end(), key) != pressed_.end();
                });
                if (all) {
                    deadly_ = true;
                    state = State::Trigger;
                    return false;
                }
            }
            clearAll(e);
            return false;
        }
        bool solved = true;
        if (isKeypad()) {
            // As in the original. Whether the entry is right is judged only while exactly as many
            // keys are in as the answer has (in its order or, where order does not matter, the same
            // keys the same number of times), and the verdict stands until it is judged again: a
            // right entry with a key more is still right. With keys that stay down, once every key
            // is down all come up again.
            if (!correct_.empty() && entered_.size() == correct_.size()) {
                // (Games 3 to 9: in any order, right when each value of the answer is somewhere in the entry.)
                const auto within = [&] {
                    for (uint16_t v : correct_) {
                        if (std::find(entered_.begin(), entered_.end(), v) == entered_.end()) return false;
                    }
                    return true;
                };
                right_ = inOrder_ ? entered_ == correct_ : fifteenSlots_ ? within() : sameSet(entered_, correct_);
            }
            if (fifteenSlots_ && staysDown_) {
                if (!spots_.empty() && entered_.size() >= std::min(correct_.size() + 1, spots_.size())) {
                    std::fill(isDown_.begin(), isDown_.end(), false);
                    entered_.clear();
                }
            } else if (staysDown_ && !spots_.empty() && entered_.size() >= spots_.size()) {
                clearAll(e);
            }
            if (!needsEnter_) {
                if (!right_) return false;
                setsFlag_ = true;
                return true;
            }
            if (!enterPressed_ || (fifteenSlots_ ? now < enterUpMs_ : e.soundPlaying(pressSound_.channel))) return false;
            if (form_ == 5) {
                // (Form 5: Enter stays down and leaves by the solved outcome's scene, right or not; its flag only
                // when right.)
                setsFlag_ = right_;
                return true;
            }
            if (fifteenSlots_) {
                // (Games 3 to 9: Enter checks the entry; not right, every key comes up and the entry is emptied.)
                enterPressed_ = false;
                if (right_) {
                    setsFlag_ = true;
                    return true;
                }
                std::fill(isDown_.begin(), isDown_.end(), false);
                entered_.clear();
                pressed_.clear();
                return false;
            }
            // Enter. What was entered is forgotten whatever follows. A record that names a scene
            // for an entry that is not right leaves without the sound, right or not.
            const bool hadKeys = !entered_.empty();
            const bool elsewhere = wrongScene_ != kNoScene && wrongScene_ != 0;
            if (right_) {
                entered_.clear();
                pressed_.clear();
                skipSound_ = elsewhere;
                setsFlag_ = true;
                return true;
            }
            if (elsewhere && !(hadKeys && staysDown_)) {
                // Not right, and nothing is in or the keys spring back: on to that scene, after the
                // same wait as for a right entry.
                entered_.clear();
                pressed_.clear();
                wrongEntry_ = true;
                skipSound_ = true;
                return true;
            }
            // Otherwise the keys come up and the puzzle waits for another try.
            clearAll(e);
            enterPressed_ = false;
            return false;
        } else if (kind_ != kPiano) {
            // The plain form, as in the original: right when the first presses, as many as the answer
            // has, are the answer in order. While it is not right, once the presses reach a limit
            // every button comes up and the count starts again. The limit is the answer's length and
            // two, three or four more, drawn by chance each time the puzzle starts, and never more
            // than there are buttons. The buttons come up silently.
            solved = entered_.size() >= correct_.size() && std::equal(correct_.begin(), correct_.end(), entered_.begin());
            if (!solved && entered_.size() >= pressLimit_) {
                std::fill(isDown_.begin(), isDown_.end(), false);
                entered_.clear();
                pressed_.clear();
                return false;
            }
            // The outcome's flag is set at once, before the wait and the sound (but see flagWithScene).
            if (solved && !flagWithScene()) e.setFlag(solved_.flag);
        } else {
            // (As in the original, game 13's piano keeps the last keys played, as many as the tune has, in a row
            // that starts as the first key over and over: a tune that begins with that key is played by fewer.)
            if (timedPiano_ && entered_.size() < correct_.size()) entered_.insert(entered_.begin(), correct_.size() - entered_.size(), 0);
            if (entered_.size() < correct_.size()) return false;
            if (entered_.size() > 30) entered_.erase(entered_.begin(), entered_.end() - ptrdiff_t(correct_.size()));
            if (!std::equal(correct_.begin(), correct_.end(), entered_.end() - ptrdiff_t(correct_.size()))) return false;
        }
        if (!solved) return false;
        setsFlag_ = true;
        return true;
    }

    void draw(Engine& e) {
        if (!picture_) return;
        if (kind_ == kOrderItems) {
            for (size_t i = 0; i < itemState_.size() && i < dest_.size(); ++i) {
                const uint8_t s = itemState_[i];
                const Rect* from = s == 1 ? &down_[i] : s == 2 ? &secondUp_[i] : s == 3 ? &secondDown_[i] : nullptr;
                if (from) e.draw({kPuzzleZ, picture_, *from, dest_[i].left, dest_[i].top});
            }
            if (stage_ != Stage::Open) {
                for (size_t i = 0; i < overlays_ && i < overlaySource_.size(); ++i) {
                    e.draw({kPuzzleZ + 1, picture_, overlaySource_[i], overlayDest_[i].left, overlayDest_[i].top});
                }
            }
            return;
        }
        for (size_t i = 0; i < isDown_.size() && i < down_.size(); ++i) {
            if (isDown_[i]) e.draw({kPuzzleZ, picture_, down_[i], dest_[i].left, dest_[i].top});
        }
        if (enterPressed_) e.draw({kPuzzleZ, picture_, enterSource_, enterDest_.left, enterDest_.top});
        if (kind_ == kKeypad && stages_ > 1) {
            if (symbolShown_ && size_t(currentStage_) < recipeSource_.size()) {
                e.draw({kPuzzleZ, picture_, recipeSource_[size_t(currentStage_)], recipeDest_[size_t(currentStage_)].left,
                        recipeDest_[size_t(currentStage_)].top});
            }
            for (size_t i = 0; i <= size_t(currentStage_) && i < mixedSource_.size(); ++i) {
                e.draw({kPuzzleZ, picture_, mixedSource_[i], mixedDest_[i].left, mixedDest_[i].top});
            }
        }
    }

    Kind kind_;
    bool lightsOnly_ = false, digitKeySound_ = false, pianoAreaShapes_ = false;
    std::string image_;
    bool staysDown_ = true, needsEnter_ = false, inOrder_ = true, timedPiano_ = false, fifteenSlots_ = false, smallUnits_ = false;
    int form_ = 0;            // (see form())
    bool shortChange_ = false;        // (game V01: see shortChange())
    uint32_t enterUpMs_ = 0;  // (games 3 to 9) when Enter comes up
    int32_t keyShape_ = 22;
    static constexpr size_t kGridKeysMost = 100;
    bool right_ = false;      // the keypad forms: the last verdict on what was entered
    bool skipSound_ = false;  // leave when the wait is over, without the sound
    std::vector<uint16_t> pressed_;  // keys that spring back: every one pressed since the last Enter
    uint32_t upAtMs_ = 0;            // when a key that springs back comes up
    uint32_t keyShapeBackMs_ = 0;    // (game 11's keypads) the key shape is withheld until then
    bool keyShapeHeld_ = false;
    size_t pressLimit_ = 0;  // the plain form: presses at which a wrong entry is cleared
    Rect enterSource_, enterDest_, exitSpot_;
    std::vector<Rect> down_, dest_, spots_;
    std::vector<uint16_t> correct_, entered_;
    std::vector<std::string> keySounds_, keyCaptions_;
    SoundRef pressSound_, solveSound_;
    Outcome solved_, exit_, danger_;
    uint16_t solveSoundSeconds_ = 0, wrongScene_ = kNoScene;
    uint16_t stages_ = 1;
    int32_t exitShape_ = 9;
    static constexpr size_t kStageTables = 777;  // where the later keypad record's three tables of places begin
    std::vector<Rect> mixedSource_, mixedDest_, recipeSource_, recipeDest_;
    bool stageBlinks_ = false;
    std::vector<std::vector<uint16_t>> stageSequences_, dangerous_;
    std::vector<bool> stageInOrder_;
    std::shared_ptr<const Surface> picture_;
    std::vector<bool> isDown_;
    // (The piano's two pointer areas: the shape over a key lying inside each.)
    struct KeyArea {
        int32_t shape = 0;
        Rect area;
    };
    std::array<KeyArea, 2> keyAreas_{};
    bool keyHeld() const { return std::find(isDown_.begin(), isDown_.end(), true) != isDown_.end(); }
    Stage stage_ = Stage::Open;
    bool enterPressed_ = false, setsFlag_ = false, deadly_ = false, wrongEntry_ = false, symbolShown_ = true;
    uint16_t currentStage_ = 0;
    // (the order-items form)
    bool hasSecond_ = false;
    int16_t secondItem_ = -1;
    uint16_t overlays_ = 0;
    std::vector<Rect> secondUp_, secondDown_, overlaySource_, overlayDest_;
    SoundRef secondSound_, wrongSound_;
    std::vector<uint8_t> itemState_;  // 0 up, 1 down, 2 second state up, 3 second state down
    int pendingItem_ = -1;
    uint32_t pendingUntilMs_ = 0;
    size_t orderPresses_ = 0;
    uint32_t solveSoundAtMs_ = 0, blinkEndMs_ = 0, blinkToggleMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 7's spigots (`spigot`, 3007 bytes); no class pulls
// spigots to turn letter wheels, so it is a class of its own. Each spigot pulled (the pull sound, its picture run a
// frame each 100 ms) counts one more pull, up to 6, shown on its release button; the release button (only after a
// pull: the release sound, 250 ms pressed) turns the spigot's letter by the record's steps for that count, each step
// its frames, each frame the spin sound and the record's delay (x 200 ms), seven letters round; the pulls then go back
// to 0. Solved when every letter is its right one: the solve sound heard out, then the solved outcome. Nothing kept
// between visits; the hand (1) over a spigot or a release button, nothing taken while something moves.
class SpigotPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        spigots_ = std::min<uint16_t>(in.u16(), kMost);
        in.skip(2);  // the letter count: the game turns seven letters whatever it says
        framesPerStep_ = std::max<uint16_t>(in.u16(), 1);
        in.skip(10);
        for (uint16_t& s : steps_) s = in.u16();
        for (Rect& r : pullDest_) r = in.rect();
        for (Rect& r : pullSpot_) r = in.rect();
        for (Rect& r : letterDest_) r = in.rect();
        for (Rect& r : releaseDest_) r = in.rect();
        for (Rect& r : releaseSpot_) r = in.rect();
        pullFrames_ = in.u16();
        for (Strip& s : strips_) {
            s.x = in.s32();
            s.y = in.s32();
            s.w = in.u16();
            s.h = in.u16();
        }
        for (auto& row : releaseSource_) {
            for (Rect& r : row) r = in.rect();
        }
        for (Rect& r : releaseDown_) r = in.rect();
        for (auto& row : letterSource_) {
            for (Rect& r : row) r = in.rect();
        }
        stepDelayMs_ = uint32_t(in.u16()) * 200;
        for (uint16_t& c : correct_) c = in.u16();
        releaseSound_.readNormal(in);
        spinSound_.readNormal(in);
        pullSound_.readNormal(in);
        solved_.read(in);
        in.skip(2);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Open ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        return state == State::Run && stage_ == Stage::Open && hit(x, y) >= 0 ? 1 : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Open) return false;
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        const int h = hit(x, y);
        if (h < 0) return false;
        const uint32_t now = e.totalTimeMs();
        active_ = size_t(h % kMost);
        if (h < int(kMost)) {
            pullSound_.play(e);
            frame_ = 0;
            nextMs_ = now + 100;
            stage_ = Stage::Pulling;
        } else {
            releaseSound_.play(e);
            nextMs_ = now + 250;
            stage_ = Stage::Pressed;
        }
        return true;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            letter_.fill(0);
            pulls_.fill(0);
            stepFrame_.fill(0);
            stage_ = Stage::Open;
            leaving_ = false;
            state = State::Run;
        }
        if (state == State::Run) {
            switch (stage_) {
                case Stage::Open: {
                    bool right = spigots_ > 0;
                    for (size_t i = 0; i < spigots_; ++i) right = right && letter_[i] == correct_[i];
                    if (right) {
                        stage_ = Stage::Sound;
                        if (silentName(solveSound_.name)) state = State::Trigger; else solveSound_.play(e);
                    }
                    break;
                }
                case Stage::Pulling:
                    if (now < nextMs_) break;
                    nextMs_ = now + 100;
                    if (++frame_ >= pullFrames_) {
                        pulls_[active_] = std::min<uint16_t>(uint16_t(pulls_[active_] + 1), 6);
                        frame_ = 0;
                        stage_ = Stage::Open;
                    }
                    break;
                case Stage::Pressed:
                    if (now < nextMs_) break;
                    turnsLeft_ = uint32_t(steps_[pulls_[active_]]) * framesPerStep_;
                    stage_ = Stage::Turning;
                    nextMs_ = now;
                    break;
                case Stage::Turning:
                    if (now < nextMs_) break;
                    if (turnsLeft_ == 0) {
                        pulls_[active_] = 0;
                        stage_ = Stage::Open;
                        break;
                    }
                    spinSound_.play(e);
                    nextMs_ = now + stepDelayMs_;
                    --turnsLeft_;
                    if (++stepFrame_[active_] >= framesPerStep_) {
                        stepFrame_[active_] = 0;
                        letter_[active_] = uint16_t((letter_[active_] + 1) % kLetters);
                    }
                    break;
                case Stage::Sound:
                    if (!e.soundPlaying(solveSound_.channel)) state = State::Trigger;
                    break;
            }
        }
        if (state == State::Trigger) {
            for (const SoundRef* s : {&releaseSound_, &spinSound_, &pullSound_}) e.stopSound(s->channel);
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (!picture_) return;
        for (size_t i = 0; i < spigots_; ++i) {
            const size_t letter = size_t(letter_[i]) * framesPerStep_ + stepFrame_[i];
            if (letter < letterSource_[i].size()) e.draw({kPuzzleZ, picture_, letterSource_[i][letter], letterDest_[i].left, letterDest_[i].top});
            if (stage_ == Stage::Pressed && i == active_) {
                e.draw({kPuzzleZ, picture_, releaseDown_[i], releaseDest_[i].left, releaseDest_[i].top});
            } else if (pulls_[i] < releaseSource_[i].size()) {
                e.draw({kPuzzleZ, picture_, releaseSource_[i][pulls_[i]], releaseDest_[i].left, releaseDest_[i].top});
            }
            // (A spigot's picture is drawn while it runs; at rest the scene's own picture shows it.)
            if (stage_ == Stage::Pulling && i == active_) {
                const Strip& s = strips_[i];
                const int32_t left = s.x + int32_t(frame_) * s.w;
                e.draw({kPuzzleZ + 1, picture_, Rect{left, s.y, left + s.w, s.y + s.h}, pullDest_[i].left, pullDest_[i].top});
            }
        }
    }

private:
    enum class Stage { Open, Pulling, Pressed, Turning, Sound };
    static constexpr size_t kMost = 6;
    static constexpr uint16_t kLetters = 7;  // (fixed in the original)
    static constexpr int32_t kPuzzleZ = 100;
    struct Strip {
        int32_t x = 0, y = 0, w = 0, h = 0;
    };
    // What a point is over: a spigot (0 to 5), a release button of a pulled spigot (6 to 11), or nothing (-1).
    int hit(int32_t x, int32_t y) const {
        for (size_t i = 0; i < spigots_; ++i) {
            if (pullSpot_[i].contains(x, y)) return int(i);
        }
        for (size_t i = 0; i < spigots_; ++i) {
            if (pulls_[i] > 0 && releaseSpot_[i].contains(x, y)) return int(kMost + i);
        }
        return -1;
    }

    std::string image_;
    uint16_t spigots_ = 0, framesPerStep_ = 1, pullFrames_ = 0;
    std::array<uint16_t, 7> steps_{};
    std::array<Rect, kMost> pullDest_{}, pullSpot_{}, letterDest_{}, releaseDest_{}, releaseSpot_{}, releaseDown_{};
    std::array<Strip, kMost> strips_{};
    std::array<std::array<Rect, 7>, kMost> releaseSource_{};
    std::array<std::array<Rect, 14>, kMost> letterSource_{};
    uint32_t stepDelayMs_ = 0;
    std::array<uint16_t, kMost> correct_{};
    SoundRef releaseSound_, spinSound_, pullSound_, solveSound_;
    Outcome solved_, exit_;
    Rect exitSpot_;

    std::shared_ptr<const Surface> picture_;
    Stage stage_ = Stage::Open;
    bool leaving_ = false;
    std::array<uint16_t, kMost> letter_{}, pulls_{}, stepFrame_{};
    size_t active_ = 0;
    uint16_t frame_ = 0;
    uint32_t nextMs_ = 0, turnsLeft_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/locks.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

}  // namespace

void detail::addLockPuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"safe-dial", made<SafeDialPuzzle>},
        {"safe-dial/title-strings", made<SafeDialPuzzle, 4>},
        {"safe-dial:ten-positions/title-strings", made<SafeDialPuzzle, 3>},
        {"override-lock", made<OverrideLockPuzzle>},
        {"rotating-lock", made<RotatingLockPuzzle>},
        {"rotating-lock/title-strings", [] { return std::unique_ptr<Record>(&(new RotatingLockPuzzle())->tenIcons()); }},
        {"rotating-lock/map-screen", [] { return std::unique_ptr<Record>(&(new RotatingLockPuzzle())->tenIcons()); }},
        {"rotating-lock/standalone-camera", made<RotatingLockPuzzle, true>},
        {"rotating-lock/interface-panels", made<RotatingLockPuzzle, false, true>},
        {"rotating-lock/character-boot-files", made<RotatingLockPuzzle, false, false, true>},
        {"two-dial", made<TwoDialPuzzle>},
        {"two-dial/index-table", made<TwoDialPuzzle, 6>},
        {"two-dial:solved-flag/index-table", made<TwoDialPuzzle, 9>},
        {"safe-dial/character-boot-files", made<MultiDialSafePuzzle>},
        {"override-lock/flat-archive", made<LeverOverrideLock>},
        {"lever", made<LeverPuzzle>},
        {"ordering", made<OrderingPuzzle, OrderingPuzzle::kOrdering>},
        {"ordering/title-strings", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kOrdering))->fifteenSlots()); }},
        {"ordering/map-screen", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kOrdering))->fifteenSlots()); }},
        {"ordering/loose-files", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kOrdering))->shortChange()); }},
        {"ordering:piano", made<OrderingPuzzle, OrderingPuzzle::kPiano>},
        {"ordering:piano/phone-camera", made<OrderingPuzzle, OrderingPuzzle::kPiano, true>},
        {"ordering:keypad", made<OrderingPuzzle, OrderingPuzzle::kKeypad>},
        {"ordering:keypad/raycast-maze", made<OrderingPuzzle, OrderingPuzzle::kStagedKeypad>},
        {"ordering:grid-keypad", made<OrderingPuzzle, OrderingPuzzle::kGridKeypad>},
        {"ordering:keypad/title-strings", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kKeypad))->form(5)); }},
        {"ordering:keypad/index-table", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kKeypad))->form(7)); }},
        {"ordering:grid-keypad/index-table", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kGridKeypad))->form(7)); }},
        {"ordering:piano/title-strings", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kPiano))->form(3)); }},
        {"ordering:piano/index-table", [] { return std::unique_ptr<Record>(&(new OrderingPuzzle(OrderingPuzzle::kPiano))->form(8)); }},
        {"ordering:order-items", made<OrderingPuzzle, OrderingPuzzle::kOrderItems>},
        {"spigot", made<SpigotPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/locks.inc"
#endif
