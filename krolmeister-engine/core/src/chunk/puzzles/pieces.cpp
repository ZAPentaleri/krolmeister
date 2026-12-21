// Part of the Krolmeister Project (2019-2026).

// The puzzles of pieces put in places: torn pictures, shapes, sliding tiles and blocks on grids, number squares, beads,
// shells, tiles, tangram pieces, rings stacked on poles, and pieces fitted to a thing turned to four views. Each is a
// general mechanic driven entirely by its record (DD-012); what each rests on is said with it.

#include "../records/records_internal.h"
#include "puzzle.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_set>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr double kNoValue = 9999;  // (a value of the game's table never set, as the engine keeps it)

// A scene change of 22 bytes: the change, then the word the original writes the game-wide sound mark from (which this
// engine keeps for game 14 only).
SceneChange readChangeAndMark(In& in) {
    SceneChange c = readSceneChange(in);
    in.skip(2);
    return c;
}

// A sound played with its words, the text table's under its name.
void playWithWords(Engine& e, const SoundRef& s) {
    if (silentName(s.name)) return;
    s.play(e);
    const std::string words = e.text(s.name);
    if (!words.empty()) e.showSpoken(words);
}

// A list of rectangles after their number.
std::vector<Rect> readRects(In& in) {
    std::vector<Rect> out(size_t(std::max<int16_t>(in.s16(), 0)));
    for (Rect& r : out) r = in.rect();
    return out;
}

// Square pieces of a torn picture, each in a place on a grid. A click on the middle of a piece takes it
// in hand; a click on a place with a piece in hand puts it there and takes up what was there; a click
// on a piece's top strip turns it. Solved when every place holds the piece wanted at the turn wanted.
//
// The clicks and the solved test follow the original's behavior. Pieces that count as alike
// are fixed groups of five numbers in the record, used only if the record's count of groups is not
// zero. In game 12: a turn is a quarter turn clockwise, the board is kept from visit to
// visit for as long as the original runs, and a piece in hand is drawn with its middle at the pointer.
class RippedLetterPuzzle : public Puzzle {
public:
    // placeGroups: game 14's: each place has a group, and a piece goes down only in a place of the group of the place
    // it belongs to by its own number (the original's arrays are rows of six; the piece's place is its row and column
    // there); pieces are never joined or moved together. An empty part of a place means the whole place. The way out
    // is refused with a piece in hand and comes after the places; the piece in hand is drawn with its written size
    // halved off the pointer and kept inside the view; a turn of the kind other than 1 goes 0 to 2, 1 to 2, 2 to 0
    // and leaves 3; the second answer is tried when the first fails on a turn, or on a piece where the record allows
    // it, and alike pieces are read on to the list's -1. The board is kept in the saved game's own table, a hole and
    // all while a piece is in hand (a save puts that piece in the first hole), starts again from the record's when
    // it holds a hole, and goes with solving and a new game; the end silences the take, put and turn channels.
    // The earlier forms: form 3 (games 2 to 4; game 2 in its
    // units) 6 x 4 places, no size bytes, no turn kind (pieces always turn a quarter), the four arrays as bytes, no
    // alike groups, second answer, picture in hand or pointer word; form 5 (games 5, 6) the same with the columns and
    // rows bytes, its arrays still in rows of six (a board narrower than six leaves the rest of each row unused);
    // form 7 (game 7) 30 places in rows of six as form 5's, the turn kind, byte arrays and a picture in hand (a flag
    // and its rect);
    // form 8 (game 8) the same with word arrays. Game 9 has the full read.
    // The rules of games 2 to 9: the way out only with nothing in hand; a sound only while its channel is quiet
    // (games 3 to 5 on); the piece in hand kept inside the view, or drawn as the record's picture in hand where it says
    // so; the parts show the hand (1) and the turning pointer (4), and nothing elsewhere, the way out 3 (game 2 the
    // same); the board is kept as it stands, and one found with an empty place starts again from the record's; solving
    // clears every kept board.
    explicit RippedLetterPuzzle(bool placeGroups = false, int shortForm = 0) : placeGroups_(placeGroups), form_(shortForm) {}
    Rect exitArea() const override { return state == State::Run && !((shortRecord() || placeGroups_) && held_ >= 0) ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return exitShape_; }
    void readWith(In& in, Engine& e) override {
        shortLayout_ = e.has(Feature::rippedLetterShortRecord);
        read(in);
    }
    void read(In& in) override {
        if (form_ != 0) {
            readShortRecord(in);
            return;
        }
        image_ = in.name();
        const uint8_t columns = in.u8(), rows = in.u8();
        columns_ = columns;
        count_ = std::min<size_t>(size_t(columns) * rows, kMost);
        for (Rect& r : source_) r = in.rect();
        for (Rect& r : place_) r = in.rect();
        turnPart_ = in.rect();
        takePart_ = in.rect();
        putPart_ = in.rect();
        turnKind_ = in.u16();
        for (int16_t& v : startPiece_) v = in.s16();
        for (int16_t& v : startTurn_) v = in.s16();
        groups_ = in.u16();
        for (int16_t& v : alike_) v = in.s16();
        if (placeGroups_) {
            for (int16_t& v : placeGroup_) v = in.s16();
        }
        for (auto& answer : wanted_) {
            if (&answer == &wanted_[1]) useSecond_ = in.u8() != 0;
            for (int16_t& v : answer.piece) v = in.s16();
            for (int16_t& v : answer.turn) v = in.s16();
        }
        in.skip(1 + 16);  // a picture of its own for a piece in hand: not used by the game seen
        takeSound_.readNormal(in);
        putSound_.readNormal(in);
        turnSound_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        exitShape_ = in.s16();
    }

    // The pointer, as the original sets it: with a piece in hand, the hand; otherwise, over a place, the turning
    // pointer over the strip that turns its piece (where pieces turn) and the hand, lit, over the middle that
    // takes it up; over the rest of the puzzle, the hand. (The exit's shape is the engine's usual one.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        if (shortRecord()) {
            const int32_t hand = 1, turn = 4;
            for (size_t i = 0; i < count_; ++i) {
                const Rect& at = place_[i];
                if (held_ >= 0) {
                    if (partOf(putPart_, at).contains(x, y)) return hand;
                } else if (piece_[i] >= 0) {
                    if (turnKind_ != 0 && partOf(turnPart_, at).contains(x, y)) return turn;
                    if (partOf(takePart_, at).contains(x, y)) return hand;
                }
            }
            return -1;
        }
        // (Game 14: numbers of its own table. With a piece in hand, 28 lit over the put part of a place of the piece's
        // group, 24 anywhere else (the way out too); with none, over each place in turn the turning pointer 25 over its
        // turn strip (where pieces turn) and 28 lit over its take part, a piece there or not; the way out then shows
        // its record's own.)
        if (placeGroups_) {
            for (size_t i = 0; i < count_; ++i) {
                const Rect& at = place_[i];
                if (held_ >= 0) {
                    if (partOf(putPart_, at).contains(x, y) && placeGroup_[homeOf(held_)] == placeGroup_[i]) return kOwnTableHand;
                } else {
                    if (turnKind_ != 0 && partOf(turnPart_, at).contains(x, y)) return kOwnTableTurn;
                    if (partOf(takePart_, at).contains(x, y)) return kOwnTableHand;
                }
            }
            return held_ >= 0 ? kOwnTableHeld : -1;
        }
        if (held_ < 0) {
            for (size_t i = 0; i < count_; ++i) {
                if (piece_[i] < 0) continue;
                const Rect& at = place_[i];
                if (turnKind_ != 0 && partOf(turnPart_, at).contains(x, y)) return kTurnShape;
                if (partOf(takePart_, at).contains(x, y)) return kHandShape;
            }
        }
        return kHandShape;
    }
    // (Game 14: its shapes are already of its own table; see partShape.)
    bool partShapeUntranslated() const override { return placeGroups_; }
    bool partLit(int32_t x, int32_t y) const override {
        if (shortRecord()) return true;
        if (placeGroups_) return partShape(x, y) == kOwnTableHand;
        if (held_ >= 0) return false;
        for (size_t i = 0; i < count_; ++i) {
            if (piece_[i] < 0) continue;
            const Rect& at = place_[i];
            if (turnKind_ != 0 && partOf(turnPart_, at).contains(x, y)) return false;
            if (partOf(takePart_, at).contains(x, y)) return true;
        }
        return false;
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        const auto leave = [&] {
            keep(e);
            leaving_ = true;
            state = State::Trigger;
            return true;
        };
        if (!placeGroups_ && exitSpot_.contains(x, y) && !(shortRecord() && held_ >= 0)) return leave();
        for (size_t i = 0; i < count_; ++i) {
            const Rect& at = place_[i];
            const auto within = [&](const Rect& part) { return partOf(part, at).contains(x, y); };
            if (held_ >= 0) {
                if (!within(putPart_)) continue;
                if (placeGroups_ && placeGroup_[homeOf(held_)] != placeGroup_[i]) continue;
                std::swap(held_, piece_[i]);
                std::swap(heldTurn_, turn_[i]);
                playMarked(e, putSound_);
            } else if (piece_[i] >= 0 && within(takePart_)) {
                held_ = piece_[i];
                heldFrom_ = i;
                heldTurn_ = turn_[i];
                piece_[i] = -1;
                playMarked(e, takeSound_);
            } else if (piece_[i] >= 0 && turnKind_ != 0 && within(turnPart_)) {
                static constexpr int16_t kHalfTurn[4] = {2, 2, 0, 3};
                if (placeGroups_ && turnKind_ != 1) turn_[i] = turn_[i] >= 0 && turn_[i] <= 3 ? kHalfTurn[turn_[i]] : turn_[i];
                else turn_[i] = int16_t((turn_[i] + (turnKind_ == 1 ? 1 : 2)) & 3);
                playMarked(e, turnSound_);
            } else {
                continue;
            }
            if (held_ < 0 && solvedNow()) {
                isSolved_ = true;
                solveSound_.play(e);
            }
            keep(e);
            return true;
        }
        if (placeGroups_ && held_ < 0 && exitSpot_.contains(x, y)) return leave();
        return false;
    }

    void execute(Engine& e) override {
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            const std::string key = keptKey(e);
            const bool kept = e.remembered(key) == 1;
            bool hole = false;
            for (size_t i = 0; i < count_; ++i) {
                piece_[i] = startPiece_[i];
                turn_[i] = int16_t(startTurn_[i] & 3);
                if (kept) {
                    const int32_t v = e.remembered(key + std::to_string(i));
                    piece_[i] = int16_t(v / 4 - 1);
                    turn_[i] = int16_t(v & 3);
                    hole = hole || piece_[i] < 0;
                }
            }
            // (Games 2 to 9 and game 14: a kept board with an empty place starts again from the record's.)
            if ((shortRecord() || placeGroups_) && hole) {
                for (size_t i = 0; i < count_; ++i) {
                    piece_[i] = startPiece_[i];
                    turn_[i] = int16_t(startTurn_[i] & 3);
                }
            }
            held_ = -1;
            isSolved_ = leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (placeGroups_) {
                for (const SoundRef* s : {&takeSound_, &putSound_, &turnSound_}) e.stopSound(s->channel);
            }
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (placeGroups_ && !isSolved_) keep(e);  // (the saved game's table follows the board, a save's placing undone)
        if (isSolved_ && !e.soundPlaying(solveSound_.channel)) {
            e.remembered(keptKey(e)) = 0;  // solved: a later visit starts afresh
            // (Game 12: solving one clears every kept board; games 2 to 9 and game 14 the same.)
            if (e.has(Feature::tornPictureSolvedClears) || shortRecord() || placeGroups_) e.forgetRemembered("torn picture ");
            state = State::Trigger;
        }
        for (size_t i = 0; i < count_; ++i) {
            if (piece_[i] >= 0) e.draw({kPuzzleZ, face(piece_[i], turn_[i]), {0, 0, source_[0].width(), source_[0].height()}, place_[i].left, place_[i].top});
        }
        int32_t x = 0, y = 0;
        if (held_ >= 0 && e.pointerInView(x, y)) {
            const auto picture = face(held_, heldTurn_);
            Rect from = picture->bounds();
            // (Game 7: where the record says so, its picture in hand is drawn in place of the piece, from the piece's
            // turned picture.)
            if (heldPicture_ && form_ >= 7) from = heldSource_;
            int32_t left = x - from.width() / 2, top = y - from.height() / 2;
            if (placeGroups_) {
                const Rect view = e.boot().viewport;
                const int32_t w = from.width() - 1, h = from.height() - 1;  // (the sizes as the record writes them)
                left = std::clamp(x - (w >> 1), 0, std::max(view.width() - 1 - w, 0));
                top = std::clamp(y - (h >> 1), 0, std::max(view.height() - 1 - h, 0));
            }
            // (Games 2 to 9: kept inside the view.)
            if (shortRecord()) {
                const Rect view = e.boot().viewport;
                left = std::clamp(left, 0, std::max(view.width() - from.width(), 0));
                top = std::clamp(top, 0, std::max(view.height() - from.height(), 0));
            }
            e.draw({kPuzzleZ + 1, picture, from, left, top});
        }
    }

private:
    static constexpr size_t kMost = 30;
    static constexpr int32_t kHandShape = 18, kTurnShape = 20;  // (the original's: the hand, and the turning pointer)
    // (game 14's own table: see partShape)
    static constexpr int32_t kOwnTableHand = 28, kOwnTableTurn = 25, kOwnTableHeld = 24;
    // (Game 14: the record's three sounds, the turn's and the two of a piece put into the grid, play only while
    // the main-rendering word is set and only if their channel is not playing already.)
    static void playMarked(Engine& e, const SoundRef& s) {
        if (e.has(Feature::soundsNeedRendering) && (!e.mainRendering() || e.soundPlaying(s.channel))) return;
        if (e.has(Feature::markedSoundsWaitChannel) && e.soundPlaying(s.channel)) return;
        s.play(e);
    }
    bool shortRecord() const { return form_ != 0 || shortLayout_; }
    void readShortRecord(In& in) {
        smallUnits_ = in.units.smallSizes();
        // (Game 2: the way out shows kind 3.)
        if (smallUnits_) exitShape_ = 3;
        image_ = in.name();
        size_t places = 24, gridColumns = 6, gridRows = 4;
        if (form_ >= 5) {
            const uint8_t columns = in.u8(), rows = in.u8();
            gridColumns = columns;
            gridRows = rows;
            count_ = std::min<size_t>(size_t(columns) * rows, kMost);
            if (form_ >= 7) places = 30;
        } else {
            count_ = 24;
        }
        for (size_t i = 0; i < places; ++i) source_[i] = in.rect();
        for (size_t i = 0; i < places; ++i) place_[i] = in.rect();
        turnPart_ = in.rect();
        takePart_ = in.rect();
        putPart_ = in.rect();
        turnKind_ = form_ >= 7 ? in.u16() : 1;
        const auto list = [&](std::array<int16_t, kMost>& to) {
            for (size_t i = 0; i < places; ++i) to[i] = form_ >= 8 ? in.s16() : int16_t(int8_t(in.u8()));
        };
        list(startPiece_);
        list(startTurn_);
        list(wanted_[0].piece);
        list(wanted_[0].turn);
        if (form_ >= 7) {
            heldPicture_ = in.u8() != 0;
            heldSource_ = in.rect();
        }
        takeSound_.readNormal(in);
        putSound_.readNormal(in);
        turnSound_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        count_ = std::min(count_, places);
        // (Forms 5 and 7: every array holds rows of six; the board is the first columns of the first rows, read row by
        // row.)
        if (form_ == 5 || form_ == 7) packRowsOfSix(std::min<size_t>(gridColumns, 6), std::min<size_t>(gridRows, places / 6));
    }
    void packRowsOfSix(size_t columns, size_t rows) {
        size_t k = 0;
        for (size_t r = 0; r < rows; ++r) {
            for (size_t c = 0; c < columns; ++c, ++k) {
                const size_t from = r * 6 + c;
                source_[k] = source_[from];
                place_[k] = place_[from];
                startPiece_[k] = startPiece_[from];
                startTurn_[k] = startTurn_[from];
                wanted_[0].piece[k] = wanted_[0].piece[from];
                wanted_[0].turn[k] = wanted_[0].turn[from];
            }
        }
        count_ = k;
    }
    int form_ = 0;
    bool shortLayout_ = false;
    bool smallUnits_ = false, heldPicture_ = false;
    Rect heldSource_;
    bool placeGroups_ = false;
    std::array<int16_t, kMost> placeGroup_{};
    size_t heldFrom_ = kMost, columns_ = 6;
    struct Answer {
        std::array<int16_t, kMost> piece{}, turn{};
    };

    static std::string keptKey(Engine& e) { return "torn picture " + std::to_string(e.currentScene().scene) + " "; }
    Rect partOf(const Rect& part, const Rect& at) const {
        if (placeGroups_ && part.height() == 0) return at;
        return part.moved(at.left, at.top);
    }
    // (Game 12: a save made with a piece in hand first puts the piece in the first empty place of the board,
    // which is then kept; the boards themselves are not saved.)
    // (Game 14: the same for the saved game only, the board in play keeping its hole.)
    void beforeSave(Engine& e) override {
        if ((!e.has(Feature::heldPieceSaved) && !placeGroups_) || state != State::Run || held_ < 0) return;
        for (size_t i = 0; i < count_; ++i) {
            if (piece_[i] >= 0) continue;
            if (placeGroups_) {
                e.remembered(keptKey(e) + std::to_string(i)) = (held_ + 1) * 4 + (heldTurn_ & 3);
                return;
            }
            piece_[i] = held_;
            turn_[i] = heldTurn_;
            held_ = -1;
            keep(e);
            return;
        }
    }
    // The place a piece belongs to in rows of six (game 14).
    size_t homeOf(int16_t piece) const {
        const size_t columns = std::max<size_t>(columns_, 1), p = size_t(std::max<int16_t>(piece, 0));
        return std::min((p / columns) * 6 + p % columns, kMost - 1);
    }
    bool solvedNow() const {
        if (!placeGroups_) return matches(wanted_[0]) || (useSecond_ && matches(wanted_[1]));
        bool turnWrong = false;
        if (matchesTurnFirst(wanted_[0], turnWrong)) return true;
        bool ignored = false;
        return (turnWrong || useSecond_) && matchesTurnFirst(wanted_[1], ignored);
    }
    // (Game 14: place by place, the turn as written, then the piece; turnWrong says which failed first.)
    bool matchesTurnFirst(const Answer& answer, bool& turnWrong) const {
        for (size_t i = 0; i < count_; ++i) {
            if (turn_[i] != answer.turn[i]) {
                turnWrong = true;
                return false;
            }
            if (piece_[i] < 0 || !same(piece_[i], answer.piece[i])) return false;
        }
        return true;
    }
    void keep(Engine& e) {
        // (a board with a piece in hand is not one to come back to)
        if (held_ >= 0 && !shortRecord() && !placeGroups_) return;
        const std::string key = keptKey(e);
        e.remembered(key) = 1;
        for (size_t i = 0; i < count_; ++i) e.remembered(key + std::to_string(i)) = (piece_[i] + 1) * 4 + turn_[i];
    }
    bool same(int16_t a, int16_t b) const {
        if (a == b) return true;
        for (uint16_t g = 0; g < groups_ && size_t(g) * 5 + 5 <= alike_.size(); ++g) {
            bool hasA = false, hasB = false;
            for (size_t k = 0; placeGroups_ ? size_t(g) * 5 + k < alike_.size() : k < 5; ++k) {
                const int16_t v = alike_[size_t(g) * 5 + k];
                if (v == -1) break;
                hasA = hasA || v == a;
                hasB = hasB || v == b;
            }
            if (hasA && hasB) return true;
        }
        return false;
    }
    bool matches(const Answer& answer) const {
        for (size_t i = 0; i < count_; ++i) {
            if (piece_[i] < 0 || !same(piece_[i], answer.piece[i]) || turn_[i] != (answer.turn[i] & 3)) return false;
        }
        return true;
    }
    std::shared_ptr<const Surface> face(int16_t piece, int16_t turn) {
        const int key = piece * 4 + (turn & 3);
        auto found = faces_.find(key);
        if (found != faces_.end()) return found->second;
        auto made = std::make_shared<const Surface>(turned(*picture_, source_[size_t(piece) % kMost], turn & 3));
        faces_[key] = made;
        return made;
    }

    std::string image_;
    size_t count_ = 0;
    std::array<Rect, kMost> source_, place_;
    Rect turnPart_, takePart_, putPart_, exitSpot_;
    uint16_t turnKind_ = 0, groups_ = 0;
    std::array<int16_t, kMost> startPiece_{}, startTurn_{}, piece_{}, turn_{};
    std::array<int16_t, 20> alike_{};
    std::array<Answer, 2> wanted_;
    bool useSecond_ = false;
    SoundRef takeSound_, putSound_, turnSound_, solveSound_;
    Outcome solved_, exit_;
    int32_t exitShape_ = 9;
    std::shared_ptr<const Surface> picture_;
    std::map<int, std::shared_ptr<const Surface>> faces_;
    int16_t held_ = -1, heldTurn_ = 0;
    bool isSolved_ = false, leaving_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Steps of a dance: things (feet) on a grid each of their own, moved a cell at a time: a click takes one up, a click
