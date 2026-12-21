// Part of the Krolmeister Project (2019-2026).

// The build puzzles of games 9 to 13: pieces put in their places (the one-build: `one-build`, `one-build/index-table`,
// and the later layout `one-build/raycast-maze`, `one-build/phone-camera`) and things of several kinds put together in
// one area (the multi-build: `multi-build`, `multi-build/index-table`, and the later layout
// `multi-build/phone-camera`).

#include "puzzle.h"
#include "zones.h"
#include "../../game/leftover.h"
#include "../records/records_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <sstream>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;
constexpr double kNoValue = 9999;  // (a value of the game's table never set, as the engine keeps it)

// (Game 9's one-build and multi-build hovers: while a piece is in hand each hover moves the place it tests to the place
// the hover before took, then takes the pointer's new place. step() gives back, in x and y, the pointer place to test:
// the one before while holding, the present one otherwise. Nothing clears the place kept between one piece in hand and
// the next, only the puzzle's start (reset()); the first hover after it tests the pointer's own place, as the
// multi-build does. The one-build there tests an empty place instead, which only a second click on the very next frame
// after the first take-up could meet.)
struct HeldLag {
    bool set = false;
    int32_t x = 0, y = 0;
    void reset() { set = false; }
    void step(bool holding, int32_t& px, int32_t& py) {
        if (!holding) return;
        const int32_t nx = px, ny = py;
        if (set) {
            px = x;
            py = y;
        }
        x = nx;
        y = ny;
        set = true;
    }
};

// (Game 10: the build puzzles' animation.) Frames cut from one picture in a grid (row by row, `columns` to a row), each
// the size of the record's place, `gap` pixels apart from the corner (x0, y0); drawn plain (the key color too) at the
// place over the puzzle, one a step, the steps 100 ms apart, through the frames `loops` times. Each step first starts
// the sound on its channel if that channel is quiet. Loaded only where the original loads it (the one-build: the place
// has height; both: the name is neither "NO_FILE" nor empty). The original puts the background back under the place
// when it ends; Krolmeister draws the whole view every frame, so it only stops drawing. Game 11's records hold none.
struct BuildAnimation {
    std::string name;
    Rect place;
    int16_t rows = 0, columns = 0, x0 = 0, y0 = 0, gap = 0, loops = 0;
    SoundRef sound;  // the one-build's own; the multi-build plays its put-down sound

    std::shared_ptr<const Surface> picture;
    int16_t frame = 0, loop = 0;
    Rect source;
    bool shown = false;

    bool named() const { return !name.empty() && name != "NO_FILE"; }
    void load(Engine& e) {
        picture.reset();
        frame = loop = 0;
        shown = false;
        if (e.resources().has(name)) picture = e.resources().image(name, false);
    }
    // One step: false once the loops are done (then nothing is drawn).
    bool step(Engine& e, const SoundRef& s) {
        if (s.name != "NO SOUND" && !e.soundPlaying(s.channel)) s.play(e);
        const int32_t cols = std::max<int32_t>(columns, 1);
        if (frame / cols >= rows) {
            frame = 0;
            ++loop;
        }
        if (loop >= loops) {
            loop = 0;
            shown = false;
            return false;
        }
        const int32_t w = place.width(), h = place.height();
        source.left = x0 + (w + gap) * (frame % cols);
        source.top = y0 + (h + gap) * (frame / cols);
        source.right = source.left + w;
        source.bottom = source.top + h;
        ++frame;
        shown = true;
        return true;
    }
    void draw(Engine& e, int32_t z) const {
        if (shown && picture) e.draw({z, picture, source, place.left, place.top});
    }
};

// What the build puzzles share: the puzzle's picture, the pieces cut from it, and the view they are kept in.
class BuildCore : public Puzzle {
protected:
    // A part of the puzzle's picture as a picture of its own (blank where there is no picture).
    std::shared_ptr<const Surface> cut(const Rect& from) const {
        auto out = std::make_shared<Surface>(std::max(from.width(), 1), std::max(from.height(), 1), 0u);
        if (picture_) blit(*out, 0, 0, *picture_, from, out->bounds());
        return out;
    }

    // Moves a rect, keeping its size, so that it lies inside the view.
    static void keepInView(Engine& e, Rect& r) {
        const int32_t w = r.width(), h = r.height(), viewW = e.boot().viewport.width(), viewH = e.boot().viewport.height();
        if (r.top < 0) r.top = 0;
        if (r.top + h > viewH) r.top = viewH - h;
        if (r.left < 0) r.left = 0;
        if (r.left + w > viewW) r.left = viewW - w;
        r.right = r.left + w;
        r.bottom = r.top + h;
    }

    // A piece's pictures, one for each quarter turn.
    using Faces = std::array<std::shared_ptr<const Surface>, 4>;
    // Turns a piece a quarter turn clockwise about its middle: `turn` steps on, `at` takes the size of that turn's
    // picture in `faces`, and is kept in the view.
    static void turnAboutMiddle(Engine& e, Rect& at, uint8_t& turn, const Faces& faces) {
        const int32_t cx = at.left + faces[turn]->width / 2, cy = at.top + faces[turn]->height / 2;
        turn = uint8_t((turn + 1) % 4);
        const Surface& face = *faces[turn];
        at.left = cx - face.width / 2;
        at.top = cy - face.height / 2;
        at.right = at.left + face.width;
        at.bottom = at.top + face.height;
        keepInView(e, at);
    }

    // Puts piece `i` of `pieces` (each with its place `at` and its `layer`) on top of every piece it overlaps.
    template <class Pieces>
    static void raiseOver(Pieces& pieces, int i) {
        auto& p = pieces[size_t(i)];
        for (size_t k = 0; k < pieces.size(); ++k) {
            const auto& o = pieces[k];
            if (int(k) == i || o.at.right <= p.at.left || o.at.left >= p.at.right || o.at.bottom <= p.at.top || o.at.top >= p.at.bottom) continue;
            p.layer = std::max(p.layer, o.layer);
        }
        ++p.layer;
    }
    // The pieces' numbers in drawing order: by layer, bottom first, the order kept among equal layers.
    template <class Pieces>
    static std::vector<size_t> byLayer(const Pieces& pieces) {
        std::vector<size_t> order(pieces.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return pieces[a].layer < pieces[b].layer; });
        return order;
    }

    // Shows a remark's words: the game's text under `key`, or `text` where the key gives none. False (nothing shown)
    // when both are empty.
    static bool say(Engine& e, const std::string& key, const std::string& text) {
        std::string words = key.empty() ? "" : e.text(key);
        if (words.empty()) words = text;
        if (!words.empty()) e.showSpoken(words);
        return !words.empty();
    }

    // Takes the pointer's place in the view into x and y, and keeps it for the next step's clicks; whether the pointer
    // is over the view.
    bool notePointer(Engine& e, int32_t& x, int32_t& y) {
        hadPointer_ = e.pointerInViewport(x, y);
        lastX_ = x;
        lastY_ = y;
        return hadPointer_;
    }
    // A click taken where the pointer was at the step before (when it was over the view then).
    void atLastPointer(int32_t& x, int32_t& y) const {
        if (hadPointer_) {
            x = lastX_;
            y = lastY_;
        }
    }

    std::shared_ptr<const Surface> picture_;
    bool hadPointer_ = false;        // the pointer was over the view at the last step
    int32_t lastX_ = 0, lastY_ = 0;  // and there
};

// Pieces to be put in their places: a jigsaw. A click picks a loose piece up, it
// follows the pointer, and a second click puts it down; put down close enough
// to its place, the right way up, it goes there and stays. A click of the
// right button turns a piece a quarter turn. Solved when every piece that has
// a place is in it.
//
// This emulates what the original of the first game on this engine
// version does, step for step, including where that is odd:
// - Pieces are not dragged with the button held. (Here a press that moves
//   before it is let go is also taken as pick up, carry, put down, so that a
//   finger can drag one: an addition for touch.)
// - While the pick-up or put-down sound's wait lasts (0.3 s) clicks do nothing.
// - A piece counts as over its place when its whole outline lies within the
//   place's outline grown by the record's tolerance, and it is unturned.
// - A piece put down goes on top of every piece it overlaps; of the loose
//   pieces under the pointer the topmost is the one picked up.
// - A right click on a loose piece turns it and also picks it up.
// - A quarter turn is clockwise and keeps the piece's middle where it was.
// - Whether the puzzle is solved is looked at only after a piece has gone into
//   its place, in the wait that follows the put-down sound.
// The record's check button asks for the test; (game 10) its animation, where the record has one, plays first (see
// BuildAnimation).
class OneBuildPuzzle : public BuildCore {
public:
    // noLayerTable: game 9's record (`one-build/index-table`, 3279 bytes): no
    // fixed-layers byte or layer table, pieces of 50 bytes (no picture in hand), no board, allowed area, animation,
    // check spot or not-solved sound; the rules as built, a remark waited 1000 ms, the turning pointer 4.
    explicit OneBuildPuzzle(bool noLayerTable = false) : noLayerTable_(noLayerTable) {}
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    void read(In& in) override {
        image_ = in.name();
        const uint16_t count = in.u16();
        if (count > kMaxPieces) throw Error("a jigsaw has more pieces than its record has room for");
        returnsToStart_ = in.u8() != 0;
        canTurn_ = in.u8() != 0;
        cornerHandle_ = in.u8() != 0;
        handleH_ = in.u16();
        handleW_ = in.u16();
        const bool usesTolerance = in.u8() != 0;
        tolerance_ = in.u16();
        if (!usesTolerance) tolerance_ = 0;
        ordered_ = in.u8() != 0;
        for (uint16_t& o : order_) o = in.u16();
        if (!noLayerTable_) {
            fixedLayers_ = in.u8() != 0;
            for (uint16_t& o : layerOrder_) o = in.u16();
        }
        pieces_.assign(kMaxPieces, Piece());
        for (Piece& p : pieces_) {
            p.source = in.rect();
            if (!noLayerTable_) p.heldSource = in.rect();
            p.home = in.rect();
            p.start = in.rect();
            p.startTurn = in.u8() % 4;
            p.startPlaced = in.u8() != 0;
        }
        pieces_.resize(count);
        if (!noLayerTable_) {
            board_ = in.rect();
            allowed_ = in.rect();
            anim_.name = in.name();
            anim_.place = in.rect();
            checkSpot_ = in.rect();
            for (int16_t* w : {&anim_.rows, &anim_.columns, &anim_.x0, &anim_.y0, &anim_.gap, &anim_.loops}) *w = int16_t(in.u16());
            anim_.sound.readNormal(in);
            notSolvedSound_.readNormal(in);
        }
        turnSound_.readNormal(in);
        pickSound_.readNormal(in);
        dropSound_.readNormal(in);
        for (std::string& name : dropOthers_) name = in.name();
        right_.read(in);
        wrong_.read(in);
        pieceCursor_ = in.u16();
        exitCursor_ = in.u16();
        solved_.read(in);
        solveSound_.readNormal(in);
        solveKey_ = in.name();
        solveText_ = in.name(200);
        exit_.read(in);
        exitSpot_ = in.rect();
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // (Game 11: a piece in hand is put down where the pointer was on the frame before the click.)
        if (held_ >= 0 && e.has(Feature::buildDropsAtLastPointer)) atLastPointer(x, y);
        // (Game 9: the click pass runs before the frame's hover pass, so every click acts on what the frame before's
        // hover found: its command and the pieces under the pointer then.)
        const Over over = noLayerTable_ ? lastOver_ : look(e, x, y);
        if (over == Over::Nothing) return false;
        if (isSolved_ || stage_ != Stage::Idle) return true;  // the click is lost, as in the original
        switch (over) {
            case Over::Exit:
                leaving_ = true;
                state = State::Trigger;
                break;
            case Over::Check:
                checkAsked_ = true;
                break;
            case Over::Handle:
                turn(e, handleUnder_);
                turnSound_.play(e);
                take(handleUnder_);
                break;
            case Over::Loose:
                pickUp(e, looseUnder_);
                break;
            case Over::Holding:
            case Over::HoldingOverHome:
                putDown(e, over == Over::HoldingOverHome);
                break;
            case Over::Nothing:
                break;
        }
        return true;
    }

    bool rightTap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || !canTurn_ || cornerHandle_ || isSolved_ || stage_ != Stage::Idle) return false;
        int piece = held_;
        if (piece < 0) {
            look(e, x, y);
            piece = looseUnder_;
            if (piece < 0) return false;
        }
        turn(e, piece);
        if (held_ < 0) take(piece);
        turnSound_.play(e);
        relayer(piece);
        return true;
    }

    // A press that goes on to move is a drag: the piece under it is picked up at once
    // and put down where the press ends. A press that does not move is left to be a click.
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_ || stage_ != Stage::Idle || held_ >= 0) return false;
        if (look(e, x, y) != Over::Loose) return false;
        pickUp(e, looseUnder_);
        pressX_ = x;
        pressY_ = y;
        carried_ = false;
        return true;
    }
    void moved(Engine&, int32_t x, int32_t y) override {
        if (std::abs(x - pressX_) > kDragSlop || std::abs(y - pressY_) > kDragSlop) carried_ = true;
    }
    void released(Engine&, int32_t, int32_t) override { dropAsked_ = carried_ && held_ >= 0; }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (size_t i = 0; i < pieces_.size(); ++i) {
                Piece& p = pieces_[i];
                p.placed = p.startPlaced;
                p.turn = p.startTurn;
                p.at = p.placed ? p.home : p.start;
                p.layer = 0;
                // A piece with a second picture shows the first while it lies where it started.
                p.showsFace = p.heldSource.empty();
                p.faces[0] = cut(p.heldSource.empty() ? p.source : p.heldSource);
                for (size_t t = 1; t < 4; ++t) p.faces[t] = turnedClockwise(*p.faces[t - 1]);
                if (p.placed && fixedLayers_) relayer(int(i));
            }
            held_ = handleUnder_ = looseUnder_ = -1;
            lag_.reset();
            anim_.picture.reset();
            // (Game 10: loaded only when the place has height and the name is a file's.)
            if (!noLayerTable_ && e.has(Feature::animLoadedByPlace) && anim_.place.bottom != anim_.place.top && anim_.named()) anim_.load(e);
            placedCount_ = 0;
            stage_ = Stage::Idle;
            isSolved_ = leaving_ = checkAsked_ = dropAsked_ = false;
            state = State::Run;
        }
        if (state == State::Trigger) {
            for (const SoundRef* s : {&pickSound_, &dropSound_, &turnSound_, &solveSound_}) e.stopSound(s->channel);
            if (leaving_) exit_.apply(e);
            else if (isSolved_) solved_.apply(e);
            hasHotspot = false;
            finish();
            return;
        }

        // The pointer: a held piece goes with it, and its shape says what a click would do.
        int32_t x = 0, y = 0;
        const bool inView = notePointer(e, x, y);
        const Over over = inView ? look(e, x, y) : Over::Nothing;
        lastOver_ = over;
        hasHotspot = over != Over::Nothing;
        if (hasHotspot) {
            hotspot = Rect{x, y, x + 1, y + 1};
            cursor = over == Over::Exit ? exitCursor_ : over == Over::Check ? uint16_t(kCheckCursor)
                     : over == Over::Handle ? uint16_t(noLayerTable_ ? 4 : kHandleCursor) : pieceCursor_;
        }
        // (Game 11: over a piece's handle the shape 20 is set unlit; every other shape lit.)
        cursorUnlit = hasHotspot && over == Over::Handle && e.has(Feature::buildHandleShapeUnlit);

        switch (stage_) {
            case Stage::Idle:
                if (dropAsked_) {
                    dropAsked_ = false;
                    if (held_ >= 0 && (over == Over::Holding || over == Over::HoldingOverHome)) putDown(e, over == Over::HoldingOverHome);
                } else if (checkAsked_) {
                    checkAsked_ = false;
                    if (anim_.picture) {
                        // (Game 10: the animation first, its first step at once, the next 100 ms after the click.)
                        until_ = now + kAnimStepMs;
                        stage_ = Stage::Animate;
                    } else {
                        checkResult(e, now);
                    }
                }
                break;
            case Stage::Animate:
                if (anim_.step(e, anim_.sound)) {
                    stage_ = Stage::AnimateWait;
                } else {
                    // Done: the sound stopped, then the test.
                    e.stopSound(anim_.sound.channel);
                    stage_ = Stage::Idle;
                    checkResult(e, now);
                }
                break;
            case Stage::AnimateWait:
                if (now < until_) break;
                until_ = now + kAnimStepMs;
                stage_ = Stage::Animate;
                break;
            case Stage::Wait:  // after the pick-up or put-down sound has had its time
                if (now < until_) break;
                e.stopSound(waitChannel_);
                stage_ = Stage::Idle;
                if (putDown_ && wentHome_) {
                    remark(e, right_);
                    if (checkSpot_.empty()) testSolved();
                } else if (putDown_ && !within(lastPutDown_, board_)) {
                    // (Game 9: with no board, every piece put down elsewhere than its place, or out of order, says the
                    // wrong remark.)
                    remark(e, wrong_);
                }
                break;
            case Stage::Remark:
                if (e.soundPlaying(remarkChannel_) && now < until_) break;
                e.stopSound(remarkChannel_);
                if (remarkShown_) e.showCaption("");
                remarkShown_ = false;
                stage_ = Stage::Idle;
                break;
            case Stage::Pause:
                if (now >= until_) stage_ = Stage::Idle;
                break;
            case Stage::Solved:
                if (solveSound_.name == "NO SOUND") {
                    state = State::Trigger;
                    break;
                }
                solveSound_.play(e);
                say(e, solveKey_, solveText_);
                stage_ = Stage::SolvedSound;
                break;
            case Stage::SolvedSound:
                if (!e.soundPlaying(solveSound_.channel)) {
                    e.stopSound(solveSound_.channel);
                    state = State::Trigger;
                }
                break;
        }
        draw(e);
    }

