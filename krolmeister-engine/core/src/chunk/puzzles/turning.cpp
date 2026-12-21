// Part of the Krolmeister Project (2019-2026).

// The turning puzzles: pieces each showing one of several faces, a click turning a piece and the pieces it lists on
// by one face, solved when every piece shows its face of an answer. Two record layouts: the earlier (`turning`, and
// `turning/raycast-maze` with a flag and the way out's pointer) and the later (`turning/phone-camera`,
// `turning/standalone-camera`, `turning/interface-panels`).

#include "puzzle.h"
#include "../records/records_internal.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <sstream>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

// Spindles that each show one of several faces. Tapping one turns it, and up to four spindles linked to it, to the
// next face, with in-between pictures; no click is taken while a turn is under way, and no spindle while the turn
// sound plays.
// Solved when every spindle shows its required face: the solved sound, the show if the record asks for one, then
// the solved outcome.
class TurningPuzzle : public Puzzle {
public:
    // flagAndExitPointer: the form that adds a flag, set as each turn is taken, and the pointer shape for the way
    // out (`turning/raycast-maze`); its in-between pictures take half the time (see animate).
    explicit TurningPuzzle(bool flagAndExitPointer = false) : flagAndExitPointer_(flagAndExitPointer) {}
    int32_t exitShape() const override { return exitShape_; }
    void readWith(In& in, Engine& e) override {
        hotspotHand_ = e.has(Feature::turningHotspotHand);
        read(in);
    }
    // (As the original does for this puzzle: the blue hand over a piece that turns. Games 3 to 9:
    // the hotspot hand, 1. The pointers stay while a piece turns and once solved, through the solved sound and
    // the show, though no click is taken then.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run && state != State::Trigger) return -1;
        if (anyContains(spots_, x, y)) return hotspotHand_ ? 1 : 18;
        return -1;
    }
    Rect exitArea() const override { return state == State::Run || state == State::Trigger ? exitSpot_ : Rect{}; }
    void read(In& in) override {
        image_ = in.name();
        const uint16_t count = std::min<uint16_t>(in.u16(), kMost);
        faces_ = in.u16();
        framesPerTurn_ = std::max<uint16_t>(in.u16(), 1);
        std::array<uint16_t, kMost> words{};
        for (uint16_t& w : words) w = in.u16();
        start_.assign(words.begin(), words.begin() + count);
        std::array<Rect, kMost> rects{};
        for (Rect& r : rects) r = in.rect();
        dest_.assign(rects.begin(), rects.begin() + count);
        for (Rect& r : rects) r = in.rect();
        spots_.assign(rects.begin(), rects.begin() + count);
        separateRows_ = in.u8() != 0;
        sourceX_ = in.s32();
        sourceY_ = in.s32();
        stepX_ = in.s16();
        stepY_ = in.s16();
        links_.resize(count);
        for (size_t i = 0; i < kMost; ++i) {
            for (int j = 0; j < 4; ++j) {
                const uint16_t link = in.u16();
                if (link != 0 && i < count) links_[i].push_back(link);  // numbered from 1; a zero is no link
            }
        }
        turnSeconds_ = in.u16();
        solveAnimates_ = in.u8() != 0;
        solveRepeats_ = in.u16();
        turnSound_.readNormal(in);
        if (flagAndExitPointer_) {
            worked_.label = in.s16();
            worked_.value = in.u8();
        }
        for (uint16_t& w : words) w = in.u16();
        correct_.assign(words.begin(), words.begin() + count);
        solved_.read(in);
        solveSoundSeconds_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        if (flagAndExitPointer_) exitShape_ = in.s16();
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // No click at all, the way out's included, while a piece is turning.
        if (turning_ != -1) return exitSpot_.contains(x, y) || anyContains(spots_, x, y);
        if (exitSpot_.contains(x, y)) {
            state = State::Trigger;  // leaving unsolved
            return true;
        }
        for (size_t i = 0; i < spots_.size(); ++i) {
            if (!spots_[i].contains(x, y)) continue;
            // A tap is ignored for as long as the previous turn's sound keeps playing.
            if (e.soundPlaying(turnSound_.channel)) return true;
            // (The form with a flag: the record's flag is set as each turn is taken, every time.)
            if (worked_.label != kNoFlag) e.setFlag(worked_);
            turnSound_.play(e);
            turning_ = int(i);
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            order_ = start_;
            shownFace_ = order_;
            shownFrame_.assign(order_.size(), 0);
            showing_ = false;
            showRests_ = 0;
            e.setHeldItem(-1);
            state = State::Run;
        }
        animate(e, now);
        if (state == State::Run) {
            if (turning_ == -1 && order_ == correct_) {
                // As in the original: once every spindle shows its right face, the solved sound is played and heard
                // out (the turn sound may still be playing); then the spindles' show, if the record asks for one; then
                // the solved outcome, the turn sound cut.
                state = State::Trigger;
                solveSound_.play(e);
                stage_ = Stage::Sound;
            }
        } else if (state == State::Trigger) {
            switch (stage_) {
                case Stage::Sound:
                    if (e.soundPlaying(solveSound_.channel)) break;
                    e.stopSound(solveSound_.channel);
                    if (solveAnimates_) {
                        // (The show starts once the turn sound is over.)
                        if (e.soundPlaying(turnSound_.channel)) break;
                        startShowTurn(e);
                        stage_ = Stage::Animation;
                        break;
                    }
                    solved_.apply(e);
                    finishUp(e);
                    return;
                case Stage::Animation:
                    break;  // animate() runs the show and sets Done when it is over
                case Stage::Done:
                    solved_.apply(e);
                    finishUp(e);
                    return;
                case Stage::Unsolved:
                    exit_.apply(e);
                    finishUp(e);
                    return;
            }
        }
        for (size_t i = 0; i < dest_.size(); ++i) drawSpindle(e, i);
    }