// on a cell puts it down there, if that thing has not stood there yet in this routine (its start cell always takes it,
// and putting it back there, or clicking its start cell while it is away, starts the routine afresh). Each step is
// judged against the record's routine: a wrong one is undone if the thing is marked so. A step holds the board for
// 0.3 seconds, then its right or wrong sound. When the steps taken are the routine: the solved sound, then the
// outcome. Where a thing has stood is shown by its footprint (the record's picture, or the thing's own, faded).
//
// The layout is game 13's (field by field); all three of the game's records read to the byte.
// As in the original (game 13): the taking up, the cells a thing may not stand on again (where it was taken up from,
// its start cell excepted), the start cell's click starting afresh, the undoing of a wrong step, the 0.3 seconds a take
// or a step holds the board (none, and no right or wrong sound, where the record has no sound for it), the right or
// wrong sound after a step, the check once as many steps are taken as the routine has; after a fresh start the board is
// held while a right or wrong sound still plays (two seconds at most), and the words shown are then cleared. Faded
// here by leaving out every other point of the picture, as the engine draws nothing half seen.
class StepObjectsPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && !solved_ ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        image_ = in.name();
        shape_ = in.u16();
        rows_ = in.u16();
        columns_ = in.u16();
        pitchY_ = in.u16();
        pitchX_ = in.u16();
        won_ = readShortOutcome(in);
        routine_.resize(in.u16());
        for (Step& s : routine_) {
            s.thing = in.u8();
            s.row = in.s16();
            s.column = in.s16();
        }
        things_.resize(in.u16());
        for (Thing& t : things_) {
            t.undoWrong = in.u8() != 0;
            t.source = in.rect();
            t.footprint = in.rect();
            const Rect origin = in.rect();
            t.originX = origin.left;
            t.originY = origin.top;
            t.startRow = in.u16();
            t.startColumn = in.u16();
        }
        exits_.read(in);
        for (SpokenSoundBlock& s : sounds_) s.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || solved_) return -1;
        if (held_ >= 0) return shape_;
        for (const Thing& t : things_) {
            if (cell(t, t.row, t.column).contains(x, y) || cell(t, t.startRow, t.startColumn).contains(x, y)) return shape_;
        }
        return -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t, int32_t) const override { return false; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || solved_) return false;
        if (stage_ != Stage::Idle) return true;
        if (held_ >= 0) {
            Thing& t = things_[size_t(held_)];
            for (int r = 0; r < rows_; ++r) {
                for (int c = 0; c < columns_; ++c) {
                    if (cell(t, r, c).contains(x, y) && canStand(size_t(held_), r, c)) {
                        put(e, r, c);
                        return true;
                    }
                }
            }
            return true;
        }
        for (size_t i = 0; i < things_.size(); ++i) {
            Thing& t = things_[i];
            if (cell(t, t.row, t.column).contains(x, y)) {
                trail_.push_back({uint8_t(i), int16_t(t.row), int16_t(t.column)});
                held_ = int(i);
                hold(e, 0, false);
                return true;
            }
            if (cell(t, t.startRow, t.startColumn).contains(x, y)) {
                startAfresh(e);
                return true;
            }
        }
        if (exits_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            faded_.clear();
            for (const Thing& t : things_) faded_.push_back(fade(t.source));
            restart();
            solved_ = leaving_ = false;
            stage_ = Stage::Idle;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                exits_.apply(e);
            } else {
                won_.apply(e);
            }
            finish();
            return;
        }
        if (stage_ == Stage::Stepping && now >= holdUntilMs_) {
            if (lastWasPut_) sounds_[lastRight_ ? 2 : 3].play(e);
            stage_ = Stage::Idle;
        }
        if (stage_ == Stage::Restarting && (now >= holdUntilMs_ || !(sounds_[2].playing(e) || sounds_[3].playing(e)))) {
            e.showSpoken("");
            stage_ = Stage::Idle;
        }
        if (stage_ == Stage::Idle && !solved_ && !routine_.empty() && taken_.size() == routine_.size() &&
            std::equal(taken_.begin(), taken_.end(), routine_.begin(),
                       [](const Step& a, const Step& b) { return a.thing == b.thing && a.row == b.row && a.column == b.column; })) {
            solved_ = true;
            sounds_[5].play(e);
            stage_ = Stage::Solved;
        }
        if (stage_ == Stage::Solved && !sounds_[5].playing(e)) state = State::Trigger;
        draw(e);
    }

private:
    enum class Stage { Idle, Stepping, Restarting, Solved };
    void startAfresh(Engine& e) {
        sounds_[4].play(e);
        restart();
        if (sounds_[4].names.empty()) return;
        stage_ = Stage::Restarting;
        holdUntilMs_ = e.totalTimeMs() + 2000;
    }
    struct Step {
        uint8_t thing = 0;
        int16_t row = 0, column = 0;
    };
    struct Thing {
        bool undoWrong = false;
        Rect source, footprint;
        int32_t originX = 0, originY = 0;
        int startRow = 0, startColumn = 0, row = 0, column = 0;
    };
    Rect cell(const Thing& t, int row, int column) const {
        const int32_t left = t.originX + pitchX_ * column, top = t.originY + pitchY_ * row;
        return {left, top, left + t.source.width(), top + t.source.height()};
    }
    bool canStand(size_t i, int row, int column) const {
        const Thing& t = things_[i];
        if (row == t.startRow && column == t.startColumn) return true;
        for (const Step& s : trail_) {
            if (s.thing == i && s.row == row && s.column == column) return false;
        }
        return true;
    }
    void restart() {
        trail_.clear();
        taken_.clear();
        held_ = -1;
        for (Thing& t : things_) t.row = t.startRow, t.column = t.startColumn;
    }
    void hold(Engine& e, int sound, bool put) {
        sounds_[size_t(sound)].play(e);
        if (sounds_[size_t(sound)].names.empty()) return;  // (no hold, and no right or wrong sound after it)
        lastWasPut_ = put;
        holdUntilMs_ = e.totalTimeMs() + kStepMs;
        stage_ = Stage::Stepping;
    }
    void put(Engine& e, int row, int column) {
        Thing& t = things_[size_t(held_)];
        const int fromRow = t.row, fromColumn = t.column;
        t.row = row;
        t.column = column;
        taken_.push_back({uint8_t(held_), int16_t(row), int16_t(column)});
        const size_t at = taken_.size() - 1;
        const bool right = at < routine_.size() && routine_[at].thing == taken_.back().thing && routine_[at].row == row &&
                           routine_[at].column == column;
        if (!right) {
            if (t.undoWrong) {
                taken_.pop_back();
                if (!trail_.empty()) trail_.pop_back();
                t.row = fromRow;
                t.column = fromColumn;
            } else if (row == t.startRow && column == t.startColumn) {
                startAfresh(e);
                return;
            }
        }
        held_ = -1;
        lastRight_ = right;
        hold(e, 1, true);
    }
    std::shared_ptr<const Surface> fade(const Rect& source) const {
        auto out = std::make_shared<Surface>(std::max(source.width(), 1), std::max(source.height(), 1), 0u);
        if (!picture_) return out;
        blit(*out, 0, 0, *picture_, source, out->bounds());
        for (int32_t y = 0; y < out->height; ++y) {
            for (int32_t x = (y & 1); x < out->width; x += 2) out->pixels[size_t(y) * out->width + x] = 0;
        }
        return out;
    }
    void draw(Engine& e) {
        for (const Step& s : trail_) {
            if (s.thing >= things_.size()) continue;
            const Thing& t = things_[s.thing];
            const Rect c = cell(t, s.row, s.column);
            if (!t.footprint.empty()) e.draw({kPuzzleZ, picture_, t.footprint, c.left, c.top});
            else e.draw({kPuzzleZ, faded_[s.thing], faded_[s.thing]->bounds(), c.left, c.top});
        }
        for (size_t i = 0; i < things_.size(); ++i) {
            if (int(i) == held_) continue;
            const Thing& t = things_[i];
            const Rect c = cell(t, t.row, t.column);
            e.draw({kPuzzleZ + 1, picture_, t.source, c.left, c.top});
        }
        if (held_ >= 0) {
            int32_t px = 0, py = 0;
            const Thing& t = things_[size_t(held_)];
            if (e.pointerInView(px, py)) e.draw({kPuzzleZ + 2, picture_, t.source, px - t.source.width() / 2, py - t.source.height() / 2});
        }
    }

    static constexpr uint32_t kStepMs = 300;
    std::string image_;
    int32_t shape_ = 0;
    int rows_ = 5, columns_ = 5;
    int32_t pitchX_ = 0, pitchY_ = 0;
    Outcome won_;
    std::vector<Step> routine_, trail_, taken_;
    std::vector<Thing> things_;
    ExitZones exits_;
    std::array<SpokenSoundBlock, 6> sounds_;
    std::shared_ptr<const Surface> picture_;
    std::vector<std::shared_ptr<const Surface>> faded_;
    int held_ = -1;
    Stage stage_ = Stage::Idle;
    bool solved_ = false, leaving_ = false, lastWasPut_ = false, lastRight_ = false;
    uint32_t holdUntilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Shapes on a board of cells, each shape with turnings: a click takes the shape in a cell into the hand, and a click on
// a cell puts it down there, taking up whatever shape was there. A shape is turned on a turntable (a click there turns
// the one on it) or, where the record has none, in the hand by a click of the right button; a turn goes through the
// shape's in-between pictures over the record's turn time. Solved when every cell holds its shape at its turning: the
// success sound, then the outcome. Entering sets the record's flag.
//
// The layout is game 13's (field by field); both of the game's records read to the byte. As in
// the original (game 13): the taking up, putting down and swapping (on the cells and the turntable), the turn
// in the hand by the right button where there is no turntable, a turn's in-between pictures each shown for the turn
// time over one more than their count, no click while a shape turns, the flag set on entering, and the check whenever
// nothing turns: solved when every cell holds its shape at its turning, whatever is in the hand.
class BlocksPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && !isSolved_ ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        image_ = in.name();
        turnMs_ = in.u16();
        carryShape_ = in.u16();
        turnShape_ = in.u16();
        startFlag_.label = in.s16();
        startFlag_.value = in.u8();
        overlaySource_ = in.rect();
        overlayPlace_ = in.rect();
        turntable_ = in.rect();
        turntableSpot_ = in.rect();
        solved_.change.scene = in.u16();
        solved_.change.continueSound = true;
        solved_.flag.label = in.s16();
        solved_.flag.value = in.u8();
        exits_.read(in);
        shapes_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Shape& s : shapes_) {
            s.turns = std::max<int>(in.u8(), 1);
            s.between = in.s16();
            s.gap = in.s16();
            s.width = in.s16();
            s.height = in.s16();
            s.left = in.s16();
            s.top = in.s16();
        }
        cells_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Cell& c : cells_) {
            c.startShape = in.s16();
            c.startTurn = in.u8();
            c.wantShape = in.s16();
            c.wantTurn = in.u16();
            c.place = in.rect();
            c.spot = in.rect();
        }
        for (SpokenSoundBlock& s : sounds_) s.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        if (held_ >= 0) return cellAt(x, y, false) >= 0 || (hasTurntable() && turntable_.contains(x, y)) ? carryShape_ : -1;
        if (cellAt(x, y, true) >= 0) return carryShape_;
        if (hasTurntable() && onTable_ >= 0 && turntableSpot_.contains(x, y)) return turnShape_;
        if (hasTurntable() && onTable_ >= 0 && turntable_.contains(x, y)) return carryShape_;
        return -1;
    }
    bool partShapeFromData() const override { return true; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        if (turning_) return true;
        if (held_ >= 0) {
            const int c = cellAt(x, y, false);
            if (c >= 0) {
                sounds_[kHandle].play(e);
                Cell& cell = cells_[size_t(c)];
                std::swap(cell.shape, held_);
                std::swap(cell.turn, heldTurn_);
                return true;
            }
            if (hasTurntable() && turntable_.contains(x, y)) {
                sounds_[kHandle].play(e);
                std::swap(onTable_, held_);
                std::swap(tableTurn_, heldTurn_);
                return true;
            }
            return false;
        }
        const int c = cellAt(x, y, true);
        if (c >= 0) {
            sounds_[kHandle].play(e);
            Cell& cell = cells_[size_t(c)];
            held_ = cell.shape;
            heldTurn_ = cell.turn;
            cell.shape = -1;
            return true;
        }
        if (hasTurntable() && onTable_ >= 0) {
            if (turntableSpot_.contains(x, y)) {
                startTurn(e, false);
                return true;
            }
            if (turntable_.contains(x, y)) {
                sounds_[kHandle].play(e);
                held_ = onTable_;
                heldTurn_ = tableTurn_;
                onTable_ = -1;
                return true;
            }
        }
        if (exits_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    bool rightTap(Engine& e, int32_t, int32_t) override {
        if (state != State::Run || isSolved_ || turning_ || hasTurntable() || held_ < 0) return false;
        startTurn(e, true);
        return true;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (Cell& c : cells_) c.shape = c.startShape, c.turn = c.startTurn;
            held_ = onTable_ = -1;
            turning_ = isSolved_ = leaving_ = false;
            e.setFlag(startFlag_);
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                exits_.apply(e);
            } else {
                solved_.apply(e);
            }
            finish();
            return;
        }
        if (turning_ && now >= nextFrameMs_) {
            int16_t& shape = turnInHand_ ? held_ : onTable_;
            uint8_t& turn = turnInHand_ ? heldTurn_ : tableTurn_;
            const Shape& s = shapes_[size_t(shape)];
            ++turnFrame_;
            if (turnFrame_ > s.between) {
                turn = uint8_t((turn + 1) % s.turns);
                turnFrame_ = 0;
                turning_ = false;
            } else {
                nextFrameMs_ = now + uint32_t(turnMs_ / std::max(s.between + 1, 1));
            }
        }
        if (!isSolved_ && !turning_ && solvedNow()) {
            isSolved_ = true;
            sounds_[kSuccess].play(e);
        }
        if (isSolved_ && !sounds_[kSuccess].playing(e)) state = State::Trigger;
        draw(e);
    }

private:
    static constexpr size_t kTurn = 0, kHandle = 1, kSuccess = 2;
    struct Shape {
        int turns = 1;
        int16_t between = 0, gap = 0, width = 0, height = 0, left = 0, top = 0;
    };
    struct Cell {
        int16_t startShape = -1, wantShape = -1, shape = -1;
        uint8_t startTurn = 0, turn = 0;
        uint16_t wantTurn = 0;
        Rect place, spot;
    };
    bool hasTurntable() const { return !turntable_.empty(); }
    Rect source(int16_t shape, int turn, int frame) const {
        const Shape& s = shapes_[size_t(shape)];
        const int32_t left = s.left + ((s.between + 1) * turn + frame) * (s.gap + s.width);
        return {left, s.top, left + s.width, s.top + s.height};
    }
    int cellAt(int32_t x, int32_t y, bool filled) const {
        for (size_t i = 0; i < cells_.size(); ++i) {
            if ((!filled || cells_[i].shape >= 0) && cells_[i].spot.contains(x, y)) return int(i);
        }
        return -1;
    }
    bool solvedNow() const {
        for (const Cell& c : cells_) {
            if (c.shape < 0 || c.shape != c.wantShape || c.turn != c.wantTurn) return false;
        }
        return !cells_.empty();
    }
    void startTurn(Engine& e, bool inHand) {
        sounds_[kTurn].play(e);
        turning_ = true;
        turnInHand_ = inHand;
        turnFrame_ = 0;
        nextFrameMs_ = e.totalTimeMs();
    }
    void draw(Engine& e) {
        for (const Cell& c : cells_) {
            if (c.shape >= 0) e.draw({kPuzzleZ, picture_, source(c.shape, c.turn, 0), c.place.left, c.place.top});
        }
        if (!overlayPlace_.empty()) e.draw({kPuzzleZ + 1, picture_, overlaySource_, overlayPlace_.left, overlayPlace_.top});
        if (hasTurntable() && onTable_ >= 0) {
            const int frame = turning_ && !turnInHand_ ? turnFrame_ : 0;
            e.draw({kPuzzleZ + 1, picture_, source(onTable_, tableTurn_, frame), turntable_.left, turntable_.top});
        }
        if (held_ >= 0) {
            int32_t px = 0, py = 0;
            const int frame = turning_ && turnInHand_ ? turnFrame_ : 0;
            const Rect s = source(held_, heldTurn_, frame);
            if (e.pointerInView(px, py)) e.draw({kPuzzleZ + 2, picture_, s, px - s.width() / 2, py - s.height() / 2});
        }
    }

    std::string image_;
    uint16_t turnMs_ = 0;
    int32_t carryShape_ = 0, turnShape_ = 0;
    Flag startFlag_;
    Rect overlaySource_, overlayPlace_, turntable_, turntableSpot_;
    Outcome solved_;
    ExitZones exits_;
    std::vector<Shape> shapes_;
    std::vector<Cell> cells_;
    std::array<SpokenSoundBlock, 3> sounds_;
    std::shared_ptr<const Surface> picture_;
    int16_t held_ = -1, onTable_ = -1;
    uint8_t heldTurn_ = 0, tableTurn_ = 0;
    bool turning_ = false, turnInHand_ = false, isSolved_ = false, leaving_ = false;
    int turnFrame_ = 0;
    uint32_t nextFrameMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    uint16_t wantedTurnFor(int16_t shape) const;
    int cellWanting(int16_t shape) const;
#endif
};

// Blocks of several lengths on a grid, each sliding only along its own line. A click on an end cell of a
// block sends it that way, as far as it can go. One kind of block has to be brought to the way out, where
// it slides on off the board.
//
// As the original does: a block has a click area one cell in size at each of its two
// ends; it moves a cell in the record's number of frames and runs on until blocked, when the "hit" sound
// plays; the block to get out is kind 6, and where the record says so it starts in a slot of two cells to
// the left of the board; the test is whether the way-out cell holds it; it then slides the record's number
// of cells further, and the wait before the solved sound is in seconds. The board's measures: the
// original takes a picture's width as its right edge less its left, one less than the picture's real width
// (the record's edges are both inside it), so a cell steps that width plus the line between cells: 44 points
// in this game, where a one-cell piece is 43 wide and a two-cell piece 87. As in game 12:
// no other block may move into the slot's columns, but the block to get out may go back into
// them as far as their first column; the square block (2 by 2) moves all four ways, by a strip a quarter of a cell
// deep along each of its sides, edges included (short of the corners by as much); a frame is one turn of the engine;
// the way-out cell is counted from the board's own first column; and the board starts afresh each visit.
class TileMovePuzzle : public Puzzle {
public:
    // form 8 (`collision:tile-move/index-table`, 778 bytes): an 8 x 8 table and no slot byte; the quit button (its
    // sound, 500 ms pressed, then the way out) and the clock (its pictures, the flags of its steps, the way out when
    // its time is up) used; the square block's strips a quarter of a cell deep; the run-out along the last move;
    // pointers left 6, up 10, down 11, right 7, the button 1, the way out 9. Form 5
    // (`collision:tile-move/title-strings`, 497 bytes: game 5's layout, no button, no clock): its pointers as in game 5
    // (the arrows, the way out 9, no hand); its other rules game 8's, as in game 5 (rows then columns, a board built
    // afresh each start, the run-out along the last move).
    explicit TileMovePuzzle(int form = 0) : form_(form) {}
    void readWith(In& in, Engine& e) override {
        noSlotByte_ = e.has(Feature::tileMoveNoSlotByte);
        leaverReentersSlot_ = e.has(Feature::tileMoveLeaverReentersSlot);
        read(in);
    }
    Rect exitArea() const override {
        if (state != State::Run || quitButton_) return {};
        return exitSpot_;
    }
    void read(In& in) override {
        const bool shortRecord = form_ != 0;
        image_ = in.name();
        rows_ = std::min<uint16_t>(in.u16(), kSide);
        columns_ = std::min<uint16_t>(in.u16(), kSide);
        outRow_ = in.u16();
        outColumn_ = in.u16();
        runOut_ = in.u16();
        // (Games 10 and 11: no slot byte; the table follows the run-out word. Games 5 and 8 likewise, with a
        // table of 8 x 8.)
        slot_ = noSlotByte_ || shortRecord ? 0 : in.u8() != 0 ? 2 : 0;
        const size_t side = shortRecord ? 8 : kSide;
        std::array<uint16_t, kSide * kSide> table{};
        for (size_t i = 0; i < side * side; ++i) table[i] = in.u16();
        for (Rect& r : source_) r = in.rect();
        if (form_ == 8) {
            quitButton_ = in.u8() != 0;
            quitDown_ = in.rect();
            quitPlace_ = in.rect();
        } else if (!shortRecord) {
            in.skip(1 + 32);  // a button to leave by, with its picture and place: not used by the game seen
        }
        gridX_ = in.s32();
        gridY_ = in.s32();
        line_ = in.u16();
        frames_ = std::max<uint16_t>(in.u16(), 1);
        if (form_ == 8) {
            clockCount_ = std::min<uint16_t>(in.u16(), 10);
            clockSeconds_ = in.s32();
            for (Rect& r : clockSource_) r = in.rect();
            for (int16_t& f : clockFlag_) f = in.s16();
            clockPlace_ = in.rect();
        } else if (form_ == 5) {
            in.skip(3);  // (three bytes of game 5's record that the reading did not name)
        } else {
            in.skip(2 + 4 + 160 + 20 + 16);  // a clock of pictures and a time allowed: not used by the game seen
        }
        moveSound_.readNormal(in);
        hitSound_.readNormal(in);
        if (form_ == 8) quitSound_.readNormal(in);
        else if (!shortRecord) in.skip(49);  // the leaving button's sound
        solved_.read(in);
        solveWaitMs_ = uint32_t(std::max<int16_t>(in.s16(), 0)) * 1000;
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        // A cell is as wide as an upright block and as tall as a level one; cells are a step apart (see above).
        cellW_ = std::max(source_[1].width(), 1);
        cellH_ = std::max(source_[0].height(), 1);
        stepX_ = std::max(cellW_ - 1 + line_, 1);
        stepY_ = std::max(cellH_ - 1 + line_, 1);
        start_.clear();
        for (int32_t r = 0; r < rows_ && r < int32_t(side); ++r) {
            for (int32_t c = 0; c < columns_ && c < int32_t(side); ++c) {
                const uint16_t kind = table[size_t(r) * side + size_t(c)];
                if (kind < 1 || kind > kKinds) continue;
                Block b;
                b.kind = kind;
                b.row = r;
                b.col = kind == kLeaver && slot_ ? 0 : c + slot_;
                const Rect& look = source_[kind - 1];
                b.wide = std::max((look.width() - 1 + line_) / stepX_, 1);
                b.tall = std::max((look.height() - 1 + line_) / stepY_, 1);
                b.level = kind != 2 && kind != 4;
                b.square = b.wide == b.tall && b.wide > 1;
                start_.push_back(b);
            }
        }
    }