private:
    static constexpr size_t kMaxPieces = 20;
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr uint32_t kWaitMs = 300, kRemarkMs = 2000, kNotSolvedMs = 800, kAnimStepMs = 100;
    static constexpr int32_t kDragSlop = 6;
    static constexpr int kHandleCursor = 20, kCheckCursor = 22;

    enum class Stage { Idle, Wait, Remark, Pause, Solved, SolvedSound, Animate, AnimateWait };
    // What the pointer is over, in the order the original tests for it.
    enum class Over { Nothing, Holding, HoldingOverHome, Handle, Loose, Check, Exit };

    struct Piece {
        Rect source, heldSource, home, start;
        uint8_t startTurn = 0;
        bool startPlaced = false;

        Rect at;
        uint8_t turn = 0;
        bool placed = false, showsFace = true;
        int32_t layer = 0;
        Faces faces;
    };

    // Something said when a piece is put down: one of up to three sounds, each with its own words.
    struct Said {
        SoundRef sound;
        std::array<std::string, 2> others;
        std::array<std::string, 3> keys, texts;

        void read(In& in) {
            sound.readNormal(in);
            for (std::string& name : others) name = in.name();
            for (std::string& key : keys) key = in.name();
            for (std::string& text : texts) text = in.name(200);
        }
    };

    static bool within(const Rect& inner, const Rect& outer) {
        return inner.top >= outer.top && inner.bottom <= outer.bottom && inner.left >= outer.left && inner.right <= outer.right;
    }

    // Of the loose pieces under a point, the one lying on top; -1 if there is none.
    int topLooseAt(int32_t x, int32_t y) const {
        int best = -1;
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            if (p.placed || !p.at.contains(x, y)) continue;
            if (best < 0 || p.layer > pieces_[size_t(best)].layer) best = int(i);
        }
        return best;
    }

    // Works out what the pointer is over. A held piece is first brought to the pointer.
    // (Game 9: the hover first copies the held piece's last place to the one it tests, then takes the new one; so the
    // "in its place" test, and a piece left elsewhere, use the pointer of the hover before.)
    Over look(Engine& e, int32_t x, int32_t y) {
        if (noLayerTable_) lagPointer(held_ >= 0, x, y);
        if (held_ >= 0) {
            Piece& p = pieces_[size_t(held_)];
            const int32_t w = p.at.width(), h = p.at.height();
            p.at = Rect{x - w / 2, y - h / 2, x - w / 2 + w, y - h / 2 + h};
            keepInView(e, p.at);
            if (!allowed_.empty() && !allowed_.contains(x, y)) return Over::Nothing;
            const Rect reach{p.home.left - tolerance_, p.home.top - tolerance_, p.home.right + tolerance_, p.home.bottom + tolerance_};
            return p.turn == 0 && within(p.at, reach) ? Over::HoldingOverHome : Over::Holding;
        }
        handleUnder_ = -1;
        if (canTurn_ && cornerHandle_) {
            for (size_t i = 0; i < pieces_.size(); ++i) {
                const Piece& p = pieces_[i];
                if (x < p.at.left || x > p.at.left + handleW_ || y < p.at.top || y > p.at.top + handleH_) continue;
                if (handleUnder_ < 0 || p.layer > pieces_[size_t(handleUnder_)].layer) handleUnder_ = int(i);
            }
        }
        looseUnder_ = topLooseAt(x, y);
        if (handleUnder_ >= 0) return Over::Handle;
        if (looseUnder_ >= 0) return Over::Loose;
        if (!checkSpot_.empty() && checkSpot_.contains(x, y)) return Over::Check;
        return exitSpot_.contains(x, y) ? Over::Exit : Over::Nothing;
    }

    void take(int piece) {
        held_ = piece;
        pieces_[size_t(piece)].showsFace = true;
    }

    void wait(Engine& e, const SoundRef& sound, bool putDown) {
        waitChannel_ = sound.channel;
        until_ = e.totalTimeMs() + kWaitMs;
        putDown_ = putDown;
        stage_ = Stage::Wait;
    }

    void pickUp(Engine& e, int piece) {
        if (pickSound_.name != "NO SOUND") {
            pickSound_.play(e);
            wait(e, pickSound_, false);
        }
        take(piece);
    }

    void putDown(Engine& e, bool overHome) {
        if (dropSound_.name != "NO SOUND") {
            const int which = oneOfThree(e, dropOthers_);
            e.playSound(which == 0 ? dropSound_.name : dropOthers_[size_t(which - 1)], dropSound_.channel, dropSound_.loops, dropSound_.volume);
            wait(e, dropSound_, true);
        }
        const int piece = held_;
        Piece& p = pieces_[size_t(piece)];
        held_ = -1;
        wentHome_ = false;
        if (overHome && (!ordered_ || order_[placedCount_ % kMaxPieces] == piece + 1)) {
            p.at = p.home;
            p.placed = true;
            wentHome_ = true;
            ++placedCount_;
        } else if (returnsToStart_) {
            p.at = p.start;
            p.turn = p.startTurn;
            p.showsFace = p.heldSource.empty();
        }
        lastPutDown_ = p.at;
        relayer(piece);
    }

    // The base sound, or one of the two others if chance picks one that is there.
    static int oneOfThree(Engine& e, const std::array<std::string, 2>& others) {
        for (;;) {
            const int n = int(e.random()() % 3);
            if (n == 0 || others[size_t(n - 1)] != "NO SOUND") return n;
        }
    }

    void remark(Engine& e, const Said& said) {
        if (said.sound.name == "NO SOUND") return;
        const int which = oneOfThree(e, said.others);
        e.playSound(which == 0 ? said.sound.name : said.others[size_t(which - 1)], said.sound.channel, said.sound.loops, said.sound.volume);
        remarkShown_ = say(e, said.keys[size_t(which)], said.texts[size_t(which)]);
        remarkChannel_ = said.sound.channel;
        until_ = e.totalTimeMs() + (noLayerTable_ ? 1000 : kRemarkMs);
        stage_ = Stage::Remark;
    }

    void turn(Engine& e, int piece) {
        Piece& p = pieces_[size_t(piece)];
        turnAboutMiddle(e, p.at, p.turn, p.faces);
    }

    // Puts a piece on top of whatever it overlaps (or where the record's list says, if it has one).
    void relayer(int piece) {
        Piece& p = pieces_[size_t(piece)];
        if (fixedLayers_) {
            for (size_t i = 0; i < pieces_.size(); ++i) {
                if (layerOrder_[i] == piece + 1) p.layer = int32_t(i);
            }
            return;
        }
        raiseOver(pieces_, piece);
    }

    void testSolved() {
        for (const Piece& p : pieces_) {
            if (!p.placed && !(p.home.top == 0 && p.home.bottom == 0)) return;
        }
        isSolved_ = true;
        stage_ = Stage::Solved;
    }

    // The check button's test: solved, or the not-solved sound and a pause.
    void checkResult(Engine& e, uint32_t now) {
        testSolved();
        if (isSolved_) return;
        notSolvedSound_.play(e);
        until_ = now + kNotSolvedMs;
        stage_ = Stage::Pause;
    }

    void draw(Engine& e) {
        const std::vector<size_t> order = byLayer(pieces_);
        int32_t z = kPuzzleZ;
        auto put = [&](const Piece& p) {
            if (p.showsFace) {
                e.draw({z++, p.faces[p.turn], p.faces[p.turn]->bounds(), p.at.left, p.at.top});
            } else if (picture_) {
                e.draw({z++, picture_, p.source, p.at.left, p.at.top});
            }
        };
        for (size_t i : order) {
            if (int(i) != held_) put(pieces_[i]);
        }
        if (held_ >= 0) put(pieces_[size_t(held_)]);
        anim_.draw(e, z);  // (game 10: over the piece in hand)
    }

    bool noLayerTable_ = false;
    std::string image_;
    bool returnsToStart_ = false, canTurn_ = false, cornerHandle_ = false, ordered_ = false, fixedLayers_ = false;
    uint16_t handleH_ = 0, handleW_ = 0, tolerance_ = 0;
    std::array<uint16_t, kMaxPieces> order_{}, layerOrder_{};
    std::vector<Piece> pieces_;
    Rect board_, allowed_, checkSpot_, exitSpot_;
    BuildAnimation anim_;
    SoundRef notSolvedSound_, turnSound_, pickSound_, dropSound_, solveSound_;
    std::array<std::string, 2> dropOthers_;
    Said right_, wrong_;
    uint16_t pieceCursor_ = 0, exitCursor_ = 0;
    Outcome solved_, exit_;
    std::string solveKey_, solveText_;

    Stage stage_ = Stage::Idle;
    int held_ = -1, handleUnder_ = -1, looseUnder_ = -1;
    Over lastOver_ = Over::Nothing;   // what the last step's hover found (game 9's clicks act on it)
    HeldLag lag_;                     // (game 9) the held piece's place one hover behind
    void lagPointer(bool holding, int32_t& x, int32_t& y) { lag_.step(holding, x, y); }
    size_t placedCount_ = 0;
    bool isSolved_ = false, leaving_ = false, checkAsked_ = false;
    bool putDown_ = false, wentHome_ = false, remarkShown_ = false;
    bool carried_ = false, dropAsked_ = false;
    int32_t pressX_ = 0, pressY_ = 0;
    Rect lastPutDown_;
    int waitChannel_ = 0, remarkChannel_ = 0;
    uint32_t until_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/build.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Things of several kinds to be put into one area: plants to arrange in a
// planter, ingredients to put in a bowl. A click picks a thing up, it follows
// the pointer, and a second click puts it down. Inside the area it stays;
// anywhere else it goes back to where it rests. Some kinds are sources that
// hand out a new thing every time. The record says how many of each kind are
// wanted and which must be left out; the result is judged when enough things
// are in the area, or when the player clicks a "finish" area.
//
// This emulates what the original of the first game on this engine
// version does, step for step, including where that is odd:
// - A thing fits when the pointer, by half the thing's size each way, lies
//   strictly inside the area; and, if the record forbids overlapping, when it
//   does not overlap another thing in the area by 3 pixels or more each way.
// - Where the record has a picture of close-ups, the first click on a thing
//   shows its close-up and a click on that picks the thing up.
// - "Enough things" counts every thing ever taken from a source, whether or
//   not it ended up in the area.
// - The flags of both outcomes are set when the result is judged, not when the
//   puzzle is left: the exit's flag says whether there was enough to judge,
//   the solved flag whether it was right.
// (Game 10) Where the record has an animation it plays after each thing put down in the area, with the put-down sound
// as its sound, the result judged before and again after it (see BuildAnimation). Every judging keeps the things, their
// kinds' counts and how many there are in one game-wide slot (in the saved game); a record whose keep byte is set takes
// them back at its start when the slot was last started in this scene (the first thing of each kind then put back where
// it rests), and any other start names this scene in the slot and starts afresh, leaving what the slot holds. The maze
// chase's start names its own scene there too (see MazeChasePuzzle). Game 11's records hold no animation and no keep
// byte set.
class MultiBuildPuzzle : public BuildCore {
public:
    // noKeepByte: game 9's record (`multi-build/index-table`, 1952 bytes):
    // no keep byte, no animation, kinds of 67 bytes (no close-up place), no wrong sound or its words; the rules as
    // built, the turning pointer 4.
    explicit MultiBuildPuzzle(bool noKeepByte = false) : noKeepByte_(noKeepByte) {}
    void read(In& in) override {
        image_ = in.name();
        closeUpImage_ = in.name();
        if (!noKeepByte_) keeps_ = in.u8() != 0;  // whether things are kept between visits (game 10)
        const uint16_t kinds = in.u16();
        if (kinds > kMaxKinds) throw Error("an arranging puzzle has more kinds of thing than its record has room for");
        needed_ = in.u16();
        finishesItself_ = in.u8() != 0;
        canTurn_ = in.u8() != 0;
        cornerHandle_ = in.u8() != 0;
        handleH_ = in.u16();
        handleW_ = in.u16();
        target_ = in.rect();
        mode_ = in.u8();
        noOverlap_ = in.u8() != 0;
        if (!noKeepByte_) {
            // The animation: its picture, place and frames (rows, columns, gap, loops; game 10's from (1, 1)).
            anim_.name = in.name();
            anim_.place = in.rect();
            for (int16_t* w : {&anim_.rows, &anim_.columns, &anim_.gap, &anim_.loops}) *w = int16_t(in.u16());
            anim_.x0 = anim_.y0 = 1;
        }
        kinds_.assign(kMaxKinds, Kind());
        for (Kind& k : kinds_) {
            k.source = in.rect();
            k.rest = in.rect();
            k.heldSource = in.rect();
            k.closeUpSource = in.rect();
            if (!noKeepByte_) k.closeUpPlace = in.rect();
            k.isSource = in.u8() != 0;
            k.wanted = in.u8();
            k.unwanted = in.u8() != 0;
        }
        kinds_.resize(kinds);
        turnSound_.readNormal(in);
        pickSound_.readNormal(in);
        dropSound_.readNormal(in);
        if (!noKeepByte_) {
            wrongSound_.readNormal(in);
            wrongKey_ = in.name();
            wrongText_ = in.name(200);
        }
        thingCursor_ = in.u16();
        for (uint16_t& c : finishCursor_) c = in.u16();
        solved_.read(in);
        solveSound_.readNormal(in);
        solveKey_ = in.name();
        solveText_ = in.name(200);
        exit_.read(in);
        for (Rect& r : finishSpot_) r = in.rect();
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // (Game 11: a piece in hand is put down where the pointer was on the frame before the click.)
        if (held_ >= 0 && e.has(Feature::buildDropsAtLastPointer)) atLastPointer(x, y);
        // (Game 9: every click acts on what the frame before's hover found.)
        const Over over = noKeepByte_ ? lastOver_ : look(e, x, y);
        if (over == Over::Nothing) return false;
        if (isSolved_ || stage_ != Stage::Idle) return true;  // the click is lost, as in the original
        switch (over) {
            case Over::FinishA:
            case Over::FinishB:
                judge(e, true);
                leaving_ = !isSolved_;
                state = State::Trigger;
                break;
            case Over::Handle:
                turn(e, handleUnder_);
                play(e, turnSound_, kTurnMs);
                held_ = handleUnder_;
                break;
            case Over::Loose:
                pickUp(e);
                break;
            case Over::Holding:
                putDown(e);
                break;
            case Over::Nothing:
                break;
        }
        return true;
    }

    bool rightTap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || !canTurn_ || cornerHandle_ || isSolved_ || stage_ != Stage::Idle || showingCloseUp_) return false;
        int thing = held_;
        if (thing < 0) {
            look(e, x, y);
            thing = looseUnder_;
            if (thing < 0) return false;
            held_ = thing;
            leaveArea(thing);
        }
        turn(e, thing);
        play(e, turnSound_, kTurnMs);
        relayer(thing);
        return true;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            closeUps_.reset();
            if (!closeUpImage_.empty() && closeUpImage_ != "NO_FILE" && e.resources().has(closeUpImage_)) {
                closeUps_ = e.resources().image(closeUpImage_);
            }
            things_.clear();
            const bool keepsSlot = !noKeepByte_ && e.has(Feature::thingsFormTen);
            const std::string here = std::to_string(e.currentScene().scene);
            const bool restore = keepsSlot && keeps_ && e.keptTextOf(kSlotScene) == here && takeBack(e);
            if (keepsSlot && !restore) e.keptText(kSlotScene) = here;
            for (size_t k = 0; k < kinds_.size(); ++k) {
                Kind& kind = kinds_[k];
                kind.faces[0] = cut(kind.heldSource.empty() ? kind.source : kind.heldSource);
                for (size_t t = 1; t < 4; ++t) kind.faces[t] = turnedClockwise(*kind.faces[t - 1]);
                if (!restore) kind.inArea = 0;
                const Thing first{uint8_t(k), 0, false, kind.rest, 0};
                if (restore) things_[k] = first;
                else things_.push_back(first);
            }
            anim_.picture.reset();
            if (keepsSlot && anim_.named()) anim_.load(e);
            held_ = handleUnder_ = looseUnder_ = -1;
            lag_.reset();
            stage_ = Stage::Idle;
            isSolved_ = leaving_ = showingCloseUp_ = fits_ = false;
            state = State::Run;
        }
        if (state == State::Trigger) {
            for (const SoundRef* s : {&pickSound_, &dropSound_, &wrongSound_, &turnSound_, &solveSound_}) e.stopSound(s->channel);
            // Only the scene changes here: the flags were set when the result was judged.
            if (leaving_) e.changeScene(exit_.change);
            else if (isSolved_) e.changeScene(solved_.change);
            hasHotspot = false;
            finish();
            return;
        }

        int32_t x = 0, y = 0;
        const bool inView = notePointer(e, x, y);
        const Over over = inView ? look(e, x, y) : Over::Nothing;
        lastOver_ = over;
        hasHotspot = over != Over::Nothing;
        if (hasHotspot) {
            hotspot = Rect{x, y, x + 1, y + 1};
            // (Game 9: the turning pointer 4 over a handle; with a thing in hand the record's pointer, no fit test.)
            cursor = over == Over::FinishA ? finishCursor_[0] : over == Over::FinishB ? finishCursor_[1]
                     : over == Over::Handle ? uint16_t(noKeepByte_ ? 4 : kHandleCursor)
                     : over == Over::Loose || fits_ || noKeepByte_ ? thingCursor_ : uint16_t(kNoFitCursor);
        }
        // (Game 11: over a thing's handle the shape 20 is set unlit; every other shape lit.)
        cursorUnlit = hasHotspot && over == Over::Handle && e.has(Feature::buildHandleShapeUnlit);

        switch (stage_) {
            case Stage::Idle:
                if (things_.size() >= kMaxThings) state = State::Trigger;  // the original gives up at this many
                break;
            case Stage::Wait:
                if (now < until_) break;
                stage_ = isSolved_ ? Stage::Solved : Stage::Idle;
                break;
            case Stage::Animate:
                if (anim_.step(e, dropSound_)) {
                    stage_ = Stage::AnimateWait;
                    break;
                }
                // (Game 10: done, the result judged again; the sound left to end.)
                judge(e, false);
                stage_ = isSolved_ ? Stage::Solved : Stage::Idle;
                break;
            case Stage::AnimateWait:
                if (now < until_) break;
                until_ = now + kAnimStepMs;
                stage_ = Stage::Animate;
                break;
            case Stage::Solved:
                if (solveSound_.name == "NO SOUND") {
                    state = State::Trigger;
                    break;
                }
                solveSound_.play(e);
                say(e, solveKey_, solveText_);
                stage_ = Stage::SolvedSound;
                break;
            case Stage::SolvedSound:
                if (!e.soundPlaying(solveSound_.channel)) {
                    e.stopSound(solveSound_.channel);
                    state = State::Trigger;
                }
                break;
        }
        draw(e);
    }