private:
    enum class Stage { Unsolved, Sound, Animation, Done };
    static constexpr uint16_t kMost = 16;
    static constexpr int32_t kPuzzleZ = 100;

    void finishUp(Engine& e) {
        e.stopSound(turnSound_.channel);
        e.stopSound(solveSound_.channel);
        finish();
    }

    void show(size_t i, uint32_t face, uint32_t frame) {
        shownFace_[i] = uint16_t(face);
        shownFrame_[i] = uint16_t(frame);
    }

    // Whether spindle i takes part in the turn under way: the one clicked and those it lists, or, in the show, all.
    bool moving(size_t i) const {
        if (showing_) return true;
        if (turning_ < 0) return false;
        if (i == size_t(turning_)) return true;
        for (uint16_t link : links_[size_t(turning_)]) {
            if (link >= 1 && size_t(link - 1) == i) return true;
        }
        return false;
    }

    // A turn of the show: every spindle at once, the turn sound with it.
    void startShowTurn(Engine& e) {
        showing_ = true;
        turning_ = 0;
        frame_ = 0;
        nextMs_ = 0;
        turnSound_.play(e);
    }

    // The in-between pictures of a turn, and the show put on when solved. Each in-between picture shows for the
    // record's seconds over the count of in-between pictures, the first at once; the last is the next face, shown as
    // the turn ends. The show turns every spindle as one turn, rests eight in-between-picture times after each, and
    // is over, as a turn ends, once the first spindle shows its last face and the rests taken reach the record's
    // repeats times (faces less one), less one. (The form with a flag gives an in-between picture half that time;
    // its show's rests are as long as the other form's.)
    void animate(Engine& e, uint32_t now) {
        const uint32_t frameMs = uint32_t(turnSeconds_) * (flagAndExitPointer_ ? 500 : 1000) / framesPerTurn_;
        if (showing_ && turning_ == -1) {
            if (now < nextMs_) return;
            startShowTurn(e);
        }
        if (turning_ == -1 || now < nextMs_) return;
        nextMs_ = now + frameMs;
        ++frame_;
        for (size_t i = 0; i < order_.size(); ++i) {
            if (!moving(i)) continue;
            uint32_t face = order_[i], frame = frame_;
            if (frame == framesPerTurn_ && face + 1 == faces_) face = frame = 0;
            show(i, face, frame);
        }
        if (frame_ < framesPerTurn_) return;
        for (size_t i = 0; i < order_.size(); ++i) {
            if (moving(i) && ++order_[i] >= faces_) order_[i] = 0;
        }
        turning_ = -1;
        frame_ = 0;
        nextMs_ = 0;
        if (!showing_) return;
        const int64_t rests = int64_t(solveRepeats_) * (int64_t(faces_) - 1) - 1;
        if (!order_.empty() && order_[0] + 1 >= faces_ && int64_t(showRests_) >= rests) {
            showing_ = false;
            stage_ = Stage::Done;
            return;
        }
        ++showRests_;
        nextMs_ = now + uint32_t(turnSeconds_) * 8000 / framesPerTurn_;
    }

    void drawSpindle(Engine& e, size_t i) {
        const Rect& d = dest_[i];
        const int32_t incX = stepX_ == 1 ? d.width() : stepX_;
        const int32_t incY = stepY_ == -2 ? d.height() : stepY_;
        const int32_t x = sourceX_ + incX * int32_t(shownFrame_[i]) + incX * int32_t(framesPerTurn_) * int32_t(shownFace_[i]);
        const int32_t y = sourceY_ + (separateRows_ ? incY * int32_t(i) : 0);
        e.draw({kPuzzleZ, picture_, {x, y, x + d.width(), y + d.height()}, d.left, d.top});
    }

    std::string image_;
    uint16_t faces_ = 1, framesPerTurn_ = 1;
    std::vector<uint16_t> start_, correct_, order_, shownFace_, shownFrame_;
    std::vector<Rect> dest_, spots_;
    bool separateRows_ = false;
    int32_t sourceX_ = 0, sourceY_ = 0, stepX_ = 0, stepY_ = 0;
    std::vector<std::vector<uint16_t>> links_;
    uint16_t turnSeconds_ = 0, solveRepeats_ = 0, solveSoundSeconds_ = 0;
    bool solveAnimates_ = false;
    SoundRef turnSound_, solveSound_;
    Outcome solved_, exit_;
    Rect exitSpot_;
    std::shared_ptr<const Surface> picture_;
    int turning_ = -1;
    uint32_t frame_ = 0, nextMs_ = 0;
    bool showing_ = false;     // the show after solving is under way
    uint32_t showRests_ = 0;   // the show's rests taken
    Stage stage_ = Stage::Unsolved;
    bool flagAndExitPointer_ = false;
    Flag worked_{kNoFlag, 0};
    int32_t exitShape_ = 9;
    bool hotspotHand_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/turning.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Pieces of pipe or the like, each with a number of faces, turned a face on by a click; a click also turns the