    // As the original does: over a block's edge that would move it a way it can go, that way's arrow, lit (left 25,
    // right 26, up 23, down 24).
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Idle) return -1;
        for (size_t i = 0; i < blocks_.size(); ++i) {
            for (int k = 0; k < 4; ++k) {
                const bool across = k < 2;
                const int way = k % 2 ? 1 : -1;
                if (!moves(blocks_[i], across) || !clickArea(blocks_[i], way, across).contains(x, y)) continue;
                if (!canStep(blocks_, i, way, across)) continue;
                if (form_ != 0) return across ? (way < 0 ? 6 : 7) : (way < 0 ? 10 : 11);
                return across ? (way < 0 ? 25 : 26) : (way < 0 ? 23 : 24);
            }
        }
        if (quitButton_ && quitPlace_.contains(x, y)) return 1;
        return -1;
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (quitButton_ && stage_ == Stage::Idle && quitPlace_.contains(x, y)) {
            // (Game 8: the quit button's sound, the button pressed 500 ms, then the way out.)
            quitSound_.play(e);
            stage_ = Stage::Quitting;
            untilMs_ = e.totalTimeMs() + 500;
            return true;
        }
        if (stage_ == Stage::Idle) {
            for (size_t i = 0; i < blocks_.size(); ++i) {
                for (int k = 0; k < 4; ++k) {
                    const bool across = k < 2;
                    const int way = k % 2 ? 1 : -1;
                    if (!moves(blocks_[i], across)) continue;
                    if (!clickArea(blocks_[i], way, across).contains(x, y)) continue;
                    if (!canStep(blocks_, i, way, across)) continue;
                    moving_ = int(i);
                    way_ = way;
                    across_ = across;
                    step_ = 0;
                    stage_ = Stage::Moving;
                    moveSound_.play(e);
                    return true;
                }
            }
        }
        if (!quitButton_ && exitSpot_.contains(x, y) && stage_ == Stage::Idle) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            blocks_ = start_;
            stage_ = Stage::Idle;
            moving_ = -1;
            leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
            // (Game 8: the clock starts at its first picture, its first step's flag set.)
            clockStep_ = 0;
            clockStartMs_ = now;
            blinkSecond_ = 0;
            blinkFrames_ = 15;
            if (clockCount_ > 0 && clockFlag_[0] != kNoFlag) e.setFlag(clockFlag_[0], 1);
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (clockCount_ > 0 && clockSeconds_ > 0 && (stage_ == Stage::Idle || stage_ == Stage::Moving)) {
            // (Game 8: every seconds / count the clock steps on, the step's flag cleared and the next one's set; when
            // the last step's time is up the puzzle ends by the way out.)
            const uint32_t stepMs = uint32_t(clockSeconds_) * 1000 / clockCount_;
            while (stepMs > 0 && now - clockStartMs_ >= stepMs * uint32_t(clockStep_ + 1)) {
                if (clockStep_ + 1 >= clockCount_) {
                    leaving_ = true;
                    state = State::Trigger;
                    return;
                }
                if (clockFlag_[size_t(clockStep_)] != kNoFlag) e.setFlag(clockFlag_[size_t(clockStep_)], 0);
                ++clockStep_;
                if (clockFlag_[size_t(clockStep_)] != kNoFlag) e.setFlag(clockFlag_[size_t(clockStep_)], 1);
            }
        }
        switch (stage_) {
            case Stage::Idle:
                break;
            case Stage::Quitting:
                if (now >= untilMs_) {
                    leaving_ = true;
                    state = State::Trigger;
                }
                break;
            case Stage::Moving:
                if (++step_ >= frames_) {
                    step_ = 0;
                    Block& b = blocks_[size_t(moving_)];
                    (across_ ? b.col : b.row) += way_;
                    if (!canStep(blocks_, size_t(moving_), way_, across_)) {
                        if (!silent(hitSound_.name)) hitSound_.play(e);
                        if (uncovers() && uncovered()) {
                            // (Uncovered: nothing slides off; the wait begins at once.)
                            stage_ = Stage::Waiting;
                            untilMs_ = now + solveWaitMs_;
                        } else if (!uncovers() && out()) {
                            stage_ = Stage::RunningOut;
                            // (Games 5 and 8 run on along the last move.)
                            if (form_ == 0) {
                                way_ = 1;
                                across_ = true;
                            }
                        } else {
                            stage_ = Stage::Idle;
                            moving_ = -1;
                        }
                    }
                }
                break;
            case Stage::RunningOut:
                if (++step_ >= uint32_t(frames_) * runOut_) {
                    stage_ = Stage::Waiting;
                    untilMs_ = now + solveWaitMs_;
                }
                break;
            case Stage::Waiting:
                if (now >= untilMs_) {
                    solveSound_.play(e);
                    stage_ = Stage::Sound;
                }
                break;
            case Stage::Sound:
                if (!e.soundPlaying(solveSound_.channel)) state = State::Trigger;
                break;
        }
        for (size_t i = 0; i < blocks_.size(); ++i) {
            const Block& b = blocks_[i];
            int32_t x = cellLeft(b.col), y = cellTop(b.row);
            if (int(i) == moving_ && (stage_ == Stage::Moving || stage_ == Stage::RunningOut)) {
                const int32_t along = int32_t(step_) * (across_ ? stepX_ : stepY_) / frames_ * way_;
                (across_ ? x : y) += along;
            } else if (int(i) == moving_ && stage_ != Stage::Idle && stage_ != Stage::Quitting && !uncovers()) {
                (across_ ? x : y) += runOut_ * (across_ ? stepX_ : stepY_) * way_;  // gone off the board
            }
            e.draw({kPuzzleZ, picture_, source_[b.kind - 1], x, y});
        }
        if (stage_ == Stage::Quitting && !quitDown_.empty()) e.draw({kPuzzleZ + 1, picture_, quitDown_, quitPlace_.left, quitPlace_.top});
        if (clockCount_ > 0 && size_t(clockStep_) < clockSource_.size()) {
            // (Game 8: on its last step the clock's picture is hidden at each whole second of the step and a count of
            // frames begun; it shows again on the 15th frame, until the next second. The count is the original's
            // frames, so how long it stays hidden follows the frame rate.)
            const bool last = clockStep_ + 1 >= clockCount_;
            if (last && clockSeconds_ > 0) {
                const uint32_t stepMs = uint32_t(clockSeconds_) * 1000 / clockCount_;
                const uint32_t since = now - clockStartMs_ - std::min(now - clockStartMs_, stepMs * uint32_t(clockStep_));
                if (since / 1000 != blinkSecond_) {
                    blinkSecond_ = since / 1000;
                    blinkFrames_ = since >= 1000 ? 0 : 15;
                } else if (blinkFrames_ < 15) {
                    ++blinkFrames_;
                }
            }
            if (!last || blinkFrames_ >= 15) {
                e.draw({kPuzzleZ + 1, picture_, clockSource_[size_t(clockStep_)], clockPlace_.left, clockPlace_.top});
            }
        }
    }

private:
    enum class Stage { Idle, Moving, RunningOut, Waiting, Sound, Quitting };
    int form_ = 0;  // (5 or 8: games 5 and 8's forms)
    bool quitButton_ = false;
    Rect quitDown_, quitPlace_, clockPlace_;
    SoundRef quitSound_;
    uint16_t clockCount_ = 0;
    int32_t clockSeconds_ = 0, clockStep_ = 0;
    uint32_t clockStartMs_ = 0;
    uint32_t blinkSecond_ = 0, blinkFrames_ = 15;  // (game 8) the last step's whole seconds, the frames since one
    std::array<Rect, 10> clockSource_{};
    std::array<int16_t, 10> clockFlag_{};
    static constexpr uint16_t kSide = 11, kKinds = 6, kLeaver = 6;
    bool noSlotByte_ = false, leaverReentersSlot_ = false;
    struct Block {
        uint16_t kind = 0;
        int32_t row = 0, col = 0, wide = 1, tall = 1;
        bool level = true, square = false;
    };

    int32_t cellLeft(int32_t col) const { return gridX_ + (col - slot_) * stepX_; }
    int32_t cellTop(int32_t row) const { return gridY_ + row * stepY_; }
    // Whether a block moves across (along its row) or down and up: a level block across, an upright one down and
    // up, the square one both.
    static bool moves(const Block& b, bool across) { return b.square || b.level == across; }
    // Where a click sends a block one way: way -1 left or up, 1 right or down. For a long block, the cell at that
    // end; for the square one, the strip along that side.
    Rect clickArea(const Block& b, int way, bool across) const {
        const int32_t left = cellLeft(b.col), top = cellTop(b.row);
        const int32_t right = left + (b.wide - 1) * stepX_ + cellW_, bottom = top + (b.tall - 1) * stepY_ + cellH_;
        if (b.square) {
            // (In games 12, 8 and 10: strips a quarter of a cell deep, their edges included; the cell's size across
            // from the second block picture, down from the first.)
            const int32_t sx = cellW_ / 4, sy = cellH_ / 4;
            if (across) return way < 0 ? Rect{left, top + sy, left + sx + 1, bottom - sy + 1} : Rect{right - sx, top + sy, right + 1, bottom - sy + 1};
            return way < 0 ? Rect{left + sx, top, right - sx + 1, top + sy + 1} : Rect{left + sx, bottom - sy, right - sx + 1, bottom + 1};
        }
        if (across) {
            const int32_t x = way > 0 ? right - cellW_ : left;
            return {x, top, x + cellW_, bottom};
        }
        const int32_t y = way > 0 ? bottom - cellH_ : top;
        return {left, y, right, y + cellH_};
    }
    bool canStep(const std::vector<Block>& all, size_t which, int way, bool across) const {
        const Block& b = all[which];
        const int32_t col = b.col + (across ? way : 0), row = b.row + (across ? 0 : way);
        // (Nothing moves into the slot's columns; a block in them may only move out. Game 12: the block that must get
        // out may go back into the slot, as far as its first column.)
        const bool intoSlot = leaverReentersSlot_ && b.kind == kLeaver ? col < 0 : col < slot_;
        if ((intoSlot && way < 0 && across) || row < 0 || col + b.wide > columns_ + slot_ || row + b.tall > rows_) return false;
        for (size_t i = 0; i < all.size(); ++i) {
            if (i == which) continue;
            const Block& o = all[i];
            if (col < o.col + o.wide && o.col < col + b.wide && row < o.row + o.tall && o.row < row + b.tall) return false;
        }
        return true;
    }
    static bool outIn(const std::vector<Block>& all, int32_t row, int32_t col) {
        for (const Block& b : all) {
            if (b.kind == kLeaver && row >= b.row && row < b.row + b.tall && col >= b.col && col < b.col + b.wide) return true;
        }
        return false;
    }
    bool out() const { return outIn(blocks_, outRow_, outColumn_ + slot_); }
    // (Games 10 and 11: a run-out of 20 is the "uncover" form: the board is solved when the way-out cell is
    // empty, the kind-6 block starting on it. The original keeps a kind in every cell a block covers, and moves them
    // all with it, so the cell is empty when no block covers it, whatever the block's length.)
    bool uncovers() const { return noSlotByte_ && runOut_ == 20; }
    static bool coveredIn(const std::vector<Block>& all, int32_t row, int32_t col) {
        for (const Block& b : all) {
            if (row >= b.row && row < b.row + b.tall && col >= b.col && col < b.col + b.wide) return true;
        }
        return false;
    }
    bool goalIn(const std::vector<Block>& all) const {
        return uncovers() ? !coveredIn(all, outRow_, outColumn_ + slot_) : outIn(all, outRow_, outColumn_ + slot_);
    }
    bool uncovered() const { return goalIn(blocks_); }


    std::string image_;
    int32_t rows_ = 0, columns_ = 0, outRow_ = 0, outColumn_ = 0, runOut_ = 0, slot_ = 0;
    std::array<Rect, kKinds> source_;
    int32_t gridX_ = 0, gridY_ = 0, line_ = 0, cellW_ = 1, cellH_ = 1, stepX_ = 1, stepY_ = 1;
    uint16_t frames_ = 1;
    SoundRef moveSound_, hitSound_, solveSound_;
    Outcome solved_, exit_;
    uint32_t solveWaitMs_ = 0, untilMs_ = 0, step_ = 0;
    Rect exitSpot_;
    std::shared_ptr<const Surface> picture_;
    std::vector<Block> start_, blocks_;
    Stage stage_ = Stage::Idle;
    int moving_ = -1, way_ = 0;
    bool across_ = true;
    bool leaving_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    bool firstMove(int& block, int& way, bool& across) const;
#endif
};

// ── The bead purse (CBeadPuzzle, game 10's form) ──
// One thread of beads, strung from bins of every color without limit. A full thread is judged against the record's
// design: right (solved), close (up to the record's number of mistakes: its own sound and flag) or wrong. In game
// 10: a click on a bin with the hand empty takes a bead of that color; a click on the thread with a bead in hand
// strings it (it falls from the top place a place every 40 ms to the first free one); a click on the thread with the
// hand empty takes the top bead off (it rises a place every 40 ms past the top); a bead in hand put back on its own
// bin (shrunk by 10) goes back. After a verdict that is not right only a click on the purse does anything: it takes
// the words down and the top bead off at once. The strung beads are kept for the whole game. Taking a bead from a
// bin and putting it back there sound the take sound for 300 ms, then stop it; clicks in those 300 ms are lost. The
// verdict's wait is 1 s, 4 s once right. Drawn: while the thread is worked, the purse's picture under the strung
// beads; from the full thread's verdict on, right or not, only the beads at their final places. The bead in hand is
// centered on the middle of the pointer's picture and kept inside the view; every sound plays at its record's own
// volume.
class BeadThreadPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        full_ = std::clamp<int32_t>(in.s16(), 0, kPlaces);
        colors_ = std::clamp<int32_t>(in.s16(), 0, kColors);
        for (Rect& r : beadArt_) r = in.rect();
        purseArt_ = in.rect();
        purseAt_ = in.rect();
        threadArea_ = in.rect();
        purseArea_ = in.rect();
        for (Rect& r : bins_) r = in.rect();
        for (Rect& r : threadAt_) r = in.rect();
        for (Rect& r : finalAt_) r = in.rect();
        for (int16_t& v : design_) v = in.s16();
        pointer_ = in.s16();
        takeSound_.readNormal(in);
        putSound_.readNormal(in);
        offSound_.readNormal(in);
        allowed_ = in.s16();
        closeSound_.readNormal(in);
        wrongSound_.readNormal(in);
        closeFlag_.label = in.s16();
        closeFlag_.value = in.u8();
        rightSound_.readNormal(in);
        rightFlag_.label = in.s16();
        rightFlag_.value = in.u8();
        solved_ = readChangeAndMark(in);
        exit_ = readChangeAndMark(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && stage_ != Stage::Verdict ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Idle) return -1;
        if (held_ < 0) {
            if (int32_t(thread_.size()) < full_ && binAt(x, y) >= 0) return pointer_;
            if (!thread_.empty() && threadArea_.contains(x, y)) return pointer_;
            return -1;
        }
        if (threadArea_.contains(x, y) || ownBin().contains(x, y)) return pointer_;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (stage_ == Stage::Verdict) {
            if (isSolved_ || !purseArea_.contains(x, y)) return true;
            if (!words_.empty()) e.takeDownText(words_);
            words_.clear();
            if (!thread_.empty()) thread_.pop_back();
            keep(e);
            stage_ = Stage::Idle;
            return true;
        }
        if (stage_ == Stage::Taking) return true;  // (lost)
        if (stage_ != Stage::Idle) return false;
        if (held_ < 0) {
            const int bin = binAt(x, y);
            if (int32_t(thread_.size()) < full_ && bin >= 0) {
                held_ = bin;
                startTaking(e);
                return true;
            }
            if (!thread_.empty() && threadArea_.contains(x, y)) {
                moving_ = thread_.back();
                thread_.pop_back();
                keep(e);
                place_ = int32_t(thread_.size());
                stepAtMs_ = e.totalTimeMs() + kStepMs;
                stage_ = Stage::TakingOff;
                offSound_.play(e);
                return true;
            }
        } else {
            if (threadArea_.contains(x, y) && int32_t(thread_.size()) < full_) {
                moving_ = held_;
                held_ = -1;
                place_ = full_ - 1;
                stepAtMs_ = e.totalTimeMs() + kStepMs;
                stage_ = Stage::Stringing;
                putSound_.play(e);
                return true;
            }
            if (ownBin().contains(x, y)) {
                held_ = -1;
                startTaking(e);
                return true;
            }
        }
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            thread_.clear();
            for (char c : e.keptTextOf(kKey)) {
                if (c >= 'a' && c < 'a' + kColors && int32_t(thread_.size()) < full_) thread_.push_back(c - 'a');
            }
            held_ = moving_ = -1;
            stage_ = Stage::Idle;
            isSolved_ = leaving_ = false;
            words_.clear();
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) e.changeScene(exit_);
            else e.changeScene(solved_);
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Idle:
                break;
            case Stage::Taking:
                if (now >= stepAtMs_) {
                    e.stopSound(takeSound_.channel);
                    stage_ = Stage::Idle;
                }
                break;
            case Stage::Stringing:
                while (now >= stepAtMs_ && stage_ == Stage::Stringing) {
                    stepAtMs_ += kStepMs;
                    if (place_ > int32_t(thread_.size())) {
                        --place_;
                        continue;
                    }
                    thread_.push_back(moving_);
                    moving_ = -1;
                    keep(e);
                    stage_ = Stage::Idle;
                    if (int32_t(thread_.size()) >= full_) judge(e, now);
                }
                break;
            case Stage::TakingOff:
                while (now >= stepAtMs_ && stage_ == Stage::TakingOff) {
                    stepAtMs_ += kStepMs;
                    if (++place_ >= full_) {
                        moving_ = -1;
                        stage_ = Stage::Idle;
                    }
                }
                break;
            case Stage::Verdict:
                if (now >= verdictUntilMs_ && !stopped_) {
                    stopped_ = true;
                    e.stopSound(said_.channel);
                    if (isSolved_) state = State::Trigger;
                }
                break;
        }
        draw(e);
    }

private:
    enum class Stage { Idle, Taking, Stringing, TakingOff, Verdict };
    static constexpr int32_t kPlaces = 25, kColors = 10;
    static constexpr uint32_t kStepMs = 40, kTakeMs = 300;
    static constexpr const char* kKey = "bead thread 10";

    // A bead taken from its bin or put back there: the take sound for 300 ms (the wait kept in stepAtMs_).
    void startTaking(Engine& e) {
        takeSound_.play(e);
        stepAtMs_ = e.totalTimeMs() + kTakeMs;
        stage_ = Stage::Taking;
    }

    int binAt(int32_t x, int32_t y) const {
        for (int32_t i = 0; i < colors_; ++i) {
            if (bins_[size_t(i)].contains(x, y)) return int(i);
        }
        return -1;
    }
    Rect ownBin() const {
        if (held_ < 0 || held_ >= kColors) return {};
        const Rect& b = bins_[size_t(held_)];
        return {b.left + 10, b.top + 10, b.right - 10, b.bottom - 10};
    }
    void keep(Engine& e) const {
        std::string s;
        for (int c : thread_) s.push_back(char('a' + c));
        e.keptText(kKey) = s;
    }
    // The verdict on a full thread: the mistakes counted against the design (its colors counted from 1).
    void judge(Engine& e, uint32_t now) {
        int32_t mistakes = 0;
        for (int32_t i = 0; i < full_; ++i) mistakes += thread_[size_t(i)] + 1 != design_[size_t(i)] ? 1 : 0;
        if (mistakes == 0) {
            said_ = rightSound_;
            if (rightFlag_.label != kNoFlag) e.setFlag(rightFlag_);
            isSolved_ = true;
        } else if (mistakes <= allowed_) {
            said_ = closeSound_;
            if (closeFlag_.label != kNoFlag) e.setFlag(closeFlag_);
        } else {
            said_ = wrongSound_;
        }
        playWithWords(e, said_);
        words_ = silentName(said_.name) ? std::string() : e.text(said_.name);
        // (1 s from the verdict's sound, 4 s once right.)
        verdictUntilMs_ = now + (isSolved_ ? 4000 : 1000);
        stopped_ = false;
        stage_ = Stage::Verdict;
    }
    void drawBead(Engine& e, int32_t color, const Rect& at, int32_t z) const {
        if (color < 0 || color >= kColors) return;
        e.draw({z, picture_, beadArt_[size_t(color)], at.left, at.top});
    }
    void draw(Engine& e) const {
        if (!e.drawing() || !picture_) return;
        if (stage_ == Stage::Verdict) {
            // (From the full thread's verdict to its end, right or not, only the beads at their final places.)
            for (size_t i = 0; i < thread_.size() && i < finalAt_.size(); ++i) drawBead(e, thread_[i], finalAt_[i], kPuzzleZ + 1);
            return;
        }
        // (While the thread is worked, the purse's picture under the strung beads.)
        e.draw({kPuzzleZ, picture_, purseArt_, purseAt_.left, purseAt_.top});
        for (size_t i = 0; i < thread_.size() && i < threadAt_.size(); ++i) drawBead(e, thread_[i], threadAt_[i], kPuzzleZ + 1);
        if (moving_ >= 0 && place_ >= 0 && place_ < full_) drawBead(e, moving_, threadAt_[size_t(place_)], kPuzzleZ + 1);
        // (The bead in hand is centered on the middle of the pointer's picture, its rectangle from there by half its
        // picture's size less one (halves cut), then moved in from any edge of the view, keeping its size.)
        int32_t x = 0, y = 0;
        if (held_ >= 0 && e.pointerInView(x, y)) {
            const Rect& art = beadArt_[size_t(held_)];
            const Rect& view = e.boot().viewport;
            e.pointerPictureMiddle(x, y);
            const int32_t left = std::max(std::min(x - ((art.width() - 1) >> 1), view.width() - art.width()), 0);
            const int32_t top = std::max(std::min(y - ((art.height() - 1) >> 1), view.height() - art.height()), 0);
            e.draw({kPuzzleZ + 2, picture_, art, left, top});
        }
    }

    std::string image_;
    int32_t full_ = 0, colors_ = 0, pointer_ = 18, allowed_ = 0;
    std::array<Rect, kColors> beadArt_{}, bins_{};
    Rect purseArt_, purseAt_, threadArea_, purseArea_, exitSpot_;
    std::array<Rect, kPlaces> threadAt_{}, finalAt_{};
    std::array<int16_t, kPlaces> design_{};
    SoundRef takeSound_, putSound_, offSound_, closeSound_, wrongSound_, rightSound_, said_;
    Flag closeFlag_, rightFlag_;
    SceneChange solved_, exit_;
    std::shared_ptr<const Surface> picture_;
    std::vector<int> thread_;
    int held_ = -1, moving_ = -1;
    int32_t place_ = 0;
    uint32_t stepAtMs_ = 0, verdictUntilMs_ = 0;
    Stage stage_ = Stage::Idle;
    bool isSolved_ = false, leaving_ = false, stopped_ = false;
    std::string words_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