private:
    static constexpr size_t kMaxKinds = 20, kMaxThings = 80;
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr uint32_t kPickMs = 300, kTurnMs = 350, kWrongMs = 200, kAnimStepMs = 100;
    static constexpr int kHandleCursor = 20, kNoFitCursor = 22;
    static constexpr int32_t kOverlapSlack = 3;
    // (Game 10) The game-wide slot: the scene it was last started in, and what it keeps (kept with the saved game).
    static constexpr const char* kSlotScene = "multi-build slot scene";
    static constexpr const char* kSlot = "multi-build slot";

    enum class Stage { Idle, Wait, Solved, SolvedSound, Animate, AnimateWait };
    enum class Over { Nothing, Holding, Handle, Loose, FinishA, FinishB };

    struct Kind {
        Rect source, rest, heldSource, closeUpSource, closeUpPlace;
        bool isSource = false, unwanted = false;
        uint8_t wanted = 0;

        Faces faces;
        int inArea = 0;  // how many of this kind are in the area
    };
    struct Thing {
        uint8_t kind = 0, turn = 0;
        bool inArea = false;
        Rect at;
        int32_t layer = 0;
    };

    // Whether a thing can be picked up: one from a source cannot once it is in the area.
    bool pickable(const Thing& t) const { return !(t.inArea && kinds_[t.kind].isSource); }

    int topLooseAt(int32_t x, int32_t y) const {
        int best = -1;
        for (size_t i = 0; i < things_.size(); ++i) {
            const Thing& t = things_[i];
            if (showingCloseUp_ && int(i) != held_) continue;
            if (!pickable(t) || !t.at.contains(x, y)) continue;
            if (best < 0 || t.layer > things_[size_t(best)].layer) best = int(i);
        }
        return best;
    }

    // Works out what the pointer is over. A held thing is first brought to the pointer.
    // (Game 9: the fit test and a thing left elsewhere use the pointer of the hover before; see HeldLag.)
    Over look(Engine& e, int32_t x, int32_t y) {
        if (noKeepByte_) lag_.step(held_ >= 0 && !showingCloseUp_, x, y);
        if (held_ >= 0 && !showingCloseUp_) {
            Thing& t = things_[size_t(held_)];
            const int32_t w = t.at.width(), h = t.at.height();
            t.at = Rect{x - w / 2, y - h / 2, x - w / 2 + w, y - h / 2 + h};
            keepInView(e, t.at);
            // The original measures with the stored size, which is one less than the size in pixels.
            const int32_t halfW = (w - 1) / 2, halfH = (h - 1) / 2;
            fits_ = y - halfH > target_.top && y + halfH < target_.bottom - 1 && x - halfW > target_.left && x + halfW < target_.right - 1;
            if (!fits_ && mode_ == 1) fits_ = restsOnAnother(x, y, halfW, halfH);
            if (fits_ && mode_ == 0 && noOverlap_) fits_ = !overlapsOneInArea(t);
            return Over::Holding;
        }
        handleUnder_ = -1;
        if (canTurn_ && cornerHandle_) {
            for (size_t i = 0; i < things_.size(); ++i) {
                const Thing& t = things_[i];
                if (!pickable(t) || x < t.at.left || x > t.at.left + handleW_ || y < t.at.top || y > t.at.top + handleH_) continue;
                if (handleUnder_ < 0 || t.layer > things_[size_t(handleUnder_)].layer) handleUnder_ = int(i);
            }
        }
        looseUnder_ = topLooseAt(x, y);
        if (handleUnder_ >= 0) return Over::Handle;
        if (looseUnder_ >= 0) return Over::Loose;
        if (finishSpot_[0].contains(x, y)) return Over::FinishA;
        if (finishSpot_[1].contains(x, y)) return Over::FinishB;
        return Over::Nothing;
    }

    // Mode 1: a thing may also be set down on top of one that has left its resting place.
    bool restsOnAnother(int32_t x, int32_t y, int32_t halfW, int32_t halfH) const {
        for (size_t i = 0; i < things_.size(); ++i) {
            const Thing& o = things_[i];
            const Rect& rest = kinds_[o.kind].rest;
            if (o.at.left == rest.left && o.at.top == rest.top && o.at.right == rest.right && o.at.bottom == rest.bottom) continue;
            if (y + halfH > o.at.top - 4 && y < o.at.top && x - halfW > o.at.left - 20 && x + halfW < o.at.right - 1 + 20) return true;
        }
        return false;
    }

    bool overlapsOneInArea(const Thing& held) const {
        for (size_t i = 0; i < things_.size(); ++i) {
            const Thing& o = things_[i];
            // The original looks the count up by the thing's number, which is its kind's for the first of each kind.
            if (&o == &held || i >= kinds_.size() || kinds_[i].inArea == 0) continue;
            const int32_t right = held.at.right - 1, bottom = held.at.bottom - 1, oRight = o.at.right - 1, oBottom = o.at.bottom - 1;
            const bool across = held.at.left < o.at.left ? right >= o.at.left + kOverlapSlack : held.at.left <= oRight - kOverlapSlack;
            const bool down = held.at.top < o.at.top ? bottom >= o.at.top + kOverlapSlack : held.at.top <= oBottom - kOverlapSlack;
            if (across && down) return true;
        }
        return false;
    }

    void play(Engine& e, const SoundRef& sound, uint32_t ms) {
        if (sound.name == "NO SOUND") return;
        sound.play(e);
        until_ = e.totalTimeMs() + ms;
        stage_ = Stage::Wait;
    }

    // A thing picked up out of the area no longer counts as in it.
    void leaveArea(int thing) {
        Kind& kind = kinds_[things_[size_t(thing)].kind];
        if (kind.inArea > 0 && !kind.isSource) --kind.inArea;
    }

    void pickUp(Engine& e) {
        if (closeUps_ && !showingCloseUp_) {
            // First the close-up: at its own place if the record gives one, else over the thing.
            held_ = looseUnder_;
            Thing& t = things_[size_t(held_)];
            const Kind& kind = kinds_[t.kind];
            if (!kind.closeUpPlace.empty()) {
                t.at = kind.closeUpPlace;
            } else {
                const int32_t cx = (t.at.left + t.at.right) / 2, cy = (t.at.top + t.at.bottom) / 2;
                const int32_t w = kind.closeUpSource.width(), h = kind.closeUpSource.height();
                t.at = Rect{cx - w / 2, cy - h / 2, cx - w / 2 + w, cy - h / 2 + h};
                keepInView(e, t.at);
            }
            showingCloseUp_ = true;
            return;
        }
        if (!showingCloseUp_) held_ = looseUnder_;
        showingCloseUp_ = false;
        Thing& t = things_[size_t(held_)];
        const uint8_t k = t.kind;
        if (kinds_[k].isSource) {
            // Another takes its place where it rested.
            things_.push_back(Thing{k, 0, false, kinds_[k].rest, 0});
            relayer(int(things_.size()) - 1);
        }
        Thing& held = things_[size_t(held_)];
        const Surface& face = *kinds_[k].faces[held.turn];
        held.at = Rect{held.at.left, held.at.top, held.at.left + face.width, held.at.top + face.height};
        leaveArea(held_);
        play(e, pickSound_, kPickMs);
    }

    void putDown(Engine& e) {
        const int thing = held_;
        Thing& t = things_[size_t(thing)];
        Kind& kind = kinds_[t.kind];
        held_ = -1;
        relayer(thing);
        if (fits_) {
            ++kind.inArea;
            t.inArea = mode_ != 2;
            if (dropSound_.name != "NO SOUND") dropSound_.play(e);
            until_ = e.totalTimeMs() + (dropSound_.name != "NO SOUND" ? kPickMs : 0);
            stage_ = Stage::Wait;
            judge(e, false);
            if (anim_.picture) {
                // (Game 10: the animation in place of the sound's wait, its first step at once.)
                until_ = e.totalTimeMs() + kAnimStepMs;
                stage_ = Stage::Animate;
            }
            if (mode_ != 2) return;
        } else if (wrongSound_.name != "NO SOUND") {
            play(e, wrongSound_, kWrongMs);
            say(e, wrongKey_, wrongText_);
        }
        // Back to where its kind rests, the right way up.
        t.inArea = false;
        t.at = kind.rest;
        t.turn = 0;
    }

    // (Game 10) The slot's text: the kinds' counts, then each thing (kind, turn, in the area, place, layer).
    void keepInSlot(Engine& e) const {
        std::ostringstream out;
        out << kinds_.size();
        for (const Kind& k : kinds_) out << ' ' << k.inArea;
        out << ' ' << things_.size();
        for (const Thing& t : things_) {
            out << ' ' << int(t.kind) << ' ' << int(t.turn) << ' ' << (t.inArea ? 1 : 0) << ' ' << t.at.left << ' ' << t.at.top
                << ' ' << t.at.right << ' ' << t.at.bottom << ' ' << t.layer;
        }
        e.keptText(kSlot) = out.str();
    }
    // Takes the slot's things and counts back; false (nothing taken) where the slot is empty or
    // not this record's shape.
    bool takeBack(Engine& e) {
        std::istringstream in(e.keptTextOf(kSlot));
        size_t kinds = 0, count = 0;
        if (!(in >> kinds) || kinds != kinds_.size()) return false;
        std::vector<int> counts(kinds);
        for (int& c : counts) {
            if (!(in >> c)) return false;
        }
        if (!(in >> count) || count < kinds || count > kMaxThings) return false;
        std::vector<Thing> things(count);
        for (Thing& t : things) {
            int kind = 0, turn = 0, inArea = 0;
            if (!(in >> kind >> turn >> inArea >> t.at.left >> t.at.top >> t.at.right >> t.at.bottom >> t.layer)) return false;
            if (kind < 0 || size_t(kind) >= kinds) return false;
            t.kind = uint8_t(kind);
            t.turn = uint8_t(turn % 4);
            t.inArea = inArea != 0;
        }
        for (size_t k = 0; k < kinds; ++k) kinds_[k].inArea = counts[k];
        things_ = std::move(things);
        return true;
    }

    // Judges what is in the area, setting the flags of both outcomes as the original does.
    void judge(Engine& e, bool finishing) {
        // (game 10: every judging fills the slot)
        if (!noKeepByte_ && e.has(Feature::slotFilledAtJudging)) keepInSlot(e);
        int count = int(things_.size()) - int(kinds_.size());
        for (const Kind& k : kinds_) {
            if (k.inArea >= 1 && (!k.isSource || mode_ == 2)) count += k.inArea;
        }
        if (count < int(needed_)) {
            if (exit_.flag.label != kNoFlag) e.setFlag(exit_.flag.label, exit_.flag.value ? 0 : 1);
            return;
        }
        if (exit_.flag.label != kNoFlag) e.setFlag(exit_.flag.label, exit_.flag.value);
        if (solved_.flag.label != kNoFlag) e.setFlag(solved_.flag.label, solved_.flag.value ? 0 : 1);
        for (const Kind& k : kinds_) {
            if (k.inArea >= 1 && k.unwanted) return;
            if (k.wanted > 0 && k.inArea != int(k.wanted)) return;
        }
        if (solved_.flag.label != kNoFlag) e.setFlag(solved_.flag.label, solved_.flag.value);
        // (Game 10: a finishing click marks the puzzle solved only where it finishes itself; otherwise the click goes on
        // to leave by the exit, see buildFinishClickLeaves.)
        if (finishesItself_ || (finishing && !e.has(Feature::buildFinishClickLeaves))) isSolved_ = true;
    }

    void turn(Engine& e, int thing) {
        Thing& t = things_[size_t(thing)];
        turnAboutMiddle(e, t.at, t.turn, kinds_[t.kind].faces);
    }

    // Puts a thing on top of whatever it overlaps.
    void relayer(int thing) { raiseOver(things_, thing); }

    void draw(Engine& e) {
        const std::vector<size_t> order = byLayer(things_);
        int32_t z = kPuzzleZ;
        for (size_t i : order) {
            const Thing& t = things_[i];
            if (int(i) == held_) continue;
            const Kind& kind = kinds_[t.kind];
            if (t.inArea) {
                e.draw({z++, kind.faces[t.turn], kind.faces[t.turn]->bounds(), t.at.left, t.at.top});
            } else if (picture_ && !kind.source.empty()) {
                e.draw({z++, picture_, kind.source, t.at.left, t.at.top});  // as it looks where it rests
            }
        }
        anim_.draw(e, z + 1);  // (game 10: over the thing in hand)
        if (held_ < 0) return;
        const Thing& t = things_[size_t(held_)];
        const Kind& kind = kinds_[t.kind];
        if (showingCloseUp_) {
            if (closeUps_) e.draw({z, closeUps_, kind.closeUpSource, t.at.left, t.at.top});
        } else {
            e.draw({z, kind.faces[t.turn], kind.faces[t.turn]->bounds(), t.at.left, t.at.top});
        }
    }

    bool noKeepByte_ = false, keeps_ = false;
    BuildAnimation anim_;
    std::string image_, closeUpImage_;
    uint16_t needed_ = 0, handleH_ = 0, handleW_ = 0;
    bool finishesItself_ = false, canTurn_ = false, cornerHandle_ = false, noOverlap_ = false;
    uint8_t mode_ = 0;
    Rect target_;
    std::vector<Kind> kinds_;
    SoundRef turnSound_, pickSound_, dropSound_, wrongSound_, solveSound_;
    std::string wrongKey_, wrongText_, solveKey_, solveText_;
    uint16_t thingCursor_ = 0;
    std::array<uint16_t, 2> finishCursor_{};
    Outcome solved_, exit_;
    std::array<Rect, 2> finishSpot_;

    std::shared_ptr<const Surface> closeUps_;
    std::vector<Thing> things_;
    Stage stage_ = Stage::Idle;
    int held_ = -1, handleUnder_ = -1, looseUnder_ = -1;
    Over lastOver_ = Over::Nothing;   // what the last step's hover found (game 9's clicks act on it)
    HeldLag lag_;                     // (game 9) the held thing's place one hover behind
    bool isSolved_ = false, leaving_ = false, showingCloseUp_ = false, fits_ = false;
    uint32_t until_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/build.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Pieces to be put in their places, in the later form of the record, which serves three sorts of puzzle:
// pieces with a home and a place each; pieces that must also be turned the right way; and many small
// pieces strewn about, each to be dropped into its own region, which then vanish and are counted.
//
// As the originals of games 12 and 13 do: a click picks a piece up and a click puts it down; a piece fits a place when
// its whole outline lies within the place's, grown by the tolerance, and it is turned as wanted, and is then put
// square in it; a piece let go within a place that is not its own is, where rightly placed pieces vanish, a wrong
// placement (it vanishes too, and more wrong ones than the record allows end the puzzle as failed); otherwise, in drop
// mode 2, it settles into the place it lies within; let go outside every place, it goes back to its home turned as it
// began where the record says so, and is otherwise left where it is let go; with drop mode zero the fit must be exact;
// a piece whose wanted turn is 10 starts in its place; a rightly placed piece can be taken up again where the record's
// placement is 1, and then no longer counts; the right button turns the piece in hand, or turns the topmost piece
// under the pointer and takes it up; the counter shows right placements, or wrong ones, or pieces left, plain or as a
// share of a hundred. In game 12: where the record describes fewer pieces than it counts,
// each is there the same number of times; and the puzzle is solved once as many pieces are right as the record needs.
// The one record of the earlier form left in the game seen lies in a scene nothing leads to, and is left out.
class OneBuildWithCounter : public BuildCore {
public:
    // Game 13's form (`one-build/phone-camera`) has no way out in its first part but a list of them after its solved
    // outcome, a seventh sound (a close-up's), and a close-up picture, its place and a sound flag for each piece.
    explicit OneBuildWithCounter(bool exitList = false) : exitList_(exitList) {}
    // As the original sets the pointer: with a piece in hand, the record's held pointer, lit, everywhere (the way
    // out does not answer then); otherwise, over the corner of a piece where the record gives one for turning,
    // the turning pointer, not lit, and over the rest of a piece the record's piece pointer, lit (over a rightly
    // placed piece too, where rightly placed pieces stay). Nothing once the puzzle is decided.
    Rect exitArea() const override {
        return state == State::Run && stage_ == Stage::Playing && held_ < 0 && closeUp_ < 0 ? exitSpot_ : Rect{};
    }
    int32_t exitShape() const override { return exitShape_; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Playing) return -1;
        // (In game 13: while a close-up shows, the hover's event is "take" wherever the pointer is, so the pointer is
        // the piece pointer everywhere and a click anywhere takes the close-up down.)
        if (closeUp_ >= 0) return pieceShape_;
        if (held_ >= 0) return heldShape_;
        for (size_t i = order_.size(); i-- > 0;) {
            const Piece& q = pieces_[size_t(order_[i])];
            if (q.gone) continue;
            if (turns_ && turnCorner_ && x >= q.x && x <= q.x + cornerWidth_ && y >= q.y && y <= q.y + cornerHeight_) return exitList_ ? kOwnTableTurnCorner : kTurnCorner;
        }
        for (size_t i = order_.size(); i-- > 0;) {
            const Piece& q = pieces_[size_t(order_[i])];
            if (q.gone || (q.right && placement_ != 1)) continue;
            const Rect me = outline(q);
            if (x >= me.left && x <= me.right && y >= me.top && y <= me.bottom) return pieceShape_;
        }
        return -1;
    }
    // (Game 13: the piece shapes are the record's, of game 13's table, passed on as given; the turning corner's,
    // Krolmeister's own, is given in game 13's table already: the earlier 20 there is 25.)
    bool partShapeUntranslated() const override { return exitList_; }
    bool partLit(int32_t x, int32_t y) const override {
        const int32_t shape = partShape(x, y);
        return shape != kTurnCorner && !(exitList_ && shape == kOwnTableTurnCorner);
    }
    void read(In& in) override {
        if (!exitList_ && in.remaining() >= kOneBuildRecordSize && (in.remaining() - kOneBuildRecordSize) % 16 == 0) throw Error("this record is of the earlier form");
        image_ = in.name();
        backHome_ = in.u8() != 0;
        turns_ = in.u8() != 0;
        turnCorner_ = in.u8() != 0;
        cornerHeight_ = in.s16();
        cornerWidth_ = in.s16();
        dropMode_ = in.u8();
        tolerance_ = dropMode_ == 0 ? 0 : in.u16();
        if (dropMode_ == 0) in.skip(2);
        placement_ = in.u8();
        countMode_ = in.u8();
        percent_ = in.u8() != 0;
        for (Rect& r : digits_) r = in.rect();
        counterX_ = in.s32();
        counterY_ = in.s32();
        digitGap_ = in.s16();
        in.skip(16);  // a "passed" picture: none in the game seen
        needed_ = in.u16();
        strewn_ = in.rect();
        dropArea_ = in.rect();
        if (!exitList_) exitSpot_ = in.rect();
        pieceShape_ = in.s16();
        heldShape_ = in.s16();
        if (!exitList_) exitShape_ = in.s16();
        in.skip(33 + 32 + 12 + 49 + 49);  // a closing animation: none in the game seen
        solved_.read(in);
        if (exitList_) {
            const std::vector<ExitZone> exits = readExitZones(in);
            if (!exits.empty()) {
                exitSpot_ = exits[0].area;
                exitShape_ = exits[0].shape;
                exit_ = exits[0].outcome;
            }
        } else {
            exit_.read(in);
        }
        for (SoundBlock& sound : sounds_) sound.read(in);
        if (exitList_) closeUpSound_.read(in);
        total_ = in.u16();
        kinds_.resize(in.u16());
        for (Kind& k : kinds_) {
            k.source = in.rect();
            in.skip(16);
            k.slot = in.rect();
            k.home = in.rect();
            if (exitList_) {  // a close-up: its picture's part, its place in the view, and whether it has a remark
                k.closeSource = in.rect();
                k.closePlace = in.rect();
                k.closeSound = in.u8() != 0;
            }
            k.startTurn = in.u8() & 3;
            k.wantedTurn = in.u8();
        }
        for (int list = 0; list < 2; ++list) {
            if (in.u8() != 0) in.skip(2 * kinds_.size());  // an order of placing, and one of stacking: not used
        }
        if (kinds_.empty()) throw Error("the puzzle has no pieces");
        described_ = kinds_.size();
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // (Games 12 and 13: the frame takes the click before the pointer routine stores the pointer's place and its
        // hover, so every click (a take-up, a put-down, a close-up's) acts where the pointer was on the frame before.)
        atLastPointer(x, y);
        if (stage_ != Stage::Playing) return true;
        if (closeUp_ >= 0) {
            closeAndTake(e, x, y);
            return true;
        }
        if (held_ >= 0) {
            if (mayLetGo(x, y)) putDown(e, x, y);
            return true;
        }
        const int at = pieceAt(x, y);
        if (at >= 0) {
            if (hasCloseUp(at)) openCloseUp(e, at, x, y); else pickUp(e, at, x, y);
            return true;
        }
        if (exitSpot_.contains(x, y)) {
            failed_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    bool rightTap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Playing) return false;
        if (closeUp_ >= 0) {  // (as the left button, and turned as well)
            closeAndTake(e, x, y);
            if (!turns_ || closeUp_ >= 0) return true;
        }
        // As in the originals of games 12 and 13: the right button turns the piece in hand, or else turns the topmost
        // piece under the pointer and takes it into the hand (held by its middle; a rightly placed one taken so still
        // counts until it is put down again); not where the record turns pieces by their corner.
        if (!turns_ || turnCorner_) return false;
        const int at = held_ >= 0 ? held_ : pieceAt(x, y);
        if (at < 0) return false;
        Piece& q = pieces_[size_t(at)];
        q.turn = (q.turn + 1) & 3;
        if (held_ < 0) {
            const Rect r = outline(q);
            held_ = at;
            grabX_ = r.width() / 2;
            grabY_ = r.height() / 2;
            q.fromX = q.x;
            q.fromY = q.y;
            toTop(at);
        } else {
            const Rect r = outline(q);  // (still held by its middle)
            grabX_ = r.width() / 2;
            grabY_ = r.height() / 2;
        }
        sounds_[kTurn].play(e);
        return true;
    }
    // A press that goes on to move is a drag, as in the earlier form: the piece is taken up at once and put
    // down where the press ends.
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Playing || held_ >= 0 || closeUp_ >= 0) return false;
        const int at = pieceAt(x, y);
        if (at < 0 || hasCloseUp(at)) return false;  // (a piece with a close-up shows it first, on the click)
        pickUp(e, at, x, y);
        pressX_ = x;
        pressY_ = y;
        carried_ = false;
        return true;
    }
    void moved(Engine&, int32_t x, int32_t y) override {
        if (std::abs(x - pressX_) > 6 || std::abs(y - pressY_) > 6) carried_ = true;
    }
    void released(Engine& e, int32_t x, int32_t y) override {
        if (carried_ && held_ >= 0 && state == State::Run && stage_ == Stage::Playing && mayLetGo(x, y)) putDown(e, x, y);
    }

    void execute(Engine& e) override {
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            pieces_.clear();
            // (In game 12: the record's total of pieces is made; piece i below the number described takes
            // description i, and each further piece is a copy of a description chosen by chance, its start turn and
            // its wanted turn set to 0; a total of 0 makes no pieces. Game 13's the same.)
            kinds_.resize(described_);
            const size_t total = described_ != 0 ? size_t(total_) : 0;
            for (size_t n = 0; n < total; ++n) {
                size_t k = n;
                if (n >= described_) {
                    Kind copy = kinds_[krol::UniformInt<size_t>(0, described_ - 1)(e.random())];
                    copy.startTurn = 0;
                    copy.wantedTurn = 0;
                    kinds_.push_back(copy);
                    k = kinds_.size() - 1;
                }
                {
                    const Kind& kind = kinds_[k];
                    Piece q;
                    q.kind = k;
                    q.turn = kind.startTurn;
                    if (kind.wantedTurn == kStartsPlaced) {
                        q.turn = 0;
                        q.x = kind.slot.left;
                        q.y = kind.slot.top;
                        q.right = true;
                    } else if (!kind.home.empty()) {
                        q.x = kind.home.left;
                        q.y = kind.home.top;
                    } else {
                        const Rect me = outline(q);
                        q.x = strewn_.left + krol::UniformInt<int32_t>(0, std::max(strewn_.width() - me.width(), 0))(e.random());
                        q.y = strewn_.top + krol::UniformInt<int32_t>(0, std::max(strewn_.height() - me.height(), 0))(e.random());
                    }
                    pieces_.push_back(q);
                }
            }
            order_.clear();
            for (size_t i = 0; i < pieces_.size(); ++i) order_.push_back(int(i));
            held_ = -1;
            closeUp_ = -1;
            right_ = wrong_ = 0;
            for (const Piece& q : pieces_) right_ += q.right ? 1 : 0;
            stage_ = Stage::Playing;
            failed_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (failed_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (stage_ == Stage::Ending && !sounds_[failed_ ? kWrong : kFinished].playing(e)) state = State::Trigger;
        int32_t px = 0, py = 0;
        const bool pointing = e.pointerInView(px, py);
        hadPointer_ = pointing;
        lastX_ = px;
        lastY_ = py;
        for (int at : order_) {
            Piece& q = pieces_[size_t(at)];
            if (q.gone) continue;
            // (While a close-up shows, the piece taken up with it is in hand but not drawn: game 13 skips the held
            // piece's picture then.)
            if (at == held_ && closeUp_ >= 0) continue;
            if (at == held_ && pointing) {
                q.x = px - grabX_;
                q.y = py - grabY_;
            }
            const auto face = look(q);
            e.draw({kPuzzleZ + (at == held_ ? 1 : 0), face, face->bounds(), q.x, q.y});
        }
        if (closeUp_ >= 0) {
            const Kind& k = kinds_[pieces_[size_t(closeUp_)].kind];
            e.draw({kPuzzleZ + 3, picture_, k.closeSource, k.closePlace.left, k.closePlace.top});
        }
        if (countMode_ != 0 && !digits_[0].empty()) {
            const std::string text = std::to_string(std::max(counter(), 0));
            int32_t x = counterX_;
            for (char c : text) {
                const Rect& digit = digits_[size_t(c - '0')];
                e.draw({kPuzzleZ + 2, picture_, digit, x, counterY_});
                x += digit.width() + digitGap_;
            }
        }
    }

private:
    enum class Stage { Playing, Ending };
    enum { kTake, kTurn, kPut, kRight, kWrong, kFinished };
    bool exitList_ = false;
    static constexpr int32_t kTurnCorner = 20, kOwnTableTurnCorner = 25;
    SoundBlock closeUpSound_;
    static constexpr size_t kOneBuildRecordSize = 3847;
    static constexpr uint8_t kStartsPlaced = 10;
    // (In game 12, the counter: count mode 1 the rights; else the wrongs where placement is 2, else the pieces left;
    // as a percentage where the record says so, the count times 100 over the total plus 100 over the total, at most
    // 100, the first part cut toward zero and the 100 over the total a whole-number division (game 13's the same).)
    int counter() const {
        int shown = countMode_ == 1 ? right_ : placement_ == 2 ? wrong_ : int(pieces_.size()) - right_;
        if (percent_) {
            const int total = int(pieces_.size());
            shown = total == 0 ? 0 : std::min(shown * 100 / total + 100 / total, 100);
        }
        return shown;
    }
    // (In game 12, solved: count mode 0 when every piece that has a place is rightly placed; mode 2 when the rights
    // (or, as a percentage, 100 less the counter) reach the number needed; other modes when the counter shown
    // reaches it.)
    bool solvedNow() const {
        if (countMode_ == 0) {
            for (const Piece& q : pieces_) {
                if (!kinds_[q.kind].slot.empty() && !q.right) return false;
            }
            return true;
        }
        if (countMode_ == 2) return (percent_ ? 100 - counter() : right_) >= int(needed_);
        return counter() >= int(needed_);
    }
    static constexpr uint8_t kDropSwap = 3;
    static constexpr int32_t kDropSlop = 7;
    struct Kind {
        Rect source, slot, home;
        Rect closeSource, closePlace;
        bool closeSound = false;
        uint8_t startTurn = 0, wantedTurn = 0;
    };
    struct Piece {
        size_t kind = 0;
        int32_t x = 0, y = 0, fromX = 0, fromY = 0;
        uint8_t turn = 0;
        bool right = false, gone = false;
    };

    Rect outline(const Piece& q) const {
        const Rect& src = kinds_[q.kind].source;
        const bool swaps = (q.turn & 1) != 0;
        return {q.x, q.y, q.x + (swaps ? src.height() : src.width()), q.y + (swaps ? src.width() : src.height())};
    }
    bool within(const Rect& a, const Rect& slot) const {
        return a.left >= slot.left - tolerance_ && a.top >= slot.top - tolerance_ && a.right <= slot.right + tolerance_ &&
               a.bottom <= slot.bottom + tolerance_;
    }
    // The topmost piece under a point that can be taken up (as in the originals of games 12 and 13, a rightly placed
    // one too where the record's placement is 1).
    int pieceAt(int32_t x, int32_t y) const {
        for (size_t i = order_.size(); i-- > 0;) {
            const Piece& q = pieces_[size_t(order_[i])];
            if (!q.gone && (!q.right || placement_ == 1) && outline(q).contains(x, y)) return order_[i];
        }
        return -1;
    }
    std::shared_ptr<const Surface> look(const Piece& q) {
        const int key = int(q.kind) * 4 + q.turn;
        auto found = looks_.find(key);
        if (found != looks_.end()) return found->second;
        auto made = std::make_shared<const Surface>(turned(*picture_, kinds_[q.kind].source, q.turn));
        looks_[key] = made;
        return made;
    }
    // Close-ups, as game 13 has them: a click on a piece that has one plays the take-up sound, shows the
    // close-up over the view (with the record's remark, words and all, where the piece is marked for it) and takes
    // the piece up at once, gripped where it was clicked. While the close-up shows, the hover gives "take" everywhere
    // without looking again at what is under the pointer, so the next left click, wherever it lands, plays the
    // take-up sound, takes the close-up down, clears the words where the piece is marked for them, and keeps the same
    // piece in hand.
    bool hasCloseUp(int at) const { return exitList_ && !kinds_[pieces_[size_t(at)].kind].closePlace.empty(); }
    void openCloseUp(Engine& e, int at, int32_t x, int32_t y) {
        closeUp_ = at;
        pickUp(e, at, x, y);
        if (kinds_[pieces_[size_t(at)].kind].closeSound && !closeUpSound_.names.empty()) {
            closeUpSound_.play(e);
            const std::string words = e.text(closeUpSound_.names.front());
            if (!words.empty()) e.showSpokenOn(words, closeUpSound_.channel);
        }
    }
    void closeAndTake(Engine& e, int32_t x, int32_t y) {
        sounds_[kTake].play(e);
        const int at = closeUp_;
        closeUp_ = -1;
        if (kinds_[pieces_[size_t(at)].kind].closeSound) e.showCaption("");
        Piece& q = pieces_[size_t(at)];
        held_ = at;
        grabX_ = x - q.x;
        grabY_ = y - q.y;
    }
    void toTop(int at) {
        order_.erase(std::remove(order_.begin(), order_.end(), at), order_.end());
        order_.push_back(at);
    }
    void pickUp(Engine& e, int at, int32_t x, int32_t y) {
        Piece& q = pieces_[size_t(at)];
        if (q.right) {  // (as in the original: taken up again, it no longer counts)
            q.right = false;
            --right_;
        }
        held_ = at;
        grabX_ = x - q.x;
        grabY_ = y - q.y;
        q.fromX = q.x;
        q.fromY = q.y;
        toTop(at);
        sounds_[kTake].play(e);
    }
    void putDown(Engine& e, int32_t x, int32_t y) {
        Piece& q = pieces_[size_t(held_)];
        q.x = x - grabX_;
        q.y = y - grabY_;
        if (dropMode_ == kDropSwap) {
            swapDown(e, x, y);
            return;
        }
        held_ = -1;
        settle(e, q, false);
    }
    // The swapping drop mode (3), as in game 13 (the dolls): the piece let go needs a target,
    // another piece it lies over (within the tolerance, and in game 13 seven pixels more) or else a
    // place; let go over neither, it stays in hand. Fitting its own place it is rightly placed; otherwise it takes
    // the target's spot, lined up by their left and bottom edges. Either way the piece it lay over is pushed out
    // (no longer rightly placed) and taken into the hand in its stead.
    void swapDown(Engine& e, int32_t x, int32_t y) {
        Piece& q = pieces_[size_t(held_)];
        const Rect me = outline(q);
        const int32_t slop = exitList_ ? kDropSlop : 0;
        const auto fits = [&](const Rect& inner, const Rect& outer, int32_t t) {
            return inner.left >= outer.left - t && inner.top >= outer.top - t && inner.right <= outer.right + t && inner.bottom <= outer.bottom + t;
        };
        int displaced = -1;
        Rect anchor;
        for (size_t i = 0; i < pieces_.size() && displaced < 0; ++i) {
            if (int(i) == held_ || pieces_[i].gone) continue;
            if (fits(me, outline(pieces_[i]), tolerance_ + slop)) {
                displaced = int(i);
                anchor = outline(pieces_[i]);
            }
        }
        if (displaced < 0) {
            for (const Kind& k : kinds_) {
                if (!k.slot.empty() && fits(me, k.slot, tolerance_)) {
                    anchor = k.slot;
                    break;
                }
            }
            if (anchor.empty()) return;  // (over nothing: still in hand)
        }
        const Kind& kind = kinds_[q.kind];
        if (fits(me, kind.slot, tolerance_ + slop) && q.turn == (kind.wantedTurn & 3)) {
            q.x = kind.slot.left;
            q.y = kind.slot.top;
            q.right = true;
            ++right_;
            sounds_[kRight].play(e);
        } else {
            q.x = anchor.left;
            q.y = anchor.bottom - me.height();
        }
        if (displaced >= 0 && pieces_[size_t(displaced)].right) {
            pieces_[size_t(displaced)].right = false;
            --right_;
        }
        sounds_[kPut].play(e);
        held_ = -1;
        if (solvedNow()) {
            sounds_[kFinished].play(e);
            stage_ = Stage::Ending;
            return;
        }
        if (displaced >= 0) {
            // (Taken up where it lies, held by its middle.)
            Piece& o = pieces_[size_t(displaced)];
            const Rect r = outline(o);
            held_ = displaced;
            grabX_ = r.width() / 2;
            grabY_ = r.height() / 2;
            o.fromX = o.x;
            o.fromY = o.y;
            toTop(displaced);
            (void)x, (void)y;
        }
    }
    // Decides what becomes of a piece where it lies: let go there, or turned there.
    void settle(Engine& e, Piece& q, bool turnedOnly) {
        const Kind& kind = kinds_[q.kind];
        const Rect me = outline(q);
        if (within(me, kind.slot) && q.turn == (kind.wantedTurn & 3)) {
            q.right = true;
            ++right_;
            if (placement_ == 2) {
                q.gone = true;
            } else {  // (as in the originals of games 12 and 13: put square in its place)
                q.x = kind.slot.left;
                q.y = kind.slot.top;
            }
            sounds_[kRight].play(e);
            if (solvedNow()) {
                sounds_[kFinished].play(e);
                stage_ = Stage::Ending;
            }
            return;
        }
        if (turnedOnly) return;
        const Kind* other = nullptr;
        for (const Kind& k : kinds_) {
            if (&k != &kind && within(me, k.slot)) other = &k;
        }
        if (within(me, kind.slot)) other = &kind;  // its own place, turned wrongly
        if (placement_ == 2 && other) {
            q.gone = true;
            ++wrong_;
            sounds_[kWrong].play(e);
            if (wrong_ > int(pieces_.size()) - std::min<int>(needed_, int(pieces_.size()))) {
                failed_ = true;
                stage_ = Stage::Ending;
            }
        } else if (dropMode_ == 2 && other) {
            q.x = other->slot.left;
            q.y = other->slot.top;
            sounds_[kPut].play(e);
        } else if (backHome_) {
            // As in the originals of games 12 and 13: back to its home, turned as it began (where it has none, to
            // where it was taken up).
            if (!kind.home.empty()) {
                q.x = kind.home.left;
                q.y = kind.home.top;
                q.turn = kind.startTurn;
            } else {
                q.x = q.fromX;
                q.y = q.fromY;
            }
            sounds_[kPut].play(e);
        } else {
            sounds_[kPut].play(e);  // (as in those originals: left where it is let go)
        }
    }

    std::string image_;
    bool backHome_ = false, turns_ = false, turnCorner_ = false, percent_ = false;
    uint8_t dropMode_ = 0, placement_ = 0, countMode_ = 0;
    int32_t tolerance_ = 0, counterX_ = 0, counterY_ = 0, digitGap_ = 0, exitShape_ = 9, pieceShape_ = 18, heldShape_ = 18;
    int32_t cornerHeight_ = 0, cornerWidth_ = 0;
    std::array<Rect, 10> digits_;
    uint16_t needed_ = 0, total_ = 0;
    size_t described_ = 0;  // the pieces the record describes (copies are added after them)
    // (Game 13: where the record gives an area a piece may be let go in (one whose right differs from its left), a
    // piece in hand is let go only with the pointer inside it, its right and bottom edges outside; elsewhere a
    // click leaves it in hand. Game 12's records give none.)
    bool mayLetGo(int32_t x, int32_t y) const {
        if (dropArea_.right == dropArea_.left) return true;
        return x >= dropArea_.left && x < dropArea_.right && y >= dropArea_.top && y < dropArea_.bottom;
    }
    Rect strewn_, exitSpot_, dropArea_;
    Outcome solved_, exit_;
    std::array<SoundBlock, 6> sounds_;
    std::vector<Kind> kinds_;
    std::vector<Piece> pieces_;
    std::vector<int> order_;  // bottom to top
    std::map<int, std::shared_ptr<const Surface>> looks_;
    int held_ = -1, right_ = 0, wrong_ = 0;
    int32_t grabX_ = 0, grabY_ = 0, pressX_ = 0, pressY_ = 0;
    bool carried_ = false, failed_ = false;
    int closeUp_ = -1;  // the piece whose close-up is up, or -1
    Stage stage_ = Stage::Playing;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/build.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool asidePoint(const Rect& me, int32_t& x, int32_t& y) const;
    bool visiblePoint(const Piece& q, int32_t& x, int32_t& y) const;
#endif
};