// pieces that piece lists, once each. Solved when every piece shows its face of any of up to three answers: the
// solved sound is heard, then the solved outcome follows. A turn is drawn through the piece type's in-between pictures
// over the record's turn time; no click is taken until it is over. The first turn may set a flag.
//
// Game 13's form (`turning/phone-camera`). The layout is game 13's (field by field), and all five of
// the game's records read to the byte. As in the original (game 13): a turn's in-between pictures each show for
// the turn time over one more than their count; only the middle of a piece takes clicks (the record's inset);
// the pointer over a piece is the record's, lit; no click is taken while the turn sound plays; the flag is set at every
// turn; and the solved check looks at the first and the third answers only (a mismatch on the first steps past
// the second). Game 14's original does the same.
class MultiAnswerTurningPuzzle : public Puzzle {
public:
    // timeLimit: game 14's, which may lay a picture that runs through its frames over places on the board (each
    // place starting at the first frame, or at one by chance), and may give a time limit: when it runs out, the
    // record's own sound plays and its own scene follows. (Layout and behavior of game 14: the overlays are drawn,
    // then stepped, at every drawing, the time's being up included; the time is tested only between turns, after
    // the solve; no piece is taken once out of time; each in-between picture of a turn takes a step more than its
    // time.)
    // outcomePerAnswer: game 16's (as in the original): after the first-turn flag, a solved outcome for each
    // answer (a scene and a flag); then the ways out, the kinds and the pieces, each piece with as many answers as
    // there are outcomes; then the picture over the board, the sounds, and the time limit as game 14's.
    explicit MultiAnswerTurningPuzzle(bool timeLimit = false, bool outcomePerAnswer = false) : timeLimit_(timeLimit || outcomePerAnswer), outcomePerAnswer_(outcomePerAnswer) {}
    // (Game 14: the ways out close as the solve or time-up sound starts, so none is offered while the time-up sound
    // plays.)
    Rect exitArea() const override {
        if (closesOnTimeUp() && outOfTime_) return {};
        return state == State::Run && !isSolved_ ? exits_.area() : Rect{};
    }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        image_ = in.name();
        turnMs_ = in.u16();
        shape_ = in.u16();
        inset_ = in.u16();
        firstTurnFlag_.label = in.s16();
        firstTurnFlag_.value = in.u8();
        if (outcomePerAnswer_) {
            outcomes_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Outcome& o : outcomes_) o = readShortOutcome(in);
            if (!outcomes_.empty()) solved_ = outcomes_[0];
        } else {
            solved_ = readShortOutcome(in);
        }
        exits_.read(in);
        types_.resize(in.u16());
        for (Type& t : types_) {
            t.faces = std::max<int>(in.u8(), 1);
            t.framesPerTurn = in.s16();
            t.gap = in.s16();
            t.width = in.s16();
            t.height = in.s16();
            t.left = in.s16();
            t.top = in.s16();
        }
        pieces_.resize(in.u16());
        for (Piece& p : pieces_) {
            const uint16_t count = in.u16();
            for (uint16_t i = 0; i < count; ++i) {
                const uint8_t link = in.u8();
                if (link != 0) p.links.push_back(int(link) - 1);
            }
            p.type = std::min<size_t>(in.u16(), types_.empty() ? 0 : types_.size() - 1);
            p.start = in.u16();
            p.answers.assign(outcomePerAnswer_ ? size_t(std::max<int16_t>(in.s16(), 0)) : 3, 0xffff);
            for (uint16_t& a : p.answers) a = in.u16();
            p.place = in.rect();
            p.hit = Rect{p.place.left + inset_, p.place.top + inset_, p.place.right - inset_, p.place.bottom - inset_};
        }
        if (timeLimit_) {
            overlayImage_ = in.name();
            if (!overlayImage_.empty() && overlayImage_ != "NO_FILE") {
                overlayArt_.resize(in.u16());
                for (Rect& r : overlayArt_) r = in.rect();
                overlayByChance_ = in.u8() != 0;
                overlayFrameMs_ = in.u16();
                overlayPlaces_.resize(in.u16());
                for (Rect& r : overlayPlaces_) r = in.rect();
            } else {
                overlayImage_.clear();
            }
        }
        turnSound_.read(in);
        solveSound_.read(in);
        if (timeLimit_) {
            limitSeconds_ = in.u16();
            if (limitSeconds_ != 0) {
                timedOut_.change.scene = in.u16();
                timedOut_.change.continueSound = true;
                timedOut_.flag.label = in.s16();
                timedOut_.flag.value = in.u8();
                timeOutSound_.read(in);
            }
        }
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        for (const Piece& p : pieces_) {
            if (p.hit.contains(x, y)) return shape_;
        }
        return -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t, int32_t) const override { return true; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        if (closesOnTimeUp() && outOfTime_) return false;  // (game 14: the ways out closed with
                                                   // the time-up sound; see exitArea)
        if (exits_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        for (size_t i = 0; i < pieces_.size(); ++i) {
            if (!pieces_[i].hit.contains(x, y)) continue;
            if (turning_ >= 0) return true;
            if (closesOnTimeUp() && outOfTime_) return false;  // (game 14: no piece is taken once out of time)
            // (As in the original, game 16's too: no click while the turn sound plays, and the record's flag set at
            // every turn.)
            if (turnSound_.playing(e)) return true;
            if (firstTurnFlag_.label != kNoFlag) e.setFlag(firstTurnFlag_);
            turnSound_.play(e);
            turning_ = int(i);
            turnFrame_ = 0;
            nextFrameMs_ = e.totalTimeMs();
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        closesOnTimeUp_ = e.has(Feature::turningClosesOnTimeUp);
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (Piece& p : pieces_) p.face = p.start % faces(p);
            holdStep_ = false;
            turning_ = -1;
            isSolved_ = leaving_ = flagSet_ = soundStarted_ = outOfTime_ = false;
            overlayFrames_.assign(overlayPlaces_.size(), 0);
            if (overlayByChance_ && !overlayArt_.empty()) {
                for (size_t& f : overlayFrames_) f = krol::UniformInt<size_t>(0, overlayArt_.size() - 1)(e.random());
            }
            nextOverlayMs_ = now + overlayFrameMs_;
            deadlineMs_ = now + uint32_t(limitSeconds_) * 1000;
            // (The item in hand is kept: the grate's bolts are turned with the wrench the record waits to be held.)
            state = State::Run;
        }
        if (state == State::Trigger) {
            e.stopSound(turnSound_.channel);
            if (leaving_) {
                exits_.apply(e);
            } else if (outOfTime_) {
                e.changeScene(timedOut_.change);
                e.setFlag(timedOut_.flag);
            } else if (!outcomes_.empty()) {
                outcomes_[size_t(std::max(solvedAnswer_, 0)) % outcomes_.size()].apply(e);
            } else {
                solved_.apply(e);
            }
            finish();
            return;
        }
        if (outOfTime_) {
            if (!timeOutSound_.playing(e)) state = State::Trigger;
            drawAll(e);
            if (closesOnTimeUp()) stepOverlays(now);  // (game 14: the overlays go on while the time's up)
            return;
        }
        // (Game 14: each in-between picture of a turn takes one step more than its time, the turn's run going
        // through a state of its own between pictures.)
        if (closesOnTimeUp() && turning_ >= 0 && holdStep_) {
            holdStep_ = false;
        } else if (turning_ >= 0 && now >= nextFrameMs_) {
            const Type& t = typeOf(pieces_[size_t(turning_)]);
            ++turnFrame_;
            holdStep_ = closesOnTimeUp();
            if (turnFrame_ > t.framesPerTurn) {
                turn(size_t(turning_));
                turning_ = -1;
                turnFrame_ = 0;
            } else {
                // (Game 16, as in the original: each in-between picture shows for the turn time over one more than the
                // in-between pictures of the board's last piece's kind.)
                const Type& timing = outcomePerAnswer_ && !pieces_.empty() ? typeOf(pieces_.back()) : t;
                nextFrameMs_ = now + uint32_t(turnMs_ / uint32_t(std::max(timing.framesPerTurn + 1, 1)));
            }
        }
        if (!isSolved_ && turning_ < 0 && solvedNow()) {
            isSolved_ = true;
            solveSound_.play(e);
            soundStarted_ = true;
        }
        if (isSolved_ && !solveSound_.playing(e)) state = State::Trigger;
        // (Game 14: the time is tested only between turns, after the solve, so a turn is never cut off.)
        if (!isSolved_ && limitSeconds_ != 0 && now > deadlineMs_ && !(closesOnTimeUp() && turning_ >= 0)) {
            outOfTime_ = true;
            turning_ = -1;
            timeOutSound_.play(e);
        }
        // (Game 14: the overlays are drawn, then stepped, at every drawing.)
        if (!closesOnTimeUp()) stepOverlays(now);
        drawAll(e);
        if (closesOnTimeUp()) stepOverlays(now);
    }
    void stepOverlays(uint32_t now) {
        if (!overlayFrames_.empty() && !overlayArt_.empty() && now >= nextOverlayMs_) {
            for (size_t& f : overlayFrames_) f = (f + 1) % overlayArt_.size();
            nextOverlayMs_ = now + overlayFrameMs_;
        }
    }
    bool closesOnTimeUp() const { return closesOnTimeUp_; }
    void drawAll(Engine& e) {
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const bool moving = turning_ >= 0 && (int(i) == turning_ || isLinked(size_t(turning_), i));
            draw(e, pieces_[i], moving ? turnFrame_ : 0);
        }
        if (overlayFrames_.empty() || overlayArt_.empty() || !e.drawing() || !e.resources().has(overlayImage_)) return;
        if (!overlayPicture_) overlayPicture_ = e.resources().image(overlayImage_);
        for (size_t i = 0; i < overlayPlaces_.size(); ++i) {
            e.draw({kPuzzleZ + 2, overlayPicture_, overlayArt_[overlayFrames_[i]], overlayPlaces_[i].left, overlayPlaces_[i].top});
        }
    }