#endif
};

// ── The grid map (the petroglyph map) ──
// Pieces put on a map's cells from a tray. In game 10: a piece is offered in the tray (at its own tray cell, by its
// number) once its flag is set; with the hand empty a click on a piece, on the map or in the tray, takes it; holding
// one, a click on a cell puts it there, taking up the piece already there; only a put into an empty map cell tests
// the map: solved when, for one of the record's answers, every piece is on its cell. The pieces are kept for the
// scene they were placed in (another scene's are cleared). Cells: a map cell is as large as the first map piece's
// picture and a tray cell as the first tray piece's, a step apart by the record's gaps; a click finds a cell grown by
// half its gap. The piece in hand is drawn in its map look centered on the middle of the pointer's picture, kept
// inside the view.
// The results strip (the game's record turns it on): a row of cells, as many rows and columns as the record gives,
// each as large as the first glyph's rectangle, a step apart by the record's steps; each piece owns two cells side
// by side, its record's slot doubled counted along the rows; while the piece is on the map, the first shows the
// glyph one table gives for its map column and the second the glyph another table gives for its map row (glyphs from
// the record's first picture); off the map the two cells show the scene as it is.
class GridMapPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        piecesImage_ = in.name();
        keeps_ = in.u8() != 0;
        mapRows_ = std::clamp<int32_t>(in.s16(), 0, kSide);
        mapCols_ = std::clamp<int32_t>(in.s16(), 0, kSide);
        trayRows_ = std::clamp<int32_t>(in.s16(), 0, kSide);
        trayCols_ = std::max<int32_t>(std::clamp<int32_t>(in.s16(), 0, kSide), 1);
        stripRows_ = in.s16();
        stripCols_ = in.s16();
        count_ = std::clamp<int32_t>(in.s16(), 0, kPieces);
        mapLeft_ = in.s16();
        mapTop_ = in.s16();
        mapGapDown_ = in.s16();
        mapGapAcross_ = in.s16();
        trayLeft_ = in.s16();
        trayTop_ = in.s16();
        trayGapDown_ = in.s16();
        trayGapAcross_ = in.s16();
        stripLeft_ = in.s16();
        stripTop_ = in.s16();
        stripStepDown_ = in.s16();
        stripStepAcross_ = in.s16();
        for (Rect& r : mapArt_) r = in.rect();
        for (Rect& r : trayArt_) r = in.rect();
        for (Rect& r : glyphs_) r = in.rect();
        stripOn_ = in.u8() == 1;
        for (int16_t& v : rowGlyph_) v = in.s16();
        for (int16_t& v : columnGlyph_) v = in.s16();
        for (int16_t& v : slot_) v = in.s16();
        for (int16_t& f : flags_) f = in.s16();
        answerCount_ = std::clamp<int32_t>(in.s16(), 0, kAnswers);
        for (Answer& a : answers_) {
            for (int16_t& r : a.row) r = in.s16();
            for (int16_t& c : a.col) c = in.s16();
        }
        takeSound_.readNormal(in);
        putSound_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        exitShape_ = in.s16();
        mapW_ = std::max(mapArt_[0].width() - 1, 1);
        mapH_ = std::max(mapArt_[0].height() - 1, 1);
        trayW_ = std::max(trayArt_[0].width() - 1, 1);
        trayH_ = std::max(trayArt_[0].height() - 1, 1);
    }
    Rect exitArea() const override { return state == State::Run && !isSolved_ ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return exitShape_; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        int32_t r = 0, c = 0;
        const bool onMap = cellAt(true, x, y, r, c), onTray = !onMap && cellAt(false, x, y, r, c);
        if (!onMap && !onTray) return -1;
        if (held_ >= 0) return 36;
        return pieceAt(onMap, r, c) >= 0 ? 32 : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        int32_t r = 0, c = 0;
        const bool onMap = cellAt(true, x, y, r, c), onTray = !onMap && cellAt(false, x, y, r, c);
        if (onMap || onTray) {
            const int there = pieceAt(onMap, r, c);
            if (held_ < 0) {
                if (there < 0) return true;
                lift(there);
                held_ = there;
                sound(e, takeSound_);
            } else {
                if (there >= 0) lift(there);
                Piece& p = pieces_[size_t(held_)];
                (onMap ? p.onMap : p.inTray) = true;
                (onMap ? p.mapRow : p.trayRow) = int16_t(r);
                (onMap ? p.mapCol : p.trayCol) = int16_t(c);
                held_ = there;
                sound(e, putSound_);
                if (onMap && there < 0 && solvedNow()) {
                    isSolved_ = true;
                    if (!quiet(solveSound_.name)) solveSound_.play(e);
                }
            }
            keep(e);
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
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            piecesPicture_ = e.resources().image(piecesImage_);
            restore(e);
            held_ = -1;
            isSolved_ = leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (isSolved_ && (quiet(solveSound_.name) || !e.soundPlaying(solveSound_.channel))) state = State::Trigger;
        draw(e);
    }

private:
    static constexpr int32_t kSide = 30, kPieces = 20, kAnswers = 4;
    static constexpr const char* kKey = "gridmap 10";
    struct Piece {
        bool onMap = false, inTray = false;
        int16_t mapRow = 0, mapCol = 0, trayRow = 0, trayCol = 0;
    };
    struct Answer {
        std::array<int16_t, kPieces> row{}, col{};
    };

    Rect cellRect(bool map, int32_t r, int32_t c) const {
        if (map) {
            const int32_t left = mapLeft_ + c * (mapGapAcross_ + mapW_), top = mapTop_ + r * (mapGapDown_ + mapH_);
            return {left, top, left + mapW_ + 1, top + mapH_ + 1};
        }
        const int32_t left = trayLeft_ + c * (trayGapAcross_ + trayW_), top = trayTop_ + r * (trayGapDown_ + trayH_);
        return {left, top, left + trayW_ + 1, top + trayH_ + 1};
    }
    bool cellAt(bool map, int32_t x, int32_t y, int32_t& row, int32_t& col) const {
        const int32_t rows = map ? mapRows_ : trayRows_, cols = map ? mapCols_ : trayCols_;
        const int32_t across = (map ? mapGapAcross_ : trayGapAcross_) / 2, down = (map ? mapGapDown_ : trayGapDown_) / 2;
        for (int32_t r = 0; r < rows; ++r) {
            for (int32_t c = 0; c < cols; ++c) {
                const Rect cell = cellRect(map, r, c);
                if (!Rect{cell.left - across, cell.top - down, cell.right + across, cell.bottom + down}.contains(x, y)) continue;
                row = r;
                col = c;
                return true;
            }
        }
        return false;
    }
    int pieceAt(bool map, int32_t r, int32_t c) const {
        for (int32_t i = 0; i < count_; ++i) {
            const Piece& p = pieces_[size_t(i)];
            if (i == held_) continue;
            if (map ? (p.onMap && p.mapRow == r && p.mapCol == c) : (p.inTray && p.trayRow == r && p.trayCol == c)) return int(i);
        }
        return -1;
    }
    void lift(int piece) {
        pieces_[size_t(piece)].onMap = false;
        pieces_[size_t(piece)].inTray = false;
    }
    // (The take and put sounds: only while their channel is free.)
    static void sound(Engine& e, const SoundRef& s) {
        if (!silentName(s.name) && !e.soundPlaying(s.channel)) s.play(e);
    }
    bool solvedNow() const {
        for (int32_t a = 0; a < answerCount_; ++a) {
            bool all = true;
            for (int32_t i = 0; i < count_ && all; ++i) {
                const Piece& p = pieces_[size_t(i)];
                all = p.onMap && p.mapRow == answers_[size_t(a)].row[size_t(i)] && p.mapCol == answers_[size_t(a)].col[size_t(i)];
            }
            if (all) return true;
        }
        return false;
    }
    void restore(Engine& e) {
        for (Piece& p : pieces_) p = Piece{};
        const int32_t scene = e.currentScene().scene;
        std::istringstream in(e.keptTextOf(kKey));
        int32_t keptScene = -1;
        if (keeps_ && (in >> keptScene) && keptScene == scene) {
            for (Piece& p : pieces_) {
                int32_t a = 0, b = 0, mr = 0, mc = 0, tr = 0, tc = 0;
                if (!(in >> a >> b >> mr >> mc >> tr >> tc)) break;
                p = {a != 0, b != 0, int16_t(mr), int16_t(mc), int16_t(tr), int16_t(tc)};
            }
        }
        // A piece whose flag is set and is not on the map goes to its own tray cell.
        for (int32_t i = 0; i < count_; ++i) {
            Piece& p = pieces_[size_t(i)];
            const int16_t flag = flags_[size_t(i)];
            if (flag == -1 || !e.flag(flag, 1) || p.onMap) continue;
            p.inTray = true;
            p.trayRow = int16_t(i / trayCols_);
            p.trayCol = int16_t(i % trayCols_);
        }
        keep(e);
    }
    void keep(Engine& e) const {
        std::ostringstream out;
        out << e.currentScene().scene;
        for (const Piece& p : pieces_) {
            out << ' ' << (p.onMap ? 1 : 0) << ' ' << (p.inTray ? 1 : 0) << ' ' << p.mapRow << ' ' << p.mapCol << ' ' << p.trayRow << ' ' << p.trayCol;
        }
        e.keptText(kKey) = out.str();
    }
    void draw(Engine& e) const {
        if (!e.drawing()) return;
        for (int32_t i = 0; i < count_; ++i) {
            const Piece& p = pieces_[size_t(i)];
            if (i == held_) continue;
            if (p.onMap && picture_) {
                const Rect at = cellRect(true, p.mapRow, p.mapCol);
                e.draw({kPuzzleZ, picture_, mapArt_[size_t(i)], at.left, at.top});
            } else if (p.inTray && piecesPicture_) {
                const Rect at = cellRect(false, p.trayRow, p.trayCol);
                e.draw({kPuzzleZ, piecesPicture_, trayArt_[size_t(i)], at.left, at.top});
            }
        }
        // (The results strip after the pieces and before the piece in hand.)
        if (stripOn_ && picture_ && stripCols_ > 0) {
            const int32_t w = glyphs_[0].right - glyphs_[0].left, h = glyphs_[0].bottom - glyphs_[0].top;
            const auto glyph = [&](int16_t index, int32_t r, int32_t c) {
                if (index < 0 || size_t(index) >= glyphs_.size()) return;
                e.draw({kPuzzleZ, picture_, glyphs_[size_t(index)], stripLeft_ + c * (stripStepAcross_ + w), stripTop_ + r * (stripStepDown_ + h)});
            };
            for (int32_t i = 0; i < count_; ++i) {
                const Piece& p = pieces_[size_t(i)];
                if (!p.onMap) continue;
                const int32_t v = 2 * slot_[size_t(i)], r = v / stripCols_, c = v % stripCols_;
                if (r >= stripRows_) continue;
                if (p.mapCol >= 0 && size_t(p.mapCol) < columnGlyph_.size()) glyph(columnGlyph_[size_t(p.mapCol)], r, c);
                if (p.mapRow >= 0 && size_t(p.mapRow) < rowGlyph_.size()) glyph(rowGlyph_[size_t(p.mapRow)], r, c + 1);
            }
        }
        // (The piece in hand from the first picture, in its map look, at a rectangle the first map piece's size
        // centered on the middle of the pointer's picture (halves rounded down) and moved in from any edge of the view
        // it crosses.)
        int32_t x = 0, y = 0;
        if (held_ >= 0 && picture_ && e.pointerInView(x, y)) {
            const Rect& view = e.boot().viewport;
            e.pointerPictureMiddle(x, y);
            const int32_t w = mapArt_[0].width(), h = mapArt_[0].height();
            const int32_t left = std::max(std::min(x - (w >> 1), view.width() - w), 0);
            const int32_t top = std::max(std::min(y - (h >> 1), view.height() - h), 0);
            e.draw({kPuzzleZ + 1, picture_, mapArt_[size_t(held_)], left, top});
        }
    }

    std::string image_, piecesImage_;
    bool keeps_ = false;
    int32_t mapRows_ = 0, mapCols_ = 0, trayRows_ = 0, trayCols_ = 1, count_ = 0;
    int32_t mapLeft_ = 0, mapTop_ = 0, mapGapDown_ = 0, mapGapAcross_ = 0;
    int32_t trayLeft_ = 0, trayTop_ = 0, trayGapDown_ = 0, trayGapAcross_ = 0;
    int32_t mapW_ = 1, mapH_ = 1, trayW_ = 1, trayH_ = 1;
    std::array<Rect, kPieces> mapArt_{}, trayArt_{};
    int32_t stripRows_ = 0, stripCols_ = 0, stripLeft_ = 0, stripTop_ = 0, stripStepDown_ = 0, stripStepAcross_ = 0;
    std::array<Rect, kPieces> glyphs_{};
    bool stripOn_ = false;
    std::array<int16_t, kPieces> rowGlyph_{}, columnGlyph_{}, slot_{};
    std::array<int16_t, kPieces> flags_{};
    int32_t answerCount_ = 0;
    std::array<Answer, kAnswers> answers_{};
    SoundRef takeSound_, putSound_, solveSound_;
    Outcome solved_, exit_;
    Rect exitSpot_;
    int32_t exitShape_ = 9;
    std::shared_ptr<const Surface> picture_, piecesPicture_;
    std::array<Piece, kPieces> pieces_{};
    int held_ = -1;
    bool isSolved_ = false, leaving_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// The number square (game 15's "grid flow"). A grid of number cells, some blank, and loose numbered
// pieces in a tray. The record lays the grid out on a board of twice the grid's size plus one each way: the cells at
// the odd places, an adding mark at every even place, a head at the start of each row (to the left, running across) and
// each column (above, running down), and a result at each row's and column's far end. A click takes a piece out of a
// player's cell or a tray place and puts the piece carried there (a swap when both happen); a click on nothing returns
// the carried piece to the first free tray place, where the record allows it. After any change each block's player's
// cells showing a number shown twice in their block are flagged, and every head walks its line: numbers are queued and
// added at each adding mark, an empty cell leaves the line unfinished, and at the result the head is marked right (or
// wrong), unless the line is unfinished or holds a flagged cell. A mark turning on or off plays one of six sounds; the
// puzzle is solved when every head is marked right. A piece carried is drawn at the pointer. Nothing slides: a piece is
// put down at once.
class MagicBoxPuzzle : public Puzzle {
public:
    void readWith(In& in, Engine& e) override {
        read(in);
        // (Each of these the reader's checks sends to the error routine, which ends the game. Game 15's one record
        // passes them all.)
        if (!loadError_.empty()) e.endProgram("number square: " + loadError_);
    }
    void read(In& in) override {
        loadError_.clear();
        // (The grid kind: 0, the number square, is the only one the game makes.)
        if (in.s16() != 0) {
            loadError_ = "a grid kind other than the number square";
            return;
        }
        columns_ = in.s32();
        rows_ = in.s32();
        blockColumns_ = in.s32();
        blockRows_ = in.s32();
        if (columns_ <= 0 || rows_ <= 0 || columns_ > 64 || rows_ > 64 || blockColumns_ <= 0 || blockRows_ <= 0 ||
            columns_ % blockColumns_ != 0 || rows_ % blockRows_ != 0) {
            loadError_ = "the grid does not divide evenly into its blocks";
            return;
        }
        boardWidth_ = 2 * columns_ + 2;
        boardHeight_ = 2 * rows_ + 2;
        everyCellPlayers_ = in.u8() != 0;
        placedStayPlayers_ = in.u8() != 0;
        returnToTray_ = in.u8() != 0;
        board_.clear();
        for (int32_t j = 0; j < rows_; ++j) {
            for (int32_t i = 0; i < columns_; ++i) {
                Node n;
                n.kind = kNumber;
                n.value = in.s32();
                n.players = everyCellPlayers_ || n.value == 0;
                board_[{2 * i + 1, 2 * j + 1}] = n;
            }
        }
        // The players' cells take the places' rectangles in the board's order (row by row).
        const std::vector<Rect> places = readRects(in);
        size_t next = 0;
        for (auto& [key, n] : board_) {
            if (next >= places.size()) break;
            if (n.players) n.place = places[next++];
        }
        tray_.assign(size_t(std::max<int16_t>(in.s16(), 0)), Piece{});
        for (Piece& p : tray_) p.value = in.s32();
        tileImage_ = in.name();
        tileArt_ = readRects(in);
        const std::vector<Rect> trayPlaces = readRects(in);
        if (trayPlaces.size() < tray_.size()) {
            loadError_ = "more loose pieces than tray places";
            return;
        }
        for (size_t i = 0; i < tray_.size(); ++i) tray_[i].place = trayPlaces[i];
        markImage_ = in.name();
        markArt_ = readRects(in);
        heads_.assign(size_t(std::max<int16_t>(in.s16(), 0)), Head{});
        for (Head& h : heads_) h.mark = in.rect();
        if (heads_.size() != size_t(rows_ + columns_)) {
            loadError_ = "the heads' count is not the rows' and columns' count";
            return;
        }
        // The rows' heads first, then the columns'; each head's place holds the way its line runs, and its result
        // lies at the board's far edge.
        size_t head = 0;
        for (int32_t y = 1; y < boardHeight_ - 1; y += 2) {
            heads_[head].x = 0;
            heads_[head++].y = y;
            board_[{0, y}] = Node{kHeadMark, kAcross};
            board_[{boardWidth_ - 1, y}] = Node{kResult, in.s32()};
        }
        for (int32_t x = 1; x < boardWidth_ - 1; x += 2) {
            heads_[head].x = x;
            heads_[head++].y = 0;
            board_[{x, 0}] = Node{kHeadMark, kDown};
            board_[{x, boardHeight_ - 1}] = Node{kResult, in.s32()};
        }
        for (int32_t x = 2; x < boardWidth_; x += 2) {
            for (int32_t y = 0; y < boardHeight_; ++y) board_[{x, y}] = Node{kAdd, 1};
        }
        for (int32_t y = 2; y < boardHeight_; y += 2) {
            for (int32_t x = 0; x < boardWidth_; ++x) board_[{x, y}] = Node{kAdd, 1};
        }
        carryShape_ = in.u16();
        overShape_ = in.u16();
        carryOffsetX_ = in.s32();
        carryOffsetY_ = in.s32();
        for (SpokenSoundBlock& s : sounds_) s.read(in);
        readSceneFrameFlag(in, solved_);
        solveSound_.read(in);
        // (A failure's scene, flag and sound: read, and used by nothing of the class.)
        in.skip(2 + 2 + 2 + 1);
        SpokenSoundBlock failSound;
        failSound.read(in);
        ways_ = readWaysOut(in);
        carried_ = 0;
        carrying_ = false;
        dirty_ = true;
    }
    Rect exitArea() const override { return state == State::Run && !carrying_ && !ways_.empty() ? ways_[0].area : Rect{}; }
    int32_t exitShape() const override { return !ways_.empty() && ways_[0].shape != 0 ? ways_[0].shape : 9; }
    bool partShapeUntranslated() const override { return true; }  // (the record's own shapes, passed on as they are)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (carrying_) return carryShape_;
        const Hit h = hitAt(x, y);
        if (h.tray >= 0) return tray_[size_t(h.tray)].set() ? int32_t(overShape_) : -1;
        if (h.cell) return board_.at(*h.cell).set() ? int32_t(overShape_) : -1;
        return -1;
    }
    bool partLit(int32_t x, int32_t y) const override {
        if (!carrying_) return true;
        const Hit h = hitAt(x, y);
        return h.tray >= 0 || h.cell;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        const Hit h = hitAt(x, y);
        bool changed = dirty_;
        auto take = [&](Value& v) {
            const Value out = v;
            if (v.set()) changed = true;
            v.value = 0;
            return out;
        };
        auto pickUp = [&](const Value& v, int soundIndex) {
            carried_ = v.value;
            carrying_ = true;
            changed = true;
            sounds_[size_t(soundIndex)].play(e);
        };
        if (h.cell) {
            Node& n = board_.at(*h.cell);
            const Value old = take(n);
            if (carrying_) {
                n.value = carried_;
                sounds_[kPutInGrid].play(e);
                if (!placedStayPlayers_) n.players = false;
                changed = true;
                carrying_ = false;
            }
            if (old.set()) pickUp(old, kTakeFromGrid);
        } else if (h.tray >= 0) {
            Piece& p = tray_[size_t(h.tray)];
            const Value old = take(p);
            if (carrying_) {
                p.value = carried_;
                sounds_[kPutInTray].play(e);
                changed = true;
                carrying_ = false;
            }
            if (old.set()) pickUp(old, kTakeFromTray);
        } else if (carrying_ && returnToTray_) {
            for (Piece& p : tray_) {
                if (p.set()) continue;
                p.value = carried_;
                sounds_[kPutInTray].play(e);
                changed = true;
                carrying_ = false;
                break;
            }
        }
        if (changed) {
            dirty_ = true;
            if (check(e)) state = State::Trigger;
            return true;
        }
        // (A click that changes nothing takes the way out under it, when no piece is carried.)
        const WayOut* way = nullptr;
        for (const WayOut& w : ways_) {
            if (w.area.contains(x, y)) way = &w;
        }
        if (way && !carrying_) {
            e.setFlag(way->flag);
            e.changeScene(way->change);
            finish();
        }
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            e.setHeldItem(-1);
            triggerStage_ = 0;
            state = State::Run;
            if (check(e)) state = State::Trigger;
        }
        if (state == State::Trigger) {
            // (The solving block plays its sound, waits for it to end, then sets its flag and changes the scene.)
            if (triggerStage_ == 0) {
                solveSound_.play(e);
                triggerStage_ = 1;
            } else if (!solveSound_.playing(e)) {
                flagThenScene(e, solved_);
                finish();
                return;
            }
        }
        draw(e);
        dirty_ = false;  // (the original's drawing step clears its change mark every frame)
    }