// Things of several kinds put together in one area, game 13's form (`multi-build/phone-camera`): the counter where
// an order is made up. A click on a kind takes one into the hand (a kind marked as a supply leaves another in its
// place) and a click puts it down: inside the area it stays and counts; anywhere else it is thrown away, with the
// record's sound and words. A thing in the area can be taken out again. A kind marked for inspecting shows its close-up
// on a click, which the next click puts away; one marked as the reset button clears the area. The first way out hands
// the order over as it stands: one flag says whether enough things are in it, the solved flag whether it is right (each
// kind exactly, at least, or none, of what the record asks), its sound and words, then its scene and flag. The second
// way out leaves, setting its flag.
//
// The layout is game 13's (the record kept whole and its fields used where the original uses them), and all
// five of the game's records read to the byte. As in the original (game 13): the two flags are written whenever
// a thing is put in the area as well as when the order is handed over (the solved one only when there are enough);
// where the record says so, an order that is right ends at once, with the solved sound and words, and is handed over
// (none of game 13's records does); the second way out sets its flag whatever is in the area. Where a thing fits is as
// in game 13 (see fits); no record of the game turns things (the record's turning is
// left out, as none uses it).
class MultiBuildOrder : public BuildCore {
public:
    void read(In& in) override {
        image_ = in.name();
        closeUpImage_ = in.name();
        in.u8();  // (whether things are kept between visits)
        const uint16_t count = std::min<uint16_t>(in.u16(), kSlots);
        needed_ = in.u16();
        finishesWhenRight_ = in.u8() != 0;
        in.u8();  // (turning, which no record of game 13 uses: left out)
        in.u8();
        in.s16();
        in.s16();
        area_ = in.rect();
        areaKind_ = in.u8();  // (how things may rest: 0 a rectangle)
        noOverlap_ = in.u8() != 0;
        in.skip(33 + 16 + 8);  // (an animation: not in this game's records)
        kinds_.resize(count);
        for (size_t i = 0; i < kSlots; ++i) {
            Kind k;
            k.source = in.rect();
            k.home = in.rect();
            k.heldSource = in.rect();
            k.closeUpSource = in.rect();
            k.closeUpPlace = in.rect();
            k.image = in.name();
            k.supply = in.u8() != 0;
            const uint8_t must = in.u8();
            k.compare = in.u8();
            if (must >= kInspect) {
                k.role = must;
                k.must = 0;
            } else {
                k.must = must;
            }
            if (i < count) kinds_[i] = k;
        }
        turnSound_.readNormal(in);
        pickSound_.readNormal(in);
        dropSound_.readNormal(in);
        missedSound_.readNormal(in);
        missedKey_ = in.name();
        missedText_ = in.name(200);
        heldShape_ = in.s16();
        enoughFlag_.label = in.s16();
        enoughFlag_.value = in.u8();
        solved_.change = readSceneChange(in);
        in.skip(2);
        solveSound_.readNormal(in);
        solveKey_ = in.name();
        solveText_ = in.name(200);
        solved_.flag.label = in.s16();
        solved_.flag.value = in.u8();
        handed_.change = readSceneChange(in);
        in.skip(2);
        handSound_.readNormal(in);
        handKey_ = in.name();
        handText_ = in.name(200);
        handSpot_ = in.rect();
        handShape_ = in.s16();
        handed_.flag.label = in.s16();
        handed_.flag.value = in.u8();
        exit_.change = readSceneChange(in);
        in.skip(2);
        exitSpot_ = in.rect();
        exitShape_ = in.s16();
        exit_.flag.label = in.s16();
        exit_.flag.value = in.u8();
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Idle) return -1;
        // (Game 13: a thing in hand that fits where the pointer is shows the record's shape, lit; one that does not
        // fit shows 29, the hand, lit.)
        if (held_ >= 0 && closeUp_ < 0) return fitsFor(halfSizes_, size_t(held_), x, y) ? heldShape_ : kNoFitShape;
        if (held_ >= 0 || closeUp_ >= 0) return heldShape_;
        if (thingAt(x, y) >= 0) return heldShape_;
        if (handSpot_.contains(x, y)) return handShape_;
        if (exitSpot_.contains(x, y)) return exitShape_;
        return -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t, int32_t) const override { return true; }

    // Where a thing in hand fits. (Game 13: when the thing's whole picture, centered on the pointer, lies strictly
    // inside the area; with area kind 0 and where the record forbids overlapping, not over a thing already there,
    // with three pixels of slack. With area kind 1 a thing outside the area still fits when it rests on a thing
    // already placed: its bottom below that thing's top less 4, the pointer above that top, its sides within 20
    // pixels beyond that thing's sides; a thing still at its kind's own resting place is passed over. Other area
    // kinds: the pointer inside the area. The original measures with the record's own numbers: the half
    // sizes are half the right less the left (and the bottom less the top), cut toward zero, and the area's right and
    // bottom are the record's, not one past them.)
    bool fits(Engine& e, size_t held, int32_t x, int32_t y) const { return fitsFor(e.has(Feature::dropTestFitsByHalfSizes), held, x, y); }
    bool fitsFor(bool halfSizes, size_t held, int32_t x, int32_t y) const {
        if (!halfSizes || areaKind_ > 1) return area_.contains(x, y);
        const auto& t = things_[held];
        const Rect& s = sourceOf(t.kind, true);
        // (In::rect gives a filled rectangle one past its record's right and bottom.)
        const auto filled = [](const Rect& r) { return r.right > r.left && r.bottom > r.top ? 1 : 0; };
        const int32_t hw = (s.width() - filled(s)) / 2, hh = (s.height() - filled(s)) / 2;
        const int32_t areaRight = area_.right - filled(area_), areaBottom = area_.bottom - filled(area_);
        const bool inside = x - hw > area_.left && x + hw < areaRight && y - hh > area_.top && y + hh < areaBottom;
        if (areaKind_ == 1) {
            if (inside) return true;
            for (const auto& o : things_) {
                if (&o == &t) continue;
                const Rect& home = kinds_[o.kind].home;
                if (o.at.left == home.left && o.at.top == home.top && o.at.right == home.right && o.at.bottom == home.bottom) continue;
                if (y + hh > o.at.top - 4 && y < o.at.top && x - hw > o.at.left - 20 && x + hw < o.at.right - 1 + 20) return true;
            }
            return false;
        }
        if (!inside) return false;
        if (!noOverlap_) return true;
        const Rect mine{x - hw + 3, y - hh + 3, x + hw - 3, y + hh - 3};
        for (const auto& o : things_) {
            if (&o == &t || !o.inArea) continue;
            if (mine.left < o.at.right && o.at.left < mine.right && mine.top < o.at.bottom && o.at.top < mine.bottom) return false;
        }
        return true;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // (Game 13: the frame takes the click before the pointer routine stores the pointer's place, so every click
        // acts where the pointer was on the frame before.)
        atLastPointer(x, y);
        if (stage_ != Stage::Idle) return true;
        if (closeUp_ >= 0) {
            closeUp_ = -1;
            return true;
        }
        if (held_ >= 0) {
            Thing& t = things_[size_t(held_)];
            if (fits(e, size_t(held_), x, y)) {
                const Rect& s = sourceOf(t.kind, true);
                t.at = Rect{x - s.width() / 2, y - s.height() / 2, x - s.width() / 2 + s.width(), y - s.height() / 2 + s.height()};
                t.inArea = true;
                dropSound_.play(e);
                held_ = -1;
                if (writeFlags(e) && finishesWhenRight_) finishRight(e);
                return true;
            } else {
                missedSound_.play(e);
                say(e, missedKey_, missedText_);
                things_.erase(things_.begin() + held_);
            }
            held_ = -1;
            return true;
        }
        const int at = thingAt(x, y);
        if (at >= 0) {
            const Kind& k = kinds_[things_[size_t(at)].kind];
            if (k.role == kInspect) {
                closeUp_ = int(things_[size_t(at)].kind);
                return true;
            }
            if (k.role == kReset) {
                things_.erase(std::remove_if(things_.begin(), things_.end(), [](const Thing& t) { return t.inArea; }), things_.end());
                return true;
            }
            Thing& t = things_[size_t(at)];
            if (!t.inArea && k.supply) things_.push_back(Thing{t.kind, false, kinds_[t.kind].home});
            things_[size_t(at)].inArea = false;
            held_ = at;
            pickSound_.play(e);
            return true;
        }
        if (handSpot_.contains(x, y)) {
            handOver(e);
            return true;
        }
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        halfSizes_ = e.has(Feature::dropTestFitsByHalfSizes);
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            closeUps_.reset();
            if (!closeUpImage_.empty() && closeUpImage_ != "NO_FILE" && e.resources().has(closeUpImage_)) closeUps_ = e.resources().image(closeUpImage_);
            for (Kind& k : kinds_) {
                k.own.reset();
                if (!k.image.empty() && k.image != "NO_FILE" && e.resources().has(k.image)) k.own = e.resources().image(k.image);
            }
            things_.clear();
            for (size_t i = 0; i < kinds_.size(); ++i) things_.push_back(Thing{i, false, kinds_[i].home});
            held_ = closeUp_ = -1;
            stage_ = Stage::Idle;
            leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            for (const SoundRef* s : {&pickSound_, &dropSound_, &missedSound_, &solveSound_, &handSound_}) e.stopSound(s->channel);
            if (leaving_) {
                e.changeScene(exit_.change);
                e.setFlag(exit_.flag);
            } else {
                flagThenScene(e, handed_);
            }
            finish();
            return;
        }
        if (stage_ == Stage::Handing && !e.soundPlaying(handSound_.channel)) state = State::Trigger;
        if (stage_ == Stage::Finishing && !e.soundPlaying(solveSound_.channel)) state = State::Trigger;
        hadPointer_ = e.pointerInView(lastX_, lastY_);
        draw(e);
    }

private:
    static constexpr size_t kSlots = 20;
    static constexpr int32_t kNoFitShape = 29;
    bool halfSizes_ = true;
    static constexpr uint8_t kInspect = 101, kReset = 102;
    static constexpr uint8_t kExactly = 0, kNone = 1, kAtLeast = 2;
    enum class Stage { Idle, Handing, Finishing };
    struct Kind {
        Rect source, home, heldSource, closeUpSource, closeUpPlace;
        std::string image;
        bool supply = false;
        uint8_t must = 0, compare = kExactly, role = 0;
        std::shared_ptr<const Surface> own;
    };
    struct Thing {
        size_t kind = 0;
        bool inArea = false;
        Rect at;
    };
    const Rect& sourceOf(size_t kind, bool placed) const {
        const Kind& k = kinds_[kind];
        return placed && !k.heldSource.empty() ? k.heldSource : k.source;
    }
    int countOf(size_t kind) const {
        int n = 0;
        for (const Thing& t : things_) n += t.inArea && t.kind == kind ? 1 : 0;
        return n;
    }
    int thingAt(int32_t x, int32_t y) const {
        for (size_t i = things_.size(); i-- > 0;) {
            if (int(i) != held_ && things_[i].at.contains(x, y)) return int(i);
        }
        return -1;
    }
    // The two flags, as the order stands; whether it is enough and right.
    bool writeFlags(Engine& e) {
        int total = 0;
        for (const Thing& t : things_) total += t.inArea ? 1 : 0;
        const bool enough = total >= int(needed_);
        if (enoughFlag_.label != kNoFlag) e.setFlag(enoughFlag_.label, enough ? enoughFlag_.value : uint8_t(enoughFlag_.value ? 0 : 1));
        bool right = enough;
        for (size_t i = 0; i < kinds_.size() && right; ++i) {
            const Kind& k = kinds_[i];
            if (k.role != 0) continue;
            const int n = countOf(i);
            if (k.compare == kNone && n > 0) right = false;
            if (k.must > 0 && k.compare == kExactly && n != k.must) right = false;
            if (k.must > 0 && k.compare == kAtLeast && n < k.must) right = false;
        }
        if (enough && solved_.flag.label != kNoFlag) e.setFlag(solved_.flag.label, right ? solved_.flag.value : uint8_t(solved_.flag.value ? 0 : 1));
        return enough && right;
    }
    // A right order where the record ends it at once: the solved sound and words, then it is handed over.
    void finishRight(Engine& e) {
        solveSound_.play(e);
        say(e, solveKey_, solveText_);
        stage_ = Stage::Finishing;
    }
    void handOver(Engine& e) {
        if (writeFlags(e) && finishesWhenRight_) {
            finishRight(e);
            return;
        }
        handSound_.play(e);
        say(e, handKey_, handText_);
        stage_ = Stage::Handing;
    }
    void draw(Engine& e) {
        int32_t z = kPuzzleZ;
        for (size_t i = 0; i < things_.size(); ++i) {
            if (int(i) == held_) continue;
            const Thing& t = things_[i];
            const Rect& s = sourceOf(t.kind, t.inArea);
            if (!s.empty() && picture_) e.draw({z++, picture_, s, t.at.left, t.at.top});
        }
        if (held_ >= 0) {
            int32_t px = 0, py = 0;
            const Rect& s = sourceOf(things_[size_t(held_)].kind, true);
            if (!s.empty() && picture_ && e.pointerInView(px, py)) e.draw({z++, picture_, s, px - s.width() / 2, py - s.height() / 2});
        }
        if (closeUp_ >= 0) {
            const Kind& k = kinds_[size_t(closeUp_)];
            const std::shared_ptr<const Surface>& from = k.own ? k.own : closeUps_;
            if (from) {
                const Rect source = k.own && k.closeUpSource.empty() ? from->bounds() : k.closeUpSource;
                const Rect place = k.closeUpPlace.empty() ? k.home : k.closeUpPlace;
                e.draw({z++, from, source, place.left, place.top});
            }
        }
    }

    std::string image_, closeUpImage_;
    uint16_t needed_ = 0;
    Rect area_, handSpot_, exitSpot_;
    uint8_t areaKind_ = 0;
    bool noOverlap_ = false;
    std::vector<Kind> kinds_;
    SoundRef turnSound_, pickSound_, dropSound_, missedSound_, solveSound_, handSound_;
    std::string missedKey_, missedText_, solveKey_, solveText_, handKey_, handText_;
    int32_t heldShape_ = 0, handShape_ = 9, exitShape_ = 9;
    Flag enoughFlag_;
    bool finishesWhenRight_ = false;
    Outcome solved_, handed_, exit_;
    std::shared_ptr<const Surface> closeUps_;
    std::vector<Thing> things_;
    int held_ = -1, closeUp_ = -1;
    Stage stage_ = Stage::Idle;
    bool leaving_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/build.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// A sound given as a list of names, one of which is played at random each time (in games 14 and 15: the build puzzle's