private:
    struct Type {
        int faces = 1;
        int16_t framesPerTurn = 0, gap = 0, width = 0, height = 0, left = 0, top = 0;
    };
    struct Piece {
        std::vector<int> links;
        size_t type = 0;
        uint16_t start = 0;
        std::vector<uint16_t> answers;  // (three in game 14; one for each outcome in game 16)
        Rect place, hit;
        int face = 0;
    };
    bool timeLimit_ = false, outcomePerAnswer_ = false, overlayByChance_ = false, outOfTime_ = false;
    bool holdStep_ = false;  // (game 14) the step between two pictures of a turn
    bool closesOnTimeUp_ = false;
    std::vector<Outcome> outcomes_;  // (game 16: one for each answer)
    int solvedAnswer_ = -1;
    std::string overlayImage_;
    std::vector<Rect> overlayArt_, overlayPlaces_;
    uint16_t overlayFrameMs_ = 0, limitSeconds_ = 0;
    std::vector<size_t> overlayFrames_;
    uint32_t nextOverlayMs_ = 0, deadlineMs_ = 0;
    SceneAndFlag timedOut_;
    SpokenSoundBlock timeOutSound_;
    std::shared_ptr<const Surface> overlayPicture_;
    const Type& typeOf(const Piece& p) const { static const Type none; return p.type < types_.size() ? types_[p.type] : none; }
    int faces(const Piece& p) const { return typeOf(p).faces; }
    bool isLinked(size_t from, size_t to) const {
        const std::vector<int>& l = pieces_[from].links;
        return std::find(l.begin(), l.end(), int(to)) != l.end();
    }
    void turn(size_t i) {
        pieces_[i].face = (pieces_[i].face + 1) % faces(pieces_[i]);
        for (int j : pieces_[i].links) {
            if (j >= 0 && size_t(j) < pieces_.size()) pieces_[size_t(j)].face = (pieces_[size_t(j)].face + 1) % faces(pieces_[size_t(j)]);
        }
    }
    size_t answerCount() const { return pieces_.empty() ? 0 : pieces_[0].answers.size(); }
    bool solvedNow() {
        if (pieces_.empty()) return false;
        for (size_t a = 0; a < answerCount(); a += outcomePerAnswer_ ? 1 : 2) {
            bool all = true;
            for (const Piece& p : pieces_) all = all && a < p.answers.size() && p.answers[a] == p.face;
            if (all) {
                solvedAnswer_ = int(a);
                return true;
            }
        }
        return false;
    }
    void draw(Engine& e, const Piece& p, int frame) {
        const Type& t = typeOf(p);
        const int32_t stride = t.gap + t.width;
        const int32_t step = (t.framesPerTurn + 1) * p.face + frame;
        const Rect source{t.left + stride * step, t.top, t.left + stride * step + t.width, t.top + t.height};
        e.draw({kPuzzleZ, picture_, source, p.place.left, p.place.top});
    }

    std::string image_;
    uint16_t turnMs_ = 0;
    int32_t shape_ = 0;
    int32_t inset_ = 0;
    Flag firstTurnFlag_;
    Outcome solved_;
    ExitZones exits_;
    std::vector<Type> types_;
    std::vector<Piece> pieces_;
    SpokenSoundBlock turnSound_, solveSound_;
    std::shared_ptr<const Surface> picture_;
    int turning_ = -1, turnFrame_ = 0;
    uint32_t nextFrameMs_ = 0;
    bool isSolved_ = false, leaving_ = false, flagSet_ = false, soundStarted_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/turning.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    int nextPiece() const;