private:
    // Board places: x then y, ordered row by row (y first), as the original's map orders them.
    struct Key {
        int32_t x = 0, y = 0;
        bool operator<(const Key& o) const { return y != o.y ? y < o.y : x < o.x; }
    };
    enum Kind : int32_t { kHeadMark = 0, kResult = 1, kAdd = 2, kNumber = 3 };
    enum : int32_t { kAcross = 1, kDown = 0x40 };
    enum { kPutInGrid = 0, kPutInTray = 1, kTakeFromGrid = 2, kTakeFromTray = 3, kRightOn = 4, kWrongOn = 5,
           kDoubledOn = 6, kRightOff = 7, kWrongOff = 8, kDoubledOff = 9, kSounds = 10 };
    // A held number: a number holds something unless it is 0; every other kind always does.
    struct Value {
        int32_t kind = kNumber;
        int32_t value = 0;
        bool set() const { return kind != kNumber || value != 0; }
    };
    struct Node : Value {
        Node() = default;
        Node(int32_t k, int32_t v) {
            kind = k;
            value = v;
        }
        bool players = false;  // a cell the player may take from and put into
        bool doubled = false;  // a player's cell whose number its block shows twice
        Rect place;            // where it is drawn (players' cells only)
    };
    struct Piece : Value {
        Rect place;
    };
    struct Head {
        Rect mark;
        int32_t x = 0, y = 0;
        bool right = false, doubled = false, wrong = false;
    };
    struct Hit {
        int32_t tray = -1;
        std::optional<Key> cell;
    };
    // What the pointer is over: a tray place (the last in the list whose place holds the point, whatever it holds),
    // else the first player's cell, in the board's order, whose place holds it.
    Hit hitAt(int32_t x, int32_t y) const {
        Hit h;
        for (size_t i = tray_.size(); i-- > 0;) {
            if (tray_[i].place.contains(x, y)) {
                h.tray = int32_t(i);
                return h;
            }
        }
        for (const auto& [key, n] : board_) {
            if (n.place.contains(x, y) && n.players) {
                h.cell = key;
                return h;
            }
        }
        return h;
    }
    // Each block's players' cells holding a number the block holds more than once are flagged.
    static void flagBlocks(std::map<Key, Node>& board, int32_t blocksAcross, int32_t blocksDown, int32_t bw, int32_t bh) {
        for (int32_t by = 0; by < blocksDown; ++by) {
            for (int32_t bx = 0; bx < blocksAcross; ++bx) {
                std::vector<Node*> cells;
                for (int32_t r = 0; r < bh; ++r) {
                    for (int32_t c = 0; c < bw; ++c) cells.push_back(&board.at({2 * (bx * bw + c) + 1, 2 * (by * bh + r) + 1}));
                }
                std::map<int32_t, int32_t> seen;
                for (const Node* n : cells) ++seen[n->value];
                for (Node* n : cells) n->doubled = n->set() && n->players && seen[n->value] > 1;
            }
        }
    }
    // A head's walk of its line (its marks set). Its way is its head mark's, across or down; a mark of any other value
    // keeps the way of the head walked before (dx, dy carried from head to head, as the original does).
    static void walk(Head& h, const std::map<Key, Node>& board, int32_t width, int32_t height, int32_t& dx, int32_t& dy) {
        h.right = h.wrong = h.doubled = false;
        const auto at = board.find({h.x, h.y});
        if (at != board.end() && at->second.value == kAcross) dx = 1, dy = 0;
        else if (at != board.end() && at->second.value == kDown) dx = 0, dy = 1;
        if (dx == 0 && dy == 0) return;
        int32_t running = 0;
        std::vector<int32_t> queue;
        bool unfinished = false;
        for (int32_t x = h.x + dx, y = h.y + dy; x >= 0 && x < width && y >= 0 && y < height; x += dx, y += dy) {
            const auto it = board.find({x, y});
            if (it == board.end()) {
                unfinished = true;
                continue;
            }
            const Node& n = it->second;
            h.doubled = h.doubled || n.doubled;
            if (!n.set()) unfinished = true;
            if (n.kind == kResult) {
                if (unfinished || h.doubled) return;
                h.right = running == n.value;
                h.wrong = running != n.value;
                return;
            }
            if (n.kind == kAdd) {
                for (int32_t v : queue) running += v;
                queue.clear();
            } else if (n.kind == kNumber) {
                queue.push_back(n.value);
            }
        }
    }
    // After a change (and as the puzzle begins): the blocks' flags, every head's walk, a sound for each mark turning on
    // or off; true when every head is right.
    bool check(Engine& e) {
        flagBlocks(board_, columns_ / blockColumns_, rows_ / blockRows_, blockColumns_, blockRows_);
        size_t right = 0;
        int32_t dx = 1, dy = 0;
        for (Head& h : heads_) {
            const Head before = h;
            walk(h, board_, boardWidth_, boardHeight_, dx, dy);
            if (!before.right && h.right) sounds_[kRightOn].play(e);
            if (!before.wrong && h.wrong) sounds_[kWrongOn].play(e);
            if (!before.doubled && h.doubled) sounds_[kDoubledOn].play(e);
            if (before.right && !h.right) sounds_[kRightOff].play(e);
            if (before.wrong && !h.wrong) sounds_[kWrongOff].play(e);
            if (before.doubled && !h.doubled) sounds_[kDoubledOff].play(e);
            if (before.right != h.right || before.wrong != h.wrong || before.doubled != h.doubled) dirty_ = true;
            if (h.right) ++right;
        }
        return right == heads_.size();
    }
    // (The engine's reader adds one to a rectangle's right and bottom when it has a size: these are them as written.)
    static int32_t writtenRight(const Rect& r) { return r.right > r.left && r.bottom > r.top ? r.right - 1 : r.right; }
    static int32_t writtenBottom(const Rect& r) { return r.right > r.left && r.bottom > r.top ? r.bottom - 1 : r.bottom; }
    const Rect* art(const std::vector<Rect>& list, int32_t index) const {
        return index >= 0 && size_t(index) < list.size() ? &list[size_t(index)] : nullptr;
    }
    // The board's cells in its order (a held number drawn from the tile picture, its art the number less one, where the
    // cell has a place), the tray's pieces last to first, then the heads' marks last to first (the record's third mark
    // art for a flagged line, else the second for a wrong one, else the first for a right one, where that art is not
    // empty), and the carried piece at the pointer, moved by the record's offset.
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (!tiles_ && e.resources().has(tileImage_)) tiles_ = e.resources().image(tileImage_);
        if (!marks_ && e.resources().has(markImage_)) marks_ = e.resources().image(markImage_);
        auto drawValue = [&](const Value& v, const Rect& at) {
            if (!tiles_ || !v.set() || at.empty() || v.kind != kNumber) return;
            if (const Rect* a = art(tileArt_, v.value - 1)) e.draw({kPuzzleZ, tiles_, *a, at.left, at.top});
        };
        for (const auto& [key, n] : board_) drawValue(n, n.place);
        for (size_t i = tray_.size(); i-- > 0;) drawValue(tray_[i], tray_[i].place);
        if (marks_) {
            for (size_t i = heads_.size(); i-- > 0;) {
                const Head& h = heads_[i];
                const int32_t which = h.doubled ? 2 : h.wrong ? 1 : h.right ? 0 : -1;
                const Rect* a = art(markArt_, which);
                if (a && !a->empty()) e.draw({kPuzzleZ, marks_, *a, h.mark.left, h.mark.top});
            }
        }
        int32_t x = 0, y = 0;
        if (carrying_ && tiles_ && e.pointerInView(x, y)) {
            if (const Rect* a = art(tileArt_, carried_ - 1)) {
                // (The art's middle (its edges as written, the middle by halves) put on the pointer, the move cut
                // toward zero, then moved back by the record's offset.)
                const double midX = a->left + (writtenRight(*a) - a->left) * 0.5;
                const double midY = a->top + (writtenBottom(*a) - a->top) * 0.5;
                e.draw({kPuzzleZ + 1, tiles_, *a, a->left + int32_t(double(x) - midX) - carryOffsetX_,
                        a->top + int32_t(double(y) - midY) - carryOffsetY_});
            }
        }
    }

    std::string loadError_;
    int32_t columns_ = 0, rows_ = 0, blockColumns_ = 1, blockRows_ = 1, boardWidth_ = 0, boardHeight_ = 0;
    bool everyCellPlayers_ = false, placedStayPlayers_ = false, returnToTray_ = false;
    std::map<Key, Node> board_;
    std::vector<Piece> tray_;
    std::vector<Head> heads_;
    std::string tileImage_, markImage_;
    std::vector<Rect> tileArt_, markArt_;
    uint16_t carryShape_ = 0, overShape_ = 0;
    int32_t carryOffsetX_ = 0, carryOffsetY_ = 0;
    std::array<SpokenSoundBlock, kSounds> sounds_;
    SceneAndFlag solved_;
    SpokenSoundBlock solveSound_;
    std::vector<WayOut> ways_;
    int32_t carried_ = 0;
    bool carrying_ = false, dirty_ = true;
    int triggerStage_ = 0;
    std::shared_ptr<const Surface> tiles_, marks_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    static bool middle(const Rect& r, int32_t& x, int32_t& y);
    std::map<Key, int32_t> solve() const;
    void walkAll(std::vector<Head>& heads, const std::map<Key, Node>& board) const;
#endif
};

// The necklace: a box of shells of several kinds and strands hanging from needles. A click takes a shell from the box
// (how many of each are left is a value of the game's table, so the box keeps its count between visits); a click on a
// needle strings it: it slides down the strand, taking the record's time for the strand's whole length, and stacks on
// the shells already there, and a flag is set. A strand takes only the kinds it lists, and only while there is room; a
// full one may let the shell on top be swapped for the one carried. A click on a needle (or, on some strands, on the
// top shell) takes the top shell back. A click elsewhere puts the carried shell back in the box. Solved once every
// strand holds its design, top first; left unsolved, the shells strung go back into the box if the record says so.
// (Layout and behavior of game 15, its BeadPuzzle. The record
// lengths agree for the game's records.)
class NecklacePuzzle : public Puzzle {
public:
    void read(In& in) override {
        refund_ = in.u8() != 0;
        overlapPlaced_ = in.s32();
        overlapFalling_ = in.s32();
        dropFlag_.label = in.s16();
        dropFlag_.value = in.u8();
        carryShape_ = in.u16();
        overShape_ = in.u16();
        in.skip(8);  // where the carried shell sits from the pointer
        countFont_ = in.u16();
        in.skip(2);
        const uint16_t countExtraY = in.u16();
        countX_ = in.s32();
        countY_ = in.s32() + countExtraY;
        kinds_.resize(in.u16());
        for (Kind& k : kinds_) {
            k.key = in.s32();
            k.overlaps = in.u8() != 0;
            for (size_t& image : k.images) image = imageIndex(in.name());  // carried, strung, in the box
        }
        shells_.resize(in.u16());
        for (Shell& s : shells_) {
            s.kind = in.u8();
            s.carried = rawRect(in);
            s.strung = rawRect(in);
            s.boxArt = rawRect(in);
            s.box = rawRect(in);
            s.value = in.s16();
        }
        strands_.resize(in.u16());
        for (Strand& s : strands_) {
            s.grabTop = in.u8() != 0;
            s.swaps = in.u8() != 0;
            s.kinds.resize(in.u16());
            for (uint8_t& k : s.kinds) k = in.u8();
            s.design.resize(in.u16());
            for (uint16_t& d : s.design) d = in.u16();
            s.needle = rawRect(in);
            s.area = rawRect(in);
            uint32_t bits = in.u32();
            std::memcpy(&s.dropSeconds, &bits, 4);
        }
        pickUpSound_.read(in);
        putDownSound_.read(in);
        SpokenSoundBlock unused;
        unused.read(in);
        solved_ = readChange(in);
        solveSound_.read(in);
        unsolved_ = readChange(in);
        unsolvedSound_.read(in);
        readFirstWayOut(in, way_);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    // (Its pointers are numbers of its record's: see Record::partShapeFromData.)
    bool partShapeFromData() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || !engine_) return -1;
        if (carried_ >= 0) return carryShape_;
        const Hover h = hover(*engine_, x, y);
        return h.strand >= 0 || h.shell >= 0 ? int32_t(overShape_) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || solvedNow_ || leaving_) return false;
        if (falling_ >= 0) return true;  // nothing can be clicked while a shell slides down
        const Hover h = hover(e, x, y);
        if (h.strand >= 0) {
            Strand& strand = strands_[size_t(h.strand)];
            if (carried_ >= 0) {
                int32_t displaced = -1;
                if (h.swap) {
                    displaced = strand.placed.back().shell;
                    strand.placed.pop_back();
                }
                stringOn(e, h.strand);
                carried_ = displaced;
            } else {
                carried_ = strand.placed.back().shell;
                strand.placed.pop_back();
            }
            return true;
        }
        if (h.shell >= 0) {
            const int32_t was = carried_;
            if (was >= 0) {
                addCount(e, shells_[size_t(was)], 1);
                putDownSound_.play(e);
                carried_ = -1;
            }
            if (was != h.shell) {  // (a click on the shell carried puts it back)
                addCount(e, shells_[size_t(h.shell)], -1);
                carried_ = h.shell;
                pickUpSound_.play(e);
            }
            return true;
        }
        if (carried_ >= 0) {
            addCount(e, shells_[size_t(carried_)], 1);
            putDownSound_.play(e);
            carried_ = -1;
            return true;
        }
        if (way_.area.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            for (Strand& s : strands_) s.placed.clear();
            carried_ = falling_ = -1;
            solvedNow_ = leaving_ = false;
            e.setHeldItem(-1);
            ticks_.restart();
            state = State::Run;
        }
        // (In game 15: each step is handed the whole 20 ms ticks since the record's mark (see StepTicks); the falling
        // shell moves only on a whole tick, by the gap to where it lands times the share of the time left those ticks
        // are (at most all of it), cut toward zero; at none left it is placed.)
        const int32_t ticks = ticks_.take(e);
        if (state == State::Run && falling_ >= 0 && ticks > 0) {
            Placed& p = strands_[size_t(falling_)].placed.back();
            const double share = std::min(1.0, double(ticks) / double(std::max(fallLeft_, 1)));
            const int32_t y = p.at.top + int32_t(double(fallTo_ - p.at.top) * share);
            fallLeft_ -= ticks;
            p.at = {p.at.left, fallLeft_ <= 0 ? fallTo_ : y, p.at.left + p.at.width(), (fallLeft_ <= 0 ? fallTo_ : y) + p.at.height()};
            if (fallLeft_ <= 0) {
                falling_ = -1;
                if (isSolved()) {
                    solvedNow_ = true;
                    state = State::Trigger;
                }
            }
        }
        if (state == State::Trigger) {
            if (solvedNow_) {
                solveSound_.play(e);
                if (solved_.scene != kNoScene) e.changeScene(solved_);
            } else {
                giveBack(e);
                unsolvedSound_.play(e);
                e.setFlag(way_.flag);
                e.changeScene(unsolved_.scene != kNoScene ? unsolved_ : way_.change);
            }
            finish();
            return;
        }
        draw(e);
    }

private:
    struct Kind {
        int32_t key = 0;
        bool overlaps = false;
        std::array<size_t, 3> images{};
    };
    struct Shell {
        uint8_t kind = 0;
        Rect carried, strung, boxArt, box;
        int16_t value = kNoTableIndex;  // the table's value that counts how many are left
    };
    struct Placed {
        int32_t shell = -1;
        Rect at;
    };
    struct Strand {
        bool grabTop = false, swaps = false;
        std::vector<uint8_t> kinds;
        std::vector<uint16_t> design;  // the values of the shells wanted, top first
        Rect needle, area;
        float dropSeconds = 0;  // for the strand's whole length
        std::vector<Placed> placed;  // bottom first
    };
    struct Hover {
        int32_t strand = -1, shell = -1;
        bool swap = false;
    };
    static constexpr int16_t kNoTableIndex = 255;
    enum { kCarried = 0, kStrung = 1, kInBox = 2 };

    static SceneChange readChange(In& in) {
        SceneChange c;
        c.scene = in.u16();
        c.frame = in.u16();
        c.verticalOffset = uint16_t(std::max<int16_t>(in.s16(), 0));
        c.continueSound = in.u8() != 0;
        return c;
    }
    // The shells' and strands' rectangles as written: sizes are right less left and bottom less top, and a point lies
    // in one short of its right and bottom (as game 15 takes them for the strands' room, the falls and the clicks).
    static Rect rawRect(In& in) {
        Rect r;
        r.left = in.s32();
        r.top = in.s32();
        r.right = in.s32();
        r.bottom = in.s32();
        return r;
    }
    // A part of a picture as drawn, its right and bottom inside it (as In::rect gives the other records' rectangles).
    static Rect art(const Rect& r) {
        if (r.right <= r.left || r.bottom <= r.top) return r;
        return {r.left, r.top, r.right + 1, r.bottom + 1};
    }
    size_t imageIndex(const std::string& name) {
        const auto it = std::find(imageNames_.begin(), imageNames_.end(), name);
        if (it != imageNames_.end()) return size_t(it - imageNames_.begin());
        imageNames_.push_back(name);
        return imageNames_.size() - 1;
    }
    const Kind* kindOf(const Shell& s) const {
        for (const Kind& k : kinds_) {
            if (k.key == int32_t(s.kind)) return &k;
        }
        return nullptr;
    }
    static int32_t count(const Engine& e, const Shell& s) {
        if (s.value == kNoTableIndex) return 0;
        const double v = e.value(size_t(s.value));
        return v == kNoValue ? 0 : int32_t(v);
    }
    static void addCount(Engine& e, const Shell& s, int32_t delta) {
        if (s.value == kNoTableIndex) return;
        e.setValue(size_t(s.value), double(count(e, s) + delta));
    }
    // Where the next shell strung comes to rest, and where it would with the top one taken away.
    static int32_t restOn(const Strand& s) { return s.placed.empty() ? s.area.bottom : s.placed.back().at.top; }
    static int32_t restBelow(const Strand& s) { return s.placed.size() < 2 ? s.area.bottom : s.placed[s.placed.size() - 2].at.top; }
    Hover hover(const Engine& e, int32_t x, int32_t y) const {
        Hover h;
        for (size_t i = 0; i < strands_.size(); ++i) {
            const Strand& s = strands_[i];
            if (carried_ >= 0 && s.needle.contains(x, y)) {
                const Shell& held = shells_[size_t(carried_)];
                const int32_t extent = held.strung.height() - overlapFalling_;
                if (std::find(s.kinds.begin(), s.kinds.end(), held.kind) == s.kinds.end()) continue;
                if (restOn(s) - extent > s.area.top) {
                    h.strand = int32_t(i);
                    return h;
                }
                if (s.swaps && !s.placed.empty() && restBelow(s) - extent > s.area.top) {
                    h.strand = int32_t(i);
                    h.swap = true;
                    return h;
                }
                continue;
            }
            if (carried_ >= 0 || s.placed.empty()) continue;
            if ((s.grabTop ? s.placed.back().at : s.needle).contains(x, y)) {
                h.strand = int32_t(i);
                return h;
            }
        }
        for (size_t i = 0; i < shells_.size(); ++i) {
            if (shells_[i].box.contains(x, y) && count(e, shells_[i]) > 0) {
                h.shell = int32_t(i);
                return h;
            }
        }
        return h;
    }
    void stringOn(Engine& e, int32_t index) {
        Strand& s = strands_[size_t(index)];
        const Shell& held = shells_[size_t(carried_)];
        const Kind* kind = kindOf(held);
        const bool overlaps = kind && kind->overlaps;
        // It starts at the top of the strand, across its middle, and falls to what it lands on.
        const int32_t width = held.strung.width() - (overlaps ? overlapPlaced_ : 0);
        Placed p;
        p.shell = carried_;
        const int32_t left = s.area.left + (s.area.width() - width) / 2;
        p.at = {left, s.area.top, left + held.strung.width(), s.area.top + held.strung.height()};
        const int32_t rest = restOn(s);
        const int32_t full = s.area.height();
        // (In game 15: the fall's time is the strand's seconds times the share of the strand the shell falls, times 50,
        // in whole 20 ms ticks, cut toward zero, at least one.)
        const double ticks = full != 0 ? double(s.dropSeconds) * double(rest - s.area.top) * 50.0 / double(full) : 0.0;
        fallLeft_ = std::max<int32_t>(std::isfinite(ticks) && std::fabs(ticks) < 2.0e9 ? int32_t(ticks) : 1, 1);
        fallTo_ = rest - held.strung.height() + (overlaps ? overlapFalling_ : 0);
        falling_ = index;
        s.placed.push_back(p);
        e.setFlag(dropFlag_);
        putDownSound_.play(e);
    }
    bool isSolved() const {
        for (const Strand& s : strands_) {
            if (s.placed.size() != s.design.size()) return false;
            for (size_t j = 0; j < s.design.size(); ++j) {
                if (shells_[size_t(s.placed[s.placed.size() - 1 - j].shell)].value != int16_t(s.design[j])) return false;
            }
        }
        return true;
    }
    // Everything strung, and the shell carried, back into the box (when the record says so).
    void giveBack(Engine& e) {
        if (!refund_) return;
        for (Strand& s : strands_) {
            for (const Placed& p : s.placed) addCount(e, shells_[size_t(p.shell)], 1);
            s.placed.clear();
        }
        if (carried_ >= 0) addCount(e, shells_[size_t(carried_)], 1);
        carried_ = -1;
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (images_.empty()) {
            for (const std::string& name : imageNames_) images_.push_back(e.resources().has(name) ? e.resources().image(name) : nullptr);
        }
        const auto picture = [&](const Shell& s, int which) -> std::shared_ptr<const Surface> {
            const Kind* k = kindOf(s);
            return k && k->images[size_t(which)] < images_.size() ? images_[k->images[size_t(which)]] : nullptr;
        };
        for (const Shell& s : shells_) {
            if (auto p = picture(s, kInBox); p && !s.boxArt.empty()) e.draw({kPuzzleZ, p, art(s.boxArt), s.box.left, s.box.top});
            drawCount(e, s);
        }
        for (const Strand& strand : strands_) {
            for (const Placed& placed : strand.placed) {
                const Shell& s = shells_[size_t(placed.shell)];
                if (auto p = picture(s, kStrung); p && !s.strung.empty()) e.draw({kPuzzleZ + 1, p, art(s.strung), placed.at.left, placed.at.top});
            }
        }
        int32_t x = 0, y = 0;
        if (carried_ >= 0 && e.pointerInView(x, y)) {
            const Shell& s = shells_[size_t(carried_)];
            if (auto p = picture(s, kCarried); p && !s.carried.empty()) {
                const Rect part = art(s.carried);
                e.draw({kPuzzleZ + 2, p, part, x - part.width() / 2, y - part.height() / 2});
            }
        }
    }
    // How many of a shell are left, written by its place in the box.
    void drawCount(Engine& e, const Shell& s) {
        if (s.value == kNoTableIndex) return;
        const size_t font = countFont_ < e.fonts().count() ? countFont_ : 0;
        if (font >= e.fonts().count()) return;
        const std::string text = std::to_string(count(e, s));
        std::shared_ptr<Surface>& written = written_[text];
        if (!written) {
            int32_t used = 0;
            written = std::make_shared<Surface>(e.fonts().render(font, text, e.fonts().width(font, text) + 4, e.fonts().lineHeight(font), 0, 0, used));
        }
        e.draw({kPuzzleZ + 1, written, written->bounds(), s.box.left + countX_, s.box.top + countY_});
    }

    bool refund_ = false;
    int32_t overlapPlaced_ = 0, overlapFalling_ = 0;
    Flag dropFlag_;
    uint16_t carryShape_ = 0, overShape_ = 0, countFont_ = 0;
    int32_t countX_ = 0, countY_ = 0;
    std::vector<std::string> imageNames_;
    std::vector<Kind> kinds_;
    std::vector<Shell> shells_;
    std::vector<Strand> strands_;
    SpokenSoundBlock pickUpSound_, putDownSound_, solveSound_, unsolvedSound_;
    SceneChange solved_, unsolved_;
    WayOut way_;
    int32_t carried_ = -1, falling_ = -1, fallTo_ = 0, fallLeft_ = 1;  // fallLeft_: the fall's ticks still to go
    StepTicks ticks_;  // the record's tick mark (see execute)
    bool solvedNow_ = false, leaving_ = false;
    Engine* engine_ = nullptr;
    std::vector<std::shared_ptr<const Surface>> images_;
    std::map<std::string, std::shared_ptr<Surface>> written_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    static bool middle(const Rect& r, int32_t& x, int32_t& y);
    bool canFinish(const Engine& e) const;
    bool outsideEverything(const Engine& e, int32_t& x, int32_t& y) const;
    size_t rightSoFar(const Strand& s) const;