// sounds go through the general sound reader and player, which draws a name of the list).
SpokenSoundBlock readSoundList(In& in) {
    SpokenSoundBlock s;
    s.read(in);
    return s;
}

// The build puzzle: pieces taken from a shelf (by hand, or with one of the scoops some of them need) and put into
// zones, each zone with a recipe of what it wants and how many. Most pieces leave a copy in the zone and stay on the
// shelf; some are used up. A zone may show what went in where it was dropped, along its foot, or not at all. A piece
// may have a close-up shown first (clicked again, it is taken); one only to look at is never taken. Each piece may
// count into a value of the game's table, and the number placed may too; a counter may show a value with digits from
// the puzzle's picture; a picture shows over the zones once all are full. The puzzle is handed in by a button (once
// enough are placed), or ends by itself on the last piece if the record says so, or is left by one of its ways out;
// another button empties it. The board may be kept between visits. (The layout and all of this in game 14, the record
// lengths agreeing for all of the game's records.)
class HandInBuildPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        altImage_ = in.name();
        shelfFromMain_ = in.u8() == 1;
        keeps_ = in.u8() != 0;
        resumeFlag_ = in.s16();
        needed_ = in.u16();
        endsByItself_ = in.u8() != 0;
        countValue_ = in.u16();
        submitArt_ = in.rect();
        submitSpot_ = in.rect();
        submitSound_ = readSoundList(in);
        clearArt_ = in.rect();
        clearSpot_ = in.rect();
        clearSound_ = readSoundList(in);
        doneArt_ = in.rect();
        doneDest_ = in.rect();
        // (In game 14: two films, each with its place. The first, started with the puzzle and played over and over, is
        // named by none of the game's records; the second plays on each drop into a zone, see startDropFilm.)
        firstFilm_.name = in.name();
        firstFilm_.place = in.rect();
        firstFilm_.loops = true;
        dropFilm_.name = in.name();
        dropFilm_.place = in.rect();
        pieceShape_ = in.s16();
        heldShape_ = in.s16();
        thirdShape_ = in.s16();     // (in games 14 and 15: see partShape)
        inOrder_ = in.u8() != 0;    // (likewise: see zoneFor)
        zones_.resize(in.u16());
        for (Zone& z : zones_) {
            z.area = in.rect();
            z.capacity = in.u16();
            in.skip(1);  // (in game 15: kept by the zone and used by nothing in the puzzle)
            z.fill = in.u8();
            z.marksPlaced = in.u8() != 0;
            z.recipe.resize(in.u16());
            for (Ingredient& g : z.recipe) {
                g.piece = in.s16();
                g.quantity = in.u8();
                g.mode = in.u8();
            }
            z.counts.assign(z.recipe.size(), 0);
        }
        scoops_.resize(in.u16());
        for (Scoop& s : scoops_) {
            s.art = in.rect();
            s.dest = in.rect();
            s.full[0] = in.rect();
            s.full[1] = in.rect();
            s.amount = in.u8();
        }
        if (!scoops_.empty()) scoopSound_ = readSoundList(in);
        defined_ = in.u16();
        pieces_.resize(defined_);
        for (size_t i = 0; i < pieces_.size(); ++i) {
            Piece& p = pieces_[i];
            p.art = in.rect();
            p.dest = in.rect();
            p.drag = in.rect();
            p.placed = in.rect();
            p.closeArt = in.rect();
            p.closeDest = in.rect();
            p.placedDest = in.rect();
            p.kind = in.u8();
            if (p.kind == kLookOnly) p.closeImage = in.name();
            else p.zone = in.s16();
            p.value = in.s16();
            const int16_t n = in.s16();
            if (n > 0) {
                for (int16_t k = 0; k + 1 < n; ++k) p.scoops.push_back(in.s16());
                p.fullLook = in.s16();
            }
            if (p.drag.empty()) p.drag = p.art;
            if (p.placed.empty()) p.placed = p.drag;
            p.source = int16_t(i);
            p.inUse = true;
            p.live = p.dest;
        }
        counterValue_ = in.u8();
        if (counterValue_ != kNone) {
            for (Rect& r : digits_) r = in.rect();
            counterX_ = in.s32();
            counterY_ = in.s32();
            counterGap_ = in.s32();
        }
        takeSound_ = readSoundList(in);
        dropSound_ = readSoundList(in);
        notebookSound_ = readSoundList(in);
        putSound_ = readSoundList(in);
        wrongFlag_ = in.s16();
        solvedFlag_ = in.s16();
        readSceneFrameFlag(in, solved_);
        readSoundList(in);
        readSceneFrameFlag(in, failed_);
        readSoundList(in);
        ways_ = readWaysOut(in);
        // Room for the copies the recipes can ask for.
        size_t spare = 0;
        for (const Zone& z : zones_) {
            for (const Ingredient& g : z.recipe) spare += g.quantity;
        }
        pieces_.resize(defined_ + spare);
    }
    Rect exitArea() const override { return state == State::Run && !ways_.empty() ? ways_[0].area : Rect{}; }
    int32_t exitShape() const override { return !ways_.empty() && ways_[0].shape != 0 ? ways_[0].shape : 9; }
    // (Games 14 and 15: the record's shapes are passed on as they are.)
    bool partShapeUntranslated() const override { return true; }
    // (Games 14 and 15: with a piece in hand, its shape over a zone it would go into, else the third shape, unlit.)
    bool partLit(int32_t x, int32_t y) const override {
        return !(held_ >= 0 && closeUp_ < 0 && !overButton(x, y) && zoneFor(x, y) < 0);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        const int32_t plain = pieceShape_;
        if (pressed_ != Button::None) return -1;
        if (overButton(x, y)) return plain;
        if (closeUp_ >= 0) return plain;
        if (held_ >= 0) return zoneFor(x, y) >= 0 ? heldShape_ : thirdShape_;
        if (pieceUnder(x, y) >= 0) return plain;
        for (const Scoop& s : scoops_) {
            if (s.dest.contains(x, y)) return plain;
        }
        for (size_t i = 1; i < ways_.size(); ++i) {
            if (ways_[i].area.contains(x, y)) return ways_[i].shape != 0 ? ways_[i].shape : 9;
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_ || pressed_ != Button::None || dropFilm_.video) return false;
        if (!clearSpot_.empty() && clearSpot_.contains(x, y)) {
            press(e, Button::Clear);
            return true;
        }
        if (!submitSpot_.empty() && submitSpot_.contains(x, y) && placedCount_ >= int32_t(needed_)) {
            press(e, Button::Submit);
            return true;
        }
        if (closeUp_ >= 0) {
            const int16_t i = closeUp_;
            closeUp_ = -1;
            if (pieces_[size_t(i)].kind != kLookOnly) take(e, i);
            return true;
        }
        if (held_ >= 0) {
            drop(e, x, y);
            return true;
        }
        const int16_t under = pieceUnder(x, y);
        if (under >= 0) {
            const Piece& p = pieces_[size_t(under)];
            if (!p.closeArt.empty()) closeUp_ = under;
            else take(e, under);
            return true;
        }
        for (size_t i = 0; i < scoops_.size(); ++i) {
            if (!scoops_[i].dest.contains(x, y)) continue;
            scoop_ = scoop_ == int16_t(i) ? int16_t(-1) : int16_t(i);
            takeSound_.play(e);
            return true;
        }
        for (size_t i = 0; i < ways_.size(); ++i) {
            if (!ways_[i].area.contains(x, y)) continue;
            way_ = int(i);
            state = State::Trigger;
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) begin(e);
        if (state == State::Trigger) {
            if (isSolved_) {
                flagThenScene(e, solved_);
            } else if (isFailed_) {
                flagThenScene(e, failed_);
            } else if (way_ >= 0) {
                flagThenScene(e, ways_[size_t(way_)]);
            }
            finish();
            return;
        }
        if (pressed_ != Button::None && e.totalTimeMs() >= pressedUntilMs_) {
            const Button b = pressed_;
            pressed_ = Button::None;
            if (b == Button::Submit) handIn();
            else clear(e);
        }
        stepFilm(e, dropFilm_);
        stepFilm(e, firstFilm_);
        if (state == State::Run) draw(e);
    }