#endif
};

// The turning puzzle (type 171), game 17's: tiles named in the record, each a copy of a template's states (each state a
// run of pictures, its turn shown while it leaves that state), with others linked to it, a place, a first state and a
// flag that enables it (65535: always). A click on the first enabled tile under the pointer (by name) while no turn is
// under way plays the click sound and turns it and its linked tiles over the record's time; at the end of a turn (and
// once at the start, with no time given) the turned tiles step to their next states, round past the last, the second
// sound plays, and every answer's flag is written: its value where all (or any one, as the answer says) of its tiles
// show their states and are enabled, else the other. Solving does nothing more; other records answer the flag. The
// record's name for keeping its tiles between visits is empty in game 17, so nothing is kept. The ways out are the
// shared ones.
class TurningFlagsPuzzle : public Puzzle {
public:
    void read(In& in) override {
        in.name();  // (the name it is kept under between visits: empty in game 17)
        shape_ = in.u16();
        seconds_ = readDouble(in);
        image_ = in.name();
        std::map<std::string, std::vector<std::vector<Rect>>> templates;
        const int16_t kinds = in.s16();
        for (int16_t i = 0; i < kinds; ++i) {
            std::vector<std::vector<Rect>>& states = templates[in.name()];
            states.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (std::vector<Rect>& s : states) {
                s.resize(size_t(std::max<int16_t>(in.s16(), 0)));
                for (Rect& r : s) r = rectAsWritten(in);
            }
        }
        const int16_t tiles = in.s16();
        for (int16_t i = 0; i < tiles; ++i) {
            const std::string name = in.name();
            Tile& t = tiles_[name];
            const auto kind = templates.find(in.name());
            if (kind != templates.end()) t.states = kind->second;
            t.linked.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (std::string& l : t.linked) l = in.name();
            t.place = rectAsWritten(in);
            t.first = in.u32();
            t.enable = in.u16();
        }
        clickSound_.read(in);
        turnedSound_.read(in);
        answers_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Answer& a : answers_) {
            const int16_t count = in.s16();
            for (int16_t i = 0; i < count; ++i) {
                const std::string tile = in.name();
                a.states[tile] = in.u32();
            }
            a.all = in.u8() != 0;
            a.flag.label = in.s16();
            a.flag.value = in.u8();
        }
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || !engine_) return -1;
        if (!turning() && hit(*engine_, x, y)) return shape_;
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (!turning()) {
            if (Tile* t = hit(e, x, y)) {
                clickSound_.play(e);
                end_ = clock_ + seconds_;
                t->pending = true;
                for (const std::string& l : t->linked) tiles_[l].pending = true;
                return true;
            }
        }
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            for (auto& [n, t] : tiles_) {
                t.at = t.states.empty() ? 0 : t.first % t.states.size();
                t.pending = false;
            }
            clock_ = end_ = 0;
            lastMs_ = now;
            state = State::Run;
        }
        if (state != State::Run) return;
        // (The puzzles' time goes in fiftieths of a second, as in the original.)
        const uint32_t ticks = (now - lastMs_) / 20;
        lastMs_ += ticks * 20;
        if (ticks > 0) {
            const bool was = end_ > clock_ || (clock_ == end_ && seconds_ == 0);
            clock_ += ticks / 50.0;
            if (was && clock_ >= end_) {
                turnedSound_.play(e);
                for (auto& [n, t] : tiles_) {
                    if (!t.pending) continue;
                    t.pending = false;
                    if (!t.states.empty()) t.at = (t.at + 1) % t.states.size();
                }
                for (const Answer& a : answers_) {
                    bool result = a.all;
                    for (const auto& [n, want] : a.states) {
                        const auto t = tiles_.find(n);
                        const bool match = t != tiles_.end() && t->second.at == want && enabled(e, t->second);
                        result = a.all ? result && match : result || match;
                    }
                    if (a.flag.label != kNoFlag) e.setFlag({a.flag.label, uint8_t(result ? a.flag.value : !a.flag.value)});
                }
            }
        }
        if (!picture_) return;
        for (const auto& [n, t] : tiles_) {
            if (!enabled(e, t) || t.at >= t.states.size() || t.states[t.at].empty()) continue;
            const std::vector<Rect>& frames = t.states[t.at];
            size_t frame = 0;
            if (t.pending && seconds_ > 0) {
                const double p = std::clamp(1 - (end_ - clock_) / seconds_, 0.0, 1.0);
                frame = std::min(frames.size() - 1, size_t(double(frames.size()) * p));
            }
            e.draw({puzzleZ(e), picture_, frames[frame], t.place.left, t.place.top});
        }
    }