#endif
};

// Row match (type 192), as in the original: tiles of a few kinds (each a part of the record's picture), a
// place at the side holding one tile (at first, the kind the record names), and columns of places, each with the
// kind it starts with and the kind it wants, an area above the column and a place below it. With nothing in hand, a
// click on the place below a column (if it holds a tile) or on the side place (likewise) takes that tile in hand,
// shown as the pointer. With a tile in hand, a click on the area above a column pushes it in at the top: every tile
// of the column moves down one, and the bottom one drops to the place below (taking the place of any tile there);
// or a click on the empty side place puts it there. Solved when every place holds the kind it wants and the side
// place holds the kind it began with: the solved outcome (its flag, its sound, its scene) follows at once.
class RowMatchPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        kinds_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : kinds_) r = in.rect();
        side_ = in.rect();
        sideKind_ = in.u16();
        columns_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Column& c : columns_) {
            in.skip(1);  // (a byte the original steps over)
            c.places.resize(size_t(std::max<int16_t>(in.s16(), 0) / 2));
            for (Place& p : c.places) {
                p.start = in.u16();
                p.wanted = in.u16();
                p.area = in.rect();
            }
            c.above = in.rect();
            c.below = in.rect();
        }
        holdShape_ = in.u16();
        takeShape_ = in.u16();
        idleShape_ = in.u16();
        pushSound_.read(in);
        takeSound_.read(in);
        readSceneFrameFlag(in, solved_);
        solveSound_.read(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    // As the original sets it: over a place a click would work, the pointer for putting down (with a tile in hand) or
    // for taking up; elsewhere the idle one while a tile is in hand.
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (now_.held != kNone) {
            for (const Column& c : columns_) {
                if (c.above.contains(x, y)) return holdShape_;
            }
            return now_.side == kNone && side_.contains(x, y) ? holdShape_ : idleShape_;
        }
        for (size_t i = 0; i < columns_.size(); ++i) {
            if (now_.below[i] != kNone && columns_[i].below.contains(x, y)) return takeShape_;
        }
        return now_.side != kNone && side_.contains(x, y) ? takeShape_ : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        const int move = moveAt(now_, x, y);
        if (move < 0) return false;
        apply(now_, move);
        (move == kTakeSide || move >= kTakeBelow ? takeSound_ : pushSound_).play(e);
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            now_ = BoardState{};
            now_.cells.clear();
            for (const Column& c : columns_) {
                for (const Place& p : c.places) now_.cells.push_back(p.start);
            }
            now_.below.assign(columns_.size(), kNone);
            now_.side = sideKind_;
            state = State::Run;
        }
        if (state != State::Run) return;
        if (solvedIn(now_)) return solve(e);
        draw(e);
    }

private:
    static constexpr uint16_t kNone = 0xffff;
    // The moves: put at the side, take from the side, push into column N (kPush + N), take from below column N.
    enum : int { kPutSide = 0, kTakeSide = 1, kPush = 2, kTakeBelow = 1000 };
    struct Place {
        uint16_t start = 0, wanted = 0;
        Rect area;
    };
    struct Column {
        std::vector<Place> places;
        Rect above, below;
    };
    struct BoardState {
        std::vector<uint16_t> cells, below;
        uint16_t side = kNone, held = kNone;
        bool operator<(const BoardState& o) const {
            return std::tie(cells, below, side, held) < std::tie(o.cells, o.below, o.side, o.held);
        }
    };
    size_t firstCell(size_t column) const {
        size_t n = 0;
        for (size_t i = 0; i < column; ++i) n += columns_[i].places.size();
        return n;
    }
    bool solvedIn(const BoardState& s) const {
        size_t k = 0;
        for (const Column& c : columns_) {
            for (const Place& p : c.places) {
                if (s.cells[k++] != p.wanted) return false;
            }
        }
        return s.side == sideKind_;
    }
    // The move a click at a point makes, or -1.
    int moveAt(const BoardState& s, int32_t x, int32_t y) const {
        if (s.held != kNone) {
            for (size_t i = 0; i < columns_.size(); ++i) {
                if (columns_[i].above.contains(x, y)) return kPush + int(i);
            }
            return s.side == kNone && side_.contains(x, y) ? kPutSide : -1;
        }
        for (size_t i = 0; i < columns_.size(); ++i) {
            if (s.below[i] != kNone && columns_[i].below.contains(x, y)) return kTakeBelow + int(i);
        }
        return s.side != kNone && side_.contains(x, y) ? kTakeSide : -1;
    }
    void apply(BoardState& s, int move) const {
        if (move == kPutSide) {
            s.side = s.held;
            s.held = kNone;
        } else if (move == kTakeSide) {
            s.held = s.side;
            s.side = kNone;
        } else if (move >= kTakeBelow) {
            const size_t i = size_t(move - kTakeBelow);
            s.held = s.below[i];
            s.below[i] = kNone;
        } else {
            const size_t i = size_t(move - kPush), first = firstCell(i), n = columns_[i].places.size();
            uint16_t carried = s.held;
            for (size_t k = 0; k < n; ++k) std::swap(s.cells[first + k], carried);
            s.below[i] = carried;
            s.held = kNone;
        }
    }
    void solve(Engine& e) {
        e.setFlag(solved_.flag);
        solveSound_.play(e);
        e.changeScene(solved_.change);
        finish();
    }
    void draw(Engine& e) {
        if (!picture_ || !e.drawing()) return;
        const auto put = [&](uint16_t kind, const Rect& at, int32_t z) {
            if (kind < kinds_.size()) e.draw({z, picture_, kinds_[kind], at.left, at.top});
        };
        size_t k = 0;
        for (size_t i = 0; i < columns_.size(); ++i) {
            for (const Place& p : columns_[i].places) put(now_.cells[k++], p.area, kPuzzleZ);
            put(now_.below[i], columns_[i].below, kPuzzleZ);
        }
        put(now_.side, side_, kPuzzleZ);
        // (The tile in hand is the pointer's picture in the original, its corner at the pointer.)
        int32_t x = 0, y = 0;
        if (now_.held != kNone && e.pointerInView(x, y)) put(now_.held, Rect{x, y, x + 1, y + 1}, kPuzzleZ + 1);
    }

    std::string image_;
    std::vector<Rect> kinds_;
    Rect side_;
    uint16_t sideKind_ = 0;
    std::vector<Column> columns_;
    int32_t holdShape_ = 0, takeShape_ = 0, idleShape_ = 0;
    SpokenSoundBlock pushSound_, takeSound_, solveSound_;
    SceneAndFlag solved_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_;
    BoardState now_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    const Rect* nextClick() const;
    std::vector<int> movesIn(const BoardState& s) const;
    const Rect* rectOf(int move) const;
#endif
};

// The sliding tiles of games 1 and 3 to 9 (`slider`, `slider/index-table`); no later class slides tiles
// one cell into a gap, so it is a class of its own. Up to 6 x 6 cells (row x 6 + column), each holding a tile number or
// the gap (-10); a tile drawn from source (n / width) x 6 + n % width; the gap shows the scene behind. A click on a
// tile beside the gap moves it there, with the click sound. Solved when every cell holds its correct tile: the solve
// sound heard out, then the solved outcome. The board is one store for the game, kept when the puzzle is left by its
// way out and started afresh after a solve: before game 9 it starts from the boot's SPUZ table for the difficulty; game
// 9's record holds its start board and a keep byte (0: every visit starts from the record's board). Games 1 and 3 to 9
// keep the store in their saved games (each save writes the block that holds it).
class SliderPuzzle : public Puzzle {
public:
    explicit SliderPuzzle(bool hasStartBoard = false) : hasStartBoard_(hasStartBoard) {}
    void read(In& in) override {
        smallUnits_ = in.units.smallSizes();
        image_ = in.name();
        width_ = std::min<uint16_t>(in.u16(), 6);
        height_ = std::min<uint16_t>(in.u16(), 6);
        for (Rect& r : sources_) r = in.rect();
        for (Rect& r : dests_) r = in.rect();
        if (hasStartBoard_) {
            keep_ = in.u8() != 0;
            for (int16_t& t : start_) t = in.s16();
        }
        for (int16_t& t : correct_) t = in.s16();
        clickSound_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Open ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Open) return -1;
        return movable(x, y) >= 0 ? (smallUnits_ ? kCursorHotspot : 1) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Open) return false;
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        const int cell = movable(x, y);
        if (cell < 0) return false;
        std::swap(board_[size_t(cell)], board_[size_t(gap())]);
        saveBoard(e);
        if (!silentName(clickSound_.name)) clickSound_.play(e);
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            loadBoard(e);
            picture_ = e.resources().image(image_);
            leaving_ = false;
            stage_ = Stage::Open;
            state = State::Run;
        }
        if (state == State::Run) {
            if (stage_ == Stage::Open && solvedNow()) {
                stage_ = Stage::Sound;
                if (silentName(solveSound_.name)) state = State::Trigger; else solveSound_.play(e);
            } else if (stage_ == Stage::Sound && !e.soundPlaying(solveSound_.channel)) {
                state = State::Trigger;
            }
        }
        if (state == State::Trigger) {
            e.stopSound(clickSound_.channel);
            if (leaving_) {
                exit_.apply(e);
            } else {
                e.forgetText(kStore);  // (the tried mark cleared: the next visit starts afresh)
                solved_.apply(e);
            }
            finish();
            return;
        }
        if (!picture_) return;
        for (int r = 0; r < height_; ++r) {
            for (int c = 0; c < width_; ++c) {
                const int16_t v = board_[size_t(r * 6 + c)];
                if (v < 0 || width_ == 0) continue;
                const size_t from = size_t(v / width_) * 6 + size_t(v % width_);
                if (from >= sources_.size()) continue;
                const Rect& to = dests_[size_t(r * 6 + c)];
                e.draw({kPuzzleZ, picture_, sources_[from], to.left, to.top});
            }
        }
    }

private:
    enum class Stage { Open, Sound };
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr int16_t kGap = -10;
    static constexpr const char* kStore = "slider board";

    int gap() const {
        for (int r = 0; r < height_; ++r) {
            for (int c = 0; c < width_; ++c) {
                if (board_[size_t(r * 6 + c)] == kGap) return r * 6 + c;
            }
        }
        return -1;
    }
    // The cell under the point holding a tile with the gap beside it (right, left, below, above), or -1.
    int movable(int32_t x, int32_t y) const {
        for (int r = 0; r < height_; ++r) {
            for (int c = 0; c < width_; ++c) {
                const int cell = r * 6 + c;
                if (!dests_[size_t(cell)].contains(x, y) || board_[size_t(cell)] == kGap) continue;
                const bool beside = (c + 1 < width_ && board_[size_t(cell + 1)] == kGap) || (c - 1 >= 0 && board_[size_t(cell - 1)] == kGap) ||
                                    (r + 1 < height_ && board_[size_t(cell + 6)] == kGap) || (r - 1 >= 0 && board_[size_t(cell - 6)] == kGap);
                return beside ? cell : -1;
            }
        }
        return -1;
    }
    bool solvedNow() const {
        for (int r = 0; r < height_; ++r) {
            for (int c = 0; c < width_; ++c) {
                if (board_[size_t(r * 6 + c)] != correct_[size_t(r * 6 + c)]) return false;
            }
        }
        return true;
    }
    void loadBoard(Engine& e) {
        const std::string kept = e.keptTextOf(kStore);
        bool tried = !kept.empty();
        if (tried) {
            size_t i = 0;
            const char* p = kept.c_str();
            char* end = nullptr;
            for (; i < board_.size(); ++i, p = end) {
                const long v = std::strtol(p, &end, 10);
                if (end == p) break;
                board_[i] = int16_t(v);
            }
            // (As the games do: a store marked tried whose first cell is -1 is taken as not tried.)
            if (i < board_.size() || board_[0] == -1) tried = false;
        }
        if (hasStartBoard_) {
            if (!tried || !keep_) board_ = start_;
        } else if (!tried) {
            board_.fill(-1);
            int difficulty = int(e.difficultyLevel());
            if (difficulty < 0 || difficulty > 2) difficulty = 0;
            for (const Chunk& c : parseChunks(e.resources().data("boot"))) {
                if (c.tag != "SPUZ" || c.data.size() < size_t(difficulty + 1) * 72) continue;
                for (size_t i = 0; i < board_.size(); ++i) board_[i] = int16_t(le16(&c.data[size_t(difficulty) * 72 + i * 2]));
                break;
            }
        }
        saveBoard(e);
    }
    void saveBoard(Engine& e) const {
        std::string out;
        for (int16_t v : board_) out += (out.empty() ? "" : " ") + std::to_string(v);
        e.keptText(kStore) = out;
    }

    bool hasStartBoard_, smallUnits_ = false, keep_ = false, leaving_ = false;
    std::string image_;
    uint16_t width_ = 0, height_ = 0;
    std::array<Rect, 36> sources_{}, dests_{};
    std::array<int16_t, 36> start_{}, correct_{}, board_{};
    SoundRef clickSound_, solveSound_;
    Outcome solved_, exit_;
    Rect exitSpot_;
    Stage stage_ = Stage::Open;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    bool planFrom(std::array<int16_t, 36> board, int cameFrom, int budget, int& used, std::vector<int>& path) const;
    int distanceOf(const std::array<int16_t, 36>& board) const;
    mutable std::vector<int> testPlan_;  // (cells to click, in order, from testPlanBoard_)
    mutable std::array<int16_t, 36> testPlanBoard_{};
#endif
};

// Game 3's tangram (`tangram`, 826 bytes); no class fits tiles to a shape pixel by pixel, so it is a class of its own.
// The shape is every pixel of the solution picture within the record's bounds (their right and bottom the last column
// and row) that is not see-through, each counting
// the tiles over it. A tile is taken where it is not see-through under the pointer (the topmost of those there; the
// pick-up sound) and follows the pointer, kept in the view; a click puts it down (the put-down sound) on top of the
// tiles it overlaps. The right button turns the tile in hand, or the topmost under the pointer, a quarter turn about
// its middle (the rotate sound; clockwise, each turn made from the one before, and every tile starting at depth 0 and
// turn 0 at each start). Solved when every pixel of the shape is covered exactly once: the solve sound heard out, then
// the outcome. A tile in hand is drawn brightened (each channel of the game's 16-bit pixel half again, spilling into
// the next) while every solid pixel of it within the bounds lies on the shape where no other tile is. Pointers: the
// hand (1) over a tile, nothing (0) while one is held; game 3's way out is its kind 3 (Engine::choosePointer).
class TangramPuzzle : public Puzzle {
public:
    void read(In& in) override {
        tileImage_ = in.name();
        solutionImage_ = in.name();
        const uint16_t count = std::min<uint16_t>(in.u16(), 15);
        std::array<Rect, 15> source{}, dest{};
        for (size_t i = 0; i < 15; ++i) {
            source[i] = in.rect();
            dest[i] = in.rect();
        }
        bounds_ = in.rect();
        pickSound_.readNormal(in);
        dropSound_.readNormal(in);
        rotateSound_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        tiles_.clear();
        for (size_t i = 0; i < count; ++i) {
            if (source[i].width() <= 1 && source[i].height() <= 1) continue;  // (a 1 x 1 rect: no tile)
            Tile t;
            t.source = source[i];
            t.start = dest[i];
            tiles_.push_back(t);
        }
    }
    Rect exitArea() const override { return state == State::Run && held_ < 0 && !solvedNow_ ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || solvedNow_) return -1;
        if (held_ >= 0) return 0;
        return topAt(x, y) >= 0 ? 1 : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || solvedNow_) return false;
        if (held_ >= 0) {
            follow(e, x, y);
            Tile& t = tiles_[size_t(held_)];
            dropSound_.play(e);
            cover(t, 1);
            t.depth = 1 + highestUnder(size_t(held_));
            held_ = -1;
            testSolved(e);
            return true;
        }
        const int top = topAt(x, y);
        if (top >= 0) {
            held_ = top;
            cover(tiles_[size_t(top)], -1);
            pickSound_.play(e);
            follow(e, x, y);
            return true;
        }
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    bool rightTap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || solvedNow_) return false;
        const int which = held_ >= 0 ? held_ : topAt(x, y);
        if (which < 0) return false;
        Tile& t = tiles_[size_t(which)];
        if (held_ < 0) cover(t, -1);
        const int32_t cx = t.at.left + t.at.width() / 2, cy = t.at.top + t.at.height() / 2;
        t.turn = (t.turn + 1) % 4;
        const Surface& face = *t.faces[size_t(t.turn)];
        t.at = {cx - face.width / 2, cy - face.height / 2, cx - face.width / 2 + face.width, cy - face.height / 2 + face.height};
        keepInView(e, t.at);
        rotateSound_.play(e);
        if (held_ < 0) {
            cover(t, 1);
            t.depth = 1 + highestUnder(size_t(which));
            testSolved(e);
        }
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            begin(e);
            state = State::Run;
        }
        if (state == State::Run && solvedNow_ && !e.soundPlaying(solveSound_.channel)) state = State::Trigger;
        if (state == State::Trigger) {
            for (const SoundRef* s : {&pickSound_, &dropSound_, &rotateSound_}) e.stopSound(s->channel);
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        int32_t px = 0, py = 0;
        if (held_ >= 0 && e.pointerInViewport(px, py)) follow(e, px, py);
        std::vector<size_t> order(tiles_.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return tiles_[a].depth < tiles_[b].depth; });
        int32_t z = kPuzzleZ;
        for (size_t i : order) {
            if (int(i) == held_) continue;
            const Tile& t = tiles_[i];
            e.draw({z++, t.faces[size_t(t.turn)], t.faces[size_t(t.turn)]->bounds(), t.at.left, t.at.top});
        }
        if (held_ >= 0) {
            const Tile& t = tiles_[size_t(held_)];
            const auto& face = fits(t) ? t.lit[size_t(t.turn)] : t.faces[size_t(t.turn)];
            e.draw({kPuzzleZ + 50, face, face->bounds(), t.at.left, t.at.top});
        }
    }