private:
    enum class Button { None, Submit, Clear };
    static constexpr uint8_t kUsedUp = 1, kLookOnly = 3, kNone = 255;
    static constexpr uint8_t kFillAbsorb = 0, kFillWhereDropped = 1, kFillAlongFoot = 2;
    struct Ingredient {
        int16_t piece = 0;
        uint8_t quantity = 0, mode = 0;
    };
    struct Zone {
        Rect area;
        uint16_t capacity = 0;
        uint8_t fill = 0;
        bool marksPlaced = false;
        std::vector<Ingredient> recipe;
        std::vector<int32_t> counts;
        int32_t wrong = 0, held = 0;
    };
    struct Scoop {
        Rect art, dest;
        std::array<Rect, 2> full{};
        uint8_t amount = 0;
    };
    struct Piece {
        Rect art, dest, drag, placed, closeArt, closeDest, placedDest;
        uint8_t kind = 0;
        std::string closeImage;
        int16_t zone = -1, value = -1, fullLook = 0;
        std::vector<int16_t> scoops;
        Rect live;
        int16_t source = -1, inZone = -1;
        bool inUse = false, locked = false;
    };
    // One of the record's two films, at its place, and its playing.
    struct Film {
        std::string name;
        Rect place;
        bool loops = false;  // (played over and over, as the first film is)
        std::unique_ptr<Video> video;
        std::shared_ptr<const Surface> picture;
        uint32_t startMs = 0;
        int64_t shown = -1;
    };

    std::string keptKey(Engine& e) const { return "build puzzle " + std::to_string(e.currentScene().scene) + " "; }
    void begin(Engine& e) {
        state = State::Run;
        held_ = closeUp_ = scoop_ = -1;
        filledZones_ = 0;
        way_ = -1;
        isSolved_ = isFailed_ = false;
        lastSolved_ = lastWrong_ = -1;
        pressed_ = Button::None;
        // (In game 14: as the puzzle starts, resumed or not, the first film, when named, starts at once; the second
        // waits for a drop.)
        startFilm(e, firstFilm_);
        stopFilm(dropFilm_);
        const std::string key = keptKey(e);
        const bool resume = keeps_ && resumeFlag_ != kNoFlag && e.flag(resumeFlag_, 1) && e.remembered(key + "kept") == 1;
        if (resume) {
            restore(e);
            return;
        }
        e.remembered(key + "kept") = 0;
        for (size_t i = 0; i < defined_; ++i) setValueOf(e, pieces_[i].value, 0);
        setPlaced(e, 0);
        flagOnChange(e, solvedFlag_, false, lastSolved_);
        flagOnChange(e, wrongFlag_, false, lastWrong_);
    }
    // The number of the piece in use under the point, the one in front if several.
    int16_t pieceUnder(int32_t x, int32_t y) const {
        int16_t found = -1;
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            if (!p.inUse || p.locked || int16_t(i) == held_ || !p.live.contains(x, y)) continue;
            const bool needsScoop = p.drag.empty() || !p.scoops.empty();
            const bool fits = scoop_ >= 0 && (p.scoops.empty() || std::find(p.scoops.begin(), p.scoops.end(), scoop_) != p.scoops.end());
            if (p.closeArt.empty() && needsScoop && !fits) continue;
            found = int16_t(i);  // (later pieces are drawn in front)
        }
        return found;
    }
    int32_t carried() const { return scoop_ >= 0 ? std::max<int32_t>(scoops_[size_t(scoop_)].amount, 1) : 1; }
    void take(Engine& e, int16_t i) {
        Piece& p = pieces_[size_t(i)];
        // A piece taken back out of a zone is taken out of its count; a copy goes away.
        if (p.inZone >= 0) {
            count(e, p.inZone, p.source, -1);
            addValueOf(e, p.value, -1);
            setPlaced(e, placedCount_ - 1);
            p.inZone = -1;
            if (size_t(i) >= defined_) {
                p.inUse = false;
                return;
            }
        }
        held_ = i;
        takeSound_.play(e);
    }
    bool overButton(int32_t x, int32_t y) const {
        return (!clearSpot_.empty() && clearSpot_.contains(x, y)) ||
               (!submitSpot_.empty() && submitSpot_.contains(x, y) && placedCount_ >= int32_t(needed_));
    }
    // (Games 14 and 15) The zone the piece in hand would go into at a point: of the zones that hold the point, have
    // room (fewer in them than their capacity, or their byte after the fill kind 0), take the piece (its zone is
    // theirs, or -1) and, where the record's in-order flag is set, are numbered as many as the zones filled so far, the
    // last in the record's order; -1 for none.
    int16_t zoneFor(int32_t x, int32_t y) const {
        if (held_ < 0) return -1;
        const Piece& heldPiece = pieces_[size_t(held_)];
        int16_t found = -1;
        for (size_t i = 0; i < zones_.size(); ++i) {
            const Zone& z = zones_[i];
            if (inOrder_ && int32_t(i) != filledZones_) continue;
            if (z.held >= int32_t(z.capacity) && z.marksPlaced) continue;
            if (!z.area.contains(x, y)) continue;
            if (heldPiece.zone != -1 && heldPiece.zone != int16_t(i)) continue;
            found = int16_t(i);
        }
        return found;
    }
    void drop(Engine& e, int32_t x, int32_t y) {
        // (Games 14 and 15: into the zone the pointer is over, see zoneFor; over none, the piece goes back.)
        const int16_t target = zoneFor(x, y);
        if (target < 0) {
            Piece& p = pieces_[size_t(held_)];
            p.live = p.dest;
            p.inZone = -1;
            held_ = -1;
            return;
        }
        place(e, held_, target, x, y);
        scoop_ = -1;  // (the scoop is emptied by the drop and put back)
        startDropFilm(e);
    }
    // (In game 14: the record's second film starts from its start after each drop into a zone, its sound and its
    // placing; it is drawn at its place under the pieces while it plays, and a click meanwhile does nothing.)
    void startDropFilm(Engine& e) { startFilm(e, dropFilm_); }
    void stopFilm(Film& f) {
        f.video.reset();
        f.picture.reset();
    }
    // Starts one of the record's films from its first frame (none when it is not named or cannot be opened).
    void startFilm(Engine& e, Film& f) {
        stopFilm(f);
        if (f.name.empty()) return;
        try {
            f.video = e.resources().video(f.name);
        } catch (const Error& ex) {
            e.log("build puzzle: film " + f.name + " could not be opened: " + ex.what());
            f.video.reset();
        }
        if (!f.video || f.video->frameCount() == 0) {
            f.video.reset();
            return;
        }
        f.startMs = e.totalTimeMs();
        f.shown = -1;
    }
    // Steps a film; false once it has played through (or when none plays). (In game 14: the first film is opened with a
    // play count of 0, so at its last frame it goes back to its first, never ending.)
    bool stepFilm(Engine& e, Film& f) {
        if (!f.video) return false;
        uint32_t at = (e.totalTimeMs() - f.startMs) / std::max<uint32_t>(f.video->frameTimeMs(), 1);
        if (at >= f.video->frameCount()) {
            if (!f.loops) {
                stopFilm(f);
                return false;
            }
            at %= f.video->frameCount();
        }
        if (int64_t(at) != f.shown && e.drawing()) {
            try {
                f.picture = std::make_shared<const Surface>(toSurface(f.video->frame(at), true));
            } catch (const Error&) {
                stopFilm(f);
                return false;
            }
            f.shown = at;
        }
        return true;
    }
    void place(Engine& e, int16_t i, int16_t zoneAt, int32_t x, int32_t y) {
        Zone& zone = zones_[size_t(zoneAt)];
        int16_t placedAt = i;
        if (zone.fill != kFillAbsorb) {
            if (pieces_[size_t(i)].kind != kUsedUp) {
                placedAt = copyOf(i);
                Piece& original = pieces_[size_t(i)];
                original.live = original.dest;
                original.inZone = -1;
                held_ = -1;
                if (placedAt < 0) return;
            }
            pieces_[size_t(placedAt)].inZone = zoneAt;
            pieces_[size_t(placedAt)].locked = zone.marksPlaced;
        }
        Piece& p = pieces_[size_t(placedAt)];
        const int32_t w = p.placed.width(), h = p.placed.height();
        if (!p.placedDest.empty()) {
            p.live = p.placedDest;
        } else if (zone.fill == kFillWhereDropped) {
            p.live = {x - w / 2, y - h / 2, x - w / 2 + w, y - h / 2 + h};
        } else if (zone.fill == kFillAlongFoot) {
            p.live = {zone.area.left, zone.area.bottom - h, zone.area.left + w, zone.area.bottom};
        } else {
            p.live = p.kind == kUsedUp ? Rect{} : p.dest;  // taken in: a used-up piece is gone, any other goes back
        }
        count(e, zoneAt, p.source, carried());
        // (Games 14 and 15: a zone holding its capacity or more after a drop counts one more zone filled, which the
        // in-order flag follows; see zoneFor.)
        if (zone.held >= int32_t(zone.capacity)) ++filledZones_;
        addValueOf(e, p.value, carried());
        dropSound_.play(e);
        held_ = -1;
        setPlaced(e, placedCount_ + 1);
        const bool solved = isRight();
        flagOnChange(e, solvedFlag_, solved, lastSolved_);
        if (keeps_) keep(e);
        if (!endsByItself_) return;  // (waits to be handed in, so that a wrong mix can be emptied first)
        if (solved && placedCount_ >= int32_t(needed_)) {
            isSolved_ = true;
            state = State::Trigger;
        } else if (!solved && placedCount_ > int32_t(needed_)) {
            isFailed_ = true;
            state = State::Trigger;
        }
    }
    int16_t copyOf(int16_t i) {
        for (size_t k = defined_; k < pieces_.size(); ++k) {
            if (pieces_[k].inUse) continue;
            pieces_[k] = pieces_[size_t(i)];
            pieces_[k].inZone = -1;
            pieces_[k].locked = false;
            pieces_[k].inUse = true;
            return int16_t(k);
        }
        return -1;
    }
    void count(Engine& e, int16_t zoneAt, int16_t piece, int32_t delta) {
        Zone& z = zones_[size_t(zoneAt)];
        z.held += delta;
        for (size_t g = 0; g < z.recipe.size(); ++g) {
            if (z.recipe[g].piece != piece) continue;
            z.counts[g] += delta;
            return;
        }
        z.wrong += delta;  // nothing in the recipe wanted it
        int32_t wrong = 0;
        for (const Zone& each : zones_) wrong += each.wrong;
        flagOnChange(e, wrongFlag_, wrong > 0, lastWrong_);
    }
    bool isRight() const {
        for (const Zone& z : zones_) {
            if (z.wrong != 0) return false;
            for (size_t g = 0; g < z.recipe.size(); ++g) {
                const Ingredient& want = z.recipe[g];
                // (As in the original: mode 2 wants at least so many, mode 0 exactly so many; any
                // other mode is never right.)
                if (want.mode == 2 ? z.counts[g] < want.quantity : want.mode == 0 ? z.counts[g] != want.quantity : true) return false;
            }
        }
        return true;
    }
    void handIn() {
        if (isRight()) {
            if (solved_.change.scene != kNoScene) {
                isSolved_ = true;
                state = State::Trigger;
            }
        } else if (failed_.change.scene != kNoScene) {
            isFailed_ = true;
            state = State::Trigger;
        }
    }
    void clear(Engine& e) {
        for (Zone& z : zones_) {
            z.wrong = z.held = 0;
            std::fill(z.counts.begin(), z.counts.end(), 0);
        }
        for (size_t i = 0; i < pieces_.size(); ++i) {
            Piece& p = pieces_[i];
            p.inZone = -1;
            p.locked = false;
            if (i >= defined_) {
                p.inUse = false;
                continue;
            }
            p.live = p.dest;
            setValueOf(e, p.value, 0);
        }
        held_ = closeUp_ = scoop_ = -1;
        filledZones_ = 0;
        setPlaced(e, 0);
        flagOnChange(e, solvedFlag_, false, lastSolved_);
        flagOnChange(e, wrongFlag_, false, lastWrong_);
        if (keeps_) keep(e);
    }
    void press(Engine& e, Button b) {
        pressed_ = b;
        (b == Button::Submit ? submitSound_ : clearSound_).play(e);
        pressedUntilMs_ = e.totalTimeMs() + (b == Button::Submit ? 500 : 300);
    }
    // The puzzle's flags are written only when what they say changes.
    static void flagOnChange(Engine& e, int16_t label, bool value, int& last) {
        if (label == kNoFlag || last == int(value)) return;
        last = int(value);
        e.setFlag(label, value ? 1 : 0);
    }
    void setPlaced(Engine& e, int32_t n) {
        placedCount_ = std::max(0, n);
        if (countValue_ != kNone) e.setValue(countValue_, placedCount_);
    }
    static void setValueOf(Engine& e, int16_t value, int32_t v) {
        if (value >= 0 && value != kNone) e.setValue(size_t(value), v);
    }
    static void addValueOf(Engine& e, int16_t value, int32_t delta) {
        if (value < 0 || value == kNone) return;
        const double was = e.value(size_t(value));
        e.setValue(size_t(value), (was == kNoValue ? 0 : was) + delta);
    }
    // The board kept between visits: which pieces are where and in which zone, the zones' counts, the number placed.
    void keep(Engine& e) {
        const std::string key = keptKey(e);
        e.remembered(key + "kept") = 1;
        e.remembered(key + "placed") = placedCount_;
        int32_t n = 0;
        for (const Piece& p : pieces_) {
            if (!p.inUse) continue;
            const std::string at = key + "piece " + std::to_string(n++) + " ";
            e.remembered(at + "source") = p.source;
            e.remembered(at + "zone") = p.inZone;
            e.remembered(at + "left") = p.live.left;
            e.remembered(at + "top") = p.live.top;
            e.remembered(at + "right") = p.live.right;
            e.remembered(at + "bottom") = p.live.bottom;
        }
        e.remembered(key + "pieces") = n;
        for (size_t z = 0; z < zones_.size(); ++z) {
            e.remembered(key + "zone " + std::to_string(z) + " wrong") = zones_[z].wrong;
            for (size_t g = 0; g < zones_[z].counts.size(); ++g) {
                e.remembered(key + "zone " + std::to_string(z) + " " + std::to_string(g)) = zones_[z].counts[g];
            }
        }
    }
    void restore(Engine& e) {
        const std::string key = keptKey(e);
        const int32_t n = e.remembered(key + "pieces");
        for (int32_t k = 0; k < n; ++k) {
            const std::string at = key + "piece " + std::to_string(k) + " ";
            const int32_t source = e.remembered(at + "source");
            if (source < 0 || size_t(source) >= defined_) continue;
            int16_t i = int16_t(k);
            if (size_t(k) >= defined_) i = copyOf(int16_t(source));
            if (i < 0) break;
            Piece& p = pieces_[size_t(i)];
            p.inZone = int16_t(e.remembered(at + "zone"));
            p.locked = p.inZone >= 0 && size_t(p.inZone) < zones_.size() && zones_[size_t(p.inZone)].marksPlaced;
            p.live = {e.remembered(at + "left"), e.remembered(at + "top"), e.remembered(at + "right"), e.remembered(at + "bottom")};
        }
        for (size_t z = 0; z < zones_.size(); ++z) {
            Zone& zone = zones_[z];
            zone.wrong = e.remembered(key + "zone " + std::to_string(z) + " wrong");
            zone.held = zone.wrong;
            for (size_t g = 0; g < zone.counts.size(); ++g) {
                zone.counts[g] = e.remembered(key + "zone " + std::to_string(z) + " " + std::to_string(g));
                zone.held += zone.counts[g];
            }
        }
        placedCount_ = e.remembered(key + "placed");
        flagOnChange(e, solvedFlag_, isRight(), lastSolved_);
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (!main_) main_ = e.resources().image(image_);
        if (!alt_) alt_ = altImage_.empty() || !e.resources().has(altImage_) ? main_ : e.resources().image(altImage_);
        // (In game 14: the second film while it plays, then the first, then the pieces over them.)
        for (const Film* f : {&dropFilm_, &firstFilm_}) {
            if (f->video && f->picture) e.draw({kPuzzleZ, f->picture, f->picture->bounds(), f->place.left, f->place.top});
        }
        for (size_t i = 0; i < scoops_.size(); ++i) {
            if (int16_t(i) == scoop_ || scoops_[i].art.empty()) continue;
            e.draw({kPuzzleZ, alt_, scoops_[i].art, scoops_[i].dest.left, scoops_[i].dest.top});
        }
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            if (!p.inUse || p.live.empty() || int16_t(i) == held_ || int16_t(i) == closeUp_) continue;
            const bool inZone = p.inZone >= 0;
            const Rect& art = inZone ? p.placed : p.art;
            if (art.empty()) continue;
            e.draw({kPuzzleZ + 1 + int32_t(i), inZone || !shelfFromMain_ ? alt_ : main_, art, p.live.left, p.live.top});
        }
        const int32_t top = kPuzzleZ + 2 + int32_t(pieces_.size());
        bool allFull = !doneArt_.empty();
        for (const Zone& z : zones_) allFull = allFull && z.held >= int32_t(z.capacity);
        if (allFull) e.draw({top, alt_, doneArt_, doneDest_.left, doneDest_.top});
        drawCounter(e, top);
        if (pressed_ != Button::None) {
            const Rect& art = pressed_ == Button::Submit ? submitArt_ : clearArt_;
            const Rect& at = pressed_ == Button::Submit ? submitSpot_ : clearSpot_;
            if (!art.empty()) e.draw({top + 1, main_, art, at.left, at.top});
        }
        if (closeUp_ >= 0) drawCloseUp(e, top + 2);
        // What is carried: a scoop shows itself full while it carries something.
        const Rect* carriedArt = nullptr;
        if (scoop_ >= 0) {
            const Scoop& s = scoops_[size_t(scoop_)];
            if (held_ >= 0) carriedArt = &s.full[pieces_[size_t(held_)].fullLook == 0 ? 0 : 1];
            if (!carriedArt || carriedArt->empty()) carriedArt = &s.art;
        } else if (held_ >= 0) {
            carriedArt = &pieces_[size_t(held_)].drag;
        }
        int32_t x = 0, y = 0;
        if (carriedArt && !carriedArt->empty() && e.pointerInView(x, y)) {
            e.draw({top + 3, alt_, *carriedArt, x - carriedArt->width() / 2, y - carriedArt->height() / 2});
        }
    }
    void drawCounter(Engine& e, int32_t z) {
        if (counterValue_ == kNone) return;
        const double v = e.value(counterValue_);
        const int32_t shown = v == kNoValue || v < 0 ? 0 : int32_t(v);
        int32_t x = counterX_;
        for (char c : std::to_string(shown)) {
            const Rect& art = digits_[size_t(c - '0')];
            e.draw({z, main_, art, x, counterY_});
            x += art.width() + counterGap_;
        }
    }
    void drawCloseUp(Engine& e, int32_t z) {
        const Piece& p = pieces_[size_t(closeUp_)];
        std::shared_ptr<const Surface> from = shelfFromMain_ ? main_ : alt_;
        if (!p.closeImage.empty() && e.resources().has(p.closeImage)) from = e.resources().image(p.closeImage);
        Rect dest = p.closeDest;
        if (dest.empty()) {  // (none given: in the middle of the view)
            const Rect& view = e.boot().viewport;
            const int32_t w = p.closeArt.width(), h = p.closeArt.height();
            dest = {(view.width() - w) / 2, (view.height() - h) / 2, (view.width() - w) / 2 + w, (view.height() - h) / 2 + h};
        }
        e.draw({z, from, p.closeArt, dest.left, dest.top});
    }

    std::string image_, altImage_;
    bool shelfFromMain_ = false, keeps_ = false, endsByItself_ = false;
    int16_t resumeFlag_ = kNoFlag, pieceShape_ = 0, heldShape_ = 0, wrongFlag_ = kNoFlag, solvedFlag_ = kNoFlag;
    int16_t thirdShape_ = 0;     // the pointer with a piece in hand over no zone that takes it (unlit)
    bool inOrder_ = false;       // a piece goes only into the zone numbered as many as the zones filled so far
    int32_t filledZones_ = 0;    // (counted as the original does: see place)
    uint16_t needed_ = 0, countValue_ = kNone;
    Rect submitArt_, submitSpot_, clearArt_, clearSpot_, doneArt_, doneDest_;
    SpokenSoundBlock submitSound_, clearSound_, scoopSound_, takeSound_, dropSound_, notebookSound_, putSound_;
    std::vector<Zone> zones_;
    std::vector<Scoop> scoops_;
    std::vector<Piece> pieces_;
    size_t defined_ = 0;
    uint8_t counterValue_ = kNone;
    std::array<Rect, 10> digits_{};
    int32_t counterX_ = 0, counterY_ = 0, counterGap_ = 0;
    SceneAndFlag solved_, failed_;
    std::vector<WayOut> ways_;

    std::shared_ptr<const Surface> main_, alt_;
    Film firstFilm_, dropFilm_;
    int16_t held_ = -1, closeUp_ = -1, scoop_ = -1;
    int way_ = -1, lastSolved_ = -1, lastWrong_ = -1;
    int32_t placedCount_ = 0;
    bool isSolved_ = false, isFailed_ = false;
    Button pressed_ = Button::None;
    uint32_t pressedUntilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/build.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool nextClick(int32_t& x, int32_t& y, bool handIn = true) const;
    bool pointOn(int16_t i, int32_t& x, int32_t& y) const;
    static bool middleOf(const Rect& r, int32_t& x, int32_t& y);
#endif
};

// The build puzzle (type 166), game 17's: pieces on a shelf (or already in place) taken up and put into zones, each
// zone holding so many and wanting a recipe of pieces. A piece that is a source leaves a copy where it is put and goes
// back; one that moves goes itself; one of a third kind only shows a close-up. A piece can also come from the inventory
// (the item in hand). Put into a full zone that does not lock, a piece sends the one there back to the shelf; a click
// off every zone puts the held piece back. After each drop the win test runs (every recipe met; off when the record
// says so), else the second outcome's count test. A piece's flag is set while it is placed, and its game value goes up
// and down with it. With a name, the board is kept under it between visits (the trap's is read by the Goldberg record,
// type 208). Scoops (none in game 17's records) and the two films (none named) are read and not run.
// (Game 18's, the same, but: a number after the pointers, the layer it is drawn at; each piece with an area
// of its own to be clicked by on the shelf (its place's if none; in a zone its place), and a flag without which it is
// left out; and a piece with no start zone starts in the zone it fits if its own flag is set, so that the dress-up
// keeps the doll as it was left.)
class DropTestBuildPuzzle : public Puzzle {
public:
    explicit DropTestBuildPuzzle(bool pieceFlags = false) : pieceFlags_(pieceFlags) {}
    void read(In& in) override {
        image_ = in.name();
        image2_ = in.name();
        shelfFromFirst_ = in.u8() == 1;
        key_ = in.name();
        winSwitch_ = in.u16();
        countTest_ = in.u8() != 0;
        countValue_ = in.u16();
        in.name();  // (two films and their places: none in game 17's records)
        rectAsWritten(in);
        in.name();
        rectAsWritten(in);
        takeShape_ = in.u16();
        dropShape_ = in.u16();
        closeShape_ = in.u16();
        if (pieceFlags_) layer_ = int32_t(in.u32());  // (game 18: the layer it is drawn at)
        zones_.resize(size_t(std::max<int16_t>(in.s16(), 0) / 2));
        for (Zone& z : zones_) {
            z.area = rectAsWritten(in);
            z.hint = rectAsWritten(in);
            z.capacity = in.u16();
            in.u8();
            z.mode = in.u8();
            z.locks = in.u8() != 0;
            z.recipe.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Ingredient& g : z.recipe) {
                g.piece = in.u16();
                g.needed = in.u8();
                g.mode = in.u8();
            }
        }
        const int16_t scoops = in.s16();
        for (int16_t i = 0; i < scoops; ++i) {
            for (int k = 0; k < 4; ++k) rectAsWritten(in);
            in.u8();
        }
        if (scoops > 0) scoopSound_.read(in);
        first_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (size_t i = 0; i < first_.size(); ++i) {
            Piece& p = first_[i];
            p.r[0] = rectAsWritten(in);
            p.startZone = in.s16();
            for (int k = 1; k < 7; ++k) {
                p.r[size_t(k)] = rectAsWritten(in);
                if (k == 1 && pieceFlags_) p.hit = rectAsWritten(in);
            }
            p.kind = in.u8();
            p.fits = in.s16();
            p.value = in.u16();
            if (pieceFlags_) p.available = in.s16();
            p.flag = in.s16();
            p.item = in.u16();
            const int16_t n = in.s16();
            if (n > 0) {
                for (int16_t k = 0; k + 1 < n; ++k) in.u16();
                in.u16();
            }
            if (p.r[2].empty()) p.r[2] = p.r[0];
            if (p.r[3].empty()) p.r[3] = p.r[2];
            p.order = int(i);
        }
        for (SpokenSoundBlock& s : sounds_) s.read(in);
        wrongFlag_ = in.u16();
        solvedFlag_ = in.u16();
        won_.read(in);
        second_.read(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run && held_ < 0 ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || !engine_) return -1;
        pointerX_ = x, pointerY_ = y;
        const Hover h = hover(*engine_, x, y);
        if (held_ >= 0 || h.inventory >= 0) return h.zone >= 0 && closeUp_ < 0 ? dropShape_ : closeShape_;
        if (h.piece >= 0) return takeShape_;
        if (held_ < 0) {
            if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_) return false;
        pointerX_ = x, pointerY_ = y;
        const Hover h = hover(e, x, y);
        const bool holding = held_ >= 0 || h.inventory >= 0;
        if (holding && !(h.piece >= 0 && pieces_[size_t(h.piece)].kind == kLookOnly)) {
            if (held_ >= 0 && pieces_[size_t(held_)].r[1].empty() && h.zone < 0) return true;
            if (h.zone >= 0) {
                sounds_[1].play(e);
                int dragged = held_;
                if (h.inventory >= 0) {
                    dragged = h.inventory;
                    e.removeItem(int16_t(pieces_[size_t(dragged)].item));
                }
                drop(e, dragged, h.zone, h.piece, x, y);
                if (ending_) return true;
            } else {
                if (closeUp_ < 0) sounds_[3].play(e);
                if (h.inventory < 0 && held_ >= 0) {
                    shelve(e, held_);
                    held_ = -1;
                }
            }
            if (h.piece >= 0 && held_ < 0) takeUp(e, h.piece);
            keep(e);
            return true;
        }
        if (h.piece >= 0) {
            takeUp(e, h.piece);
            keep(e);
            return true;
        }
        if (held_ >= 0) return true;
        for (const ExitZone& z : exits_) {
            if (z.area.contains(x, y)) {
                keep(e);
                z.outcome.apply(e);
                finish();
                return true;
            }
        }
        return false;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            begin(e);
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (ending_->sound.playing(e)) return;
            makeEnding(e, ending_->change);
            finish();
            return;
        }
        draw(e);
    }