private:
    struct Tile {
        std::vector<std::vector<Rect>> states;
        std::vector<std::string> linked;
        Rect place;
        uint32_t first = 0;
        uint16_t enable = 0xFFFF;
        size_t at = 0;
        bool pending = false;
    };
    struct Answer {
        std::map<std::string, uint32_t> states;
        bool all = true;
        Flag flag;
    };
    static bool enabled(const Engine& e, const Tile& t) { return t.enable == 0xFFFF || e.flag(int16_t(t.enable), 1); }
    bool turning() const { return end_ > clock_; }
    Tile* hit(const Engine& e, int32_t x, int32_t y) const {
        for (const auto& [n, t] : tiles_) {
            if (enabled(e, t) && t.place.contains(x, y)) return const_cast<Tile*>(&t);
        }
        return nullptr;
    }
    uint16_t shape_ = 27;
    double seconds_ = 0, clock_ = 0, end_ = 0;
    uint32_t lastMs_ = 0;
    std::string image_;
    std::map<std::string, Tile> tiles_;
    SpokenSoundBlock clickSound_, turnedSound_;
    std::vector<Answer> answers_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_;
    const Engine* engine_ = nullptr;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/turning.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    const Rect* nextClick(const Engine& e) const;
    const Rect* fewestClicks(const Engine& e, const Answer& a) const;
#endif
};

}  // namespace

void detail::addTurningPuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"turning", made<TurningPuzzle>},
        {"turning/raycast-maze", made<TurningPuzzle, true>},
        {"turning/phone-camera", made<MultiAnswerTurningPuzzle>},
        {"turning/standalone-camera", made<MultiAnswerTurningPuzzle, true>},
        {"turning/interface-panels", made<MultiAnswerTurningPuzzle, false, true>},
        {"turning/character-boot-files", made<TurningFlagsPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/turning.inc"
#endif