private:
    static constexpr int32_t kPuzzleZ = 100;
    struct Tile {
        Rect source, start, at;
        int turn = 0;
        int32_t depth = 0;
        std::array<std::shared_ptr<const Surface>, 4> faces, lit;
    };
    static bool solid(const Surface& s, int32_t x, int32_t y) {
        return x >= 0 && y >= 0 && x < s.width && y < s.height && (s.pixels[size_t(y) * size_t(s.width) + size_t(x)] >> 24) != 0;
    }
    // The brightened copy: each channel of the pixel as the game's 16-bit (5, 6, 5) form, half again (cut down to a
    // whole number), put back without masking so that an overflow spills into the next channel up (the form is the
    // display's 16-bit mode: 5-6-5 on current Windows).
    static std::shared_ptr<const Surface> brightened(const Surface& s) {
        auto out = std::make_shared<Surface>(s);
        for (uint32_t& p : out->pixels) {
            if ((p >> 24) == 0) continue;
            const uint32_t r = (p & 0xFF) >> 3, g = ((p >> 8) & 0xFF) >> 2, b = ((p >> 16) & 0xFF) >> 3;
            const auto up = [](uint32_t c) { return std::min<uint32_t>(uint32_t(double(c) + double(c) * 0.5), 255); };
            const uint32_t word = ((up(r) << 11) | (up(g) << 5) | up(b)) & 0xFFFF;
            const uint32_t r8 = ((word >> 11) & 31) << 3, g8 = ((word >> 5) & 63) << 2, b8 = (word & 31) << 3;
            p = (p & 0xFF000000u) | (b8 << 16) | (g8 << 8) | r8;
        }
        return out;
    }
    static void keepInView(Engine& e, Rect& r) {
        const int32_t w = r.width(), h = r.height(), viewW = e.boot().viewport.width(), viewH = e.boot().viewport.height();
        r.left = std::clamp(r.left, 0, std::max(viewW - w, 0));
        r.top = std::clamp(r.top, 0, std::max(viewH - h, 0));
        r.right = r.left + w;
        r.bottom = r.top + h;
    }
    void begin(Engine& e) {
        const auto tilesPicture = e.resources().image(tileImage_);
        const auto solution = e.resources().has(solutionImage_) ? e.resources().image(solutionImage_) : nullptr;
        // (The bounds' right and bottom are their last column and row.)
        maskW_ = std::max(bounds_.width() + 1, 0);
        maskH_ = std::max(bounds_.height() + 1, 0);
        mask_.assign(size_t(maskW_) * size_t(maskH_), 0);
        onShape_.assign(mask_.size(), false);
        if (solution) {
            for (int32_t y = 0; y < maskH_; ++y) {
                for (int32_t x = 0; x < maskW_; ++x) onShape_[size_t(y) * size_t(maskW_) + size_t(x)] = solid(*solution, bounds_.left + x, bounds_.top + y);
            }
        }
        for (Tile& t : tiles_) {
            auto face = std::make_shared<Surface>(std::max(t.source.width(), 1), std::max(t.source.height(), 1), 0u);
            if (tilesPicture) blit(*face, 0, 0, *tilesPicture, t.source, face->bounds());
            t.faces[0] = face;
            t.lit[0] = brightened(*face);
            for (size_t k = 1; k < 4; ++k) {
                t.faces[k] = turnedClockwise(*t.faces[k - 1]);
                t.lit[k] = turnedClockwise(*t.lit[k - 1]);
            }
            t.turn = 0;
            t.at = {t.start.left, t.start.top, t.start.left + face->width, t.start.top + face->height};
            t.depth = 0;
            cover(t, 1);
        }
        held_ = -1;
        leaving_ = solvedNow_ = false;
    }
    // Adds (or takes away) a tile's solid pixels from the shape's counts.
    void cover(const Tile& t, int by) {
        const Surface& s = *t.faces[size_t(t.turn)];
        for (int32_t y = 0; y < s.height; ++y) {
            for (int32_t x = 0; x < s.width; ++x) {
                if (!solid(s, x, y)) continue;
                const int32_t mx = t.at.left + x - bounds_.left, my = t.at.top + y - bounds_.top;
                if (mx < 0 || my < 0 || mx >= maskW_ || my >= maskH_) continue;
                const size_t i = size_t(my) * size_t(maskW_) + size_t(mx);
                if (onShape_[i]) mask_[i] += by;
            }
        }
    }
    // The tile on top, of those whose solid pixel is under the point; -1 if none.
    int topAt(int32_t x, int32_t y) const {
        int best = -1;
        for (size_t i = 0; i < tiles_.size(); ++i) {
            const Tile& t = tiles_[i];
            if (int(i) == held_ || !t.at.contains(x, y) || !solid(*t.faces[size_t(t.turn)], x - t.at.left, y - t.at.top)) continue;
            if (best < 0 || t.depth > tiles_[size_t(best)].depth) best = int(i);
        }
        return best;
    }
    // The highest depth of the tiles a tile overlaps by solid pixels.
    int32_t highestUnder(size_t which) const {
        const Tile& t = tiles_[which];
        const Surface& s = *t.faces[size_t(t.turn)];
        int32_t most = 0;
        for (size_t i = 0; i < tiles_.size(); ++i) {
            if (i == which) continue;
            const Tile& o = tiles_[i];
            const Surface& os = *o.faces[size_t(o.turn)];
            bool touches = false;
            for (int32_t y = std::max(t.at.top, o.at.top); y < std::min(t.at.bottom, o.at.bottom) && !touches; ++y) {
                for (int32_t x = std::max(t.at.left, o.at.left); x < std::min(t.at.right, o.at.right); ++x) {
                    if (solid(s, x - t.at.left, y - t.at.top) && solid(os, x - o.at.left, y - o.at.top)) {
                        touches = true;
                        break;
                    }
                }
            }
            if (touches) most = std::max(most, o.depth);
        }
        return most;
    }
    // Whether the tile in hand lies on free parts of the shape (see the class's comment).
    bool fits(const Tile& t) const {
        const Surface& s = *t.faces[size_t(t.turn)];
        const int32_t left = std::max(t.at.left, bounds_.left), top = std::max(t.at.top, bounds_.top);
        const int32_t right = std::min(t.at.right, bounds_.right + 1), bottom = std::min(t.at.bottom, bounds_.bottom + 1);
        if (left >= right || top >= bottom) return false;
        bool any = false;
        for (int32_t y = top; y < bottom; ++y) {
            for (int32_t x = left; x < right; ++x) {
                if (!solid(s, x - t.at.left, y - t.at.top)) continue;
                const size_t i = size_t(y - bounds_.top) * size_t(maskW_) + size_t(x - bounds_.left);
                if (!onShape_[i] || (mask_[i] & 0x7f) != 0) return false;
                any = true;
            }
        }
        return any;
    }
    void follow(Engine& e, int32_t x, int32_t y) {
        Tile& t = tiles_[size_t(held_)];
        const int32_t w = t.at.width(), h = t.at.height();
        t.at = {x - w / 2, y - h / 2, x - w / 2 + w, y - h / 2 + h};
        keepInView(e, t.at);
    }
    void testSolved(Engine& e) {
        for (size_t i = 0; i < mask_.size(); ++i) {
            if (onShape_[i] && mask_[i] != 1) return;
        }
        if (mask_.empty()) return;
        solvedNow_ = true;
        solveSound_.play(e);
    }

    std::string tileImage_, solutionImage_;
    Rect bounds_, exitSpot_;
    SoundRef pickSound_, dropSound_, rotateSound_, solveSound_;
    Outcome solved_, exit_;
    std::vector<Tile> tiles_;
    std::vector<int32_t> mask_;
    std::vector<bool> onShape_;
    int32_t maskW_ = 0, maskH_ = 0;
    int held_ = -1;
    bool leaving_ = false, solvedNow_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    struct Placing {
        int turn = 0;
        int32_t left = 0, top = 0;
        bool used = false;
    };
    bool placeFrom(std::vector<int32_t>& counts, std::vector<Placing>& out, size_t& tries, int32_t spare) const;
    mutable std::vector<Placing> testPlan_;  // (where each tile of the answer goes; tiles left out are not moved)
    mutable bool testPlanned_ = false;
#endif
};

// Pieces on a grid that slide until something stops them: the edge, a wall on
// a cell's side, a block, or another piece. Each piece has a home cell; the
// puzzle is solved when every piece is at home.
//
// This emulates what the original of the first game on this engine
// version does, step for step:
// - A piece is pushed by clicking near one of its edges: the outer quarter of
//   its width on the left and right, and the upper and lower halves of the
//   middle part for up and down. An edge answers only if the piece can move
//   that way.
// - It slides a cell in the record's number of steps, then takes its place in
//   the next cell and carries on if it still can.
// - Where it stops it makes the home sound if that is its home, otherwise the
//   wall sound.
// - The record says whether the board starts afresh on each visit or is kept as
// it was left (kept only while the game runs).
// The original takes one step each time its game loop comes round to the puzzle, nothing timing the steps; a step here
// is one engine tick.
class CollisionPuzzle : public Puzzle {
public:
    // side: how many rows and columns the record's table has room for (8, or 12 in the later version).
    // early: game 4's record (`collision/title-strings`, 674 bytes): no keep byte,
    // the width before the height, 5 pieces. Its pointers: the arrows left 6, up 10, down 11, right 7, the way out 9,
    // and no hand anywhere. Its run rules: game 11's but for the push strips (see pushAt); the board built afresh at
    // every start; the grid's walls 6 to 9 (6 left, 7 up, 8 down, 9 right) and the block 10.
    explicit CollisionPuzzle(uint16_t side = 8, bool noKeepByte = false) : side_(side), noKeepByte_(noKeepByte) {}
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    // (Game 11: the pointer routine finds the push the click will make, by the strips of pushAt, each tried only where
    // the stone can move that way, and shows its arrow, lit: up 23, down 24, left 25, right 26; none elsewhere. It does
    // so whenever the puzzle runs but for the one frame a push is being taken up, so while a stone slides and once
    // solved too.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (noKeepByte_) {
            if (state != State::Run || isSolved_ || stage_ != Stage::Idle) return -1;
            size_t piece = 0;
            const int direction = pushAt(x, y, piece);
            if (direction == 0) return -1;
            return direction == kLeft ? 6 : direction == kUp ? 10 : direction == kDown ? 11 : 7;
        }
        if (side_ != 8 || state != State::Run) return -1;
        size_t piece = 0;
        const int direction = pushAt(x, y, piece);
        if (direction == 0) return -1;
        return direction == kLeft ? kPointLeft : direction == kUp ? kPointUp : direction == kDown ? kPointDown : kPointRight;
    }
    void read(In& in) override {
        image_ = in.name();
        const size_t most = noKeepByte_ ? 5 : kMostPieces;
        if (noKeepByte_) {
            keepsBoard_ = false;
            width_ = in.u16();
            height_ = in.u16();
        } else {
            keepsBoard_ = in.u8() != 0;
            height_ = in.u16();
            width_ = in.u16();
        }
        const uint16_t pieces = in.u16();
        if (height_ < 1 || height_ > side_ || width_ < 1 || width_ > side_ || pieces > most) {
            throw Error("collision board is larger than the record has room for");
        }
        for (uint16_t row = 0; row < side_; ++row) {
            for (uint16_t col = 0; col < side_; ++col) {
                grid_[row][col] = in.u16();
                if (noKeepByte_ && grid_[row][col] >= 6 && grid_[row][col] <= 10) grid_[row][col] = uint16_t(grid_[row][col] + 10);
            }
        }
        std::array<std::pair<uint16_t, uint16_t>, kMostPieces> starts{};
        for (size_t i = 0; i < most; ++i) {
            starts[i].first = in.u16();   // column
            starts[i].second = in.u16();  // row
        }
        std::array<Rect, kMostPieces> rects{};
        for (size_t i = 0; i < most; ++i) rects[i] = in.rect();
        pieceSource_.assign(rects.begin(), rects.begin() + pieces);
        for (size_t i = 0; i < most; ++i) rects[i] = in.rect();
        homeSource_.assign(rects.begin(), rects.begin() + pieces);
        uprightWall_ = in.rect();
        levelWall_ = in.rect();
        block_ = in.rect();
        gridX_ = in.s32();
        gridY_ = in.s32();
        line_ = in.u16();
        stepsPerCell_ = std::max<uint16_t>(in.u16(), 1);
        in.skip(3);
        moveSound_.readNormal(in);
        homeSound_.readNormal(in);
        wallSound_.readNormal(in);
        solved_.read(in);
        solveDelaySeconds_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        start_.clear();
        for (uint16_t i = 0; i < pieces; ++i) {
            if (starts[i].first >= width_ || starts[i].second >= height_) throw Error("a collision piece starts off the board");
            start_.push_back({int32_t(starts[i].second), int32_t(starts[i].first)});
        }
        // A cell is as wide and tall as the first piece's picture, less one, as the original measures it.
        cellW_ = pieceSource_.empty() ? 1 : std::max(pieceSource_[0].width() - 1, 1);
        cellH_ = pieceSource_.empty() ? 1 : std::max(pieceSource_[0].height() - 1, 1);
    }

    // Which way a piece would be pushed from this point, and which piece: the sides of a piece that
    // can move that way, tried in the original's order. Zero if none.
    int pushAt(int32_t x, int32_t y, size_t& piece) const {
        if (noKeepByte_) {
            // (Game 4: with w4 and h4 a quarter of the cell's width and height, cut toward zero, and every bound taken
            // in: up between top and top + h4 and between left + w4 and right - w4; right between top + h4 and bottom -
            // h4 and from right - w4 to right; down from bottom - h4 to bottom, across as up; left between top + h4 and
            // bottom - h4 and from left to left + w4; tried in that order, the cells scanned row by row.)
            const int32_t w4 = cellW_ / 4, h4 = cellH_ / 4;
            int found = 0;
            for (size_t i = 0; i < at_.size(); ++i) {
                const int32_t left = cellLeft(at_[i].col), top = cellTop(at_[i].row), right = left + cellW_, bottom = top + cellH_;
                const bool across = x >= left + w4 && x <= right - w4, sides = y >= top + h4 && y <= bottom - h4;
                int direction = 0;
                if (y >= top && y <= top + h4 && across && canMove(i, kUp)) direction = kUp;
                else if (sides && x >= right - w4 && x <= right && canMove(i, kRight)) direction = kRight;
                else if (y >= bottom - h4 && y <= bottom && across && canMove(i, kDown)) direction = kDown;
                else if (sides && x >= left && x <= left + w4 && canMove(i, kLeft)) direction = kLeft;
                if (direction == 0) continue;
                if (found != 0 && (at_[i].row > at_[piece].row || (at_[i].row == at_[piece].row && at_[i].col > at_[piece].col))) continue;
                piece = i;
                found = direction;
            }
            return found;
        }
        for (size_t i = 0; i < at_.size(); ++i) {
            const int32_t left = cellLeft(at_[i].col), top = cellTop(at_[i].row), right = left + cellW_, bottom = top + cellH_;
            int direction = 0;
            if (y >= top && y < top + cellH_ / 2 && x > left + cellW_ / 4 && x < right - cellW_ / 4 && canMove(i, kUp)) {
                direction = kUp;
            } else if (y >= top && y <= bottom && x > right - cellW_ / 4 && x <= right && canMove(i, kRight)) {
                direction = kRight;
            } else if (y >= bottom - cellH_ / 2 && y <= bottom && x > left + cellW_ / 4 && x < right - cellW_ / 4 && canMove(i, kDown)) {
                direction = kDown;
            } else if (y >= top && y <= bottom && x >= left && x < left + cellW_ / 4 && canMove(i, kLeft)) {
                direction = kLeft;
            }
            if (direction == 0) continue;
            piece = i;
            return direction;
        }
        return 0;
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_ || stage_ != Stage::Idle) return false;
        size_t piece = 0;
        if (const int direction = pushAt(x, y, piece)) {
            moving_ = piece;
            direction_ = direction;
            step_ = 0;
            stage_ = Stage::Sliding;
            if (moveSound_.name != "NO SOUND") moveSound_.play(e);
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
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            // The board is kept from the last visit only if the record says so.
            if (!keepsBoard_) e.remembered(kKept) = 0;
            at_ = start_;
            if (e.remembered(kKept) != 0) {
                for (size_t i = 0; i < at_.size(); ++i) {
                    const int32_t packed = e.remembered(kKept + std::to_string(i));
                    if (packed / 16 < height_ && packed % 16 < width_) at_[i] = {packed / 16, packed % 16};
                }
            }
            keep(e);
            stage_ = Stage::Idle;
            isSolved_ = leaving_ = false;
            state = State::Run;
            draw(e);
            return;
        }
        if (state == State::Trigger) {
            e.stopSound(moveSound_.channel);
            e.stopSound(homeSound_.channel);
            e.stopSound(wallSound_.channel);
            if (leaving_) exit_.apply(e);
            else if (isSolved_) solved_.apply(e);
            finish();
            return;
        }
        // As the original: over a side that can be pushed the pointer is the arrow for that way,
        // and over the way out it is the exit's. (Game 11's shapes are its partShape's.)
        hasHotspot = false;
        int32_t px = 0, py = 0;
        if (side_ != 8 && stage_ == Stage::Idle && !isSolved_ && e.pointerInView(px, py)) {
            size_t piece = 0;
            if (const int direction = pushAt(px, py, piece)) {
                hasHotspot = true;
                hotspot = Rect{px, py, px + 1, py + 1};
                cursor = direction == kLeft ? kPointLeft : direction == kUp ? kPointUp : direction == kDown ? kPointDown : kPointRight;
            } else if (exitSpot_.contains(px, py)) {
                hasHotspot = true;
                hotspot = exitSpot_;
                cursor = kPointExit;
            }
        }
        switch (stage_) {
            case Stage::Idle:
                if (isSolved_) {
                    stage_ = Stage::Solved;
                } else if (std::all_of(at_.begin(), at_.end(), [&](const Place& p) { return isHome(size_t(&p - at_.data())); })) {
                    isSolved_ = true;
                    stage_ = Stage::Solved;
                }
                break;
            case Stage::Sliding:
                if (++step_ == stepsPerCell_) {
                    Place& p = at_[moving_];
                    if (direction_ == kLeft) --p.col;
                    else if (direction_ == kRight) ++p.col;
                    else if (direction_ == kUp) --p.row;
                    else ++p.row;
                    step_ = 0;
                    keep(e);
                    if (!canMove(moving_, direction_)) {
                        const SoundRef& sound = isHome(moving_) ? homeSound_ : wallSound_;
                        if (sound.name != "NO SOUND") sound.play(e);
                        stage_ = Stage::Idle;
                    }
                }
                break;
            case Stage::Solved:
                solveAtMs_ = now + uint32_t(solveDelaySeconds_) * 1000;
                stage_ = Stage::BeforeSound;
                break;
            case Stage::BeforeSound:
                if (now < solveAtMs_) break;
                if (solveSound_.name != "NO SOUND") {
                    solveSound_.play(e);
                    stage_ = Stage::Sound;
                } else {
                    state = State::Trigger;
                }
                break;
            case Stage::Sound:
                if (!e.soundPlaying(solveSound_.channel)) {
                    e.stopSound(solveSound_.channel);
                    state = State::Trigger;
                }
                break;
        }
        draw(e);
    }



private:
    enum class Stage { Idle, Sliding, Solved, BeforeSound, Sound };
    // Cell values with a meaning beyond "home of piece N": a wall on one side of the cell, or a block.
    enum { kLeft = 16, kUp = 17, kDown = 18, kRight = 19, kBlock = 20 };
    // The pointer shapes the original uses for this puzzle.
    enum : uint16_t { kPointExit = 9, kPointUp = 23, kPointDown = 24, kPointLeft = 25, kPointRight = 26 };
    struct Place {
        int32_t row = 0, col = 0;
    };
    static constexpr uint16_t kMostSide = 12, kMostPieces = 10;
    uint16_t side_ = 8;
    bool noKeepByte_ = false;
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr const char* kKept = "collision board";

    int32_t cellLeft(int32_t col) const { return gridX_ + col * cellW_ + col * line_; }
    int32_t cellTop(int32_t row) const { return gridY_ + row * cellH_ + row * line_; }
    uint16_t cell(int32_t row, int32_t col) const { return grid_[size_t(row)][size_t(col)]; }
    bool isHome(size_t piece) const { return cell(at_[piece].row, at_[piece].col) == piece + 1; }
    bool occupied(int32_t row, int32_t col) const {
        return std::any_of(at_.begin(), at_.end(), [&](const Place& p) { return p.row == row && p.col == col; });
    }

    // Whether a piece can go one cell further.
    bool canMove(size_t piece, int direction) const {
        const Place& p = at_[piece];
        int32_t row = p.row, col = p.col;
        int facing = 0;
        if (direction == kLeft) { --col; facing = kRight; }
        else if (direction == kRight) { ++col; facing = kLeft; }
        else if (direction == kUp) { --row; facing = kDown; }
        else { ++row; facing = kUp; }
        if (row < 0 || col < 0 || row >= height_ || col >= width_) return false;
        if (cell(p.row, p.col) == direction) return false;  // a wall on this cell's own side
        const uint16_t next = cell(row, col);
        return next != facing && next != kBlock && !occupied(row, col);
    }

    void keep(Engine& e) {
        e.remembered(kKept) = 1;
        for (size_t i = 0; i < at_.size(); ++i) e.remembered(kKept + std::to_string(i)) = at_[i].row * 16 + at_[i].col;
    }

    void draw(Engine& e) {
        if (!picture_) return;
        for (int32_t row = 0; row < height_; ++row) {
            for (int32_t col = 0; col < width_; ++col) {
                const uint16_t value = cell(row, col);
                const int32_t left = cellLeft(col), top = cellTop(row);
                if (value >= 1 && value <= homeSource_.size() && !homeSource_[value - 1].empty()) {
                    e.draw({kPuzzleZ, picture_, homeSource_[value - 1], left, top});
                } else if (value == kBlock && !block_.empty()) {
                    e.draw({kPuzzleZ, picture_, block_, left, top});
                } else if ((value == kLeft || value == kRight) && !uprightWall_.empty()) {
                    // Centered on the line beside the cell, and half way up it.
                    const int32_t w = uprightWall_.width() - 1, h = uprightWall_.height() - 1;
                    const int32_t x = (value == kLeft ? left - line_ / 2 : left + cellW_ + line_ / 2) - w / 2;
                    e.draw({kPuzzleZ, picture_, uprightWall_, x, top + (cellH_ - h) / 2});
                } else if ((value == kUp || value == kDown) && !levelWall_.empty()) {
                    const int32_t w = levelWall_.width() - 1, h = levelWall_.height() - 1;
                    const int32_t y = (value == kUp ? top - line_ / 2 : top + cellH_ + line_ / 2) - h / 2;
                    e.draw({kPuzzleZ, picture_, levelWall_, left + (cellW_ - w) / 2, y});
                }
            }
        }
        for (size_t i = 0; i < at_.size(); ++i) {
            int32_t x = cellLeft(at_[i].col), y = cellTop(at_[i].row);
            if (stage_ == Stage::Sliding && i == moving_) {
                const int32_t dx = cellW_ / stepsPerCell_ * step_, dy = cellH_ / stepsPerCell_ * step_;
                if (direction_ == kLeft) x -= dx;
                else if (direction_ == kRight) x += dx;
                else if (direction_ == kUp) y -= dy;
                else y += dy;
            }
            e.draw({kPuzzleZ + 1, picture_, pieceSource_[i], x, y});
        }
    }

    std::string image_;
    bool keepsBoard_ = false;
    uint16_t height_ = 0, width_ = 0, line_ = 0, stepsPerCell_ = 1, solveDelaySeconds_ = 0;
    std::array<std::array<uint16_t, kMostSide>, kMostSide> grid_{};
    std::vector<Place> start_;
    std::vector<Rect> pieceSource_, homeSource_;
    Rect uprightWall_, levelWall_, block_, exitSpot_;
    int32_t gridX_ = 0, gridY_ = 0, cellW_ = 1, cellH_ = 1;
    SoundRef moveSound_, homeSound_, wallSound_, solveSound_;
    Outcome solved_, exit_;

    std::shared_ptr<const Surface> picture_;
    std::vector<Place> at_;
    Stage stage_ = Stage::Idle;
    size_t moving_ = 0;
    int direction_ = 0;
    uint16_t step_ = 0;
    bool isSolved_ = false, leaving_ = false;
    uint32_t solveAtMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Game 6's two puzzles of pieces put onto a thing turned to four views:
// the vessel (`assembly`, 3329 bytes) and the cube (`cube`, 1087); no class turns a view while pieces are placed on it,
// and the two run the same way, so one class with the two forms. The two turn areas turn the view (4 counterclockwise,
// 5 clockwise; the turn sound, then 350 ms, the cube's 300, with nothing taken); a lying piece is taken (1, the pick-up
// sound; the one held before goes back), and follows the pointer, kept in the view; taken again, or over a placed
// piece's place, it is put back (the put-down sound). Over the place, where offered, it is placed (1, the put-down
// sound). The vessel: a piece is offered its place on its layer, in any view where the record checks the view (a wrong
// view then says one of four remarks and puts the piece back) or else only in its own view; a layer of four placed
// raises the layer; all placed: the solve sound and its words, then the solved outcome, which, going nowhere, leaves
// the vessel shown until the way out; solved once, it is shown finished at every visit (kept for the game). The cube:
// piece 0 only in view 0, then piece n only in view n - 1; all five placed: the solve sound, then the scene of the view
// at that moment (the record's three for views 0 to 2, the outcome's own for view 3) with the outcome's flag.
class ViewAssemblyPuzzle : public Puzzle {
public:
    explicit ViewAssemblyPuzzle(bool cube) : cube_(cube) {}
    void readWith(In& in, Engine& e) override {
        image_ = in.name();
        if (cube_) {
            turnArea_[0] = in.rect();
            turnArea_[1] = in.rect();
            placeArea_ = in.rect();
            pieces_.resize(5);
            for (Piece& p : pieces_) {
                p.source[0] = in.rect();
                p.start = in.rect();
            }
            for (auto& view : cubeView_) {
                for (Rect& r : view) r = in.rect();
            }
            startView_ = in.u16() % 4;
            turnSound_.readNormal(in);
            pickSound_.readNormal(in);
            dropSound_.readNormal(in);
            for (uint16_t& s : viewScenes_) s = in.u16();
            solved_.read(in);
            solveSound_.readNormal(in);
        } else {
            const uint16_t count = std::min<uint16_t>(in.u16(), 12);
            layers_ = in.u16();
            turnArea_[0] = in.rect();
            turnArea_[1] = in.rect();
            pieces_.resize(12);
            for (Piece& p : pieces_) {
                for (Rect& r : p.source) r = in.rect();
                for (Rect& r : p.dest) r = in.rect();
                p.start = in.rect();
                p.view = in.u16();
                p.layer = in.u16();
                p.startPlaced = in.u16() != 0;
            }
            pieces_.resize(count);
            turnSound_.readNormal(in);
            pickSound_.readNormal(in);
            dropSound_.readNormal(in);
            checksView_ = in.u16() != 0;
            for (SoundRef& s : wrongSound_) s.readNormal(in);
            for (std::string& t : wrongText_) t = in.name(200);
            solved_.read(in);
            solveSound_.readNormal(in);
            solveText_ = in.name(200);
            (void)e;
        }
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    void read(In& in) override { throw Error("assembly puzzle read without an engine"); (void)in; }
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Open ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Open) return -1;
        int piece = -1;
        switch (hit(x, y, piece)) {
            case Hit::Place:
            case Hit::Take: return 1;
            case Hit::TurnLeft: return 4;
            case Hit::TurnRight: return 5;
            default: return -1;
        }
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Open) return false;
        const uint32_t now = e.totalTimeMs();
        int piece = -1;
        const Hit what = hit(x, y, piece);
        switch (what) {
            case Hit::Exit:
                leaving_ = true;
                state = State::Trigger;
                return true;
            case Hit::TurnLeft:
            case Hit::TurnRight: {
                // (The first area turns the view back, the second on.)
                view_ = (view_ + (what == Hit::TurnRight ? 1 : 3)) % 4;
                turnSound_.play(e);
                untilMs_ = now + (cube_ ? 300 : 350);
                stage_ = Stage::Locked;
                return true;
            }
            case Hit::Take:
                if (held_ >= 0) {
                    dropSound_.play(e);
                    if (piece == held_) {
                        held_ = -1;
                        return true;
                    }
                }
                held_ = piece;
                pickSound_.play(e);
                return true;
            case Hit::Place:
                place(e);
                return true;
            default:
                return false;
        }
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            view_ = cube_ ? startView_ : 0;
            layer_ = 1;
            held_ = -1;
            leaving_ = false;
            const bool finished = !cube_ && e.remembered(kFinished) != 0;
            for (Piece& p : pieces_) p.placed = finished || p.startPlaced;
            stage_ = Stage::Open;
            state = State::Run;
        }
        if (state == State::Run) {
            switch (stage_) {
                case Stage::Open:
                    break;
                case Stage::Locked:
                    if (now >= untilMs_) stage_ = Stage::Open;
                    break;
                case Stage::Wrong:
                    if (!e.soundPlaying(waitChannel_)) {
                        if (captioned_) e.showCaption("");
                        captioned_ = false;
                        stage_ = Stage::Open;
                    }
                    break;
                case Stage::Solving:
                    if (!e.soundPlaying(solveSound_.channel)) {
                        if (captioned_) e.showCaption("");
                        captioned_ = false;
                        state = State::Trigger;
                    }
                    break;
            }
        }
        if (state == State::Trigger) {
            for (const SoundRef* s : {&turnSound_, &pickSound_, &dropSound_}) e.stopSound(s->channel);
            if (leaving_) {
                exit_.apply(e);
                finish();
                return;
            }
            if (cube_) {
                SceneChange to = solved_.change;
                if (view_ < 3) to.scene = viewScenes_[size_t(view_)];
                e.changeScene(to);
                e.setFlag(solved_.flag);
                finish();
                return;
            }
            // (The vessel: solved for the game; an outcome going nowhere sets its flag and leaves the puzzle running.)
            e.remembered(kFinished) = 1;
            e.setFlag(solved_.flag);
            if (solved_.change.scene != kNoScene) {
                e.changeScene(solved_.change);
                finish();
                return;
            }
            state = State::Run;
            stage_ = Stage::Open;
        }
        draw(e);
    }

private:
    enum class Stage { Open, Locked, Wrong, Solving };
    enum class Hit { None, Place, TurnLeft, TurnRight, Exit, Take };
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr const char* kFinished = "assembly solved";
    struct Piece {
        std::array<Rect, 4> source{}, dest{};
        Rect start;
        uint16_t view = 0, layer = 0;
        bool startPlaced = false, placed = false;
    };

    // Where the piece in hand is drawn: centered on the pointer, kept in the view.
    Rect heldAt(Engine& e) const {
        const Rect& src = pieces_[size_t(held_)].source[0];
        int32_t x = 0, y = 0;
        e.pointerInViewport(x, y);
        const int32_t w = src.width(), h = src.height();
        const int32_t viewW = e.boot().viewport.width(), viewH = e.boot().viewport.height();
        const int32_t left = std::clamp(x - w / 2, 0, std::max(viewW - w, 0)), top = std::clamp(y - h / 2, 0, std::max(viewH - h, 0));
        return {left, top, left + w, top + h};
    }
    bool offered() const {
        if (held_ < 0) return false;
        const Piece& p = pieces_[size_t(held_)];
        if (cube_) {
            if (held_ == 0) return view_ == 0;
            return pieces_[0].placed && view_ == held_ - 1;
        }
        return p.layer == layer_ && (checksView_ || view_ == p.view);
    }
    Rect placeSpot() const {
        if (cube_) return placeArea_;
        return held_ >= 0 ? pieces_[size_t(held_)].dest[0] : Rect{};
    }
    Hit hit(int32_t x, int32_t y, int& piece) const {
        if (offered() && placeSpot().contains(x, y)) return Hit::Place;
        if (turnArea_[0].contains(x, y)) return Hit::TurnLeft;
        if (turnArea_[1].contains(x, y)) return Hit::TurnRight;
        if (exitSpot_.contains(x, y)) return Hit::Exit;
        for (size_t i = 0; i < pieces_.size(); ++i) {
            if (!pieces_[i].placed && pieces_[i].start.contains(x, y)) {
                piece = int(i);
                return Hit::Take;
            }
            if (held_ >= 0 && pieces_[i].placed && pieces_[i].start.contains(x, y)) {
                piece = held_;
                return Hit::Take;
            }
        }
        return Hit::None;
    }
    void place(Engine& e) {
        Piece& p = pieces_[size_t(held_)];
        if (!cube_ && checksView_ && view_ != p.view) {
            // (rand() & 3 picks the remark: one of the four, by chance here.)
            const size_t which = size_t(krol::UniformInt<int>(0, 3)(e.random()));
            wrongSound_[which].play(e);
            waitChannel_ = wrongSound_[which].channel;
            if (!wrongText_[which].empty()) {
                e.showSpoken(wrongText_[which]);
                captioned_ = true;
            }
            held_ = -1;
            stage_ = Stage::Wrong;
            return;
        }
        dropSound_.play(e);
        p.placed = true;
        if (!cube_ && layer_ < layers_) {
            bool all = true;
            for (size_t i = size_t(4 * layer_ - 4); i < size_t(4 * layer_) && i < pieces_.size(); ++i) all = all && pieces_[i].placed;
            if (all) ++layer_;
        }
        held_ = -1;
        if (std::all_of(pieces_.begin(), pieces_.end(), [](const Piece& q) { return q.placed; })) {
            solveSound_.play(e);
            if (!cube_ && !solveText_.empty()) {
                e.showSpoken(solveText_);
                captioned_ = true;
            }
            stage_ = Stage::Solving;
        }
    }
    // (The cube's picture of a view: nothing placed rect 0, only piece 0 rect 1, the piece of this view rect 2, else by
    // which of the faces around it are placed.)
    int cubeRect() const {
        size_t placed = 0;
        for (const Piece& p : pieces_) placed += p.placed ? 1 : 0;
        if (placed == 0) return 0;
        if (placed == 1 && pieces_[0].placed) return 1;
        if (pieces_[size_t(view_ + 1)].placed) return 2;
        const int a = (view_ + 1) % 4, b = view_ == 0 ? 3 : view_ - 1, c = (view_ + 2) % 4;
        const bool pa = pieces_[size_t(a + 1)].placed, pb = pieces_[size_t(b + 1)].placed, pc = pieces_[size_t(c + 1)].placed;
        if (pa && pb) return 8;
        if (pa && pc) return 6;
        if (pb && pc) return 7;
        if (pa) return 3;
        if (pb) return 4;
        if (pc) return 5;
        return -1;
    }
    // (Where the vessel's pieces are drawn: a placed one from its source for the view at its place for the view,
    // a lying one from its first source at its lying place; the cube's view
    // picture at the place area.)
    void draw(Engine& e) {
        if (!picture_) return;
        if (cube_) {
            const int r = cubeRect();
            if (r >= 0) e.draw({kPuzzleZ, picture_, cubeView_[size_t(view_)][size_t(r)], placeArea_.left, placeArea_.top});
        }
        int32_t z = kPuzzleZ + 1;
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            if (int(i) == held_) continue;
            if (p.placed) {
                if (!cube_) e.draw({z++, picture_, p.source[size_t(view_)], p.dest[size_t(view_)].left, p.dest[size_t(view_)].top});
            } else {
                e.draw({z++, picture_, p.source[0], p.start.left, p.start.top});
            }
        }
        if (held_ >= 0) {
            const Rect at = heldAt(e);
            e.draw({kPuzzleZ + 50, picture_, pieces_[size_t(held_)].source[0], at.left, at.top});
        }
    }

    bool cube_ = false;
    std::string image_;
    std::array<Rect, 2> turnArea_{};
    Rect placeArea_, exitSpot_;
    std::vector<Piece> pieces_;
    std::array<std::array<Rect, 9>, 4> cubeView_{};
    uint16_t startView_ = 0, layers_ = 1;
    SoundRef turnSound_, pickSound_, dropSound_, solveSound_;
    std::array<uint16_t, 3> viewScenes_{};
    bool checksView_ = false;
    std::array<SoundRef, 4> wrongSound_{};
    std::array<std::string, 4> wrongText_{};
    std::string solveText_;
    Outcome solved_, exit_;

    std::shared_ptr<const Surface> picture_;
    Stage stage_ = Stage::Open;
    int view_ = 0, held_ = -1, layer_ = 1;
    bool leaving_ = false, captioned_ = false;
    uint16_t waitChannel_ = 0;
    uint32_t untilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 2's tower of rings (`tower`); no other class stacks rings by size, so
// it is a class of its own. Three poles of up to six slots; ring 0 is the largest. At the first visit every ring (as
// many as the difficulty's count) is on the record's start pole; the board is then kept while the game runs, when the
// puzzle is left, and started afresh after a solve. A press on a pole takes its top ring (the take sound), which
// follows the pointer drawn from its held picture; let go over a pole that is empty or whose top ring is larger, it is
// put there; anywhere else it goes back where it came from (the drop sound either way). Solved when, after a drop, a
// pole other than the start pole holds every ring: the solve sound heard out, then the solved flag and scene change.
// The way out (only with nothing held) leaves at once.
class TowerPuzzle : public Puzzle {
public:
    void read(In& in) override {
        smallUnits_ = in.units.smallSizes();
        image_ = in.name();
        for (uint16_t& c : ringCounts_) c = in.u16();
        startPole_ = std::min<uint16_t>(in.u16(), 2);
        for (Rect& r : dropped_) r = in.rect();
        for (Rect& r : held_) r = in.rect();
        for (Rect& r : poles_) r = in.rect();
        for (auto& ring : dests_) {
            for (auto& pole : ring) {
                for (Rect& r : pole) r = in.rect();
            }
        }
        takeSound_.readNormal(in);
        dropSound_.readNormal(in);
        solvedChange_ = readSceneChange(in);
        solvedChange_.soundWord = in.u16();
        solvedChange_.rendering = solvedChange_.soundWord;
        solveSound_.readNormal(in);
        solvedFlag_.label = in.s16();
        solvedFlag_.value = in.u8();
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && heldRing_ < 0 && !solving_ ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || solving_) return -1;
        if (anyContains(poles_, x, y)) return smallUnits_ ? kCursorHotspot : 1;
        return -1;
    }
    bool tap(Engine&, int32_t x, int32_t y) override {
        if (state != State::Run || solving_ || heldRing_ >= 0 || !exitSpot_.contains(x, y)) return false;
        leaving_ = true;
        state = State::Trigger;
        return true;
    }
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || solving_ || heldRing_ >= 0) return false;
        for (int p = 0; p < 3; ++p) {
            if (!poles_[size_t(p)].contains(x, y)) continue;
            const int top = topSlot(e, p);
            if (top < 0) return true;
            heldRing_ = slot(e, p, top) - 1;
            slot(e, p, top) = 0;
            fromPole_ = p;
            pointerX_ = x;
            pointerY_ = y;
            takeSound_.play(e);
            return true;
        }
        return false;
    }
    void moved(Engine&, int32_t x, int32_t y) override {
        pointerX_ = x;
        pointerY_ = y;
    }
    void released(Engine& e, int32_t x, int32_t y) override {
        if (heldRing_ < 0) return;
        int to = fromPole_;
        for (int p = 0; p < 3; ++p) {
            if (!poles_[size_t(p)].contains(x, y)) continue;
            const int top = topSlot(e, p);
            if (top < 5 && (top < 0 || heldRing_ > slot(e, p, top) - 1)) to = p;
        }
        slot(e, to, topSlot(e, to) + 1) = heldRing_ + 1;
        heldRing_ = -1;
        dropSound_.play(e);
        for (int p = 0; p < 3; ++p) {
            if (p != startPole_ && topSlot(e, p) + 1 == count_ && count_ > 0) {
                solving_ = true;
                if (silentName(solveSound_.name)) state = State::Trigger; else solveSound_.play(e);
            }
        }
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            int difficulty = int(e.difficultyLevel());
            if (difficulty < 0 || difficulty > 2) difficulty = 0;
            count_ = std::min<int>(ringCounts_[size_t(difficulty)], 6);
            if (e.remembered(std::string(kStore) + "set") == 0) {
                e.forgetRemembered(kStore);
                for (int r = 0; r < count_; ++r) slot(e, startPole_, r) = r + 1;
                e.remembered(std::string(kStore) + "set") = 1;
            }
            picture_ = e.resources().image(image_);
            heldRing_ = -1;
            solving_ = leaving_ = false;
            state = State::Run;
        }
        if (state == State::Run && solving_ && !e.soundPlaying(solveSound_.channel)) state = State::Trigger;
        if (state == State::Trigger) {
            if (leaving_) {
                exit_.apply(e);
            } else {
                e.forgetRemembered(kStore);  // (started afresh at the next visit)
                e.setFlag(solvedFlag_);
                e.changeScene(solvedChange_);
            }
            finish();
            return;
        }
        if (!picture_) return;
        for (int p = 0; p < 3; ++p) {
            for (int s = 0; s < 6; ++s) {
                const int ring = slot(e, p, s) - 1;
                if (ring < 0 || ring > 5) continue;
                const Rect& to = dests_[size_t(ring)][size_t(p)][size_t(s)];
                e.draw({kPuzzleZ, picture_, dropped_[size_t(ring)], to.left, to.top});
            }
        }
        // (The ring in hand drawn centered on the pointer, as in game 2.)
        if (heldRing_ >= 0 && heldRing_ < 6) {
            const Rect& from = held_[size_t(heldRing_)];
            e.draw({kPuzzleZ + 1, picture_, from, pointerX_ - from.width() / 2, pointerY_ - from.height() / 2});
        }
    }

private:
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr const char* kStore = "tower ";
    // A slot's ring + 1 (0 empty), kept while the game runs.
    int32_t& slot(Engine& e, int pole, int s) const {
        return e.remembered(std::string(kStore) + std::to_string(pole) + " " + std::to_string(s));
    }
    int topSlot(Engine& e, int pole) const {
        int top = -1;
        for (int s = 0; s < 6; ++s) {
            if (slot(e, pole, s) > 0) top = s;
        }
        return top;
    }

    bool smallUnits_ = false, solving_ = false, leaving_ = false;
    std::string image_;
    std::array<uint16_t, 3> ringCounts_{};
    uint16_t startPole_ = 0;
    std::array<Rect, 6> dropped_{}, held_{};
    std::array<Rect, 3> poles_{};
    std::array<std::array<std::array<Rect, 6>, 3>, 6> dests_{};
    SoundRef takeSound_, dropSound_, solveSound_;
    SceneChange solvedChange_;
    Flag solvedFlag_;
    Outcome exit_;
    Rect exitSpot_;
    int count_ = 0, heldRing_ = -1, fromPole_ = 0;
    int32_t pointerX_ = 0, pointerY_ = 0;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/pieces.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

}  // namespace

void detail::addPiecePuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"ripped-letter", made<RippedLetterPuzzle>},
        {"ripped-letter/standalone-camera", made<RippedLetterPuzzle, true>},
        {"ripped-letter/title-strings", made<RippedLetterPuzzle, false, 3>},
        {"ripped-letter:grid-bytes/title-strings", made<RippedLetterPuzzle, false, 5>},
        {"ripped-letter/index-table", made<RippedLetterPuzzle, false, 7>},
        {"ripped-letter:word-arrays/index-table", made<RippedLetterPuzzle, false, 8>},
        {"step-objects", made<StepObjectsPuzzle>},
        {"blocks", made<BlocksPuzzle>},
        {"collision:tile-move", made<TileMovePuzzle>},
        {"collision:tile-move/title-strings", made<TileMovePuzzle, 5>},
        {"collision:tile-move/index-table", made<TileMovePuzzle, 8>},
        {"bead/inventory-controls", made<BeadThreadPuzzle>},
        {"gridmap/inventory-controls", made<GridMapPuzzle>},
        {"magic-box", made<MagicBoxPuzzle>},
        {"necklace", made<NecklacePuzzle>},
        {"row-match", made<RowMatchPuzzle>},
        {"slider", made<SliderPuzzle>},
        {"slider/index-table", made<SliderPuzzle, true>},
        {"tangram", made<TangramPuzzle>},
        {"collision", made<CollisionPuzzle>},
        {"collision/raycast-maze", made<CollisionPuzzle, 12>},
        {"collision/title-strings", made<CollisionPuzzle, 8, true>},
        {"assembly", made<ViewAssemblyPuzzle, false>},
        {"cube", made<ViewAssemblyPuzzle, true>},
        {"tower", made<TowerPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/pieces.inc"
#endif