private:
    static constexpr int kMoves = 1, kLookOnly = 3;
    static constexpr int kResting = 0, kHeld = 1, kShown = 2;
    struct Ingredient {
        uint16_t piece = 0;
        uint8_t needed = 0, mode = 0;
        int count = 0;
    };
    struct Zone {
        Rect area, hint;
        uint16_t capacity = 1;
        uint8_t mode = 0;
        bool locks = false;
        std::vector<Ingredient> recipe;
        int count = 0;
    };
    struct Piece {
        std::array<Rect, 7> r{};
        int16_t startZone = -1, fits = -1, flag = -1, available = -1;
        Rect hit;  // (game 18: where it is clicked on the shelf)
        uint8_t kind = 1;
        uint16_t value = 0xFFFF, item = 0xFFFF;
        int order = 0, zone = -1, state = kResting;
        bool locked = false, inUse = true;
        Rect place;
    };
    struct Hover {
        int zone = -1, piece = -1, inventory = -1;
    };
    const std::shared_ptr<const Surface>& shelfPicture() const { return shelfFromFirst_ || !picture2_ ? picture_ : picture2_; }
    bool fitsZone(const Piece& p, size_t z) const {
        if (p.fits == -1) return true;
        if (p.fits == -2) return zones_[z].area.width() == p.r[0].width() && zones_[z].area.height() == p.r[0].height();
        return p.fits == int(z);
    }
    Hover hover(const Engine& e, int32_t x, int32_t y) const {
        Hover h;
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            if (p.inUse && p.item != 0xFFFF && p.zone < 0 && e.heldItem() == int16_t(p.item)) h.inventory = int(i);
        }
        const int holding = held_ >= 0 ? held_ : h.inventory;
        if (holding >= 0 && closeUp_ < 0) {
            for (size_t z = 0; z < zones_.size(); ++z) {
                const Zone& zone = zones_[z];
                if (!zone.area.contains(x, y)) continue;
                if (zone.count > int(zone.capacity) && zone.locks) continue;
                if (!fitsZone(pieces_[size_t(holding)], z)) continue;
                h.zone = int(z);
                break;
            }
        }
        if (h.zone >= 0) {
            const Zone& zone = zones_[size_t(h.zone)];
            if (zone.count >= int(zone.capacity)) {
                for (size_t i = 0; i < pieces_.size(); ++i) {
                    if (pieces_[i].inUse && pieces_[i].zone == h.zone && !pieces_[i].locked) {
                        h.piece = int(i);
                        break;
                    }
                }
            }
            return h;
        }
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            if (!p.inUse || p.locked || p.state == kHeld) continue;
            if (closeUp_ >= 0) {
                if (p.state != kShown || !p.r[5].contains(x, y)) continue;
            } else if (!(pieceFlags_ && p.zone < 0 && !p.hit.empty() ? p.hit : p.place).contains(x, y)) {
                continue;
            }
            if (holding >= 0 && p.zone >= 0 && p.fits != pieces_[size_t(holding)].fits && pieces_[size_t(holding)].fits != -1) continue;
            h.piece = int(i);
            break;
        }
        return h;
    }
    void count(Engine& e, Piece& p, int zone, int by) {
        Zone& z = zones_[size_t(zone)];
        z.count += by;
        bool listed = false;
        for (Ingredient& g : z.recipe) {
            if (g.piece == p.order) {
                g.count += by;
                listed = true;
            }
        }
        if (!listed && wrongFlag_ != 0xFFFF) e.setFlag({int16_t(wrongFlag_), uint8_t(by > 0 ? 1 : 0)});
        if (p.value != 0xFFFF) e.setResource(p.value, e.resource(p.value) + by);
        if (p.flag >= 0) e.setFlag({p.flag, uint8_t(by > 0 ? 1 : 0)});
        placed_ += by;
        if (countValue_ != 0xFFFF) e.setResource(countValue_, placed_);
    }
    // Out of its zone, its counts undone, back to its place on the shelf.
    void shelve(Engine& e, int i) {
        Piece& p = pieces_[size_t(i)];
        if (p.zone >= 0) count(e, p, p.zone, -1);
        p.zone = -1;
        p.locked = false;
        p.state = kResting;
        p.place = p.r[1];
    }
    void takeUp(Engine& e, int i) {
        Piece& p = pieces_[size_t(i)];
        if (scoopSound_.playing(e)) e.mixer().stop(scoopSound_.channel);
        sounds_[p.kind == kLookOnly ? 2 : 0].play(e);
        if (p.state == kResting && !p.r[4].empty()) {
            p.state = kShown;
            closeUp_ = i;
            return;
        }
        if (closeUp_ >= 0) {
            pieces_[size_t(closeUp_)].state = kResting;
            closeUp_ = -1;
        }
        if (p.kind == kLookOnly) return;
        p.state = kHeld;
        held_ = i;
        if (p.zone >= 0) {
            count(e, p, p.zone, -1);
            p.zone = -1;
            p.locked = false;
        }
    }
    Rect placeIn(const Piece& p, const Zone& z, int32_t x, int32_t y) const {
        if (!p.r[6].empty()) return p.r[6];
        const int32_t w = p.r[3].width(), h = p.r[3].height();
        if (z.mode == 1) return {x - w / 2, y - h / 2, x - w / 2 + w, y - h / 2 + h};
        if (z.mode == 2) return {z.area.left, z.area.bottom - h, z.area.left + w, z.area.bottom};
        return {};
    }
    void drop(Engine& e, int dragged, int zone, int occupant, int32_t x, int32_t y) {
        Zone& z = zones_[size_t(zone)];
        int at = dragged;
        if (pieces_[size_t(dragged)].kind != kMoves) {
            Piece copy = pieces_[size_t(dragged)];
            pieces_.push_back(copy);
            at = int(pieces_.size()) - 1;
            Piece& source = pieces_[size_t(dragged)];
            source.state = kResting;
            source.place = source.r[1];
        }
        Piece& p = pieces_[size_t(at)];
        p.place = placeIn(p, z, x, y);
        p.zone = zone;
        p.state = kResting;
        count(e, p, zone, +1);
        if (!z.locks && z.count > int(z.capacity) && occupant >= 0 && occupant != at) shelve(e, occupant);
        if ((p.kind == 0 || p.kind == kMoves) && (z.mode == 0 || z.locks)) p.locked = true;
        held_ = -1;
        e.setHeldItem(-1);
        if (winSwitch_ != 0xFFFF && won()) {
            if (solvedFlag_ != 0xFFFF) e.setFlag({int16_t(solvedFlag_), 1});
            end(e, won_);
        } else {
            if (solvedFlag_ != 0xFFFF) e.setFlag({int16_t(solvedFlag_), 0});
            if (winSwitch_ != 0xFFFF && countTest_ && placed_ >= int16_t(winSwitch_)) end(e, second_);
        }
    }
    bool won() const {
        for (const Zone& z : zones_) {
            for (const Ingredient& g : z.recipe) {
                if (g.mode == 0 ? g.count != g.needed : g.mode == 2 ? g.count < g.needed : true) return false;
            }
        }
        return true;
    }
    void end(Engine& e, const SoundedOutcome& o) {
        keep(e);
        if (o.flag.label != kNoFlag) e.setFlag(o.flag);
        o.sound.play(e);
        ending_ = &o;
        handOverEnding(e, o.change, o.sound);
    }
    void begin(Engine& e) {
        if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
        if (!image2_.empty() && e.resources().has(image2_)) picture2_ = e.resources().image(image2_);
        pieces_ = first_;
        if (pieceFlags_) {
            pieces_.erase(std::remove_if(pieces_.begin(), pieces_.end(), [&](const Piece& p) { return p.available != kNoFlag && !e.flag(p.available, 1); }), pieces_.end());
            for (Piece& p : pieces_) {
                if (p.startZone < 0 && p.flag >= 0 && e.flag(p.flag, 1)) p.startZone = p.fits;
            }
        }
        for (Zone& z : zones_) {
            z.count = 0;
            for (Ingredient& g : z.recipe) g.count = 0;
        }
        placed_ = 0;
        held_ = closeUp_ = -1;
        ending_ = nullptr;
        if (wrongFlag_ != 0xFFFF) e.setFlag({int16_t(wrongFlag_), 0});
        if (solvedFlag_ != 0xFFFF) e.setFlag({int16_t(solvedFlag_), 0});
        if (!restore(e)) {
            for (Piece& p : pieces_) {
                p.place = p.r[1];
                if (p.startZone < 0 || size_t(p.startZone) >= zones_.size()) continue;
                const Zone& z = zones_[size_t(p.startZone)];
                p.place = z.mode == 2 ? Rect{z.area.left, z.area.bottom - p.r[0].height(), z.area.left + p.r[0].width(), z.area.bottom} : z.area;
                p.zone = p.startZone;
                zones_[size_t(p.zone)].count += 1;
                for (Ingredient& g : zones_[size_t(p.zone)].recipe) g.count += g.piece == p.order ? 1 : 0;
                ++placed_;
            }
        }
        keep(e);
    }
    // The board kept under the record's name: each piece's order, zone, place, state and lock (copies included).
    void keep(Engine& e) const {
        if (key_.empty()) return;
        std::string out;
        for (const Piece& p : pieces_) {
            out += std::to_string(p.order) + "," + std::to_string(p.zone) + "," + std::to_string(p.place.left) + "," + std::to_string(p.place.top) + "," +
                   std::to_string(p.place.right) + "," + std::to_string(p.place.bottom) + "," + std::to_string(p.state == kHeld ? kResting : p.state) +
                   "," + std::to_string(p.locked ? 1 : 0) + ";";
        }
        e.keptText("board " + key_) = out;
    }
    bool restore(Engine& e) {
        if (key_.empty()) return false;
        const std::string kept = e.keptText("board " + key_);
        if (kept.empty()) return false;
        std::vector<Piece> back;
        std::stringstream in(kept);
        for (std::string part; std::getline(in, part, ';');) {
            int order = 0, zone = -1, st = 0, locked = 0;
            Rect r;
            if (std::sscanf(part.c_str(), "%d,%d,%d,%d,%d,%d,%d,%d", &order, &zone, &r.left, &r.top, &r.right, &r.bottom, &st, &locked) != 8) return false;
            if (order < 0 || size_t(order) >= first_.size()) return false;
            Piece p = first_[size_t(order)];
            p.zone = zone, p.place = r, p.state = st == kShown ? kResting : st, p.locked = locked != 0;
            back.push_back(p);
        }
        pieces_ = back;
        for (const Piece& p : pieces_) {
            if (p.zone < 0 || size_t(p.zone) >= zones_.size()) continue;
            zones_[size_t(p.zone)].count += 1;
            for (Ingredient& g : zones_[size_t(p.zone)].recipe) g.count += g.piece == p.order ? 1 : 0;
            ++placed_;
        }
        return true;
    }
    void draw(Engine& e) {
        if (!picture_) return;
        const auto& shelf = shelfPicture();
        for (const Piece& p : pieces_) {
            if (!p.inUse || p.zone >= 0 || p.state != kResting || p.r[0].empty() || p.place.empty() || !shelf) continue;
            e.draw({layer(e), shelf, p.r[0], p.place.left, p.place.top});
        }
        for (const Piece& p : pieces_) {
            if (!p.inUse || p.zone < 0 || zones_[size_t(p.zone)].mode == 0 || p.place.empty()) continue;
            e.draw({layer(e), picture_, p.r[3].empty() ? p.r[0] : p.r[3], p.place.left, p.place.top});
        }
        if (held_ >= 0 && closeUp_ < 0) {
            for (size_t z = 0; z < zones_.size(); ++z) {
                if (!zones_[z].hint.empty() && fitsZone(pieces_[size_t(held_)], z)) e.draw({layer(e) + 1, picture_, zones_[z].hint, zones_[z].area.left, zones_[z].area.top});
            }
        }
        for (const Piece& p : pieces_) {
            if (p.state == kShown && shelf) e.draw({layer(e) + 2, shelf, p.r[4], p.r[5].left, p.r[5].top});
        }
        if (held_ >= 0 && pointerX_ >= 0) {
            const Rect& art = pieces_[size_t(held_)].r[2];
            e.draw({layer(e) + 3, picture_, art, pointerX_ - art.width() / 2, pointerY_ - art.height() / 2});
        }
    }
    std::string image_, image2_, key_;
    bool pieceFlags_ = false, shelfFromFirst_ = false, countTest_ = false;
    int32_t layer_ = 10;
    int32_t layer(const Engine& e) const { return e.has(Feature::puzzleLayer10) ? layer_ : kPuzzleZ; }
    uint16_t winSwitch_ = 0xFFFF, countValue_ = 0xFFFF, takeShape_ = 0, dropShape_ = 0, closeShape_ = 0, wrongFlag_ = 0xFFFF, solvedFlag_ = 0xFFFF;
    std::vector<Zone> zones_;
    std::vector<Piece> first_, pieces_;
    SpokenSoundBlock scoopSound_;
    std::array<SpokenSoundBlock, 4> sounds_{};  // (take up, put in a zone, a close-up only, put back)
    SoundedOutcome won_, second_;
    ExitZones exits_;
    int held_ = -1, closeUp_ = -1, placed_ = 0;
    const SoundedOutcome* ending_ = nullptr;
    std::shared_ptr<const Surface> picture_, picture2_;
    const Engine* engine_ = nullptr;
    mutable int32_t pointerX_ = -1, pointerY_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/build.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    Rect nextClick() const;
#endif
};

// The Goldberg record (type 208), game 17's: no puzzle of its own, it reads the board a build puzzle keeps under a name
// (the trap's) and takes the first of its outcomes whose every listed zone holds the listed piece (-1: none); that
// outcome's film is put on the named stream, with the first flag set. Unless the first outcome was taken (none taken
// included), the second flag is set as well. It runs once.
class GoldbergPuzzle : public Puzzle {
public:
    void read(In& in) override {
        key_ = in.name();
        first_.label = in.s16();
        first_.value = in.u8();
        other_.label = in.s16();
        other_.value = in.u8();
        stream_ = in.name();
        outcomes_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Outcome& o : outcomes_) {
            const int16_t n = in.s16();
            for (int16_t i = 0; i < n; ++i) {
                const int16_t zone = in.s16();
                o.wants[zone] = in.s16();
            }
            o.film = in.name();
        }
    }
    void execute(Engine& e) override {
        // The board: zone to piece, as the build puzzle keeps it (pieces in no zone left out; a later one in the
        // same zone in place of an earlier).
        std::map<int, int> board;
        std::stringstream in(e.keptText("board " + key_));
        for (std::string part; std::getline(in, part, ';');) {
            int piece = 0, zone = -1;
            if (std::sscanf(part.c_str(), "%d,%d", &piece, &zone) == 2 && zone >= 0) board[zone] = piece;
        }
        int chosen = -1;
        if (!e.keptText("board " + key_).empty()) {
            for (size_t i = 0; i < outcomes_.size() && chosen < 0; ++i) {
                bool all = true;
                for (const auto& [zone, piece] : outcomes_[i].wants) {
                    const auto at = board.find(zone);
                    all = all && (piece == -1 ? at == board.end() : at != board.end() && at->second == piece);
                }
                if (all) chosen = int(i);
            }
        }
        if (chosen >= 0) {
            if (first_.label != kNoFlag) e.setFlag(first_);
            SceneChange to;
            to.scene = e.sceneNumberFor(outcomes_[size_t(chosen)].film);
            e.changeSceneOn(stream_, to);
        }
        if (chosen != 0 && other_.label != kNoFlag) e.setFlag(other_);
        e.log("goldberg " + key_ + ": outcome " + std::to_string(chosen) + (chosen >= 0 ? " " + outcomes_[size_t(chosen)].film : std::string()));
        finish();
    }

private:
    struct Outcome {
        std::map<int, int> wants;
        std::string film;
    };
    std::string key_, stream_;
    Flag first_, other_;
    std::vector<Outcome> outcomes_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/build.inc).
    void facts(std::vector<Fact>& out) const override;
    std::vector<std::pair<std::string, std::string>> namedScenes() const override;
#endif
};

}  // namespace

void detail::addBuildPuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"one-build", made<OneBuildPuzzle>},
        {"one-build/index-table", made<OneBuildPuzzle, true>},
        {"one-build/raycast-maze", made<OneBuildWithCounter>},
        {"one-build/phone-camera", made<OneBuildWithCounter, true>},
        {"multi-build", made<MultiBuildPuzzle>},
        {"multi-build/index-table", made<MultiBuildPuzzle, true>},
        {"multi-build/phone-camera", made<MultiBuildOrder>},
        {"build/standalone-camera", made<HandInBuildPuzzle>},
        {"build/character-boot-files", made<DropTestBuildPuzzle>},
        {"build/flat-archive", made<DropTestBuildPuzzle, true>},
        {"goldberg", made<GoldbergPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/build.inc"
#endif
