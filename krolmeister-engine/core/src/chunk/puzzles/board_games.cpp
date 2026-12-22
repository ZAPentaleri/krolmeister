// Part of the Krolmeister Project (2019-2026).

// The board and table games: race boards, Bul, peg solitaire, code-breaking, fox and geese, minesweeper, matching tiles
// and pairs, a hex race and card games. Each is a general mechanic driven entirely by its record (DD-012); what each
// rests on is said with it.

#include "../../game/leftover.h"
#include "../records/records_internal.h"
#include "puzzle.h"
#include "../ndui.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_set>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr int32_t kPuzzleLayer10Z = 10;  // (the layer some of these puzzles draw at: see Feature::puzzleLayer10)

// Peg solitaire: a board of holes, every one with a peg but the record's blocked holes and (where it says so) one
// left empty. A click takes up a peg that can jump; a click on the hole two away past a neighboring peg jumps it
// there and takes the neighbor off; a click anywhere else puts it back. When no peg can jump, the puzzle is won if
// as few pegs as the record allows are left, else lost: the end's sound, half a second, then that outcome.
//
// The layout is game 13's (the record's fixed part kept whole and used at the original's offsets, each outcome a
// scene, a flag and its value; then the blocked holes, the ways out and the sounds); all three of the game's
// records read to the byte. As in the original (game 13): jumps only along rows and columns; won when no more than
// the record's count of pegs is left; the holes' places (the peg picture's size and the record's spacing, see hole) and
// the five sounds (taking up, jumping, putting back, losing, winning).
class PegsPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && !ended_ ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        image_ = in.name();
        overShape_ = in.u16();
        heldShape_ = in.u16();
        fullStart_ = in.u8() != 0;
        emptyAt_ = in.u8();
        mostLeft_ = in.u8();
        won_ = readShortOutcome(in);
        lost_ = readShortOutcome(in);
        pegSource_ = in.rect();
        heldSource_ = in.rect();  // (the peg in hand, as in game 13)
        originY_ = in.u16();
        originX_ = in.u16();
        rows_ = std::min<int>(in.u16(), 8);
        columns_ = std::min<int>(in.u16(), 8);
        gapY_ = in.u16();
        gapX_ = in.u16();
        blocked_.resize(in.u16());
        for (uint8_t& b : blocked_) b = in.u8();
        exits_.read(in);
        for (SpokenSoundBlock& s : sounds_) s.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || ended_) return -1;
        if (held_ >= 0) return heldShape_;
        const int c = cellAt(x, y);
        return c >= 0 && peg(board_, c) && canMove(board_, c) ? overShape_ : -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t, int32_t) const override { return true; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ended_) return false;
        const int c = cellAt(x, y);
        if (held_ >= 0) {
            const int over = jumpOver(board_, held_, c);
            if (over >= 0) {
                board_ &= ~(bit(held_) | bit(over));
                board_ |= bit(c);
                sounds_[1].play(e);
                if (!plan_.empty() && plan_.front().first == held_ && plan_.front().second == c) {
                    plan_.erase(plan_.begin());
                    planFor_ = board_;
                }
            } else if (e.has(Feature::pegsTiltingBoard)) {
                // (In game 13: a click on the peg's own hole puts it back, with the third sound; anywhere else it
                // does nothing, the peg staying in hand.)
                if (c != held_) return true;
                sounds_[2].play(e);
            }
            held_ = -1;
            return true;
        }
        // (Game 13: on a board that starts full the player's first click on any peg takes that peg off, with the
        // first sound, the one a peg taken up makes; the click ends there.)
        if (takesOneOff_ && c >= 0 && peg(board_, c)) {
            sounds_[0].play(e);
            board_ &= ~bit(c);
            takesOneOff_ = false;
            return true;
        }
        if (c >= 0 && peg(board_, c) && canMove(board_, c)) {
            held_ = c;
            sounds_[0].play(e);
            return true;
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
            usable_ = 0;
            for (int r = 0; r < rows_; ++r) {
                for (int c = 0; c < columns_; ++c) usable_ |= bit(r * 8 + c);
            }
            for (uint8_t b : blocked_) {
                const int c = rows_ ? b % rows_ : 0, r = columns_ ? b / columns_ : 0;
                if (r < rows_ && c < columns_) usable_ &= ~bit(r * 8 + c);
            }
            board_ = usable_;
            if (!fullStart_) {
                const int c = rows_ ? emptyAt_ % rows_ : 0, r = columns_ ? emptyAt_ / columns_ : 0;
                if (r < rows_ && c < columns_) board_ &= ~bit(r * 8 + c);
            }
            held_ = -1;
            plan_.clear();
            takesOneOff_ = fullStart_ && e.has(Feature::pegsTiltingBoard);
            ended_ = wonGame_ = leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                exits_.apply(e);
            } else {
                (wonGame_ ? won_ : lost_).apply(e);
            }
            finish();
            return;
        }
        // (Game 13: won plays the fifth sound block and lost the fourth; the outcome follows as soon as it has
        // stopped.)
        const bool tilting = e.has(Feature::pegsTiltingBoard);
        const auto endSound = [&]() -> const SpokenSoundBlock& { return tilting ? (wonGame_ ? sounds_[4] : sounds_[3]) : (wonGame_ ? sounds_[3] : sounds_[4]); };
        if (!ended_ && held_ < 0 && !takesOneOff_ && !anyMove(board_)) {
            ended_ = true;
            wonGame_ = count(board_) <= int(mostLeft_);
            endSound().play(e);
            endedMs_ = now;
        }
        if (ended_ && !endSound().playing(e) && (tilting || now - endedMs_ > 500)) state = State::Trigger;
        for (int i = 0; i < 64; ++i) {
            if (i == held_ || !peg(board_, i)) continue;
            const Rect r = hole(i);
            e.draw({kPuzzleZ, picture_, pegSource_, r.left, r.top});
        }
        if (held_ >= 0) {
            int32_t px = 0, py = 0;
            const Rect& look = e.has(Feature::pegsTiltingBoard) && !heldSource_.empty() ? heldSource_ : pegSource_;
            if (e.pointerInView(px, py)) e.draw({kPuzzleZ + 1, picture_, look, px - look.width() / 2, py - look.height() / 2});
        }
    }

private:
    static uint64_t bit(int i) { return uint64_t(1) << i; }
    static bool peg(uint64_t b, int i) { return i >= 0 && i < 64 && (b >> i & 1) != 0; }
    static int count(uint64_t b) {
        int n = 0;
        for (; b; b &= b - 1) ++n;
        return n;
    }
    bool hole(int i, int dr, int dc, int& out) const {
        const int r = i / 8 + dr, c = i % 8 + dc;
        if (r < 0 || c < 0 || r >= rows_ || c >= columns_ || !(usable_ & bit(r * 8 + c))) return false;
        out = r * 8 + c;
        return true;
    }
    // The peg jumped over by a jump from `from` to `to`, or -1 if that is no jump.
    int jumpOver(uint64_t b, int from, int to) const {
        if (to < 0 || !peg(b, from) || peg(b, to)) return -1;
        static const int ways[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
        for (const auto& w : ways) {
            int mid = 0, end = 0;
            if (hole(from, w[0], w[1], mid) && hole(from, 2 * w[0], 2 * w[1], end) && end == to && peg(b, mid)) return mid;
        }
        return -1;
    }
    bool canMove(uint64_t b, int from) const {
        static const int ways[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
        for (const auto& w : ways) {
            int mid = 0, end = 0;
            if (hole(from, w[0], w[1], mid) && hole(from, 2 * w[0], 2 * w[1], end) && peg(b, mid) && !peg(b, end)) return true;
        }
        return false;
    }
    bool anyMove(uint64_t b) const {
        for (int i = 0; i < 64; ++i) {
            if (peg(b, i) && canMove(b, i)) return true;
        }
        return false;
    }
    // A hole, as game 13 lays them: the peg picture's right less its left (and bottom less top) as the record holds
    // them, so one less than In::rect's filled size, is both the hole's size and, with the gap, the step.
    Rect hole(int i) const {
        const int32_t filled = pegSource_.right > pegSource_.left && pegSource_.bottom > pegSource_.top ? 1 : 0;
        const int32_t w = pegSource_.width() - filled, h = pegSource_.height() - filled;
        const int32_t left = originX_ + (gapX_ + w) * (i % 8), top = originY_ + (gapY_ + h) * (i / 8);
        return {left, top, left + w, top + h};
    }
    int cellAt(int32_t x, int32_t y) const {
        for (int i = 0; i < 64; ++i) {
            if ((usable_ & bit(i)) && hole(i).contains(x, y)) return i;
        }
        return -1;
    }

    std::string image_;
    int32_t overShape_ = 0, heldShape_ = 0;
    bool fullStart_ = false;
    bool takesOneOff_ = false;  // (game 13) the board started full: the first click on a peg takes it off
    uint8_t emptyAt_ = 0, mostLeft_ = 1;
    Outcome won_, lost_;
    Rect pegSource_, heldSource_;
    int32_t originX_ = 0, originY_ = 0, gapX_ = 0, gapY_ = 0;
    int rows_ = 7, columns_ = 7;
    std::vector<uint8_t> blocked_;
    ExitZones exits_;
    std::array<SpokenSoundBlock, 5> sounds_;
    std::shared_ptr<const Surface> picture_;
    uint64_t usable_ = 0, board_ = 0;
    mutable uint64_t planFor_ = 0;
    mutable std::vector<std::pair<int, int>> plan_;
    int held_ = -1;
    bool ended_ = false, wonGame_ = false, leaving_ = false;
    uint32_t endedMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    bool solve(uint64_t b, std::vector<std::pair<int, int>>& moves, std::unordered_set<uint64_t>& dead) const;
#endif
};

// A piece on a track of numbered places, shown as frames of a clip, and cards that each move it a set
// number of places, once. Each card also has one place from which it does not move the piece by its
// number but carries it to another place. Landing exactly on the place to reach wins; a card that would
// go past it loses; a button starts again.
//
// The rule of a move follows the original's behavior. Game 12's (see tapReturnOvershoot and
// stepCardMove): which sound goes with what; a played card shows its second picture only while its move runs; only an
// ordinary move landing exactly on the place to reach wins, not a carry onto it, and a card that would go past it comes
// back unplayed.
class BoardGamePuzzle : public Puzzle {
public:
    // As the original sets the pointer: while the piece moves or the game is ending, nothing of the puzzle
    // answers (not even the way out); otherwise the record's card pointer, lit, over a card not yet played and
    // over the button that starts again.
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Idle ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return exitShape_; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Idle) return -1;
        for (size_t c = 0; c < cards_; ++c) {
            if (!used_[c] && cardPlace_[c].contains(x, y)) return cardShape_;
        }
        return resetPlace_.contains(x, y) ? cardShape_ : -1;
    }
    void read(In& in) override {
        image_ = in.name();
        cards_ = std::min<uint16_t>(in.u16(), kMost);
        for (Rect& r : unplayed_) r = in.rect();
        for (Rect& r : played_) r = in.rect();
        for (Rect& r : cardPlace_) r = in.rect();
        resetDown_ = in.rect();
        resetPlace_ = in.rect();
        clip_ = in.name();
        in.skip(16);
        boardPlace_ = in.rect();
        perPlace_ = in.u16();
        target_ = in.u16();
        in.skip(2);
        for (Card& c : card_) {
            c.amount = in.s16();
            c.from = in.s16();
            c.to = in.s16();
            c.firstFrame = in.s16();
            c.lastFrame = in.s16();
        }
        cardShape_ = in.s16();
        exitShape_ = in.s16();
        exitSpot_ = in.rect();
        won_.read(in);
        lost_.read(in);
        for (SoundBlock& sound : sounds_) sound.read(in);
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (e.has(Feature::boardGamesPacedBySounds)) return tapReturnOvershoot(e, x, y);
        if (stage_ != Stage::Idle) return exitSpot_.contains(x, y) || boardPlace_.contains(x, y);
        if (resetPlace_.contains(x, y)) {
            used_.fill(false);
            place_ = 0;
            frame_ = 0;
            resetShownUntilMs_ = e.totalTimeMs() + 200;
            sounds_[kReset].play(e);
            return true;
        }
        for (size_t c = 0; c < cards_; ++c) {
            if (used_[c] || !cardPlace_[c].contains(x, y)) continue;
            used_[c] = true;
            sounds_[kButton].play(e);
            const Card& card = card_[c];
            if (place_ != 0 && place_ == card.from) {
                run(e, card.firstFrame, card.lastFrame);
                place_ = card.to;
            } else if (place_ != 0 && place_ + card.amount > target_) {
                sounds_[kLose].play(e);
                isLost_ = true;
                stage_ = Stage::Ending;
                return true;
            } else {
                run(e, place_ == 0 ? 0 : perPlace_ * place_ + 1, perPlace_ * (place_ + card.amount) + 1);
                place_ += card.amount;
            }
            return true;
        }
        if (exitSpot_.contains(x, y)) {
            isLost_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            try {
                video_ = e.resources().video(clip_);
            } catch (const Error& ex) {
                e.log("board game: " + clip_ + " could not be opened: " + ex.what());
            }
            used_.fill(false);
            place_ = 0;
            frame_ = 0;
            shown_ = -1;
            stage_ = Stage::Idle;
            isLost_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (isLost_) lost_.apply(e); else won_.apply(e);
            finish();
            return;
        }
        if (e.has(Feature::boardGamesPacedBySounds)) {
            stepCardMove(e, now);
        } else if (stage_ == Stage::Moving) {
            const uint32_t frameMs = std::max<uint32_t>(video_ ? video_->frameTimeMs() : 66, 1);
            const int32_t gone = int32_t((now - startMs_) / frameMs);
            frame_ = from_ + (to_ >= from_ ? std::min(gone, to_ - from_) : -std::min(gone, from_ - to_));
            if (frame_ == to_) {
                if (place_ == target_) {
                    sounds_[kWin].play(e);
                    stage_ = Stage::Ending;
                } else {
                    sounds_[kLand].play(e);
                    stage_ = Stage::Idle;
                }
            }
        } else if (stage_ == Stage::Ending) {
            if (!sounds_[isLost_ ? kLose : kWin].playing(e)) state = State::Trigger;
        }
        if (video_ && frame_ != shown_ && frame_ >= 0 && uint32_t(frame_) < video_->frameCount()) {
            shown_ = frame_;
            if (e.drawing()) board_ = std::make_shared<const Surface>(toSurface(video_->frame(uint32_t(frame_)), false));
        }
        if (board_) e.draw({kPuzzleZ, board_, board_->bounds(), boardPlace_.left, boardPlace_.top});
        for (size_t c = 0; c < cards_; ++c) {
            // (Game 12: a card played shows its second picture only while its move runs, then nothing.)
            if (e.has(Feature::boardGamesPacedBySounds) && used_[c] && int(c) != pressed_) continue;
            const Rect& look = used_[c] ? played_[c] : unplayed_[c];
            if (!look.empty()) e.draw({kPuzzleZ + 1, picture_, look, cardPlace_[c].left, cardPlace_[c].top});
        }
        const bool resetDown = e.has(Feature::boardGamesPacedBySounds) ? stage_ == Stage::Resetting : now < resetShownUntilMs_;
        if (resetDown && !resetDown_.empty()) e.draw({kPuzzleZ + 1, picture_, resetDown_, resetPlace_.left, resetPlace_.top});
    }

private:
    // Game 12's. The sounds by the record's order: the reset button, a card pressed, an ordinary move (for the
    // length of the move), a carry from a card's own place, won, gone past the target. A card played shows its
    // second picture while its move runs and is then gone. A card that would go past the target is not used: its
    // sound is heard and play goes on 20 ms after it. Only an ordinary move that lands on the target wins, the
    // outcome following 800 ms after the winning sound. The reset button shows pressed while its sound plays, then
    // all starts again.
    enum { kResetSound, kCardSound, kMoveSound, kCarrySound, kWinSound, kOverSound };
    bool tapReturnOvershoot(Engine& e, int32_t x, int32_t y) {
        if (stage_ != Stage::Idle) return exitSpot_.contains(x, y) || boardPlace_.contains(x, y);
        if (resetPlace_.contains(x, y)) {
            sounds_[kResetSound].play(e);
            stage_ = Stage::Resetting;
            return true;
        }
        for (size_t c = 0; c < cards_; ++c) {
            if (used_[c] || !cardPlace_[c].contains(x, y)) continue;
            used_[c] = true;
            pressed_ = int(c);
            sounds_[kCardSound].play(e);
            const Card& card = card_[c];
            if (place_ != 0 && place_ == card.from) {
                runCardMove(e, card.firstFrame, card.lastFrame, kCarrySound);
                place_ = card.to;
                ordinary_ = false;
            } else if (place_ != 0 && place_ + card.amount > target_) {
                used_[c] = false;
                pressed_ = -1;
                sounds_[kOverSound].play(e);
                stage_ = Stage::Over;
            } else {
                runCardMove(e, place_ == 0 ? 0 : perPlace_ * place_ + 1, perPlace_ * (place_ + card.amount) + 1, kMoveSound);
                place_ += card.amount;
                ordinary_ = true;
            }
            return true;
        }
        if (exitSpot_.contains(x, y)) {
            isLost_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    void runCardMove(Engine& e, int32_t from, int32_t to, int sound) {
        from_ = from;
        to_ = to;
        frame_ = from;
        startMs_ = e.totalTimeMs();
        stage_ = Stage::Moving;
        moveSound_ = sound;
        sounds_[size_t(sound)].play(e);
    }
    void stepCardMove(Engine& e, uint32_t now) {
        if (stage_ == Stage::Moving) {
            const uint32_t frameMs = std::max<uint32_t>(video_ ? video_->frameTimeMs() : 66, 1);
            const int32_t gone = int32_t((now - startMs_) / frameMs);
            frame_ = from_ + (to_ >= from_ ? std::min(gone, to_ - from_) : -std::min(gone, from_ - to_));
            if (frame_ == to_) {
                if (moveSound_ == kMoveSound && !sounds_[kMoveSound].names.empty()) e.stopSound(sounds_[kMoveSound].channel);
                pressed_ = -1;
                if (place_ == target_ && ordinary_) {
                    sounds_[kWinSound].play(e);
                    stage_ = Stage::Ending;
                    endMs_ = 0;
                } else {
                    stage_ = Stage::Idle;
                }
            }
        } else if (stage_ == Stage::Over) {
            if (!sounds_[kOverSound].playing(e)) {
                if (endMs_ == 0) endMs_ = now + 20;
                if (now >= endMs_) {
                    endMs_ = 0;
                    stage_ = Stage::Idle;
                }
            }
        } else if (stage_ == Stage::Resetting) {
            if (!sounds_[kResetSound].playing(e)) {
                used_.fill(false);
                place_ = 0;
                frame_ = 0;
                pressed_ = -1;
                stage_ = Stage::Idle;
            }
        } else if (stage_ == Stage::Ending) {
            if (!sounds_[kWinSound].playing(e)) {
                if (endMs_ == 0) endMs_ = now + 800;
                if (now >= endMs_) state = State::Trigger;
            }
        }
    }
    int pressed_ = -1, moveSound_ = kMoveSound;
    bool ordinary_ = false;
    uint32_t endMs_ = 0;

    enum class Stage { Idle, Moving, Ending, Over, Resetting };
    enum { kButton, kReset, kLand, kSlide, kWin, kLose };
    static constexpr size_t kMost = 10;
    struct Card {
        int16_t amount = 0, from = 0, to = 0, firstFrame = 0, lastFrame = 0;
    };

    void run(Engine& e, int32_t from, int32_t to) {
        from_ = from;
        to_ = to;
        frame_ = from;
        startMs_ = e.totalTimeMs();
        stage_ = Stage::Moving;
        sounds_[kSlide].play(e);
    }

    std::string image_, clip_;
    size_t cards_ = 0;
    std::array<Rect, kMost> unplayed_, played_, cardPlace_;
    Rect resetDown_, resetPlace_, boardPlace_, exitSpot_;
    int32_t perPlace_ = 1, target_ = 0, exitShape_ = 9, cardShape_ = 18;
    std::array<Card, kMost> card_;
    Outcome won_, lost_;
    std::array<SoundBlock, 6> sounds_;
    std::shared_ptr<const Surface> picture_, board_;
    std::unique_ptr<Video> video_;
    std::array<bool, kMost> used_{};
    int32_t place_ = 0, frame_ = 0, shown_ = -1, from_ = 0, to_ = 0;
    uint32_t startMs_ = 0, resetShownUntilMs_ = 0;
    Stage stage_ = Stage::Idle;
    bool isLost_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    int winningCard(int32_t place, std::array<bool, kMost>& used) const;
#endif
};

// The code-breaking game: a hidden row of colored balls, picked by chance; the player fills a row with
// balls from the colors along the bottom and submits it, and gets a marker for each ball of the right
// color in the right place and another kind for each of a right color elsewhere.
//
// As the original does: how the answer is drawn (no color twice unless the record
// allows), how a row is marked (each marker put at a place of its row picked by chance, so that where a
// marker lies says nothing), that the record's number of tries ends the game and that when the rows
// run out the last row moves to the first and play goes on from the second. In game 12:
// how a ball gets from the colors to a row (a click on a color takes it in hand, a
// click on a place of the current row puts it there and empties the hand), that a row must be full to be
// submitted, when the answer is uncovered (at the end), and which sound goes with what.
class MindPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Playing ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return exitShape_; }
    // As the original sets the pointer, lit each time: the record's own over a color, over a ball of the current
    // row and, with a ball in hand, over any place of that row; the blue arrow over the submit button once the
    // row is full; nothing once the game is decided.
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Playing) return -1;
        for (size_t c = 0; c < colors_; ++c) {
            if (colorPlace_[c].contains(x, y)) return partShape_;
        }
        const Row& row = rows_[row_];
        bool full = true;
        for (size_t i = 0; i < length_; ++i) {
            full = full && row.ball[i] >= 0;
            if (row.place[i].contains(x, y) && (held_ >= 0 || row.ball[i] >= 0)) return partShape_;
        }
        return full && submitPlace_.contains(x, y) ? 22 : -1;
    }
    void read(In& in) override {
        image_ = in.name();
        partShape_ = in.s16();
        exitShape_ = in.s16();
        exitSpot_ = in.rect();
        won_.read(in);
        guesses_ = in.u16();
        lost_.read(in);
        coverSource_ = in.rect();
        coverPlace_ = in.rect();
        for (Rect& r : answerPlace_) r = in.rect();
        nearSource_ = in.rect();
        exactSource_ = in.rect();
        submitDown_ = in.rect();
        submitPlace_ = in.rect();
        for (Rect& r : colorSource_) r = in.rect();
        for (Rect& r : colorPlace_) r = in.rect();
        repeats_ = in.u8() != 0;
        colors_ = std::min<uint16_t>(in.u16(), kMostColors);
        length_ = std::min<uint16_t>(in.u16(), kMostLength);
        rows_.resize(in.u16());
        for (Row& row : rows_) {
            for (Rect& r : row.place) r = in.rect();
            for (Rect& r : row.markPlace) r = in.rect();
        }
        for (SoundBlock& sound : sounds_) sound.read(in);
        if (rows_.empty() || length_ == 0 || colors_ == 0) throw Error("the code game has no rows, places or colors");
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (stage_ != Stage::Playing) return exitSpot_.contains(x, y);
        if (e.has(Feature::boardGamesPacedBySounds)) return tapTakeBack(e, x, y);
        for (size_t c = 0; c < colors_; ++c) {
            if (!colorPlace_[c].contains(x, y)) continue;
            held_ = int(c);
            sounds_[kClick].play(e);
            return true;
        }
        Row& row = rows_[row_];
        for (size_t i = 0; i < length_; ++i) {
            if (!row.place[i].contains(x, y)) continue;
            if (held_ >= 0) {
                row.ball[i] = held_;
                held_ = -1;
                sounds_[kWood].play(e);
            }
            return true;
        }
        if (submitPlace_.contains(x, y)) {
            for (size_t i = 0; i < length_; ++i) {
                if (row.ball[i] < 0) return true;
            }
            submitShownUntilMs_ = e.totalTimeMs() + 200;
            mark(e, row);
            --left_;
            bool right = true;
            for (size_t i = 0; i < length_; ++i) right = right && row.ball[i] == answer_[i];
            if (right || left_ <= 0) {
                isLost_ = !right;
                sounds_[right ? kApplause : kWall].play(e);
                stage_ = Stage::Ending;
                return true;
            }
            sounds_[kBall].play(e);
            if (++row_ >= rows_.size()) {
                // The rows have run out: the last one moves to the first, and play goes on from the second.
                rows_[0].ball = rows_.back().ball;
                rows_[0].mark = rows_.back().mark;
                for (size_t r = 1; r < rows_.size(); ++r) {
                    rows_[r].ball.fill(-1);
                    rows_[r].mark.fill(0);
                }
                row_ = rows_.size() > 1 ? 1 : 0;
            }
            return true;
        }
        if (exitSpot_.contains(x, y)) {
            isLost_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (Row& row : rows_) {
                row.ball.fill(-1);
                row.mark.fill(0);
            }
            for (size_t i = 0; i < length_; ++i) {
                bool again = true;
                while (again) {
                    answer_[i] = krol::UniformInt<int>(0, int(colors_) - 1)(e.random());
                    again = false;
                    for (size_t k = 0; k < i && !repeats_ && colors_ >= length_; ++k) again = again || answer_[k] == answer_[i];
                }
            }
            row_ = 0;
            left_ = guesses_;
            held_ = -1;
            stage_ = Stage::Playing;
            isLost_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (isLost_) lost_.apply(e); else won_.apply(e);
            finish();
            return;
        }
        if (e.has(Feature::boardGamesPacedBySounds)) {
            stepMarking(e);
            // (Game 12: the cover and the answer are drawn only once the game is won.)
            if (stage_ == Stage::Ending && !isLost_) {
                if (!coverSource_.empty()) e.draw({kPuzzleZ, picture_, coverSource_, coverPlace_.left, coverPlace_.top});
                for (size_t i = 0; i < length_; ++i) ball(e, answer_[i], answerPlace_[i]);
            }
        } else {
            if (stage_ == Stage::Ending && !sounds_[isLost_ ? kWall : kApplause].playing(e)) state = State::Trigger;
            if (stage_ == Stage::Playing) {
                if (!coverSource_.empty()) e.draw({kPuzzleZ, picture_, coverSource_, coverPlace_.left, coverPlace_.top});
            } else {
                for (size_t i = 0; i < length_; ++i) ball(e, answer_[i], answerPlace_[i]);
            }
        }
        for (size_t c = 0; c < colors_; ++c) ball(e, int(c), colorPlace_[c]);
        for (const Row& row : rows_) {
            for (size_t i = 0; i < length_; ++i) {
                if (row.ball[i] >= 0) ball(e, row.ball[i], row.place[i]);
                const Rect& look = row.mark[i] == 2 ? exactSource_ : nearSource_;
                if (row.mark[i] != 0) e.draw({kPuzzleZ, picture_, look, row.markPlace[i].left, row.markPlace[i].top});
            }
        }
        if (e.totalTimeMs() < submitShownUntilMs_ && !submitDown_.empty()) {
            e.draw({kPuzzleZ, picture_, submitDown_, submitPlace_.left, submitPlace_.top});
        }
        int32_t x = 0, y = 0;
        if (held_ >= 0 && e.pointerInView(x, y)) {
            const Rect& look = colorSource_[size_t(held_)];
            e.draw({kPuzzleZ + 1, picture_, look, x - look.width() / 2, y - look.height() / 2});
        }
    }

private:
    // Game 12's. With nothing in hand a click on a color takes it, one on a ball of the row takes it back out; with
    // a ball in hand a click on a place of the row puts it there (taking up the ball already there, if any), and one
    // on the colors lets it go. The sounds by the record's order: taken, put or let go, submitted, the markers (once
    // the submitting sound is over and the row is marked), won (the outcome 1.5 s after it) and lost.
    enum { kTakeSound, kPutSound, kSubmitSound, kMarksSound, kWonSound, kLostSound };
    bool tapTakeBack(Engine& e, int32_t x, int32_t y) {
        // (In game 12: the click returns at once while the puzzle waits on a sound; the take, put, submit and
        // markers sounds each set that wait as they start, and the step clears it once the last sound started has
        // stopped, then scores a submitted row. So no click is taken while any of them plays.)
        if (waiting_) return true;
        Row& row = rows_[row_];
        // (In game 12: with a ball in hand, a place of the current row puts it there; else a click anywhere in the
        // strip of colors, from the first color's left and top to the last color's right, the gaps between them
        // included, drops it with the put sound. Its bottom is the last color's, the colors lying in one row.)
        if (held_ >= 0 && colors_ > 0) {
            bool onRow = false;
            for (size_t i = 0; i < length_ && !onRow; ++i) onRow = row.place[i].contains(x, y);
            const Rect strip{colorPlace_[0].left, colorPlace_[0].top, colorPlace_[colors_ - 1].right, colorPlace_[colors_ - 1].bottom};
            if (!onRow && strip.contains(x, y)) {
                held_ = -1;
                playListed(e, kPutSound);
                return true;
            }
        }
        for (size_t c = 0; c < colors_ && held_ < 0; ++c) {
            if (!colorPlace_[c].contains(x, y)) continue;
            held_ = int(c);
            playListed(e, kTakeSound);
            return true;
        }
        for (size_t i = 0; i < length_; ++i) {
            if (!row.place[i].contains(x, y)) continue;
            if (held_ >= 0) {
                const int was = row.ball[i];
                row.ball[i] = held_;
                held_ = was;
                playListed(e, kPutSound);
            } else if (row.ball[i] >= 0) {
                held_ = row.ball[i];
                row.ball[i] = -1;
                playListed(e, kTakeSound);
            }
            return true;
        }
        if (submitPlace_.contains(x, y)) {
            for (size_t i = 0; i < length_; ++i) {
                if (row.ball[i] < 0) return true;
            }
            submitShownUntilMs_ = e.totalTimeMs() + 200;
            playListed(e, kSubmitSound);
            scoring_ = true;
            return true;
        }
        if (exitSpot_.contains(x, y)) {
            isLost_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    void stepMarking(Engine& e) {
        const uint32_t now = e.totalTimeMs();
        if (stage_ == Stage::Ending) {
            if (sounds_[isLost_ ? kLostSound : kWonSound].playing(e)) return;
            if (endMs_ == 0) endMs_ = now + (isLost_ ? 0 : 1500);
            if (now >= endMs_) state = State::Trigger;
            return;
        }
        if (!waiting_ || sounds_[lastSound_].playing(e)) return;
        waiting_ = false;
        if (!scoring_) return;
        scoring_ = false;
        Row& row = rows_[row_];
        mark(e, row);
        playListed(e, kMarksSound);
        --left_;
        bool right = true;
        for (size_t i = 0; i < length_; ++i) right = right && row.ball[i] == answer_[i];
        if (right || left_ <= 0) {
            isLost_ = !right;
            sounds_[right ? kWonSound : kLostSound].play(e);
            stage_ = Stage::Ending;
            endMs_ = 0;
            return;
        }
        if (++row_ >= rows_.size()) {
            rows_[0].ball = rows_.back().ball;
            rows_[0].mark = rows_.back().mark;
            for (size_t r = 1; r < rows_.size(); ++r) {
                rows_[r].ball.fill(-1);
                rows_[r].mark.fill(0);
            }
            row_ = rows_.size() > 1 ? 1 : 0;
        }
    }
    void playListed(Engine& e, size_t which) {
        sounds_[which].play(e);
        waiting_ = true;
        lastSound_ = which;
    }
    bool scoring_ = false, waiting_ = false;
    size_t lastSound_ = kTakeSound;
    uint32_t endMs_ = 0;

    enum class Stage { Playing, Ending };
    enum { kClick, kWall, kWood, kBall, kApplause, kCoin };
    static constexpr size_t kMostColors = 10, kMostLength = 5;
    struct Row {
        std::array<Rect, kMostLength> place, markPlace;
        std::array<int, kMostLength> ball{}, mark{};
    };

    // A ball is drawn in the middle of its place (the colors' places are larger than the balls).
    void ball(Engine& e, int color, const Rect& place) {
        const Rect& look = colorSource_[size_t(color)];
        e.draw({kPuzzleZ, picture_, look, place.left + (place.width() - look.width()) / 2, place.top + (place.height() - look.height()) / 2});
    }
    void mark(Engine& e, Row& row) {
        std::array<int, kMostColors> inAnswer{}, used{};
        for (size_t i = 0; i < length_; ++i) ++inAnswer[size_t(answer_[i])];
        std::array<bool, kMostLength> taken{};
        row.mark.fill(0);
        for (size_t i = 0; i < length_; ++i) {
            size_t at;
            do {
                at = krol::UniformInt<size_t>(0, length_ - 1)(e.random());
            } while (taken[at]);
            taken[at] = true;
            const int color = row.ball[i];
            if (color == answer_[i]) {
                ++used[size_t(color)];
                row.mark[at] = 2;
                continue;
            }
            for (size_t j = 0; j < length_; ++j) {
                if (answer_[j] != color || row.ball[j] == answer_[j] || used[size_t(color)] >= inAnswer[size_t(color)]) continue;
                ++used[size_t(color)];
                row.mark[at] = 1;
                break;
            }
        }
    }

    std::string image_;
    int32_t exitShape_ = 9, partShape_ = 18;
    Rect exitSpot_, coverSource_, coverPlace_, nearSource_, exactSource_, submitDown_, submitPlace_;
    Outcome won_, lost_;
    uint16_t guesses_ = 0;
    std::array<Rect, kMostLength> answerPlace_;
    std::array<Rect, kMostColors> colorSource_, colorPlace_;
    bool repeats_ = false;
    size_t colors_ = 0, length_ = 0;
    std::vector<Row> rows_;
    std::array<SoundBlock, 6> sounds_;
    std::shared_ptr<const Surface> picture_;
    std::array<int, kMostLength> answer_{};
    size_t row_ = 0;
    int left_ = 0, held_ = -1;
    Stage stage_ = Stage::Playing;
    bool isLost_ = false;
    uint32_t submitShownUntilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Game 14's matching game: a grid of tiles against the clock. Two clicks swap any two tiles; a run of three
// or more of a kind through a swapped tile scores (and a bonus for four and five), adds time, shows the run lit for 800
// ms (its sound again and again till then) and deals those tiles anew, each unlike its four neighbors. The score is
// judged only when the clock runs out: it must beat the best of the five high scores (the record's own, or its target
// if they are zero). The win or time-up words show for two seconds, then the score joins the high scores and they are
// shown. The button by the board is GO on that screen (a new round, unless the game was won) and leaves the game
// otherwise (won: the solved scene; not: the record's scene for leaving by it); once it has been pressed, the way out
// leads to that scene too, and after a win both lead to the solved scene. A second button shows the high scores
// mid-game; a third deals the board anew. While the high scores show, the record's "in progress" flag is set. (In game
// 14: the record's five rows are taken afresh at each visit, sorted, and the game's own table of the five best (in the
// saved game, cleared by a new game) merged in, each of its rows above the first it beats; a score joins both, below
// its ties. The original merges only once a matching game has begun since the new game, which changes nothing, the
// table holding only zeros before.)
class HighScoreMatchPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        buttonsImage_ = in.name();
        rows_ = std::clamp<int16_t>(in.s16(), 1, 20);
        cols_ = std::clamp<int16_t>(in.s16(), 1, 20);
        startsAside_ = in.u8() != 0;
        busyFlag_ = in.s16();
        partShape_ = in.u16();  // the pointer over the board and its buttons (29 in every record)
        doneArt_ = in.rect();
        doneAt_ = in.rect();
        shuffleArt_ = in.rect();
        shuffleAt_ = in.rect();
        gridX_ = in.s16();
        gridY_ = in.s16();
        rowGap_ = in.s16();
        colGap_ = in.s16();
        font_ = in.u16();
        second_ = in.u16() != 0;
        timeSuffix_ = in.name();
        wonText_ = in.name();
        timeUpText_ = in.name();
        scoreAt_ = in.rect();
        goalAt_ = in.rect();
        timeAt_ = in.rect();
        scoresButton_ = in.rect();
        limitSeconds_ = in.s16();
        perTile_ = in.s16();
        timeFor3_ = in.s16();
        scoreFor4_ = in.s16();
        timeFor4_ = in.s16();
        scoreFor5_ = in.s16();
        timeFor5_ = in.s16();
        target_ = in.s32();
        matchedArt_ = in.rect();
        tiles_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : tiles_) r = in.rect();
        scoresImage_ = in.name();
        playerName_ = in.name();
        for (Rect& r : scoreRows_) r = in.rect();
        for (Best& b : best_) {
            b.name = in.name();
            b.score = in.s32();
        }
        for (SpokenSoundBlock* s : {&matchSound_, &pickSound_, &swapSound_, &wonSound_, &timeUpSound_, &goSound_}) s->read(in);
        readSceneFrameFlag(in, solved_);
        exitShape_ = in.u16();
        exit_.scene = in.u16();
        exit_.frame = in.u16();
        exit_.continueSound = true;
        exitSpot_ = in.rect();
        done_.scene = in.u16();
        done_.frame = in.u16();
        done_.continueSound = true;
        if (tiles_.size() < 2) throw Error("matching game has too few tiles");
    }
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return exitShape_ != 0 ? exitShape_ : 9; }
    // (its shapes are the record's, passed on as they are)
    bool partShapeUntranslated() const override { return true; }
    // (In game 14: every pointer the matching game sets, the way out's too, is unlit.)
    bool partLit(int32_t, int32_t) const override { return false; }
    bool exitLit() const override { return false; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (stage_ != Stage::Playing && stage_ != Stage::Scores) return -1;
        // (In game 14: the record's pointer word over a tile, the deal-anew button and the high scores button (while
        // the high scores are not shown), and over the button by the board while it is GO (the high scores shown after
        // a loss); over that button otherwise, the way out's shape.)
        if (stage_ == Stage::Playing && (cellAt(x, y) >= 0 || shuffleAt_.contains(x, y))) return partShape_;
        if (stage_ != Stage::Scores && scoresButton_.contains(x, y)) return partShape_;
        if (doneAt_.contains(x, y)) return showingScores_ && !won_ ? int32_t(partShape_) : exitShape();
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // (In game 14, the record's end: a game won leaves to the win's scene with its flag, whichever way it is left;
        // else, once the button by the board has been pressed, to the button's scene; else to the exit's.)
        if (exitSpot_.contains(x, y)) {
            end_ = won_ ? End::Won : buttonPressed_ ? End::Done : End::Exit;
            state = State::Trigger;
            return true;
        }
        if (stage_ != Stage::Playing && stage_ != Stage::Scores) return false;
        const uint32_t now = e.totalTimeMs();
        if (doneAt_.contains(x, y)) {
            // (In game 14: the button is marked pressed and ends the record while the high scores are not shown, or
            // when they are shown after a win; shown after a loss, it starts the game again.)
            buttonPressed_ = true;
            if (!showingScores_ || won_) {
                end_ = won_ ? End::Won : End::Done;
                state = State::Trigger;
            } else {
                pressed_ = Pressed::Done;
                untilMs_ = now + kButtonMs;
                stage_ = Stage::ButtonDown;
            }
            return true;
        }
        if (stage_ != Stage::Scores && scoresButton_.contains(x, y)) {
            showingScores_ = true;
            stage_ = Stage::Scores;
            e.setFlag(busyFlag_, 1);
            return true;
        }
        if (stage_ != Stage::Playing) return false;
        if (shuffleAt_.contains(x, y)) {
            swapSound_.play(e);
            pressed_ = Pressed::Shuffle;
            untilMs_ = now + kButtonMs;
            stage_ = Stage::ButtonDown;
            return true;
        }
        const int c = cellAt(x, y);
        if (c < 0) return false;
        if (!picked_) {
            first_ = c;
            picked_ = true;
            pickSound_.play(e);
        } else {
            swapSound_.play(e);
            std::swap(grid_[size_t(first_)].kind, grid_[size_t(c)].kind);
            checkA_ = first_;
            checkB_ = c;
            picked_ = false;
        }
        return true;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) begin(e);
        if (state == State::Trigger) {
            for (SpokenSoundBlock* s : {&matchSound_, &swapSound_}) e.stopSound(s->channel);
            // (In game 14: the record's end sets the main-rendering word to 1 before it leaves.)
            if (e.has(Feature::puzzleEndSetsRendering)) e.setMainRendering(true);
            if (end_ == End::Won) {
                flagThenScene(e, solved_);
            } else if (end_ == End::Done) {
                e.changeScene(done_);
            } else {
                e.changeScene(exit_);
            }
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Playing:
                playing(e, now);
                break;
            case Stage::Lit:
                if (now >= untilMs_ && !matchSound_.playing(e)) {
                    for (size_t i = 0; i < grid_.size(); ++i) {
                        if (grid_[i].lit) deal(e, int(i), true);
                    }
                    stage_ = Stage::Playing;
                } else if (!matchSound_.playing(e)) {
                    matchSound_.play(e);  // (again, till the lit time is over)
                }
                break;
            case Stage::ButtonDown:
                if (now < untilMs_) break;
                if (pressed_ == Pressed::Shuffle) {
                    picked_ = false;
                    dealAll(e);
                } else {
                    goSound_.play(e);
                    showingScores_ = false;
                    e.setFlag(busyFlag_, 0);
                    if (canResume_) {
                        canResume_ = false;
                        newRound(e);
                    }
                }
                pressed_ = Pressed::None;
                stage_ = Stage::Playing;
                break;
            case Stage::EndWords:
                if (now < untilMs_) break;
                addBest();
                // (In game 14: the score goes into the game-wide table too, above the first row it beats outright, so
                // it stands in the next game of any matching record.)
                {
                    auto& kept = e.matchScores();
                    for (size_t i = 0; i < kept.size(); ++i) {
                        if (score_ <= kept[i].second) continue;
                        for (size_t j = kept.size() - 1; j > i; --j) kept[j] = kept[j - 1];
                        kept[i] = {playerName_, score_};
                        break;
                    }
                }
                showingScores_ = true;
                canResume_ = true;
                stage_ = Stage::Scores;
                e.setFlag(busyFlag_, 1);
                break;
            case Stage::Scores:
                break;
        }
        draw(e, now);
    }

private:
    enum class Stage { Playing, Lit, ButtonDown, EndWords, Scores };
    enum class Pressed { None, Shuffle, Done };
    enum class End { Exit, Won, Done };
    static constexpr uint32_t kLitMs = 800, kButtonMs = 250, kEndWordsMs = 2000;
    static constexpr int32_t kOverPanelsZ = 2000;
    struct Cell {
        int16_t kind = 0;
        bool lit = false;
    };
    struct Best {
        std::string name;
        int32_t score = 0;
    };

    int index(int col, int row) const { return row * cols_ + col; }
    Rect place(int i) const {
        const int col = i % cols_, row = i / cols_;
        const int32_t w = tiles_[0].width() - 1, h = tiles_[0].height() - 1;
        const int32_t left = col * (colGap_ + w) + gridX_, top = row * (rowGap_ + h) + gridY_;
        return {left, top, left + w, top + h};
    }
    int cellAt(int32_t x, int32_t y) const {
        for (int i = 0; i < rows_ * cols_; ++i) {
            const Rect r = place(i);
            if (Rect{r.left + 3, r.top + 3, r.right - 3, r.bottom - 3}.contains(x, y)) return i;
        }
        return -1;
    }
    void begin(Engine& e) {
        grid_.assign(size_t(rows_) * size_t(cols_), Cell{});
        std::stable_sort(best_.begin(), best_.end(), [](const Best& a, const Best& b) { return a.score > b.score; });
        // (In game 14: the game-wide table of the player's own scores is merged in, each of its rows in turn going in
        // above the first of the record's rows it beats outright, the rest moving down.)
        for (const Engine::ScoreRow& row : e.matchScores()) {
            for (size_t i = 0; i < best_.size(); ++i) {
                if (row.second <= best_[i].score) continue;
                for (size_t j = best_.size() - 1; j > i; --j) best_[j] = best_[j - 1];
                best_[i] = {row.first, row.second};
                break;
            }
        }
        newRound(e);
        goalShown_ = goal_;  // (in game 14: the goal's words are written at the start only)
        won_ = false;
        buttonPressed_ = false;
        pressed_ = Pressed::None;
        stage_ = Stage::Playing;
        showingScores_ = canResume_ = startsAside_;
        if (startsAside_) stage_ = Stage::Scores;
        e.setFlag(busyFlag_, startsAside_ ? 1 : 0);
        e.setHeldItem(-1);
        state = State::Run;
    }
    // (In game 14: the goal is worked out again at each round, the best row's score if above 0.)
    void newRound(Engine& e) {
        goal_ = best_[0].score > 0 ? best_[0].score : target_;
        score_ = 0;
        picked_ = false;
        checkA_ = checkB_ = -1;
        deadlineMs_ = e.totalTimeMs() + uint32_t(std::max<int16_t>(limitSeconds_, 0)) * 1000;
        dealAll(e);
    }
    // New tiles: any kind but the last, unlike the tile above and to the left (and, for one dealt into a finished
    // run, also below and to the right).
    void deal(Engine& e, int i, bool single) {
        const int kinds = int(tiles_.size()) > 1 ? int(tiles_.size()) - 1 : 1;
        const int col = i % cols_, row = i / cols_;
        int16_t chosen = 0;
        for (int attempt = 0; attempt < 100; ++attempt) {
            chosen = int16_t(krol::UniformInt<int>(0, kinds - 1)(e.random()));
            const bool above = row > 0 && grid_[size_t(index(col, row - 1))].kind == chosen;
            const bool left = col > 0 && grid_[size_t(index(col - 1, row))].kind == chosen;
            const bool below = single && row < rows_ - 1 && grid_[size_t(index(col, row + 1))].kind == chosen;
            const bool right = single && col < cols_ - 1 && grid_[size_t(index(col + 1, row))].kind == chosen;
            if (!above && !left && !below && !right) break;
        }
        grid_[size_t(i)] = {chosen, false};
    }
    void dealAll(Engine& e) {
        for (int i = 0; i < rows_ * cols_; ++i) deal(e, i, false);
    }
    // Scores a run through tile i, if there is one; true if there was.
    bool runThrough(int i, uint32_t& deadline) {
        const int col = i % cols_, row = i / cols_;
        const int16_t kind = grid_[size_t(i)].kind;
        const RunSpan run = runSpan(row, col, rows_, cols_, [&](int r, int c) { return grid_[size_t(index(c, r))].kind == kind; });
        const int r0 = run.up, r1 = run.down, c0 = run.left, c1 = run.right;
        bool any = false;
        // (In game 14: a run of three gains the time for three; four and five their score and time; longer runs nothing
        // more. The down run's test for three looks at the across run's length, so a down run crossing an across run of
        // three gains only that time.)
        const auto scoreRun = [&](int length, int forThree) {
            score_ += perTile_ * (length + 1);
            if (forThree == 2) deadline += uint32_t(std::max<int16_t>(timeFor3_, 0)) * 1000;
            else if (length == 3) score_ += scoreFor4_, deadline += uint32_t(std::max<int16_t>(timeFor4_, 0)) * 1000;
            else if (length == 4) score_ += scoreFor5_, deadline += uint32_t(std::max<int16_t>(timeFor5_, 0)) * 1000;
        };
        if (r1 - r0 >= 2) {
            any = true;
            for (int r = r0; r <= r1; ++r) grid_[size_t(index(col, r))].lit = true;
            scoreRun(r1 - r0, c1 - c0);
        }
        if (c1 - c0 >= 2) {
            any = true;
            for (int c = c0; c <= c1; ++c) grid_[size_t(index(c, row))].lit = true;
            scoreRun(c1 - c0, c1 - c0);
        }
        return any;
    }
    void playing(Engine& e, uint32_t now) {
        if (limitSeconds_ > 0) {
            // (The seconds left and the record's word after them, in the original's own form, read from the package; a
            // package that does not place it shows nothing.)
            const int32_t left = std::max<int32_t>(int32_t(deadlineMs_ - now), 0);
            if (timeForm_.empty()) timeForm_ = e.placedText("matching", "time_left");
            timeText_ = Engine::fillForm(timeForm_, {uint32_t(left / 1000)}, {timeSuffix_});
        }
        // The first tile of a swap is looked at in one step, the second in the next.
        for (int* check : {&checkA_, &checkB_}) {
            if (*check < 0) continue;
            const int i = *check;
            *check = -1;
            if (runThrough(i, deadlineMs_)) {
                picked_ = false;
                matchSound_.play(e);
                untilMs_ = now + kLitMs;
                stage_ = Stage::Lit;
            }
            return;
        }
        // The score is judged only when the clock runs out, and the best score must be beaten outright.
        if (limitSeconds_ > 0 && int32_t(deadlineMs_ - now) < 500) {
            won_ = score_ > goal_;
            timeText_ = won_ ? wonText_ : timeUpText_;
            picked_ = false;
            (won_ ? wonSound_ : timeUpSound_).play(e);
            untilMs_ = now + kEndWordsMs;
            stage_ = Stage::EndWords;
        }
    }
    void addBest() {
        for (size_t i = 0; i < best_.size(); ++i) {
            if (best_[i].score >= score_) continue;
            for (size_t j = best_.size() - 1; j > i; --j) best_[j] = best_[j - 1];
            best_[i] = {playerName_, score_};
            return;
        }
    }
    // Words with their foot at a point, in the record's typeface and color.
    void write(Engine& e, const std::string& text, int32_t x, int32_t footY) {
        if (text.empty() || e.fonts().count() == 0) return;
        const size_t font = font_ < e.fonts().count() ? font_ : 0;
        auto it = written_.find(text);
        if (it == written_.end()) {
            int32_t used = 0;
            const Fonts& fonts = e.fonts();
            auto s = std::make_shared<const Surface>(fonts.render(font, (second_ ? "<c1>" : "") + text, fonts.width(font, text) + 4, fonts.lineHeight(font), 0, 0, used));
            if (written_.size() > 200) written_.clear();
            it = written_.emplace(text, std::move(s)).first;
        }
        // (Above the scene's own panels the words are written into, which are overlays of their own.)
        e.draw({kOverPanelsZ, it->second, it->second->bounds(), x, footY - e.fonts().lineHeight(font) + 1});
    }
    void draw(Engine& e, uint32_t) {
        if (!e.drawing()) return;
        if (showingScores_) {
            if (!scoresPicture_ && !scoresImage_.empty() && e.resources().has(scoresImage_)) scoresPicture_ = e.resources().image(scoresImage_);
            if (scoresPicture_) e.draw({kOverPanelsZ - 1, scoresPicture_, scoresPicture_->bounds(), 0, 0});
            for (size_t i = 0; i < scoreRows_.size(); ++i) {
                write(e, best_[i].name, scoreRows_[i].left, scoreRows_[i].top);
                // (In game 14: the score's low sixteen bits, signed.)
                write(e, std::to_string(int16_t(best_[i].score)), scoreRows_[i].right, scoreRows_[i].bottom);
            }
        } else {
            if (!picture_) picture_ = e.resources().image(image_);
            for (int i = 0; i < rows_ * cols_; ++i) {
                const Cell& c = grid_[size_t(i)];
                const Rect r = place(i);
                const Rect& art = c.lit ? matchedArt_ : tiles_[size_t(std::clamp<int>(c.kind, 0, int(tiles_.size()) - 1))];
                e.draw({kPuzzleZ, picture_, art, r.left, r.top});
            }
            if (!scoreAt_.empty()) {
                write(e, std::to_string(score_), scoreAt_.left, scoreAt_.bottom);
                write(e, std::to_string(goalShown_), goalAt_.left, goalAt_.bottom);
            }
            if (limitSeconds_ > 0) write(e, timeText_, timeAt_.left, timeAt_.bottom);
        }
        if (pressed_ != Pressed::None && e.resources().has(buttonsImage_)) {
            if (!buttonsPicture_) buttonsPicture_ = e.resources().image(buttonsImage_);
            const bool shuffle = pressed_ == Pressed::Shuffle;
            e.draw({kOverPanelsZ, buttonsPicture_, shuffle ? shuffleArt_ : doneArt_, (shuffle ? shuffleAt_ : doneAt_).left, (shuffle ? shuffleAt_ : doneAt_).top});
        }
    }

    std::string image_, buttonsImage_, timeSuffix_, wonText_, timeUpText_, scoresImage_, playerName_;
    std::string timeForm_;  // (the original's form of the time left, read once)
    int16_t rows_ = 1, cols_ = 1, busyFlag_ = kNoFlag, gridX_ = 0, gridY_ = 0, rowGap_ = 0, colGap_ = 0;
    int16_t limitSeconds_ = 0, perTile_ = 0, timeFor3_ = 0, scoreFor4_ = 0, timeFor4_ = 0, scoreFor5_ = 0, timeFor5_ = 0;
    int32_t target_ = 0;
    bool startsAside_ = false, second_ = false;
    uint16_t font_ = 0, exitShape_ = 0, partShape_ = 0;
    Rect doneArt_, doneAt_, shuffleArt_, shuffleAt_, scoreAt_, goalAt_, timeAt_, scoresButton_, matchedArt_, exitSpot_;
    std::vector<Rect> tiles_;
    std::array<Rect, 5> scoreRows_{};
    std::array<Best, 5> best_{};
    SpokenSoundBlock matchSound_, pickSound_, swapSound_, wonSound_, timeUpSound_, goSound_;
    SceneAndFlag solved_;
    SceneChange exit_, done_;

    std::vector<Cell> grid_;
    Stage stage_ = Stage::Playing;
    Pressed pressed_ = Pressed::None;
    End end_ = End::Exit;
    bool picked_ = false, won_ = false, showingScores_ = false, canResume_ = false, buttonPressed_ = false;
    int first_ = -1, checkA_ = -1, checkB_ = -1;
    int32_t score_ = 0, goal_ = 0, goalShown_ = 0;
    uint32_t deadlineMs_ = 0, untilMs_ = 0;
    std::string timeText_;
    std::map<std::string, std::shared_ptr<const Surface>> written_;
    std::shared_ptr<const Surface> picture_, buttonsPicture_, scoresPicture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    std::pair<int, int> swapMaking() const;
#endif
};

// The escape grid: a race over a board of hexes between the player and characters the game moves. In turn each jumps to
// a neighboring solid hex; landing on a hex that can move slides the whole line of movable hexes through it one step
// the way of the jump, the front one coming round to the back, carrying whoever stands on them. The first to reach one
// of their own goal hexes wins (a character the game moves beats the player to it on the same turn). The game's
// characters look two jumps ahead for what brings them nearest a goal, and otherwise jump by chance. Hexes sink and
// rise as they slide; a jump plays a film. Which hex is under the pointer is told by a mask picture of one hex, whose
// colors name the neighbors overlapping its corners. (Layout and behavior of game 15, its EscapeGridPuzzle, the record
// lengths agreeing for the game's records.)
//
// Game 16's (as in the original): the board may be square (the byte after the steps is
// not 1), each square having eight neighbors; some of the board's squares are turned to others by chance when it is
// laid (a list after the hexes' delay: a value, what it may become, and in what share); each square's value is then
// one of the tile kinds whose number matches it but for bits 4 to 8, picked by chance; each character has a sound,
// heard as it jumps; and landing does not slide a line but works the game's ice floes (see `floes`).
class EscapeGridPuzzle : public Puzzle {
public:
    explicit EscapeGridPuzzle(bool iceFloes = false) : iceFloes_(iceFloes) {}
    void read(In& in) override {
        busyShape_ = in.u16();
        overShape_ = in.u16();
        maskImage_ = in.name();
        sinkTime_ = in.s32();
        riseTime_ = in.s32();
        tileKinds_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (TileKind& t : tileKinds_) {
            t.id = in.s32();
            t.sink = readAnimation(in);
            t.sinkSound.read(in);
            t.rise = readAnimation(in);
            t.riseSound.read(in);
            t.image = in.name();
            t.art = in.rect();
        }
        origin_ = in.rect();
        rowStep_ = in.rect();
        columnStep_ = in.rect();
        square_ = iceFloes_ && in.u8() != 1;
        if (!iceFloes_) in.skip(1);
        columns_ = std::max<int32_t>(in.s32(), 0);
        rows_ = std::max<int32_t>(in.s32(), 0);
        uint32_t bits = in.u32();
        float seconds = 0;
        std::memcpy(&seconds, &bits, 4);
        // (Game 15: the hex delay is the seconds in 20 ms ticks, cut toward zero.)
        hexDelay_ = seconds > 0 && seconds < 60 ? int32_t(seconds * (1000.0f / kTickMs) + (iceFloes_ ? 0.5f : 0.0f)) : 0;
        if (iceFloes_) {
            changes_.resize(in.u16());
            for (Change& c : changes_) {
                c.value = in.s32();
                c.into = in.s32();
                uint32_t share = in.u32();
                std::memcpy(&c.percent, &share, 4);
            }
        }
        grid_.resize(size_t(columns_) * size_t(rows_));
        for (int32_t& id : grid_) id = in.s32();
        laid_ = grid_;
        const int16_t films = in.s16();  // eight jumps for each character
        characters_.resize(size_t(std::max<int16_t>(films, 0) / kCompass));
        for (Character& c : characters_) {
            c.image = in.name();
            c.art = in.rect();
            c.offsetX = in.s32();
            c.offsetY = in.s32();
            c.onTiles.resize(size_t(std::max<int16_t>(in.s16(), 0) / kRideKinds));
            for (OnTile& o : c.onTiles) {
                o.tile = in.s32();
                for (Animation& a : o.anims) a = readAnimation(in);
            }
            if (iceFloes_) c.jumpSound.read(in);
            for (size_t j = 0; j < kCompass; ++j) {
                c.jumps[j] = in.name();
                c.jumpX[j] = in.s32();
                c.jumpY[j] = in.s32();
            }
        }
        racers_.resize(in.u16());
        for (Racer& r : racers_) {
            r.character = in.s32();
            r.start = {in.s32(), 0};
            r.start.y = in.s32();
            r.goals.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Cell& g : r.goals) {
                g.x = in.s32();
                g.y = in.s32();
            }
            r.player = in.u8() == 1;
        }
        readSceneFrameFlag(in, solved_);
        solveSound_.read(in);
        readSceneFrameFlag(in, failed_);
        failSound_.read(in);
        readFirstWayOut(in, way_);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    // (Its pointers are numbers of its record's: see Record::partShapeFromData.)
    bool partShapeFromData() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || outcome_ >= 0) return -1;
        if (!playerToMove()) return busyShape_;
        Cell c;
        return hovered(x, y, c) ? int32_t(overShape_) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        (void)e;
        if (state != State::Run || outcome_ >= 0 || leaving_) return false;
        Cell c;
        if (playerToMove() && hovered(x, y, c)) {
            clicked_ = c;
            return true;
        }
        if (way_.area.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        // (Game 16: nothing else is clicked while the others move. Game 15: the click is not taken then.)
        return playerToMove() || !iceFloes_ ? false : true;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            begin(e);
            state = State::Run;
        }
        if (state == State::Run && outcome_ >= 0) {
            const SpokenSoundBlock& sound = outcome_ == 0 ? solveSound_ : failSound_;
            if (!sound.playing(e)) state = State::Trigger;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                flagThenScene(e, way_);
            } else {
                const SceneAndFlag& end = outcome_ == 0 ? solved_ : failed_;
                flagThenScene(e, end);
            }
            finish();
            return;
        }
        if (state == State::Run && outcome_ < 0) {
            const int32_t ticks = ticks_.take(e);  // (see StepTicks)
            if (ticks > 0) turnOn(e, ticks);
        }
        draw(e);
    }

private:
    static constexpr uint32_t kTickMs = 20;
    static constexpr size_t kCompass = 8, kRideKinds = 3;
    // The bits of a hex's id.
    static constexpr int32_t kSolid = 0x001, kMoves = 0x010, kMissing = 0x100;
    // Game 16's (as in the original): a square floats (bit 1), is open water (bit 2), is ice (bits 0 and 1), may be
    // turned when the board is laid (bit 3); bits 4 to 8 tell tiles of the same kind apart by their look.
    static constexpr int32_t kFloats = 0x002, kWater = 0x004, kFixedBit = 0x008, kLookBits = 0x1F0;
    static constexpr int32_t kWaterBits = 0x006, kIceBits = 0x003;
    enum Direction { kNorth, kNorthEast, kSouthEast, kSouth, kSouthWest, kNorthWest, kDirections };
    // The jump film of each hex direction, among eight clockwise from north (a hex has no east or west).
    static constexpr std::array<size_t, kDirections> kCompassOf = {0, 1, 3, 4, 5, 7};
    enum Ride { kRise, kSinkCarried, kSink };
    struct Cell {
        int32_t x = -1, y = -1;
        bool operator==(const Cell& o) const { return x == o.x && y == o.y; }
        bool operator!=(const Cell& o) const { return !(*this == o); }
    };
    struct Animation {
        std::string image;
        std::vector<Rect> frames;
    };
    struct TileKind {
        int32_t id = 0;
        Animation sink, rise;
        SpokenSoundBlock sinkSound, riseSound;
        std::string image;
        Rect art;
    };
    struct OnTile {
        int32_t tile = 0;
        std::array<Animation, kRideKinds> anims;
    };
    struct Character {
        std::string image;
        Rect art;
        int32_t offsetX = 0, offsetY = 0;
        std::vector<OnTile> onTiles;
        std::array<std::string, kCompass> jumps;
        std::array<int32_t, kCompass> jumpX{}, jumpY{};
        SpokenSoundBlock jumpSound;  // (game 16)
    };
    struct Racer {
        int32_t character = 0;
        Cell start;
        std::vector<Cell> goals;
        bool player = false;
    };
    enum class TileShow { Stay, Blank, Sink, Rise };
    struct TileStep {
        TileShow show = TileShow::Stay;
        int32_t tile = 0, total = 0, left = 0;
    };
    enum class RacerShow { Stay, Jump, Sink, SinkCarried, Rise };
    struct RacerStep {
        RacerShow show = RacerShow::Stay;
        Cell from, to;
        int32_t tile = 0, total = 0, left = 0;
        size_t compass = 0;
    };
    using Grid = std::vector<int32_t>;

    static Animation readAnimation(In& in) {
        Animation a;
        a.image = in.name();
        a.frames.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : a.frames) r = in.rect();
        return a;
    }
    // The directions a racer may jump: the six of a hex, or on a square board (game 16) the eight of the compass,
    // clockwise from north.
    int directions() const { return square_ ? int(kCompass) : int(kDirections); }
    size_t compassOf(int dir) const { return square_ ? size_t(dir) : kCompassOf[size_t(dir)]; }
    // Odd columns hang half a hex lower than even ones.
    Cell step(const Cell& c, int dir) const {
        if (square_) {
            static constexpr std::array<int32_t, kCompass> dx = {0, 1, 1, 1, 0, -1, -1, -1}, dy = {-1, -1, 0, 1, 1, 1, 0, -1};
            return {c.x + dx[size_t(dir) % kCompass], c.y + dy[size_t(dir) % kCompass]};
        }
        const bool odd = (c.x & 1) != 0;
        switch (dir) {
            case kNorth: return {c.x, c.y - 1};
            case kNorthEast: return {c.x + 1, odd ? c.y : c.y - 1};
            case kSouthEast: return {c.x + 1, odd ? c.y + 1 : c.y};
            case kSouth: return {c.x, c.y + 1};
            case kSouthWest: return {c.x - 1, odd ? c.y + 1 : c.y};
            default: return {c.x - 1, odd ? c.y : c.y - 1};
        }
    }
    bool directionTo(const Cell& from, const Cell& to, int& dir) const {
        for (int d = 0; d < directions(); ++d) {
            if (step(from, d) == to) {
                dir = d;
                return true;
            }
        }
        return false;
    }
    // Films and frame lists run at fifteen frames a second, in whole ticks. (In games 15 and 16: the length is the
    // frames times 3.333... cut toward zero, which is frames x 10 / 3 in whole numbers.)
    static int32_t ticksFor(size_t frames) { return int32_t(frames * 10) / 3; }
    static size_t frameAt(size_t frames, int32_t elapsed) {
        const int32_t length = ticksFor(frames);
        return length <= 0 ? 0 : std::min(frames - 1, size_t(int64_t(frames) * elapsed / length));
    }
    bool valid(const Cell& c) const { return c.x >= 0 && c.y >= 0 && c.x < columns_ && c.y < rows_; }
    size_t at(const Cell& c) const { return size_t(c.y) * size_t(columns_) + size_t(c.x); }
    Rect cellRect(const Cell& c) const {
        const int32_t stepX = columnStep_.left - origin_.left, stepY = rowStep_.top - origin_.top;
        const int32_t stagger = columnStep_.top - origin_.top;
        const int32_t left = origin_.left + c.x * stepX, top = origin_.top + c.y * stepY + ((c.x & 1) ? stagger : 0);
        return {left, top, left + origin_.width(), top + origin_.height()};
    }
    const TileKind* tileKind(int32_t id) const {
        for (const TileKind& t : tileKinds_) {
            if (t.id == id) return &t;
        }
        return nullptr;
    }
    const OnTile* onTile(size_t racer, int32_t tile, size_t& index) const {
        const int32_t c = racers_[racer].character;
        if (c < 0 || size_t(c) >= characters_.size()) return nullptr;
        const std::vector<OnTile>& list = characters_[size_t(c)].onTiles;
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i].tile == tile) {
                index = i;
                return &list[i];
            }
        }
        return nullptr;
    }
    int32_t racerAt(const Cell& c) const {
        for (size_t i = 0; i < cells_.size(); ++i) {
            if (cells_[i] == c) return int32_t(i);
        }
        return -1;
    }
    bool canLand(const Grid& grid, const std::vector<Cell>& cells, const Cell& c) const {
        if (!valid(c)) return false;
        const int32_t id = grid[at(c)];
        // (Game 16, as in the original: a square with a tile kind, solid and not open water.)
        if (iceFloes_ ? (!tileKind(id) || !(id & kSolid) || (id & kWater)) : (!(id & kSolid) || (id & kMissing))) return false;
        return std::find(cells.begin(), cells.end(), c) == cells.end();
    }
    // The movable hexes ahead of the one landed on, then those behind it farthest first, closing back on it. Nothing
    // slides (the line is empty) when no movable hex lies ahead.
    std::vector<Cell> lineOf(const Grid& grid, const Cell& from, const Cell& to) const {
        std::vector<Cell> line;
        int dir = kNorth;
        if (!valid(to) || !(grid[at(to)] & kMoves) || !directionTo(from, to, dir)) return line;
        for (Cell p = to; valid(p) && (grid[at(p)] & kMoves); p = step(p, dir)) line.push_back(p);
        if (line.size() == 1) return {};
        const int back = (dir + directions() / 2) % directions();
        std::vector<Cell> behind;
        for (Cell p = to; valid(p) && (grid[at(p)] & kMoves); p = step(p, back)) behind.push_back(p);
        for (size_t i = behind.size(); i-- > 0;) line.push_back(behind[i]);
        return line;
    }
    // Each hex takes the place of the one ahead of it, the front one coming round to the back; whoever stands on the
    // line rides along.
    void turnLine(Grid& grid, std::vector<Cell>& cells, const std::vector<Cell>& line) const {
        int32_t carried = grid[at(line[0])];
        for (size_t i = 1; i < line.size(); ++i) std::swap(grid[at(line[i])], carried);
        rideLine(cells, line);
    }
    void rideLine(std::vector<Cell>& cells, const std::vector<Cell>& line) const {
        for (Cell& c : cells) {
            for (size_t i = 0; i + 1 < line.size(); ++i) {
                if (c == line[i]) {
                    c = line[i + 1];
                    break;
                }
            }
        }
    }
    // Game 16's ice floes (as in the original). Landing on a square that floats (bit 1: ice and open water alike)
    // from one that floats, the line of floating squares through both is followed to the board's edges: ahead from
    // the one landed on, and back from the one left. The square just ahead of the one landed on sinks, or if it is at
    // the edge, the farthest behind; and taking the line as a ring (the one landed on, those behind it going back,
    // then those ahead coming back), the fourth square along it rises if it is open water. Open water does not sink.
    void floes(const Grid& grid, const Cell& from, const Cell& to, Cell& sinks, Cell& rises) const {
        sinks = rises = Cell{};
        int dir = 0;
        if (!valid(to) || !(grid[at(to)] & kFloats) || !directionTo(from, to, dir)) return;
        const int back = (dir + directions() / 2) % directions();
        std::vector<Cell> ahead, behind, ring;
        for (Cell p = to; valid(p) && (grid[at(p)] & kFloats); p = step(p, dir)) ahead.push_back(p);
        for (Cell p = from; valid(p) && (grid[at(p)] & kFloats); p = step(p, back)) behind.push_back(p);
        if (ahead.size() > 1) {
            sinks = ahead[1];
            ring.push_back(ahead[0]);
            ring.insert(ring.end(), behind.begin(), behind.end());
            for (size_t i = ahead.size(); i-- > 1;) ring.push_back(ahead[i]);
        } else if (!behind.empty()) {
            sinks = behind.back();
            ring.push_back(ahead[0]);
            ring.insert(ring.end(), behind.begin(), behind.end());
        }
        if (valid(sinks) && (grid[at(sinks)] & kWaterBits) == kWaterBits) sinks = Cell{};
        if (!ring.empty()) {
            const Cell c = ring[4 % ring.size()];
            if ((grid[at(c)] & kIceBits) != kIceBits) rises = c;
        }
        if (sinks == to || sinks == rises) sinks = Cell{};
    }
    // A tile kind for a value: one of those whose number matches it but for bits 4 to 8 (picked by chance, as each
    // matching kind differs only in its look), or none.
    int32_t kindFor(Engine& e, int32_t value) const {
        std::vector<int32_t> ids;
        for (const TileKind& t : tileKinds_) {
            if ((t.id & ~kLookBits) == value) ids.push_back(t.id);
        }
        return ids.empty() ? 0 : ids[krol::UniformInt<size_t>(0, ids.size() - 1)(e.random())];
    }
    int32_t anyKindFor(int32_t value) const {
        for (const TileKind& t : tileKinds_) {
            if ((t.id & ~kLookBits) == value) return t.id;
        }
        return 0;
    }
    // The look-ahead's form of a landing: game 16's floes at once, or the line slid.
    void react(Grid& grid, std::vector<Cell>& cells, const Cell& from, const Cell& to) const {
        if (iceFloes_) {
            Cell sinks, rises;
            floes(grid, from, to, sinks, rises);
            if (valid(rises)) grid[at(rises)] = anyKindFor(kIceBits);
            if (valid(sinks)) grid[at(sinks)] = anyKindFor(kWaterBits);
            return;
        }
        const std::vector<Cell> line = lineOf(grid, from, to);
        if (!line.empty()) turnLine(grid, cells, line);
    }
    // Game 16's landing as shown: the rising square takes a new ice tile at once, rising over the record's time; the
    // sinking one sinks, then is open water.
    void floesShown(Engine& e, const Cell& from, const Cell& to) {
        Cell sinks, rises;
        floes(grid_, from, to, sinks, rises);
        if (valid(rises)) {
            grid_[at(rises)] = kindFor(e, kIceBits);
            queueTile(rises, TileShow::Rise, grid_[at(rises)], tileRiseTime(grid_[at(rises)]));
        }
        if (valid(sinks)) {
            queueTile(sinks, TileShow::Sink, grid_[at(sinks)], tileSinkTime(grid_[at(sinks)]));
            grid_[at(sinks)] = kindFor(e, kWaterBits);
        }
    }
    // (Game 16: a tile of the board sinks over the record's first time and rises over its second, in ticks of 20 ms,
    // whatever its film's length; its frames are spread evenly over that time.)
    int32_t tileSinkTime(int32_t id) const {
        if (iceFloes_) return sinkTime_;
        const TileKind* t = tileKind(id);
        return t && !t->sink.frames.empty() ? ticksFor(t->sink.frames.size()) : sinkTime_;
    }
    int32_t tileRiseTime(int32_t id) const {
        if (iceFloes_) return riseTime_;
        const TileKind* t = tileKind(id);
        return t && !t->rise.frames.empty() ? ticksFor(t->rise.frames.size()) : riseTime_;
    }
    int32_t racerSinkTime(size_t racer, int32_t tile) const {
        size_t i = 0;
        const OnTile* o = onTile(racer, tile, i);
        return o && !o->anims[kSink].frames.empty() ? ticksFor(o->anims[kSink].frames.size()) : sinkTime_;
    }
    int32_t racerRiseTime(size_t racer, int32_t tile) const {
        size_t i = 0;
        const OnTile* o = onTile(racer, tile, i);
        // (Game 15: a character with no entry for the tile it is on rises over the record's first time, the same as it
        // sinks.)
        if (!o) return sinkTime_;
        return o->anims[kRise].frames.empty() ? riseTime_ : ticksFor(o->anims[kRise].frames.size());
    }
    void queueTile(const Cell& c, TileShow show, int32_t tile, int32_t time) { tileSteps_[at(c)].push_back({show, tile, time, time}); }
    void queueRacer(size_t racer, RacerShow show, const Cell& c, int32_t tile, int32_t time) {
        RacerStep s;
        s.show = show;
        s.from = s.to = c;
        s.tile = tile;
        s.total = s.left = time;
        racerSteps_[racer].push_back(s);
    }
    int32_t tileQueued(const Cell& c) const {
        int32_t t = 0;
        for (const TileStep& s : tileSteps_[at(c)]) t += s.left;
        return t;
    }
    int32_t racerQueued(size_t racer) const {
        int32_t t = 0;
        for (const RacerStep& s : racerSteps_[racer]) t += s.left;
        return t;
    }
    bool racersMoving() const {
        return std::any_of(racerSteps_.begin(), racerSteps_.end(), [](const std::vector<RacerStep>& q) { return !q.empty(); });
    }
    // Slides the line on the board as it is shown: the hexes sink one after another along it, and each rises holding
    // the hex that was behind it once that one has sunk; whoever stands on one sinks and rises with it.
    void slide(const Cell& from, const Cell& to) {
        const std::vector<Cell> line = lineOf(grid_, from, to);
        if (line.empty()) return;
        const size_t n = line.size();
        for (size_t i = 0; i + 1 < n; ++i) {
            const Cell& c = line[i];
            const int32_t id = grid_[at(c)];
            const int32_t delay = hexDelay_ * int32_t(i);
            if (i > 0) queueTile(c, TileShow::Stay, id, delay);
            const int32_t racer = racerAt(c);
            if (racer >= 0) {
                if (delay > 0) queueRacer(size_t(racer), RacerShow::Stay, c, 0, delay);
                const int32_t time = racerSinkTime(size_t(racer), id);
                queueRacer(size_t(racer), i > 0 ? RacerShow::SinkCarried : RacerShow::Sink, c, id, time);
                queueTile(c, TileShow::Blank, 0, time);
            } else {
                queueTile(c, TileShow::Sink, id, tileSinkTime(id));
            }
        }
        std::vector<int32_t> queued(n, 0);
        for (size_t i = 1; i < n; ++i) queued[i] = tileQueued(line[i]);
        turnLine(grid_, cells_, line);
        for (size_t i = 1; i < n; ++i) {
            const Cell& c = line[i];
            const int32_t id = grid_[at(c)];
            const int32_t delay = std::max<int32_t>(0, hexDelay_ - queued[i] + queued[i - 1]);
            const int32_t racer = racerAt(c);
            if (racer >= 0) {
                if (delay > 0) queueRacer(size_t(racer), RacerShow::Stay, c, 0, delay);
                queueRacer(size_t(racer), RacerShow::Rise, c, id, racerRiseTime(size_t(racer), id));
                queueTile(c, TileShow::Blank, 0, std::max<int32_t>(0, racerQueued(size_t(racer)) - tileQueued(c) - 1));
            } else {
                if (delay > 0) queueTile(c, TileShow::Blank, 0, delay);
                queueTile(c, TileShow::Rise, id, tileRiseTime(id));
            }
        }
    }
    // Only the step at the front of each queue goes on. A finished jump is kept, so that its line slides once all
    // have come to rest.
    void advanceRacers(Engine& e, int32_t ticks) {
        for (std::vector<RacerStep>& q : racerSteps_) {
            if (q.empty()) continue;
            RacerStep& s = q.front();
            if (s.left == s.total && s.show != RacerShow::Stay && s.show != RacerShow::Jump) {
                if (const TileKind* t = tileKind(s.tile)) (s.show == RacerShow::Rise ? t->riseSound : t->sinkSound).play(e);
            }
            s.left = std::max<int32_t>(0, s.left - ticks);
            if (s.left == 0) {
                if (s.from != s.to) landed_.push_back(s);
                q.erase(q.begin());
            }
        }
    }
    // Whether any hex was still moving.
    bool advanceTiles(Engine& e, int32_t ticks) {
        bool moving = false;
        for (std::vector<TileStep>& q : tileSteps_) {
            if (q.empty()) continue;
            moving = true;
            TileStep& s = q.front();
            if (s.left == s.total && (s.show == TileShow::Sink || s.show == TileShow::Rise)) {
                if (const TileKind* t = tileKind(s.tile)) (s.show == TileShow::Rise ? t->riseSound : t->sinkSound).play(e);
            }
            s.left = std::max<int32_t>(0, s.left - ticks);
            if (s.left == 0) q.erase(q.begin());
        }
        return moving;
    }
    bool hasMove(size_t racer) const {
        for (int d = 0; d < directions(); ++d) {
            if (canLand(grid_, cells_, step(cells_[racer], d))) return true;
        }
        return false;
    }
    // Looking up to `depth` jumps ahead, the first jump of the line that comes nearest a goal (counted in columns
    // plus rows); a tie goes to the shorter line.
    void search(size_t racer, int depth, int most, Grid& grid, std::vector<Cell>& cells, std::vector<Cell>& path,
                int32_t& best, std::vector<Cell>& bestPath) const {
        const Cell here = cells[racer];
        for (const Cell& g : racers_[racer].goals) {
            const int32_t d = std::abs(g.y - here.y) + std::abs(g.x - here.x);
            if ((d < best && !path.empty()) || (d == best && path.size() < bestPath.size())) {
                best = d;
                bestPath = path;
            }
        }
        if (depth == most || best == 0) return;
        // (Game 15: every landing and every line in the look-ahead is tested on the live board, never on a slid copy;
        // only the racers' places follow the simulated slide.)
        const Grid& board = iceFloes_ ? grid : grid_;
        for (int dir = 0; dir < directions(); ++dir) {
            const Cell next = step(here, dir);
            if (!canLand(board, cells, next)) continue;
            Grid nextGrid = grid;
            std::vector<Cell> nextCells = cells;
            nextCells[racer] = next;
            if (iceFloes_) {
                react(nextGrid, nextCells, here, next);
            } else if (const std::vector<Cell> line = lineOf(grid_, here, next); !line.empty()) {
                rideLine(nextCells, line);
            }
            path.push_back(next);
            search(racer, depth + 1, most, nextGrid, nextCells, path, best, bestPath);
            path.pop_back();
        }
    }
    Cell opponentJump(Engine& e, size_t racer) {
        Grid grid = grid_;
        std::vector<Cell> cells = cells_, path, bestPath;
        int32_t best = INT32_MAX;
        search(racer, 0, 2, grid, cells, path, best, bestPath);
        Cell target;
        if (!bestPath.empty() && bestPath[0] != previousTargets_[racer]) {
            target = bestPath[0];
        } else {
            std::vector<Cell> choices;
            for (int d = 0; d < directions(); ++d) choices.push_back(step(cells_[racer], d));
            while (!choices.empty()) {
                const size_t i = krol::UniformInt<size_t>(0, choices.size() - 1)(e.random());
                if (choices[i] == previousTargets_[racer] && choices.size() > 1) continue;
                if (canLand(grid_, cells_, choices[i])) {
                    target = choices[i];
                    break;
                }
                choices.erase(choices.begin() + std::ptrdiff_t(i));
            }
        }
        previousTargets_[racer] = lastTargets_[racer];
        lastTargets_[racer] = target;
        return target;
    }
    // A target off the board: nowhere to go, and the turn is sat out.
    void jump(const Cell& target) {
        int dir = kNorth;
        const Cell from = cells_[turn_];
        if (!valid(target) || !directionTo(from, target, dir)) return;
        RacerStep s;
        s.show = RacerShow::Jump;
        s.from = from;
        s.to = target;
        s.compass = compassOf(dir);
        const Video* film = jumpFilm(turn_, s.compass);
        if (iceFloes_ && engine_) {
            const int32_t c = racers_[turn_].character;
            if (c >= 0 && size_t(c) < characters_.size()) characters_[size_t(c)].jumpSound.play(*engine_);
        }
        s.total = s.left = ticksFor(film ? film->frameCount() : 0);
        racerSteps_[turn_].push_back(s);
        cells_[turn_] = target;
    }
    // One step of the turns: the one to move jumps; once all are at rest the line it landed on slides; once the hexes
    // have settled the turn passes on.
    void turnOn(Engine& e, int32_t ticks) {
        advanceRacers(e, ticks);
        const bool moving = racersMoving();
        if (jumped_) {
            if (moving) return;
            if (const int32_t o = outcome(); o >= 0) return end(e, o);
            jumped_ = false;
            sliding_ = true;
            for (const RacerStep& s : landed_) {
                if (iceFloes_) floesShown(e, s.from, s.to);
                else slide(s.from, s.to);
            }
            landed_.clear();
            return;
        }
        if (sliding_) {
            sliding_ = advanceTiles(e, ticks);
            if (!sliding_) {
                turn_ = (turn_ + 1) % racers_.size();
                if (const int32_t o = outcome(); o >= 0) end(e, o);
            }
            return;
        }
        if (moving || racers_.empty()) return;
        if (!racers_[turn_].player) {
            jump(opponentJump(e, turn_));
        } else if (valid(clicked_)) {
            jump(clicked_);
            clicked_ = {};
        } else if (!hasMove(turn_)) {
            jump({});
        } else {
            return;
        }
        jumped_ = true;
    }
    // One of the others reaching a goal beats the player reaching one on the same turn.
    int32_t outcome() const {
        bool player = false, other = false;
        for (size_t i = 0; i < racers_.size(); ++i) {
            if (std::find(racers_[i].goals.begin(), racers_[i].goals.end(), cells_[i]) == racers_[i].goals.end()) continue;
            (racers_[i].player ? player : other) = true;
        }
        return other ? 1 : player ? 0 : -1;
    }
    void end(Engine& e, int32_t o) {
        outcome_ = o;
        (o == 0 ? solveSound_ : failSound_).play(e);
        e.log(o == 0 ? "escape grid: the player got there first" : "escape grid: another got there first");
    }
    bool playerToMove() const {
        return !racers_.empty() && racers_[turn_].player && !jumped_ && !sliding_ && !racersMoving();
    }
    // The mask's color at a point of a hex's box (key green comes through as see-through).
    enum class Mask { None, Hex, NorthEast, SouthEast, SouthWest, NorthWest };
    Mask maskAt(const Cell& c, int32_t x, int32_t y) const {
        if (!mask_) return Mask::None;
        const Rect r = cellRect(c);
        const int32_t mx = x - r.left, my = y - r.top;
        if (mx < 0 || my < 0 || mx >= mask_->width || my >= mask_->height) return Mask::None;
        const uint32_t p = mask_->pixels[size_t(my) * size_t(mask_->width) + size_t(mx)];
        if ((p >> 24) == 0) return Mask::SouthWest;  // green
        const int32_t red = int32_t(p & 0xFF), green = int32_t((p >> 8) & 0xFF), blue = int32_t((p >> 16) & 0xFF);
        const auto near = [&](int32_t rr, int32_t gg, int32_t bb) {
            return std::abs(red - rr) < kMaskTolerance && std::abs(green - gg) < kMaskTolerance && std::abs(blue - bb) < kMaskTolerance;
        };
        if (near(255, 255, 255)) return Mask::Hex;
        if (near(255, 0, 0)) return Mask::NorthEast;
        if (near(0, 0, 0)) return Mask::SouthEast;
        if (near(0, 255, 0)) return Mask::SouthWest;
        if (near(0, 0, 255)) return Mask::NorthWest;
        return Mask::None;
    }
    // The hex under a point, if the player can jump onto it: placed by the boxes first, then the mask tells whether
    // the point is on that hex or on one of the four neighbors overlapping its corners.
    // The neighbor overlapping a corner of a hex's box, which the mask names (on a square board, the diagonal one).
    Cell cornerStep(const Cell& c, Mask m) const {
        if (square_) {
            return m == Mask::NorthEast ? step(c, 1) : m == Mask::SouthEast ? step(c, 3) : m == Mask::SouthWest ? step(c, 5) : step(c, 7);
        }
        return m == Mask::NorthEast ? step(c, kNorthEast) : m == Mask::SouthEast ? step(c, kSouthEast) : m == Mask::SouthWest ? step(c, kSouthWest) : step(c, kNorthWest);
    }
    bool hovered(int32_t x, int32_t y, Cell& out) const {
        if (racers_.empty()) return false;
        const int32_t stepX = columnStep_.left - origin_.left, stepY = rowStep_.top - origin_.top;
        const int32_t stagger = columnStep_.top - origin_.top;
        if (stepX <= 0 || stepY <= 0) return false;
        int32_t dx = x - origin_.left;
        if (dx < 0) dx -= stepX;
        const int32_t column = dx / stepX;
        int32_t dy = y - origin_.top - ((column & 1) ? stagger : 0);
        if (dy < 0) dy -= stepY;
        Cell c{column, dy / stepY};
        // (Game 15: the mask is read for the box under the point even when that box is off the board; only a white
        // point and a corner's neighbor must be on it.)
        const Mask m = valid(c) || !iceFloes_ ? maskAt(c, x, y) : Mask::None;
        if (m == Mask::Hex && !valid(c)) return false;
        if (m != Mask::Hex) {
            if (m == Mask::None) return false;
            c = cornerStep(c, m);
            if (!valid(c) || maskAt(c, x, y) != Mask::Hex) return false;
        }
        int dir = 0;
        if (!directionTo(cells_[turn_], c, dir) || !canLand(grid_, cells_, c)) return false;
        out = c;
        return true;
    }
    const Video* jumpFilm(size_t racer, size_t compass) const {
        const size_t i = size_t(racers_[racer].character) * kCompass + compass;
        return i < jumpFilms_.size() ? jumpFilms_[i].get() : nullptr;
    }
    std::shared_ptr<const Surface> picture(const std::string& name) {
        if (name.empty()) return nullptr;
        auto& p = pictures_[name];
        if (!p && engine_ && engine_->resources().has(name)) p = engine_->resources().image(name);
        return p;
    }
    void begin(Engine& e) {
        if (!mask_ && !maskImage_.empty() && e.resources().has(maskImage_)) mask_ = e.resources().image(maskImage_);
        jumpFilms_.clear();
        for (const Character& c : characters_) {
            for (const std::string& name : c.jumps) {
                std::unique_ptr<Video> film;
                if (!name.empty()) {
                    try {
                        film = e.resources().video(name);
                    } catch (const Error& ex) {
                        e.log("escape grid: film " + name + " could not be opened: " + ex.what());
                    }
                }
                jumpFilms_.push_back(std::move(film));
            }
        }
        if (iceFloes_) layBoard(e);
        cells_.clear();
        for (const Racer& r : racers_) cells_.push_back(r.start);
        lastTargets_.assign(racers_.size(), Cell{});
        previousTargets_.assign(racers_.size(), Cell{});
        tileSteps_.assign(grid_.size(), {});
        racerSteps_.assign(racers_.size(), {});
        landed_.clear();
        turn_ = 0;
        jumped_ = sliding_ = leaving_ = false;
        clicked_ = {};
        outcome_ = -1;
        ticks_.restart();
        e.setHeldItem(-1);
    }
    // Game 16 (as in the original): of the squares holding each listed value, the listed share (truncated) is picked
    // by chance, in the board's order, to become the listed value; the others lose bit 3. Then every square takes
    // a tile kind for its value.
    void layBoard(Engine& e) {
        grid_ = laid_;
        for (const Change& c : changes_) {
            std::vector<size_t> holding;
            for (size_t i = 0; i < grid_.size(); ++i) {
                if (grid_[i] == c.value) holding.push_back(i);
            }
            int32_t left = int32_t(double(c.percent) * 0.01 * double(holding.size()));
            for (size_t k = 0; k < holding.size(); ++k) {
                const size_t remaining = holding.size() - k;
                if (int32_t(krol::UniformInt<size_t>(0, remaining - 1)(e.random())) < left) {
                    grid_[holding[k]] = c.into;
                    --left;
                } else {
                    grid_[holding[k]] &= ~kFixedBit;
                }
            }
        }
        for (int32_t& v : grid_) v = kindFor(e, v);
    }
    void drawFrames(Engine& e, int32_t z, const Animation& a, int32_t elapsed, int32_t x, int32_t y, int32_t over = -1) {
        if (a.frames.empty()) return;
        // (over: the frames spread evenly over that many ticks, not at fifteen a second.)
        const size_t frame = over > 0 ? std::min(a.frames.size() - 1, size_t(int64_t(a.frames.size()) * std::max(elapsed, 0) / over))
                                      : frameAt(a.frames.size(), elapsed);
        if (auto p = picture(a.image)) e.draw({z, p, a.frames[frame], x, y});
    }
    void drawRacer(Engine& e, size_t racer) {
        const int32_t id = racers_[racer].character;
        if (id < 0 || size_t(id) >= characters_.size()) return;
        const Character& c = characters_[size_t(id)];
        const std::vector<RacerStep>& q = racerSteps_[racer];
        const int32_t z = kPuzzleZ + 1;
        if (!q.empty() && q.front().show == RacerShow::Jump) {
            const RacerStep& s = q.front();
            const size_t filmIndex = size_t(racers_[racer].character) * kCompass + s.compass;
            Video* film = filmIndex < jumpFilms_.size() ? jumpFilms_[filmIndex].get() : nullptr;
            if (!film || film->frameCount() == 0) return;
            const uint32_t frame = uint32_t(frameAt(film->frameCount(), s.total - s.left));
            JumpPicture& shown = jumpShown_[racer];
            if (shown.film != film || shown.frame != frame) {
                try {
                    shown.picture = std::make_shared<const Surface>(toSurface(film->frame(frame), true));
                } catch (const Error&) {
                    return;
                }
                shown.film = film;
                shown.frame = frame;
            }
            const Rect from = cellRect(s.from);
            e.draw({z, shown.picture, shown.picture->bounds(), from.left + c.jumpX[s.compass], from.top + c.jumpY[s.compass]});
            return;
        }
        const Rect cell = cellRect(q.empty() ? cells_[racer] : q.front().from);
        const int32_t x = cell.left + c.offsetX, y = cell.top + c.offsetY;
        if (q.empty() || q.front().show == RacerShow::Stay) {
            if (auto p = picture(c.image)) e.draw({z, p, c.art, x, y});
            return;
        }
        const RacerStep& s = q.front();
        size_t index = 0;
        const OnTile* o = onTile(racer, s.tile, index);
        if (!o) return;
        const Ride which = s.show == RacerShow::Rise ? kRise : s.show == RacerShow::SinkCarried ? kSinkCarried : kSink;
        drawFrames(e, z, o->anims[size_t(which)], s.total - s.left, x, y);
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        for (int32_t row = 0; row < rows_; ++row) {
            for (int32_t column = 0; column < columns_; ++column) {
                const Cell c{column, row};
                const std::vector<TileStep>& q = tileSteps_[at(c)];
                const int32_t id = q.empty() ? grid_[at(c)] : q.front().tile;
                const TileKind* t = tileKind(id);
                if (!t) continue;
                const Rect r = cellRect(c);
                const TileShow show = q.empty() ? TileShow::Stay : q.front().show;
                if (show == TileShow::Stay) {
                    if (auto p = picture(t->image); p && !t->art.empty()) e.draw({kPuzzleZ, p, t->art, r.left, r.top});
                } else if (show == TileShow::Sink || show == TileShow::Rise) {
                    drawFrames(e, kPuzzleZ, show == TileShow::Sink ? t->sink : t->rise, q.front().total - q.front().left, r.left, r.top,
                               iceFloes_ ? q.front().total : -1);
                }
            }
        }
        jumpShown_.resize(racers_.size());
        for (size_t i = 0; i < racers_.size(); ++i) drawRacer(e, i);
    }

    static constexpr int32_t kMaskTolerance = 8;
    struct JumpPicture {
        const Video* film = nullptr;
        uint32_t frame = 0;
        std::shared_ptr<const Surface> picture;
    };
    struct Change {
        int32_t value = 0, into = 0;
        float percent = 0;
    };
    bool iceFloes_ = false, square_ = false;
    std::vector<Change> changes_;
    Grid laid_;
    uint16_t busyShape_ = 0, overShape_ = 0;
    std::string maskImage_;
    int32_t sinkTime_ = 0, riseTime_ = 0;
    std::vector<TileKind> tileKinds_;
    Rect origin_, rowStep_, columnStep_;
    int32_t columns_ = 0, rows_ = 0, hexDelay_ = 0;
    Grid grid_;
    std::vector<Character> characters_;
    std::vector<Racer> racers_;
    SceneAndFlag solved_, failed_;
    SpokenSoundBlock solveSound_, failSound_;
    WayOut way_;
    // While racing.
    std::vector<Cell> cells_, lastTargets_, previousTargets_;
    size_t turn_ = 0;
    bool jumped_ = false, sliding_ = false, leaving_ = false;
    Cell clicked_;
    std::vector<RacerStep> landed_;
    std::vector<std::vector<TileStep>> tileSteps_;
    std::vector<std::vector<RacerStep>> racerSteps_;
    StepTicks ticks_;  // the record's tick mark
    int32_t outcome_ = -1;
    Engine* engine_ = nullptr;
    std::shared_ptr<const Surface> mask_;
    std::map<std::string, std::shared_ptr<const Surface>> pictures_;
    std::vector<std::unique_ptr<Video>> jumpFilms_;
    std::vector<JumpPicture> jumpShown_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    Cell bestPlayerJump() const;
    int32_t jumpsToGoal(const Grid& grid, const std::vector<Cell>& cells, size_t r) const;
    static constexpr int32_t kDeepest = 16;
    // For tests: how many jumps bring the racer to a goal, the board sliding as it would and the others standing
    // still (kFar if none within reach of the search).
    static constexpr int32_t kFar = 99;
#endif
};

// Fox and geese (type 186), as in the original. A board of 33 holes in a cross on a 7 by 7 grid, joined
// along its rows and columns and along the diagonals of alternate points (lines built into the original game). The
// record gives each hole's place (in the order the original walks the cross, row by row), the pieces' picture,
// the fox's and a goose's parts of it, an offset, the start (a 7 by 7 map: G a goose, F the fox), three pointers,
// a move time, who moves first, whether the fox plays well, three sounds (a goose put down, the fox stepping, the fox
// jumping), a list of goal maps (* marks the holes), each with an outcome, the outcome of trapping the fox elsewhere,
// the outcome of losing, and the ways out.
// The player moves the geese: a goose is picked up with a click and put down on a hole one step from where it was
// along a line (any way); a click anywhere else puts it back. The fox then moves: it steps to an empty neighbor or
// jumps a neighboring goose along a line to the empty hole beyond, taking it, and goes on jumping while it can. When
// the fox cannot move, the goal holding it gives its outcome, or else the trapped outcome follows; when four geese or
// fewer are left after a move, the losing outcome follows.
// The fox (as in the original): while jumping on, any jump by chance, else it stops. Otherwise a fox that plays
// badly takes any jump by chance, else any step by chance; one that plays well, one time in five, any move by
// chance, else any jump by chance, else a step to where it can step the most (unless every step ties), else a step
// from which it could step to the middle, else any step.
class FoxGeesePuzzle : public Puzzle {
public:
    // (In the original, its board's and goals' loaders check the data with the error routine (see ReadWarning): a count
    // of places other than 33, no fox or more than one in the start's holes, fewer than five geese there, and two goals
    // wanting the fox in the same hole are fatal errors (the game ends at the first); a goal that wants it in no hole
    // is a warning.)
    void read(In& in) override {
        if (in.u16() != kHoles) {
            if (in.warningsGame() == WarningsForm::none) throw Error("fox and geese: not 33 holes");
            in.warnFatal("board_rects", "board_module");
            return;
        }
        for (Rect& r : holes_) r = in.rect();
        image_ = in.name();
        foxArt_ = in.rect();
        gooseArt_ = in.rect();
        offsetX_ = in.s32();
        offsetY_ = in.s32();
        start_ = readMap(in);
        if (in.warningsGame() != WarningsForm::none) {
            int foxes = 0, geese = 0;
            for (int i = 0; i < kHoles; ++i) {
                foxes += start_[size_t(cell(i))] == 'F';
                geese += start_[size_t(cell(i))] == 'G';
            }
            if (foxes != 1 || geese < 5) {
                in.warnFatal(foxes == 0 ? "fox_none" : foxes > 1 ? "fox_many" : "geese_few", "board_module");
                return;
            }
        }
        busyShape_ = in.u16();
        carryShape_ = in.u16();
        overShape_ = in.u16();
        uint32_t bits = in.u32();
        float seconds = 0;
        std::memcpy(&seconds, &bits, 4);
        moveTicks_ = int32_t(double(seconds) * 50.0);
        foxFirst_ = in.u8() == 1;
        foxPlaysWell_ = in.u8() != 0;
        putSound_.read(in);
        stepSound_.read(in);
        jumpSound_.read(in);
        goals_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (size_t n = 0; n < goals_.size(); ++n) {
            Goal& g = goals_[n];
            const std::array<char, 49> map = readMap(in);
            for (int i = 0; i < kHoles; ++i) g.holds[size_t(i)] = map[size_t(cell(i))] == '*';
            if (in.warningsGame() != WarningsForm::none) {
                if (std::none_of(g.holds.begin(), g.holds.end(), [](bool b) { return b; })) in.warn("goal_no_place", "goal_module");
                for (int i = 0; i < kHoles; ++i) {
                    for (size_t m = 0; m < n && g.holds[size_t(i)]; ++m) {
                        if (goals_[m].holds[size_t(i)]) {
                            in.warnFatal("goal_twice", "goal_module");
                            return;
                        }
                    }
                }
            }
            g.outcome = readEnding(in);
        }
        trapped_ = readEnding(in);
        lost_ = readEnding(in);
        exits_.read(in);
        buildLinks();
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    Bytes saveState() const override {
        if (state != State::Run) return {};
        Bytes out;
        const auto push32 = [&](uint32_t v) {
            for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
        };
        out.insert(out.end(), board_.begin(), board_.end());  // 33 bytes
        push32(foxTurn_ ? 1u : 0u);
        push32(moving_ ? 1u : 0u);
        push32(jumping_ ? 1u : 0u);
        push32(uint32_t(int32_t(carried_)));
        push32(uint32_t(int32_t(carriedFrom_)));
        push32(uint32_t(int32_t(moveFrom_)));
        push32(uint32_t(int32_t(moveTo_)));
        push32(uint32_t(int32_t(moveTaken_)));
        push32(uint32_t(int32_t(moveLeft_)));
        push32(uint32_t(int32_t(moveTotal_)));
        push32(lastMs_);
        return out;
    }
    void restoreState(const Bytes& in) override {
        if (in.empty()) return;
        const auto get32 = [&](size_t off) {
            return uint32_t(in[off]) | uint32_t(in[off+1]) << 8 | uint32_t(in[off+2]) << 16 | uint32_t(in[off+3]) << 24;
        };
        if (in.size() < 33 + 11*4) return;
        for (int i = 0; i < kHoles; ++i) board_[size_t(i)] = in[size_t(i)];
        foxTurn_   = get32(33)    != 0;
        moving_    = get32(37)    != 0;
        jumping_   = get32(41)    != 0;
        carried_   = int32_t(get32(45));
        carriedFrom_ = int32_t(get32(49));
        moveFrom_  = int32_t(get32(53));
        moveTo_    = int32_t(get32(57));
        moveTaken_ = int32_t(get32(61));
        moveLeft_  = int32_t(get32(65));
        moveTotal_ = int32_t(get32(69));
        lastMs_    = get32(73);
        bestKnown_.clear();
        state = State::Run;  // skip execute()'s Begin re-initialization
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (foxTurn_ || moving_) return busyShape_;
        if (carried_ >= 0) return carryShape_;
        const int h = holeAt(x, y);
        return h >= 0 && board_[size_t(h)] == kGoose ? overShape_ : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        if (foxTurn_ || moving_) return true;
        const int h = holeAt(x, y);
        if (carried_ >= 0) {
            // Put down one step away along a line, or back where it was.
            const std::vector<int> steps = stepsFrom(board_, carriedFrom_);
            if (h >= 0 && board_[size_t(h)] == kEmpty && std::find(steps.begin(), steps.end(), h) != steps.end()) {
                board_[size_t(h)] = kGoose;
                foxTurn_ = true;
                putSound_.play(e);
            } else {
                board_[size_t(carriedFrom_)] = kGoose;
            }
            carried_ = -1;
            return true;
        }
        if (h >= 0 && board_[size_t(h)] == kGoose) {
            board_[size_t(h)] = kEmpty;
            carried_ = h;
            carriedFrom_ = h;
        }
        return true;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            for (int i = 0; i < kHoles; ++i) {
                const char c = start_[size_t(cell(i))];
                board_[size_t(i)] = c == 'F' ? kFox : c == 'G' ? kGoose : kEmpty;
            }
            foxTurn_ = foxFirst_;
            moving_ = jumping_ = false;
            carried_ = carriedFrom_ = -1;
            lastMs_ = e.totalTimeMs();
            state = State::Run;
        }
        if (state != State::Run) return;
        // (A board brought back by a load has its pieces' picture loaded here, its start being passed over.)
        if (!picture_ && !image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
        const uint32_t now = e.totalTimeMs();
        if (now < lastMs_) lastMs_ = now;  // (a clock brought back behind the board's last step)
        const int32_t ticks = int32_t((now - lastMs_) / kTickMs);
        lastMs_ += uint32_t(ticks) * kTickMs;
        for (int32_t t = 0; t < ticks && state == State::Run; ++t) tick(e);
        draw(e);
    }

private:
    const Engine* engine_ = nullptr;
    static constexpr int kHoles = 33;
    static constexpr uint32_t kTickMs = 20;
    enum Piece : uint8_t { kEmpty, kGoose, kFox };
    using Board = std::array<uint8_t, kHoles>;
    struct Goal {
        std::array<bool, kHoles> holds{};
        SoundedEnding outcome;
    };
    struct Link {
        int to = 0, dx = 0, dy = 0;
    };

    static std::array<char, 49> readMap(In& in) {
        std::array<char, 49> m{};
        for (char& c : m) c = char(in.u8());
        return m;
    }
    static bool onCross(int x, int y) { return x >= 0 && y >= 0 && x < 7 && y < 7 && ((x >= 2 && x <= 4) || (y >= 2 && y <= 4)); }
    // The holes in the original's order: the cross row by row.
    static int cell(int hole) {
        int n = 0;
        for (int y = 0; y < 7; ++y) {
            for (int x = 0; x < 7; ++x) {
                if (!onCross(x, y)) continue;
                if (n++ == hole) return y * 7 + x;
            }
        }
        return 0;
    }
    static int holeOf(int x, int y) {
        if (!onCross(x, y)) return -1;
        int n = 0;
        for (int yy = 0; yy < 7; ++yy) {
            for (int xx = 0; xx < 7; ++xx) {
                if (!onCross(xx, yy)) continue;
                if (xx == x && yy == y) return n;
                ++n;
            }
        }
        return -1;
    }
    void buildLinks() {
        static constexpr int kLines[][4] = {
            {0, 2, 0, 4}, {1, 2, 1, 4}, {2, 0, 2, 6}, {3, 0, 3, 6}, {4, 0, 4, 6}, {5, 2, 5, 4}, {6, 2, 6, 4},
            {2, 0, 4, 0}, {2, 1, 4, 1}, {0, 2, 6, 2}, {0, 3, 6, 3}, {0, 4, 6, 4}, {2, 5, 4, 5}, {2, 6, 4, 6},
            {0, 4, 4, 0}, {2, 4, 4, 2}, {2, 6, 6, 2}, {0, 2, 4, 6}, {2, 2, 4, 4}, {2, 0, 6, 4}};
        for (auto& l : links_) l.clear();
        for (const auto& line : kLines) {
            const int dx = (line[2] > line[0]) - (line[2] < line[0]), dy = (line[3] > line[1]) - (line[3] < line[1]);
            for (int x = line[0], y = line[1]; x != line[2] || y != line[3]; x += dx, y += dy) {
                const int a = holeOf(x, y), b = holeOf(x + dx, y + dy);
                if (a < 0 || b < 0) continue;
                links_[size_t(a)].push_back({b, dx, dy});
                links_[size_t(b)].push_back({a, -dx, -dy});
            }
        }
    }
    std::vector<int> stepsFrom(const Board& b, int from) const {
        std::vector<int> out;
        for (const Link& l : links_[size_t(from)]) {
            if (b[size_t(l.to)] == kEmpty) out.push_back(l.to);
        }
        return out;
    }
    // The fox's jumps from a hole: (the goose jumped, where it lands).
    std::vector<std::pair<int, int>> jumpsFrom(const Board& b, int from) const {
        std::vector<std::pair<int, int>> out;
        for (const Link& l : links_[size_t(from)]) {
            if (b[size_t(l.to)] != kGoose) continue;
            for (const Link& m : links_[size_t(l.to)]) {
                if (m.dx == l.dx && m.dy == l.dy && b[size_t(m.to)] == kEmpty) out.push_back({l.to, m.to});
            }
        }
        return out;
    }
    int foxAt(const Board& b) const {
        for (int i = 0; i < kHoles; ++i) {
            if (b[size_t(i)] == kFox) return i;
        }
        return -1;
    }
    int geese(const Board& b) const { return int(std::count(b.begin(), b.end(), uint8_t(kGoose))); }
    int holeAt(int32_t x, int32_t y) const {
        for (int i = 0; i < kHoles; ++i) {
            if (holes_[size_t(i)].contains(x, y)) return i;
        }
        return -1;
    }
    template <typename T>
    static const T& pick(Engine& e, const std::vector<T>& v) { return v[krol::UniformInt<size_t>(0, v.size() - 1)(e.random())]; }
    // The fox's move as the original chooses it; false if it has none (or, jumping on, no further jump).
    bool foxMove(Engine& e, int& to, int& taken) {
        const int at = foxAt(board_);
        const std::vector<int> steps = stepsFrom(board_, at);
        const auto jumps = jumpsFrom(board_, at);
        taken = -1;
        if (jumping_) {
            if (jumps.empty()) return false;
            const auto& j = pick(e, jumps);
            taken = j.first;
            to = j.second;
            return true;
        }
        if (steps.empty() && jumps.empty()) return false;
        if (foxPlaysWell_ && krol::UniformInt<int>(0, 32767)(e.random()) < 32767 / 5) {
            const size_t i = krol::UniformInt<size_t>(0, steps.size() + jumps.size() - 1)(e.random());
            if (i < jumps.size()) {
                taken = jumps[i].first;
                to = jumps[i].second;
            } else {
                to = steps[i - jumps.size()];
            }
            return true;
        }
        if (!jumps.empty()) {
            const auto& j = pick(e, jumps);
            taken = j.first;
            to = j.second;
            return true;
        }
        if (foxPlaysWell_) {
            std::vector<int> best;
            size_t most = 0;
            for (int s : steps) {
                Board b = board_;
                b[size_t(at)] = kEmpty;
                b[size_t(s)] = kFox;
                const size_t n = stepsFrom(b, s).size();
                if (n > most) best.clear(), most = n;
                if (n == most) best.push_back(s);
            }
            if (best.size() != steps.size()) {
                to = pick(e, best);
                return true;
            }
            const int middle = holeOf(3, 3);
            std::vector<int> near;
            for (int s : steps) {
                Board b = board_;
                b[size_t(at)] = kEmpty;
                b[size_t(s)] = kFox;
                const std::vector<int> next = stepsFrom(b, s);
                if (std::find(next.begin(), next.end(), middle) != next.end()) near.push_back(s);
            }
            if (!near.empty()) {
                to = pick(e, near);
                return true;
            }
        }
        to = pick(e, steps);
        return true;
    }
    void tick(Engine& e) {
        if (moving_) {
            if (--moveLeft_ > 0) return;
            moving_ = false;
            board_[size_t(moveFrom_)] = kEmpty;
            board_[size_t(moveTo_)] = kFox;
            if (moveTaken_ >= 0) board_[size_t(moveTaken_)] = kEmpty;
            if (geese(board_) <= 4) end(e, lost_);
            return;
        }
        if (!foxTurn_) return;
        int to = -1, taken = -1;
        if (!foxMove(e, to, taken)) {
            if (jumping_) {
                jumping_ = false;
                foxTurn_ = false;
                return;
            }
            const int at = foxAt(board_);
            for (const Goal& g : goals_) {
                if (at >= 0 && g.holds[size_t(at)]) return end(e, g.outcome);
            }
            return end(e, trapped_);
        }
        moveFrom_ = foxAt(board_);
        moveTo_ = to;
        moveTaken_ = taken;
        moveLeft_ = std::max(moveTicks_, 1);
        moveTotal_ = moveLeft_;
        moving_ = true;
        if (taken >= 0) {
            jumpSound_.play(e);
            jumping_ = true;
        } else {
            stepSound_.play(e);
            foxTurn_ = false;
        }
    }
    void end(Engine& e, const SoundedEnding& o) {
        e.setFlag(o.flag);
        o.sound.play(e);
        e.changeScene(o.change);
        finish();
    }
    void draw(Engine& e) {
        if (!picture_ || !e.drawing()) return;
        for (int i = 0; i < kHoles; ++i) {
            if (moving_ && (i == moveFrom_ || i == moveTaken_)) continue;
            if (board_[size_t(i)] == kEmpty) continue;
            e.draw({kPuzzleZ, picture_, board_[size_t(i)] == kFox ? foxArt_ : gooseArt_, holes_[size_t(i)].left, holes_[size_t(i)].top});
        }
        if (moving_) {
            const double t = 1.0 - double(moveLeft_) / double(std::max(moveTotal_, 1));
            const Rect& a = holes_[size_t(moveFrom_)];
            const Rect& b = holes_[size_t(moveTo_)];
            if (moveTaken_ >= 0) {
                const Rect& g = holes_[size_t(moveTaken_)];
                // (As in the original: the goose jumped fades out evenly over the move's time.)
                const int alpha = std::clamp(int(std::lround((1.0 - t) * 255.0)), 0, 255);
                auto& faded = fadedGeese_[alpha];
                if (!faded) faded = fadedPiece(*picture_, gooseArt_, uint32_t(alpha));
                e.draw({kPuzzleZ, faded, faded->bounds(), g.left, g.top});
            }
            e.draw({kPuzzleZ + 1, picture_, foxArt_, int32_t(std::lround(a.left + (b.left - a.left) * t)),
                    int32_t(std::lround(a.top + (b.top - a.top) * t))});
        }
        int32_t x = 0, y = 0;
        if (carried_ >= 0 && e.pointerInView(x, y)) e.draw({kPuzzleZ + 2, picture_, gooseArt_, x - offsetX_, y - offsetY_});
    }

    // ── for tests: the geese's move by looking ahead, the fox answering as well as it could ──
    // A fox's whole turn: a step, or a chain of jumps (each landing may jump on, or stop where no jump is left).
    void foxTurns(const Board& b, int at, bool chained, std::vector<Board>& out) const {
        const auto jumps = jumpsFrom(b, at);
        if (chained && jumps.empty()) {
            out.push_back(b);
            return;
        }
        for (const auto& j : jumps) {
            Board n = b;
            n[size_t(at)] = kEmpty;
            n[size_t(j.first)] = kEmpty;
            n[size_t(j.second)] = kFox;
            foxTurns(n, j.second, true, out);
        }
        if (chained) return;
        for (int s : stepsFrom(b, at)) {
            Board n = b;
            n[size_t(at)] = kEmpty;
            n[size_t(s)] = kFox;
            out.push_back(n);
        }
    }
    int trappedScore(const Board& b, int aim) const {
        const int at = foxAt(b);
        if (aim >= 0 && size_t(aim) < goals_.size() && !goals_[size_t(aim)].holds[size_t(at)]) return 0;
        return 100000;
    }
    int evaluate(const Board& b, int aim) const {
        const int at = foxAt(b);
        // The holes the fox could reach by stepping, however far: the fewer, the nearer it is to being trapped.
        std::array<bool, kHoles> seen{};
        std::vector<int> open{at};
        seen[size_t(at)] = true;
        int area = 0;
        while (!open.empty()) {
            const int h = open.back();
            open.pop_back();
            ++area;
            for (const Link& l : links_[size_t(h)]) {
                if (!seen[size_t(l.to)] && b[size_t(l.to)] == kEmpty) {
                    seen[size_t(l.to)] = true;
                    open.push_back(l.to);
                }
            }
        }
        int score = geese(b) * 1000 - area * 25 - int(stepsFrom(b, at).size()) * 30 - int(jumpsFrom(b, at).size()) * 400;
        for (int i = 0; i < kHoles; ++i) {
            if (b[size_t(i)] != kGoose) continue;
            // Geese kept together, and pressing on toward the fox's side of the board.
            for (const Link& l : links_[size_t(i)]) score += b[size_t(l.to)] == kGoose ? 2 : 0;
            score += cell(i) / 7 * 4;
        }
        if (aim >= 0 && size_t(aim) < goals_.size()) {
            int dist = 99;
            const int fx = cell(at) % 7, fy = cell(at) / 7;
            for (int i = 0; i < kHoles; ++i) {
                if (goals_[size_t(aim)].holds[size_t(i)]) dist = std::min(dist, std::abs(cell(i) % 7 - fx) + std::abs(cell(i) / 7 - fy));
            }
            // (Toward one goal of several, as game 16's board played for each arm of the cross in turn: the fox kept
            // near that arm, and the open holes it could still reach outside it counted against.)
            int outside = 0;
            for (int i = 0; i < kHoles; ++i) outside += seen[size_t(i)] && !goals_[size_t(aim)].holds[size_t(i)] ? 1 : 0;
            score -= dist * 60 + outside * 30;
        }
        return score;
    }
    // The value of the geese to move (depth: geese turns left to look at).
    int geeseValue(const Board& b, int depth, int aim, int alpha, int beta) const {
        if (geese(b) <= 4) return -100000;
        if (depth == 0) return evaluate(b, aim);
        int best = -1000000;
        for (int i = 0; i < kHoles; ++i) {
            if (b[size_t(i)] != kGoose) continue;
            for (int s : stepsFrom(b, i)) {
                Board n = b;
                n[size_t(i)] = kEmpty;
                n[size_t(s)] = kGoose;
                const int v = foxValue(n, depth, aim, alpha, beta);
                best = std::max(best, v);
                alpha = std::max(alpha, v);
                if (alpha >= beta) return best;
            }
        }
        return best == -1000000 ? evaluate(b, aim) : best;
    }
    // The fox's turns its own way of choosing allows (its one move in five by chance aside), for the geese's look
    // ahead: any jump if it has one; else, playing well, the steps to where it can step the most (unless all tie), else
    // those from which it could step to the middle, else any step. (Far fewer than every turn, so
    // the geese can look further.)
    void likelyFoxTurns(const Board& b, std::vector<Board>& out) const {
        const int at = foxAt(b);
        std::vector<Board> all;
        foxTurns(b, at, false, all);
        if (!jumpsFrom(b, at).empty()) {
            for (const Board& r : all) {
                if (geese(r) < geese(b)) out.push_back(r);
            }
            if (out.empty()) out = all;
            return;
        }
        if (!foxPlaysWell_) {
            out = all;
            return;
        }
        const std::vector<int> steps = stepsFrom(b, at);
        std::vector<int> best;
        size_t most = 0;
        for (int st : steps) {
            Board n = b;
            n[size_t(at)] = kEmpty;
            n[size_t(st)] = kFox;
            const size_t k = stepsFrom(n, st).size();
            if (k > most) best.clear(), most = k;
            if (k == most) best.push_back(st);
        }
        if (best.size() == steps.size()) {
            const int middle = holeOf(3, 3);
            std::vector<int> near;
            for (int st : steps) {
                Board n = b;
                n[size_t(at)] = kEmpty;
                n[size_t(st)] = kFox;
                const std::vector<int> next = stepsFrom(n, st);
                if (std::find(next.begin(), next.end(), middle) != next.end()) near.push_back(st);
            }
            best = near.empty() ? steps : near;
        }
        for (const Board& r : all) {
            if (std::find(best.begin(), best.end(), foxAt(r)) != best.end()) out.push_back(r);
        }
        if (out.empty()) out = all;
    }
    int foxValue(const Board& b, int depth, int aim, int alpha, int beta) const {
        std::vector<Board> replies;
        if (lookAhead() > kLookAhead) likelyFoxTurns(b, replies);
        else foxTurns(b, foxAt(b), false, replies);
        if (replies.empty()) return trappedScore(b, aim) + depth;
        int worst = 1000000;
        for (const Board& r : replies) {
            const int v = geese(r) <= 4 ? -100000 : geeseValue(r, depth - 1, aim, alpha, beta);
            worst = std::min(worst, v);
            beta = std::min(beta, v);
            if (alpha >= beta) return worst;
        }
        return worst;
    }
    mutable std::map<std::pair<Board, int>, std::pair<int, int>> bestKnown_;
    static constexpr int kLookAhead = 3;
    // (For trying the self-play aid deeper: KROL_FOX_DEPTH, else kLookAhead.)
    static int lookAhead() {
        static const int depth = [] {
            const char* d = std::getenv("KROL_FOX_DEPTH");
            return d ? std::clamp(std::atoi(d), 1, 8) : kLookAhead;
        }();
        return depth;
    }

    std::array<Rect, kHoles> holes_{};
    std::array<std::vector<Link>, kHoles> links_;
    std::string image_;
    Rect foxArt_, gooseArt_;
    int32_t offsetX_ = 0, offsetY_ = 0;
    std::array<char, 49> start_{};
    int32_t busyShape_ = 0, carryShape_ = 0, overShape_ = 0;
    std::map<int, std::shared_ptr<const Surface>> fadedGeese_;  // the goose's picture at each strength, as made
    // (As in the original: while a goose is carried it is the pointer, the ordinary pointer not shown.)
    bool drawsPointer() const override { return state == State::Run && carried_ >= 0; }
    int32_t moveTicks_ = 50;
    bool foxFirst_ = false, foxPlaysWell_ = false;
    SpokenSoundBlock putSound_, stepSound_, jumpSound_;
    std::vector<Goal> goals_;
    SoundedEnding trapped_, lost_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_;
    Board board_{};
    bool foxTurn_ = false, moving_ = false, jumping_ = false;
    int carried_ = -1, carriedFrom_ = -1;
    int moveFrom_ = -1, moveTo_ = -1, moveTaken_ = -1;
    int32_t moveLeft_ = 0, moveTotal_ = 0;
    uint32_t lastMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool proveConfig(const Board& b, int aim) const;
    bool bestGooseMove(const Board& b, int aim, int& from, int& to) const;
#endif
};

// The snow shovel (type 195), as in the original. A rink of squares laid out by
// the record (rows of text: * thin ice, - sound), each sound square knowing how many thin ones touch it; a shovel and
// a pile of cones (each with its pictures, pointer, spot and sounds), how many cracks may be made before the ice
// gives, where the shovel and the cones rest, where the cones left are counted (font and color), four sounds, the
// outcomes of winning and losing, and the squares' pictures (hidden, cracked, and the counts 0 to 8, and a cone).
// The shovel or a cone is taken up with a click where it rests (a cone only while any are left). With the shovel, a
// hidden square is cleared, if it is at the rink's edge or touches a square already cleared or cracked: sound ice shows
// its count; thin ice cracks (and more cracks than the record allows lose the game); shovelling a crack loses it; a
// coned or cleared square only taps. With a cone, a hidden or cracked square is coned, or a coned one cleared of it;
// the last cone put down, or a square cleared, wins the game when every thin square has a cone. A click off the rink
// puts the tool down. The right button, with one tool in hand, uses the other (as the original has it).
class MinesweeperPuzzle : public Puzzle {
public:
    void read(In& in) override {
        in.name();  // (a name the original keeps and does not use here)
        crackLimit_ = in.s32();
        image_ = in.name();
        for (Tool& t : tools_) {
            t.art = in.rect();
            t.held = in.rect();
            t.shape = in.u16();
            t.spotX = in.s32();
            t.spotY = in.s32();
            t.take.read(in);
            t.drop.read(in);
        }
        overShape_ = in.u16();
        tools_[0].rest = in.rect();
        tools_[1].rest = in.rect();
        countBox_ = in.rect();
        const uint8_t a = in.u8(), r = in.u8(), g = in.u8(), b = in.u8();
        color_ = (uint32_t(a) << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
        font_ = in.name();
        clearSound_.read(in);
        crackSound_.read(in);
        tapSound_.read(in);
        coneTapSound_.read(in);
        won_ = readEnding(in);
        lost_ = readEnding(in);
        for (Rect& r : faces_) r = in.rect();
        coneArt_ = in.rect();
        in.name();  // (the squares' picture, the same as the puzzle's)
        first_ = in.rect();
        stepX_ = first_.width() + in.s32();
        stepY_ = first_.height() + in.s32();
        rows_ = std::max<int16_t>(in.s16(), 0);
        layout_.clear();
        for (int32_t i = 0; i < rows_; ++i) {
            const std::string row = in.name();
            if (i == 0) columns_ = int32_t(row.size());
            if (int32_t(row.size()) != columns_) throw Error("snow shovel: rows of different lengths");
            layout_ += row;
        }
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (holding_ >= 0) return tools_[size_t(holding_)].shape;
        if (tools_[0].rest.contains(x, y) || (conesLeft() > 0 && tools_[1].rest.contains(x, y))) return overShape_;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        for (const ExitZone& z : exits_) {
            if (z.area.contains(x, y) && holding_ < 0) {
                z.outcome.apply(e);
                finish();
                return true;
            }
        }
        if (holding_ == 0) return dig(e, x, y, true);
        if (holding_ == 1) return cone(e, x, y, true);
        if (tools_[0].rest.contains(x, y)) return takeUp(e, 0);
        if (tools_[1].rest.contains(x, y) && conesLeft() > 0) return takeUp(e, 1);
        // (A cone on the rink is taken back up with an empty hand.)
        const int c = cellAt(x, y);
        if (c >= 0 && cells_[size_t(c)].coned) {
            cells_[size_t(c)].coned = false;
            return takeUp(e, 1);
        }
        return false;
    }
    bool rightTap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || holding_ < 0) return false;
        if (holding_ == 1) return dig(e, x, y, false);
        if (conesLeft() > 0) return cone(e, x, y, false);
        const int c = cellAt(x, y);
        if (c >= 0 && cells_[size_t(c)].coned) cells_[size_t(c)].coned = false;
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            cells_.assign(layout_.size(), Cell{});
            for (int32_t i = 0; i < int32_t(layout_.size()); ++i) {
                if (layout_[size_t(i)] == '*') {
                    cells_[size_t(i)].kind = kThin;
                    continue;
                }
                int touching = 0;
                for (int32_t n : neighbors(i)) touching += layout_[size_t(n)] == '*' ? 1 : 0;
                cells_[size_t(i)].kind = 2 + touching;
            }
            cracks_ = 0;
            holding_ = -1;
            // (As in the original: every square's state and cone are kept with the game, and put back when the rink is
            // come to again, its cracks counted anew from them.)
            const std::string kept = e.keptTextOf(keptKey());
            if (kept.size() == cells_.size() * 2) {
                for (size_t i = 0; i < cells_.size(); ++i) {
                    cells_[i].shown = kept[i * 2] - '0';
                    cells_[i].coned = kept[i * 2 + 1] == 'c';
                    cracks_ += cells_[i].shown == kThin ? 1 : 0;
                }
            }
            state = State::Run;
        }
        if (state == State::Run) {
            std::string now;
            for (const Cell& c : cells_) {
                now.push_back(char('0' + c.shown));
                now.push_back(c.coned ? 'c' : '.');
            }
            if (now != e.keptTextOf(keptKey())) e.keptText(keptKey()) = now;
        }
        if (state != State::Run || !e.drawing() || !picture_) return;
        for (int32_t i = 0; i < int32_t(cells_.size()); ++i) {
            const Rect r = cellRect(i);
            const Cell& c = cells_[size_t(i)];
            if (size_t(c.shown) < faces_.size()) e.draw({kPuzzleZ, picture_, faces_[size_t(c.shown)], r.left, r.top});
            if (c.coned) e.draw({kPuzzleZ + 1, picture_, coneArt_, r.left, r.top});
        }
        if (holding_ != 0) e.draw({kPuzzleZ, picture_, tools_[0].art, tools_[0].rest.left, tools_[0].rest.top});
        if (conesLeft() > 0) e.draw({kPuzzleZ, picture_, tools_[1].art, tools_[1].rest.left, tools_[1].rest.top});
        auto count = std::make_shared<const Surface>(e.typesetNamed(std::to_string(conesLeft()), font_, countBox_.width(), countBox_.height(), 0, color_));
        e.draw({kPuzzleZ + 1, count, count->bounds(), countBox_.left, countBox_.top});
        int32_t px = 0, py = 0;
        if (holding_ >= 0 && e.pointerInView(px, py)) {
            const Tool& t = tools_[size_t(holding_)];
            e.draw({kPuzzleZ + 2, picture_, t.held, px - t.spotX, py - t.spotY});
        }
    }

private:
    static constexpr int kThin = 1;
    std::string keptKey() const { return "snow shovel " + std::to_string(fromScene) + " " + std::to_string(fromIndex); }
    struct Tool {
        Rect art, held, rest;
        int32_t shape = 0, spotX = 0, spotY = 0;
        SpokenSoundBlock take, drop;
    };
    struct Cell {
        int kind = 0;   // 1 thin ice, else 2 and the count of thin squares touching it
        int shown = 0;  // 0 hidden, else the kind shown
        bool coned = false;
    };
    Rect cellRect(int32_t i) const {
        const int32_t col = i % std::max(columns_, 1), row = i / std::max(columns_, 1);
        return {first_.left + col * stepX_, first_.top + row * stepY_, first_.left + col * stepX_ + first_.width(),
                first_.top + row * stepY_ + first_.height()};
    }
    int cellAt(int32_t x, int32_t y) const {
        for (int32_t i = 0; i < int32_t(cells_.size()); ++i) {
            if (cellRect(i).contains(x, y)) return i;
        }
        return -1;
    }
    std::vector<int32_t> neighbors(int32_t i) const {
        std::vector<int32_t> out;
        const int32_t col = i % columns_, row = i / columns_;
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                if ((dx || dy) && col + dx >= 0 && col + dx < columns_ && row + dy >= 0 && row + dy < rows_) out.push_back((row + dy) * columns_ + col + dx);
            }
        }
        return out;
    }
    int conesLeft() const {
        int thin = 0, coned = 0;
        for (const Cell& c : cells_) {
            thin += c.kind == kThin ? 1 : 0;
            coned += c.coned ? 1 : 0;
        }
        return thin - coned;
    }
    bool won() const {
        for (const Cell& c : cells_) {
            if (c.kind == kThin && !c.coned) return false;
        }
        return true;
    }
    bool takeUp(Engine& e, int tool) {
        holding_ = tool;
        tools_[size_t(tool)].take.play(e);
        return true;
    }
    void putDown(Engine& e) {
        if (holding_ < 0) return;
        tools_[size_t(holding_)].drop.play(e);
        holding_ = -1;
    }
    void end(Engine& e, const SoundedEnding& o) {
        holding_ = -1;
        e.setFlag(o.flag);
        o.sound.play(e);
        e.changeScene(o.change);
        finish();
    }
    // The shovel on a point (as in the original).
    bool dig(Engine& e, int32_t x, int32_t y, bool offPutsDown) {
        const int i = cellAt(x, y);
        if (i < 0) {
            if (offPutsDown) putDown(e);
            return true;
        }
        Cell& c = cells_[size_t(i)];
        // (A square inside the rink is dug only next to one already open.)
        const std::vector<int32_t> n = neighbors(i);
        bool reachable = n.size() != 8;
        for (int32_t k : n) reachable = reachable || cells_[size_t(k)].shown == cells_[size_t(k)].kind;
        if (!reachable || c.coned || c.shown == c.kind) {
            tapSound_.play(e);
            return true;
        }
        if (c.shown == kThin) {
            end(e, lost_);
            return true;
        }
        c.shown = c.kind;
        if (c.kind == kThin) {
            if (++cracks_ > crackLimit_) {
                end(e, lost_);
                return true;
            }
            crackSound_.play(e);
            return true;
        }
        if (won()) {
            for (Cell& k : cells_) {
                if (!k.coned) k.shown = k.kind;
            }
            end(e, won_);
            return true;
        }
        clearSound_.play(e);
        return true;
    }
    // A cone on a point (as in the original).
    bool cone(Engine& e, int32_t x, int32_t y, bool offPutsDown) {
        const int i = cellAt(x, y);
        if (i < 0) {
            if (offPutsDown) putDown(e);
            return true;
        }
        Cell& c = cells_[size_t(i)];
        if (c.coned) {
            c.coned = false;
            tools_[1].take.play(e);
            return true;
        }
        if (c.shown != 0 && c.shown != kThin) {
            coneTapSound_.play(e);
            return true;
        }
        c.coned = true;
        tools_[1].drop.play(e);
        if (conesLeft() == 0) {
            holding_ = -1;
            if (won()) {
                for (Cell& k : cells_) {
                    if (!k.coned) k.shown = k.kind;
                }
                end(e, won_);
            }
        }
        return true;
    }

    int32_t crackLimit_ = 0;
    std::string image_, font_;
    std::array<Tool, 2> tools_{};
    int32_t overShape_ = 0;
    Rect countBox_;
    uint32_t color_ = 0xFFFFFFFFu;
    SpokenSoundBlock clearSound_, crackSound_, tapSound_, coneTapSound_;
    SoundedEnding won_, lost_;
    std::array<Rect, 11> faces_{};
    Rect coneArt_, first_;
    int32_t stepX_ = 0, stepY_ = 0, rows_ = 0, columns_ = 0;
    std::string layout_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_;
    std::vector<Cell> cells_;
    int cracks_ = 0, holding_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// The flash memory (type 202), game 17's: a game of pairs in the dark. Each light flashes at a time drawn between its
// least and most seconds, with its thunder, in one of three ways (a steady flash; a flash that dips; a flicker), the
// room and the tiles still on the board lit by it as it fades. Pictures are read in pairs that match each other, dealt
// to the places by chance; a click picks a tile (or puts the one picked back); two picked are judged after the record's
// time, a pair taken off the board and anything else put back, each with its sound. With every tile matched the puzzle
// ends by its outcome. It has no ways out of its own.
class FlashMemoryPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        lights_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Light& l : lights_) {
            l.room = in.name();
            l.sheet = in.name();
            l.least = readDouble(in);
            l.most = readDouble(in);
            l.thunder.read(in);
        }
        // (Read two at a time; the original keeps them under falling numbers, so deals from the last read first.)
        const int16_t pictures = in.s16();
        for (int16_t left = pictures; left > 0; left = int16_t(left - 2)) {
            std::pair<Rect, Rect> pair;
            pair.first = rectAsWritten(in);
            pair.second = rectAsWritten(in);
            pairs_.insert(pairs_.begin(), pair);
        }
        spots_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : spots_) r = rectAsWritten(in);
        shape_ = in.u16();
        judgeSeconds_ = readDouble(in);
        pickSound_.read(in);
        matchSound_.read(in);
        wrongSound_.read(in);
        won_.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || second_ >= 0) return -1;
        for (const Tile& t : tiles_) {
            if (!t.matched && t.place.contains(x, y)) return shape_;
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || second_ >= 0 || ending_) return false;
        for (size_t i = tiles_.size(); i-- > 0;) {
            Tile& t = tiles_[i];
            if (t.matched || !t.place.contains(x, y)) continue;
            if (t.onBoard) {
                t.onBoard = false;
                (first_ < 0 ? first_ : second_) = int(i);
            } else {
                t.onBoard = true;
                first_ = -1;
            }
            pickSound_.play(e);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            begin(e);
            lastMs_ = now;
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (won_.sound.playing(e)) return;
            makeEnding(e, won_.change);
            finish();
            return;
        }
        const double dt = (now - lastMs_) / 1000.0;
        lastMs_ = now;
        for (size_t i = 0; i < lights_.size(); ++i) {
            Light& l = lights_[i];
            l.timer += dt;
            if (l.timer >= l.next) {
                flashes_.push_back(newFlash(e, l));
                flashes_.back().light = i;
                l.thunder.play(e);
            }
        }
        for (auto f = flashes_.begin(); f != flashes_.end();) f = step(e, *f, dt) ? std::next(f) : flashes_.erase(f);
        if (second_ >= 0) {
            judged_ += dt;
            if (judged_ >= judgeSeconds_) {
                Tile &a = tiles_[size_t(first_)], &b = tiles_[size_t(second_)];
                if (a.key == b.key) {
                    a.matched = b.matched = true;
                    matchSound_.play(e);
                } else {
                    a.onBoard = b.onBoard = true;
                    wrongSound_.play(e);
                }
                first_ = second_ = -1;
                judged_ = 0;
                if (std::all_of(tiles_.begin(), tiles_.end(), [](const Tile& t) { return t.matched; })) {
                    if (won_.flag.label != kNoFlag) e.setFlag(won_.flag);
                    won_.sound.play(e);
                    ending_ = true;
                    handOverEnding(e, won_.change, won_.sound);
                    return;
                }
            }
        }
        draw(e);
    }

private:
    struct Light {
        std::string room, sheet;
        double least = 0, most = 0, timer = 0, next = 0;
        SpokenSoundBlock thunder;
        std::shared_ptr<const Surface> roomPicture, sheetPicture;
    };
    struct Flash {
        size_t light = 0;
        std::vector<std::pair<double, double>> keys;  // (time, brightness)
        double length = 0, period = 1000, elapsed = 0, jitterTimer = 0, jitter = 0, brightness = 0;
    };
    struct Tile {
        Rect picture, place;
        int key = 0;
        bool onBoard = true, matched = false;
    };
    static double chance(Engine& e) { return krol::UniformInt<int>(0, 32767)(e.random()) / 32767.0; }
    void begin(Engine& e) {
        if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
        for (Light& l : lights_) {
            for (const auto& [name, to] : {std::pair{&l.room, &l.roomPicture}, std::pair{&l.sheet, &l.sheetPicture}}) {
                if (e.resources().has(*name)) *to = e.resources().image(*name);
                else e.log("flash memory: a picture not in the package: " + *name);
            }
            l.timer = 0;
            l.next = l.least + (l.most - l.least) * chance(e);
        }
        // The deal: each place takes the first picture of a pair drawn by chance from those left, or the second,
        // after which the pair is gone.
        std::vector<int> left(pairs_.size());
        std::vector<bool> firstUsed(pairs_.size(), false);
        for (size_t i = 0; i < left.size(); ++i) left[i] = int(i);
        tiles_.clear();
        for (const Rect& spot : spots_) {
            if (left.empty()) break;
            const size_t r = krol::UniformInt<size_t>(0, left.size() - 1)(e.random());
            const int key = left[r];
            Tile t;
            t.place = spot;
            t.key = key;
            if (!firstUsed[size_t(key)]) {
                t.picture = pairs_[size_t(key)].first;
                firstUsed[size_t(key)] = true;
            } else {
                t.picture = pairs_[size_t(key)].second;
                left.erase(left.begin() + std::ptrdiff_t(r));
            }
            tiles_.push_back(t);
        }
        flashes_.clear();
        first_ = second_ = -1;
        judged_ = 0;
        ending_ = false;
    }
    static Flash newFlash(Engine& e, Light& l) {
        l.timer = 0;
        l.next = l.least + (l.most - l.least) * chance(e);
        Flash f;
        const double r = chance(e);
        if (r < 0.2) {
            f.length = 0.5 + 0.25 * chance(e);
            f.keys = {{0, 1}, {f.length, 1}};
        } else if (r < 0.5) {
            f.length = 1 + 0.5 * chance(e);
            const double g = 0.25 + 0.1 * chance(e);
            f.keys = {{0, 1}, {f.length * g, 1}, {f.length * g + 0.001, 0.05}, {f.length, 0}};
        } else {
            f.period = 1 / 15.0;
            f.length = 1 + chance(e);
            const double peak = 0.5 + 0.25 * chance(e);
            f.keys = {{0, peak}};
            const int k = krol::UniformInt<int>(0, 2)(e.random()) + 1;
            for (int i = 0; i < k; ++i) {
                const double at = chance(e) * f.length;
                f.keys.push_back({at, chance(e) * peak});
            }
            f.keys.push_back({f.length, 0});
            std::stable_sort(f.keys.begin(), f.keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        }
        return f;
    }
    // A flash's brightness now; false once it is over.
    static bool step(Engine& e, Flash& f, double dt) {
        f.elapsed += dt;
        f.jitterTimer += dt;
        if (f.elapsed > f.keys.back().first) return false;
        if (f.jitterTimer > f.period) {
            f.jitterTimer = 0;
            f.jitter = 0.08 * chance(e) - 0.04;
            const double p = f.length > 0 ? f.elapsed / f.length : 1;
            if (p < 0.2) f.jitter *= 5 * p;
            else if (p > 0.8) f.jitter *= 1 - (5 * p - 4);
        }
        double value = f.keys.back().second;
        for (size_t i = 0; i + 1 < f.keys.size(); ++i) {
            const auto &a = f.keys[i], &b = f.keys[i + 1];
            if (f.elapsed < a.first || f.elapsed > b.first) continue;
            value = b.first > a.first ? a.second + (b.second - a.second) * (f.elapsed - a.first) / (b.first - a.first) : b.second;
            break;
        }
        f.brightness = std::clamp(value + f.jitter, 0.0, 1.0);
        return true;
    }
    void draw(Engine& e) {
        for (const Flash& f : flashes_) {
            const Light& l = lights_[f.light];
            if (l.roomPicture) e.draw({puzzleZ(e), l.roomPicture, {0, 0, 640, 385}, 0, 0, int32_t(f.brightness * 255)});
        }
        if (!picture_) return;
        for (const Tile& t : tiles_) {
            if (t.onBoard && !t.matched) e.draw({puzzleZ(e) + 1, picture_, t.picture, t.place.left, t.place.top});
        }
        for (const Flash& f : flashes_) {
            const Light& l = lights_[f.light];
            if (!l.sheetPicture) continue;
            for (const Tile& t : tiles_) {
                if (t.onBoard && !t.matched) e.draw({puzzleZ(e) + 2, l.sheetPicture, t.picture, t.place.left, t.place.top, int32_t(f.brightness * 255)});
            }
        }
    }
    std::string image_;
    std::vector<Light> lights_;
    std::vector<std::pair<Rect, Rect>> pairs_;
    std::vector<Rect> spots_;
    uint16_t shape_ = 0;
    double judgeSeconds_ = 0.25, judged_ = 0;
    SpokenSoundBlock pickSound_, matchSound_, wrongSound_;
    SoundedOutcome won_;
    std::vector<Tile> tiles_;
    std::vector<Flash> flashes_;
    int first_ = -1, second_ = -1;
    bool ending_ = false;
    uint32_t lastMs_ = 0;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// ── Scopa (type 211) ──
// As in the original: one hand of two-player Scopa a visit, the player against the computer, the forty cards dealt
// three each (the leader first) and four to the table, three more each as the hands run out. A card captures table
// cards of its rank or that add up to it (one of its rank before any sum; a card that can capture may not be laid
// down); a capture that clears the table is a scopa (but the very last play of the hand). The computer takes its best
// capture (by the card values the original weighs) or else lays its least card, after showing its choice two seconds.
// At the end the last to capture takes what is left; each player's captures are laid out in a grid by suit, and a
// point each for most cards, most coins, the seven of coins and the best primiera, and a point a scopa, is added as
// its line ends. The running totals, who dealt and two lines said once ever are kept under the record's key; a match
// is to the record's points, whose winner's flag (or the "nobody yet" flag), and the flag of the hand's dealer, are
// set as the hand ends; three kings to the table is a misdeal (its flag, and the hand ends at once).
// (As the original has it, all its timing is in real milliseconds, by two queues: moves of cards from pile to pile,
// one at a time, each followed by what it waits for, and things waited for, a delay, a card's fades or a line, whose
// points are added when each is over. When the waits are over and a move ran, the state goes one step on. A card that
// changes its look or place cross-fades: its old look fades out where it was, its new look fades in.)
class ScopaPuzzle : public Puzzle {
public:
    void read(In& in) override {
        key_ = in.name();
        target_ = in.u32();
        noWinnerFlag_ = in.u16();
        misdealFlag_ = in.u16();
        image_ = in.name();
        textFont_ = in.u32();
        textColor_ = in.u32();
        for (Player& p : players_) {
            // (A player's marker takes the fade times as they stand before this record's own are read, as the
            // original has it: those of the Scopa record read before, none on the first, so an instant fade.)
            p.markerInMs = fadeInMs_;
            p.markerOutMs = fadeOutMs_;
            p.shape = in.u16();
            p.wonFlag = in.u16();
            p.dealtFlag = in.u16();
            p.markerPicture = rectAsWritten(in);
            p.marker = rectAsWritten(in);
            p.totalRect = rectAsWritten(in);
            p.totalFont = in.u32();
            p.totalColor = in.u32();
            for (SpokenSoundBlock* s : {&p.scopaLine, &p.lastFirstLine, &p.lastLine, &p.cardsLine, &p.coinsLine, &p.setteLine, &p.primieraLine,
                                    &p.noneLine, &p.unusedLine}) {
                s->read(in);
            }
        }
        captureButtonPicture_ = rectAsWritten(in);
        captureButton_ = rectAsWritten(in);
        placeButtonPicture_ = rectAsWritten(in);
        placeButton_ = rectAsWritten(in);
        thinkMs_ = in.u32();
        dealMs_ = in.u32();
        layMs_ = in.u32();
        for (SpokenSoundBlock* s : {&dealSound_, &placeSound_, &flipSound_, &sumWrong_, &mustCapture_, &singleFirst_, &lastClears_, &primieraShown_,
                                &primieraTie_, &scopasCounted_}) {
            s->read(in);
        }
        for (int k : {0, 3, 7, 8, 9, 10}) slots_[k] = rectListAsWritten(in);
        // (The card sheet, the two fade times, the tint of chosen cards and the card back are shared by the whole game,
        // as the original has them: every Scopa record read sets them, the last read holding.)
        sheetName_ = in.name();
        fadeInMs_ = in.u32();
        fadeOutMs_ = in.u32();
        tint_ = 0;
        for (int i = 0; i < 4; ++i) tint_ = (tint_ << 8) | in.u8();
        back_ = rectAsWritten(in);
        faces_ = rectListAsWritten(in);
        const int16_t tricks = in.s16();
        for (int16_t i = 0; i + 1 < tricks; i += 2) in.skip(80);
        // (The cards and the buttons are made after, with this record's fade times.)
        cardInMs_ = fadeInMs_;
        cardOutMs_ = fadeOutMs_;
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || step_ != 2) return -1;
        const int32_t shape = players_[size_t(current_)].shape;
        int pile = 0, at = 0;
        if (pass_ == 0 && hovered(x, y, pile, at)) return shape;
        if ((placeOn_ && inside(placeButton_, x, y)) || (captureOn_ && inside(captureButton_, x, y))) return shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || busy_) return false;
        const uint32_t now = e.totalTimeMs();
        int pile = 0, at = 0;
        if (hovered(x, y, pile, at)) {
            const int id = piles_[size_t(pile)][size_t(at)];
            const bool was = cards_[size_t(id)].look.mode == 3;
            if (pile == 0 && !was) {
                for (size_t i = 0; i < piles_[0].size(); ++i) {
                    if (int(i) != at && chosen(0, i)) change(piles_[0][i], 0, cards_[size_t(piles_[0][i])].look.place, now);
                }
            }
            change(id, was ? 0 : 3, cards_[size_t(id)].look.place, now);
            updateButtons(now);
            return true;
        }
        const bool viaPlace = placeOn_ && (inside(placeButton_, x, y) || slotAt(7, x, y) >= 0);
        const bool viaCapture = captureOn_ && inside(captureButton_, x, y);
        if (!viaPlace && !viaCapture) return false;
        Play wanted;
        bool haveHand = false;
        for (size_t i = 0; i < piles_[0].size() && !haveHand; ++i) {
            if (chosen(0, i)) wanted.hand = i, haveHand = true;
        }
        if (!haveHand) return false;
        for (size_t t = 0; t < piles_[7].size(); ++t) {
            if (chosen(7, t)) wanted.taken.push_back(t);
        }
        const int code = check(wanted);
        if (code == 0) {
            if (lastHint_ && lastHint_->playing(e)) e.stopSound(lastHint_->channel);
            queuePlay(e, 0, wanted);
            setButton(placeOn_, placeFade_, false, now);
            setButton(captureOn_, captureFade_, false, now);
        } else if (code == 1) {
            hint(e, sumWrong_);
        } else if (code == 2 && inside(placeButton_, x, y)) {
            hint(e, mustCapture_);
        } else if (code == 3) {
            hint(e, singleFirst_);
        }
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) begin(e);
        if (state != State::Run) return;
        const uint32_t now = e.totalTimeMs();
        pumpWaits(e, now);
        while (waits_.empty() && !moves_.empty()) {
            const Move m = moves_.front();
            moves_.pop_front();
            runMove(e, m, now);
            busy_ = true;
            pumpWaits(e, now);
        }
        if (busy_ && waits_.empty()) {
            busy_ = false;
            runStep(e, now);
        }
        if (state == State::Run) draw(e, now);
    }

private:
    // (Piles by number, as the original has them: 0 the player's hand, 3 the computer's, 7 the table, 6 the deck, 2
    // and 5 what each took this round of three, 1 and 4 all each took this hand, 8 the scoring grid, 9 the primiera
    // cards. 0, 3, 7, 8 (and 9 here) keep places: a card leaving leaves a gap.)
    static constexpr int kPiles = 11;
    // A fade's strength runs straight from 0 to 1 (in) or 1 to 0 (out) over its time; it multiplies the alpha drawn.
    // A fade runs linearly over its time from where it starts: begin() from none (in) or full (out), turn() from
    // where it is now, as the original turns its buttons and markers.
    struct Fade {
        uint32_t start = 0, length = 0;
        bool in = true;
        double from = 0.0;
        void begin(bool fadeIn, uint32_t ms, uint32_t now) {
            in = fadeIn;
            length = ms;
            start = now;
            from = fadeIn ? 0.0 : 1.0;
        }
        void turn(bool fadeIn, uint32_t ms, uint32_t now) {
            const double at = value(now);
            begin(fadeIn, ms, now);
            from = at;
        }
        double raw(uint32_t now) const {
            const double f = double(now - start) / double(length);
            return in ? from + f : from - f;
        }
        bool stopped(uint32_t now) const { return length == 0 || (in ? raw(now) >= 1.0 : raw(now) <= 0.0); }
        double value(uint32_t now) const {
            if (stopped(now)) return in ? 1.0 : 0.0;
            return raw(now);
        }
    };
    // (Modes: 0 face up, 1 face down, 2 hidden, 3 face up in the tint of chosen cards.)
    struct Look {
        int mode = 2;
        Rect place;
        Fade fade;
    };
    struct Card {
        int rank = -1, suit = -1;
        Look look, ghost;
        bool gone = false;
    };
    struct Player {
        uint16_t shape = 0, wonFlag = 0xFFFF, dealtFlag = 0xFFFF;
        Rect markerPicture, marker, totalRect;
        uint32_t totalFont = 0, totalColor = 0, markerInMs = 0, markerOutMs = 0;
        SpokenSoundBlock scopaLine, unusedLine, noneLine, lastFirstLine, lastLine, cardsLine, coinsLine, setteLine, primieraLine;
        int total = 0, scopas = 0;
        bool markerOn = false;
        Fade markerFade{0, 0, false};
        std::string shownTotal;
        std::shared_ptr<const Surface> totalPicture;
    };
    struct Play {
        size_t hand = 0;
        std::vector<size_t> taken;
    };
    // A move: the card at a place of a pile (or the first of a pile without places) to another pile, in a mode, and
    // then a wait of so many milliseconds (-1: its fades). With no pile it is only a line said and waited for.
    struct Move {
        int from = -1;
        size_t index = 0;
        int32_t delay = 0;
        int to = -1, mode = 0, toSlot = -1;
        const SpokenSoundBlock* sound = nullptr;
        std::array<int, 2> points{};
    };
    struct Wait {
        int kind = 0;  // 0 a delay, 1 a card's fades, 2 a line
        uint32_t until = 0;
        int card = -1, channel = -1;
        std::array<int, 2> points{};
    };
    static bool inside(const Rect& r, int32_t x, int32_t y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    static bool same(const Rect& a, const Rect& b) { return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom; }
    static int cardValue(const Card& c) {
        static const int byRank[11] = {0, 12, 4, 5, 6, 7, 23, 34, 3, 2, 1};
        return (c.rank >= 1 && c.rank <= 10 ? byRank[c.rank] : 0) + (c.suit == 0 ? 10 : 0);
    }
    static int primieraValue(const Card& c) {
        static const int byRank[11] = {0, 16, 12, 13, 14, 15, 18, 21, 10, 10, 10};
        return c.rank >= 1 && c.rank <= 10 ? byRank[c.rank] : 0;
    }
    static int handPile(int who) { return who == 0 ? 0 : 3; }
    static int roundPile(int who) { return who == 0 ? 2 : 5; }
    static int takenPile(int who) { return who == 0 ? 1 : 4; }
    static bool placesKept(int pile) { return pile == 0 || pile == 3 || pile == 7 || pile == 8; }
    Rect slotRect(int pile, size_t i) const {
        const auto found = slots_.find(pile);
        return found != slots_.end() && i < found->second.size() ? found->second[i] : Rect{};
    }
    int slotAt(int pile, int32_t x, int32_t y) const {
        const auto found = slots_.find(pile);
        if (found == slots_.end()) return -1;
        for (size_t i = 0; i < found->second.size(); ++i) {
            if (inside(found->second[i], x, y)) return int(i);
        }
        return -1;
    }
    int cardIn(int pile, size_t i) const { return i < piles_[size_t(pile)].size() ? piles_[size_t(pile)][i] : -1; }
    int rankIn(int pile, size_t i) const {
        const int id = cardIn(pile, i);
        return id >= 0 ? cards_[size_t(id)].rank : -1;
    }
    bool chosen(int pile, size_t i) const {
        const int id = cardIn(pile, i);
        return id >= 0 && cards_[size_t(id)].look.mode == 3;
    }
    bool pileEmpty(int pile) const {
        return std::none_of(piles_[size_t(pile)].begin(), piles_[size_t(pile)].end(), [](int id) { return id >= 0; });
    }
    // The card under the pointer, on the player's turn only: the first of the player's hand whose place holds it, else
    // the first of the table's.
    bool hovered(int32_t x, int32_t y, int& pile, int& at) const {
        if (current_ != 0) return false;
        for (int p : {0, 7}) {
            for (size_t i = 0; i < piles_[size_t(p)].size(); ++i) {
                const int id = piles_[size_t(p)][i];
                if (id >= 0 && inside(cards_[size_t(id)].look.place, x, y)) {
                    pile = p;
                    at = int(i);
                    return true;
                }
            }
        }
        return false;
    }
    // A card's look or place changed, as the original does it: the old look stays at full strength, fading out if
    // the card goes elsewhere or is hidden; the card fades in in its new look at its new place.
    void change(int id, int mode, const Rect& place, uint32_t now) {
        Card& c = cards_[size_t(id)];
        const bool moved = !same(place, c.look.place);
        c.ghost = c.look;
        c.ghost.fade = Fade{};
        if (moved || mode == 2) c.ghost.fade.begin(false, cardOutMs_, now);
        c.look.mode = mode;
        c.look.place = place;
        c.look.fade.begin(true, cardInMs_, now);
    }
    int take(int pile, size_t index) {
        std::vector<int>& p = piles_[size_t(pile)];
        if (placesKept(pile)) {
            if (index >= p.size() || p[index] < 0) return -1;
            const int id = p[index];
            p[index] = -1;
            return id;
        }
        if (p.empty()) return -1;
        const int id = p.front();
        p.erase(p.begin());
        return id;
    }
    // A card into a pile: at a place given; in the grid at its suit's row, after those of its suit there; in a pile of
    // places at the first gap, else after the rest.
    size_t put(int id, int pile, int toSlot) {
        std::vector<int>& p = piles_[size_t(pile)];
        size_t at = p.size();
        if (toSlot >= 0) {
            at = size_t(toSlot);
        } else if (pile == 8) {
            const int suit = cards_[size_t(id)].suit;
            const size_t there = size_t(std::count_if(p.begin(), p.end(), [&](int k) { return k >= 0 && cards_[size_t(k)].suit == suit; }));
            at = size_t(std::max(suit, 0)) * 10 + there;
            if (p.size() < 40) p.resize(40, -1);
        } else if (placesKept(pile)) {
            const auto gap = std::find(p.begin(), p.end(), -1);
            at = size_t(gap - p.begin());
        }
        if (at >= p.size()) p.resize(at + 1, -1);
        p[at] = id;
        return at;
    }
    void pumpWaits(Engine& e, uint32_t now) {
        for (auto it = waits_.begin(); it != waits_.end();) {
            bool done = false;
            if (it->kind == 0) {
                done = int32_t(now - it->until) >= 0;
            } else if (it->kind == 1) {
                const Card& c = cards_[size_t(it->card)];
                done = c.look.fade.stopped(now) && c.ghost.fade.stopped(now);
            } else {
                done = it->channel < 0 || !e.soundPlaying(it->channel);
            }
            if (!done) {
                ++it;
                continue;
            }
            players_[0].total += it->points[0];
            players_[1].total += it->points[1];
            it = waits_.erase(it);
        }
    }
    void waitFor(uint32_t now, uint32_t ms) {
        Wait w;
        w.kind = 0;
        w.until = now + ms;
        waits_.push_back(w);
    }
    // A line said, waited for until its channel is quiet (at once if it did not start), its points then added.
    void say(Engine& e, const SpokenSoundBlock& s, std::array<int, 2> points = {}) {
        s.play(e);
        Wait w;
        w.kind = 2;
        w.channel = s.playing(e) ? int(s.channel) : -1;
        w.points = points;
        waits_.push_back(w);
    }
    static std::array<int, 2> point(int who) {
        std::array<int, 2> p{};
        p[size_t(who)] = 1;
        return p;
    }
    void hint(Engine& e, const SpokenSoundBlock& s) {
        s.play(e);
        lastHint_ = &s;
    }
    void runMove(Engine& e, const Move& m, uint32_t now) {
        if (m.from < 0) {
            if (m.sound) say(e, *m.sound, m.points);
            return;
        }
        if (m.sound) m.sound->play(e);
        const int id = take(m.from, m.index);
        if (id < 0) return;
        const size_t at = put(id, m.to, m.toSlot);
        const Rect r = slotRect(m.to, at);
        change(id, m.mode, r.empty() ? cards_[size_t(id)].look.place : r, now);
        if (m.delay >= 0) {
            waitFor(now, uint32_t(m.delay));
        } else {
            Wait w;
            w.kind = 1;
            w.card = id;
            waits_.push_back(w);
        }
    }
    void setButton(bool& on, Fade& fade, bool want, uint32_t now) {
        if (on == want) return;
        on = want;
        fade.turn(want, want ? cardInMs_ : cardOutMs_, now);
    }
    void updateButtons(uint32_t now) {
        bool hand = false, table = false;
        for (size_t i = 0; i < piles_[0].size(); ++i) hand = hand || chosen(0, i);
        for (size_t i = 0; i < piles_[7].size(); ++i) table = table || chosen(7, i);
        setButton(placeOn_, placeFade_, hand && !table, now);
        setButton(captureOn_, captureFade_, hand && table, now);
    }
    void setMarker(Player& p, bool on, uint32_t now) {
        if (p.markerOn == on) return;
        p.markerOn = on;
        p.markerFade.turn(on, on ? p.markerInMs : p.markerOutMs, now);
    }
    // (The markers show while a player has taken cards this hand.)
    void refreshMarkers(uint32_t now) {
        for (int who = 0; who < 2; ++who) setMarker(players_[size_t(who)], !pileEmpty(takenPile(who)) || !pileEmpty(roundPile(who)), now);
    }
    void begin(Engine& e) {
        if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
        sheetPicture_ = nullptr;
        if (!sheetName_.empty() && e.resources().has(sheetName_)) sheetPicture_ = e.resources().image(sheetName_);
        tinted_ = nullptr;
        cards_.clear();
        for (std::vector<int>& p : piles_) p.clear();
        for (int suit = 0; suit < 4; ++suit) {
            for (int rank : {7, 6, 1, 5, 4, 3, 2, 10, 9, 8}) {
                Card c;
                c.rank = rank;
                c.suit = suit;
                piles_[6].push_back(int(cards_.size()));
                cards_.push_back(c);
            }
        }
        // (As the original's shuffle: each card from the second on swapped with one drawn among it and those before.)
        std::vector<int>& deck = piles_[6];
        for (size_t i = 1; i < deck.size(); ++i) std::swap(deck[i], deck[krol::UniformInt<size_t>(0, i)(e.random())]);
        moves_.clear();
        waits_.clear();
        for (Player& p : players_) {
            p.total = p.scopas = 0;
            p.markerOn = false;
            p.markerFade = Fade{0, 0, false};
            p.shownTotal.clear();
            p.totalPicture = nullptr;
        }
        placeOn_ = captureOn_ = false;
        placeFade_ = captureFade_ = Fade{0, 0, false};
        leader_ = 0;
        dealer_ = 1;
        const auto& kept = e.keptTexts();
        const auto found = kept.find("kept " + key_);
        if (!key_.empty() && found != kept.end()) {
            std::stringstream in(found->second);
            int swap = 0;
            in >> players_[0].total >> players_[1].total >> swap >> saidLastFirst_ >> saidLastClears_;
            if (swap) std::swap(leader_, dealer_);
        }
        current_ = leader_;
        lastCapturer_ = -1;
        step_ = 0;
        busy_ = true;
        pass_ = 0;
        misdeal_ = false;
        announceStep_ = finishStep_ = 0;
        layingOut_ = revealed_ = pointGiven_ = false;
        lastHint_ = nullptr;
        numberPictures_.clear();
        state = State::Run;
    }
    void runStep(Engine& e, uint32_t now) {
        switch (step_) {
            case 0: deal(e); break;
            case 1: afterDeal(e, now); break;
            case 2: afterPlay(e, now); break;
            case 3: score(e, now); break;
            case 4: announce(e, now); break;
            case 5: finishSteps(e, now); break;
            default: break;
        }
    }
    // Three each, the leader first, and at the start of a hand four to the table (three kings among them a misdeal).
    void deal(Engine& e) {
        const bool start = pileEmpty(7) && pileEmpty(1) && pileEmpty(4);
        for (int k = 0; k < 6; ++k) {
            const int who = k % 2 == 0 ? leader_ : dealer_;
            Move m;
            m.from = 6;
            m.delay = int32_t(dealMs_);
            m.to = handPile(who);
            m.mode = who == 0 ? 0 : 1;
            moves_.push_back(m);
        }
        if (start) {
            int kings = 0;
            for (size_t i = 6; i < 10; ++i) kings += rankIn(6, i) == 10 ? 1 : 0;
            misdeal_ = kings >= 3;
            for (int k = 0; k < 4; ++k) {
                Move m;
                m.from = 6;
                m.delay = int32_t(dealMs_);
                m.to = 7;
                m.mode = 0;
                moves_.push_back(m);
            }
        }
        dealSound_.play(e);
        step_ = 1;
    }
    void afterDeal(Engine& e, uint32_t now) {
        if (dealSound_.playing(e)) e.stopSound(dealSound_.channel);
        current_ = leader_;
        step_ = 2;
        if (misdeal_) {
            if (misdealFlag_ != 0xFFFF) e.setFlag(int16_t(misdealFlag_), 1);
            finish();
            return;
        }
        beginTurn(e, now);
    }
    // The computer shows the play it chose (its card and those it takes, in the tint) and makes it at once, its sound
    // starting then; its cards move once the time it thinks is over. The player's turn waits for clicks.
    void beginTurn(Engine& e, uint32_t now) {
        if (current_ != 1) return;
        const std::vector<Play> plays = legalPlays(1);
        if (plays.empty()) {
            busy_ = true;
            return;
        }
        const Play p = choose(plays);
        const int hand = cardIn(3, p.hand);
        if (hand >= 0) change(hand, 3, cards_[size_t(hand)].look.place, now);
        for (size_t t : p.taken) {
            const int id = cardIn(7, t);
            if (id >= 0) change(id, 3, cards_[size_t(id)].look.place, now);
        }
        waitFor(now, thinkMs_);
        queuePlay(e, 1, p);
    }
    // A play made: a card laid goes to the table's first gap, face up; a capture sends the card and those taken to
    // the player's pile of the round, hidden, where they fade out. The last move waits for its fades. The sound
    // starts as the play is made, before its moves run.
    void queuePlay(Engine& e, int who, const Play& p) {
        if (p.taken.empty()) {
            placeSound_.play(e);
            Move m;
            m.from = handPile(who);
            m.index = p.hand;
            m.delay = -1;
            m.to = 7;
            m.mode = 0;
            moves_.push_back(m);
            return;
        }
        lastCapturer_ = who;
        flipSound_.play(e);
        std::vector<std::pair<int, size_t>> from{{handPile(who), p.hand}};
        for (size_t t : p.taken) from.push_back({7, t});
        for (size_t i = 0; i < from.size(); ++i) {
            Move m;
            m.from = from[i].first;
            m.index = from[i].second;
            m.delay = i + 1 == from.size() ? -1 : 0;
            m.to = roundPile(who);
            m.mode = 2;
            moves_.push_back(m);
        }
    }
    void afterPlay(Engine& e, uint32_t now) {
        if (pass_ == 0 && pileEmpty(7)) {
            if (piles_[6].empty() && pileEmpty(handPile(dealer_))) {
                if (!saidLastClears_) {
                    saidLastClears_ = true;
                    say(e, lastClears_);
                }
            } else {
                ++players_[size_t(current_)].scopas;
                say(e, players_[size_t(current_)].scopaLine);
            }
            pass_ = 1;
            busy_ = true;
            return;
        }
        pass_ = 0;
        if (!pileEmpty(handPile(dealer_))) {
            refreshMarkers(now);
            current_ = 1 - current_;
            beginTurn(e, now);
            return;
        }
        // The round of three is over: what each took this round joins what each took this hand.
        for (int who = 0; who < 2; ++who) {
            for (size_t k = 0; k < piles_[size_t(roundPile(who))].size(); ++k) {
                Move m;
                m.from = roundPile(who);
                m.to = takenPile(who);
                m.mode = 2;
                moves_.push_back(m);
            }
        }
        busy_ = true;
        if (!piles_[6].empty()) {
            step_ = 0;
            return;
        }
        // The hand is over: the last to capture takes what is left on the table (a line the first time ever, another
        // after), and the scoring follows. The line is said at once; every queued move waits for it to end.
        if (lastCapturer_ >= 0 && !pileEmpty(7)) {
            for (size_t t = 0; t < piles_[7].size(); ++t) {
                if (piles_[7][t] < 0) continue;
                Move m;
                m.from = 7;
                m.index = t;
                m.to = takenPile(lastCapturer_);
                m.mode = 2;
                moves_.push_back(m);
            }
            if (!moves_.empty()) moves_.back().delay = -1;
            Player& last = players_[size_t(lastCapturer_)];
            say(e, saidLastFirst_ ? last.lastLine : last.lastFirstLine);
            saidLastFirst_ = true;
        }
        step_ = 3;
    }
    // A player's captures laid out in the grid, by suit and in each suit by card value, highest first, face up, so
    // many milliseconds apart, the deal sound playing.
    void layOut(Engine& e, int who) {
        const int pile = takenPile(who);
        for (size_t k = 0; k < piles_[size_t(pile)].size(); ++k) {
            Move m;
            m.from = pile;
            m.delay = int32_t(layMs_);
            m.to = 8;
            m.mode = 0;
            moves_.push_back(m);
        }
        dealSound_.play(e);
        layingOut_ = true;
    }
    void score(Engine& e, uint32_t now) {
        for (int who = 0; who < 2; ++who) {
            std::vector<int>& t = piles_[size_t(takenPile(who))];
            t.erase(std::remove(t.begin(), t.end(), -1), t.end());
            std::stable_sort(t.begin(), t.end(), [&](int a, int b) {
                const Card& x = cards_[size_t(a)];
                const Card& y = cards_[size_t(b)];
                if (x.suit != y.suit) return x.suit < y.suit;
                return cardValue(x) > cardValue(y);
            });
            cards_n_[size_t(who)] = int(t.size());
            coins_n_[size_t(who)] = 0;
            sette_[size_t(who)] = false;
            primiera_[size_t(who)] = 0;
            best_[size_t(who)].fill(-1);
            for (int id : t) {
                const Card& c = cards_[size_t(id)];
                if (c.suit == 0) ++coins_n_[size_t(who)];
                if (c.suit == 0 && c.rank == 7) sette_[size_t(who)] = true;
                if (c.suit < 0 || c.suit > 3) continue;
                int& b = best_[size_t(who)][size_t(c.suit)];
                if (b < 0 || primieraValue(c) > primieraValue(cards_[size_t(b)])) b = id;
            }
            for (int b : best_[size_t(who)]) primiera_[size_t(who)] += b >= 0 ? primieraValue(cards_[size_t(b)]) : 0;
        }
        for (int who = 0; who < 2; ++who) {
            const size_t w = size_t(who), o = size_t(1 - who);
            wonCards_[w] = cards_n_[w] > cards_n_[o];
            wonCoins_[w] = coins_n_[w] > coins_n_[o];
        }
        piles_[8].assign(40, -1);
        piles_[9].clear();
        current_ = 0;
        announceStep_ = 0;
        layOut(e, 0);
        for (Player& p : players_) setMarker(p, false, now);
        step_ = 4;
    }
    template <typename Lit>
    void tintGrid(uint32_t now, const Lit& lit) {
        for (int id : piles_[8]) {
            if (id >= 0) change(id, lit(cards_[size_t(id)]) ? 3 : 0, cards_[size_t(id)].look.place, now);
        }
    }
    // Once an update, for the player being scored: most cards (the whole grid in the tint), most coins (the coins),
    // the seven of coins, each with its line and its point as the line ends, or the line for none of them; then its
    // primiera cards go to their places, hidden, and the rest of the grid goes; then the computer the same way.
    void announce(Engine& e, uint32_t now) {
        // (Each time, the original stops the deal sound's channel if anything is playing on it.)
        if (dealSound_.playing(e)) e.stopSound(dealSound_.channel);
        layingOut_ = false;
        const int who = current_;
        const size_t w = size_t(who);
        Player& pl = players_[w];
        while (announceStep_ < 4) {
            const int s = announceStep_++;
            if (s == 0 && wonCards_[w]) {
                tintGrid(now, [](const Card&) { return true; });
                say(e, pl.cardsLine, point(who));
                busy_ = true;
                return;
            }
            if (s == 1 && wonCoins_[w]) {
                tintGrid(now, [](const Card& c) { return c.suit == 0; });
                say(e, pl.coinsLine, point(who));
                busy_ = true;
                return;
            }
            if (s == 2 && sette_[w]) {
                tintGrid(now, [](const Card& c) { return c.suit == 0 && c.rank == 7; });
                say(e, pl.setteLine, point(who));
                busy_ = true;
                return;
            }
            if (s == 3 && !wonCards_[w] && !wonCoins_[w] && !sette_[w]) {
                say(e, pl.noneLine);
                busy_ = true;
                return;
            }
        }
        // Moved at once, in suit order, each to the end of pile 9; a suit the player took none of adds an empty place.
        for (size_t suit = 0; suit < 4; ++suit) {
            const int id = best_[w][suit];
            const auto at = id < 0 ? piles_[8].end() : std::find(piles_[8].begin(), piles_[8].end(), id);
            if (at == piles_[8].end()) {
                piles_[9].push_back(-1);
                continue;
            }
            Move m;
            m.from = 8;
            m.index = size_t(at - piles_[8].begin());
            m.to = 9;
            m.mode = 2;
            m.toSlot = int(piles_[9].size());
            const size_t waiting = waits_.size();
            runMove(e, m, now);
            waits_.resize(waiting);  // (the original drops the move's waiter)
        }
        for (int& id : piles_[8]) {
            if (id < 0 || std::find(best_[w].begin(), best_[w].end(), id) != best_[w].end()) continue;
            cards_[size_t(id)].gone = true;
            id = -1;
        }
        busy_ = true;
        if (who == 0) {
            current_ = 1;
            announceStep_ = 0;
            layOut(e, 1);
        } else {
            step_ = 5;
            finishStep_ = 0;
        }
    }
    // Once an update: the primiera cards shown with their values, its line; the primiera point (or the line for a
    // tie), the two primiera sums shown from then; the scopas counted with their line, added as it ends; then the
    // hand's end.
    void finishSteps(Engine& e, uint32_t now) {
        const int s = finishStep_++;
        if (s == 0) {
            for (int id : piles_[9]) {
                if (id >= 0) change(id, 0, cards_[size_t(id)].look.place, now);
            }
            say(e, primieraShown_);
            revealed_ = true;
            busy_ = true;
            return;
        }
        if (s == 1) {
            if (primiera_[0] != primiera_[1]) {
                const int winner = primiera_[0] > primiera_[1] ? 0 : 1;
                say(e, players_[size_t(winner)].primieraLine, point(winner));
            } else {
                say(e, primieraTie_);
            }
            pointGiven_ = true;
            busy_ = true;
            return;
        }
        if (s == 2 && (players_[0].scopas > 0 || players_[1].scopas > 0)) {
            say(e, scopasCounted_, {players_[0].scopas, players_[1].scopas});
            players_[0].scopas = players_[1].scopas = 0;
            busy_ = true;
            return;
        }
        endHand(e);
    }
    void endHand(Engine& e) {
        const int h = players_[0].total, c = players_[1].total;
        if (h >= int(target_) && h > c && players_[0].wonFlag != 0xFFFF) e.setFlag(int16_t(players_[0].wonFlag), 1);
        else if (c >= int(target_) && c > h && players_[1].wonFlag != 0xFFFF) e.setFlag(int16_t(players_[1].wonFlag), 1);
        else if (noWinnerFlag_ != 0xFFFF) e.setFlag(int16_t(noWinnerFlag_), 1);
        if (players_[size_t(dealer_)].dealtFlag != 0xFFFF) e.setFlag(int16_t(players_[size_t(dealer_)].dealtFlag), 1);
        if (!key_.empty()) {
            e.keptText("kept " + key_) = std::to_string(h) + " " + std::to_string(c) + " " + std::to_string(dealer_ == 1 ? 1 : 0) + " " +
                                         std::to_string(saidLastFirst_ ? 1 : 0) + " " + std::to_string(saidLastClears_ ? 1 : 0);
        }
        step_ = 6;
        finish();
    }
    // Every play the rules allow a player now: each hand card with each set of table cards whose ranks add up to
    // it, or with none; less any lay-down of a card that could capture, and any sum taken where the same card could
    // take a single card of its rank.
    std::vector<Play> legalPlays(int who) const {
        std::vector<Play> all;
        const int hp = handPile(who);
        std::vector<size_t> live;
        for (size_t t = 0; t < piles_[7].size(); ++t) {
            if (rankIn(7, t) > 0) live.push_back(t);
        }
        for (size_t h = 0; h < piles_[size_t(hp)].size(); ++h) {
            const int rank = rankIn(hp, h);
            if (rank <= 0) continue;
            for (uint32_t mask = 0; mask < (1u << live.size()); ++mask) {
                Play p;
                p.hand = h;
                int sum = 0;
                for (size_t k = 0; k < live.size(); ++k) {
                    if (mask & (1u << k)) p.taken.push_back(live[k]), sum += rankIn(7, live[k]);
                }
                if (p.taken.empty() || sum == rank) all.push_back(p);
            }
        }
        std::vector<Play> out;
        for (const Play& p : all) {
            bool capturable = false, single = false;
            for (const Play& q : all) {
                if (q.hand != p.hand || q.taken.empty()) continue;
                capturable = true;
                single = single || q.taken.size() == 1;
            }
            if (p.taken.empty() && capturable) continue;
            if (p.taken.size() >= 2 && single) continue;
            out.push_back(p);
        }
        return out;
    }
    // The player's own play judged: 0 allowed, 1 the cards do not add up, 2 a card laid down that could capture, 3 a
    // sum taken where a single card could be.
    int check(const Play& p) const {
        int sum = 0;
        for (size_t t : p.taken) sum += rankIn(7, t);
        if (!p.taken.empty() && sum != rankIn(0, p.hand)) return 1;
        for (const Play& q : legalPlays(0)) {
            if (q.hand == p.hand && q.taken == p.taken) return 0;
        }
        return p.taken.empty() ? 2 : 3;
    }
    // As the computer chooses: the plays ordered (captures first, then the best card value among the hand card and
    // those taken, then more cards taken, then the later hand place, then the later table places); the first if it
    // captures, else the last.
    Play choose(const std::vector<Play>& plays) const {
        std::vector<Play> sorted = plays;
        const int hp = handPile(current_);
        const auto best = [&](const Play& p) {
            int v = cardValue(cards_[size_t(cardIn(hp, p.hand))]);
            for (size_t t : p.taken) v = std::max(v, cardValue(cards_[size_t(cardIn(7, t))]));
            return v;
        };
        std::stable_sort(sorted.begin(), sorted.end(), [&](const Play& a, const Play& b) {
            if (!a.taken.empty() != !b.taken.empty()) return !a.taken.empty();
            if (best(a) != best(b)) return best(a) > best(b);
            if (a.taken.size() != b.taken.size()) return a.taken.size() > b.taken.size();
            if (a.hand != b.hand) return a.hand > b.hand;
            for (size_t i = 0; i < std::min(a.taken.size(), b.taken.size()); ++i) {
                if (a.taken[i] != b.taken[i]) return a.taken[i] > b.taken[i];
            }
            return false;
        });
        return sorted.front().taken.empty() ? sorted.back() : sorted.front();
    }
    std::shared_ptr<const Surface> tintedSheet() {
        if (!sheetPicture_) return nullptr;
        if (tinted_ && tintedBy_ == tint_) return tinted_;
        auto out = std::make_shared<Surface>(*sheetPicture_);
        const uint32_t r = (tint_ >> 16) & 0xFF, g = (tint_ >> 8) & 0xFF, b = tint_ & 0xFF;
        for (uint32_t& p : out->pixels) {
            p = (p & 0xFF000000u) | ((((p >> 16) & 0xFF) * b / 255) << 16) | ((((p >> 8) & 0xFF) * g / 255) << 8) | ((p & 0xFF) * r / 255);
        }
        tinted_ = out;
        tintedBy_ = tint_;
        return tinted_;
    }
    // A piece of a picture drawn at a strength (its alpha multiplied).
    static void drawPiece(Engine& e, const std::shared_ptr<const Surface>& from, const Rect& src, int32_t x, int32_t y, double alpha) {
        if (!from || src.empty() || alpha <= 0) return;
        if (alpha >= 1) {
            e.draw({kPuzzleLayer10Z, from, src, x, y});
            return;
        }
        const auto out = fadedPiece(*from, src, uint32_t(std::lround(alpha * 255)));
        e.draw({kPuzzleLayer10Z, out, out->bounds(), x, y});
    }
    void drawLook(Engine& e, const Card& c, const Look& l, uint32_t now) {
        if (c.rank <= 0 || l.mode == 2 || l.place.empty()) return;
        const size_t face = size_t(c.suit * 10 + c.rank - 1);
        const Rect src = l.mode == 1 ? back_ : face < faces_.size() ? faces_[face] : Rect{};
        drawPiece(e, l.mode == 3 ? tintedSheet() : sheetPicture_, src, l.place.left, l.place.top, l.fade.value(now));
    }
    // A number set as the original writes it: the game's typeface of that number in its text color, of the weight
    // and across its place as given (0 centered, 1 to the right), centered down it; the picture kept while the number
    // stays.
    void drawNumber(Engine& e, const std::string& key, const std::string& text, uint32_t font, uint32_t color, const Rect& at,
                    bool heavier = false, int alignX = 0) {
        if (at.empty()) return;
        auto& kept = numberPictures_[key];
        if (!kept.second || kept.first != text) {
            kept.first = text;
            const Typefaces::Narrow narrow(e.panelTypefaces(), true);  // (the original's narrow
                                                                       // text: see Typefaces::Narrow)
            kept.second = std::make_shared<Surface>(e.typesetText(text, font, std::max(at.width(), 1), alignX, heavier, int32_t(color)));
        }
        const auto& s = kept.second;
        const int shown = std::min(s->height, std::max(at.height(), 1));
        e.draw({kPuzzleLayer10Z, s, Rect{0, 0, s->width, shown}, at.left, at.top + (std::max(at.height(), 1) - shown) / 2});
    }
    void draw(Engine& e, uint32_t now) {
        for (const Player& p : players_) drawPiece(e, picture_, p.markerPicture, p.marker.left, p.marker.top, p.markerFade.value(now));
        for (size_t who = 0; who < 2; ++who) {
            const Player& p = players_[who];
            // (The totals as the original writes them: the heavier weight, to the right of their places.)
            drawNumber(e, "total" + std::to_string(who), std::to_string(p.total), p.totalFont, p.totalColor, p.totalRect, true, 1);
        }
        for (int pile = 0; pile < kPiles; ++pile) {
            for (int id : piles_[size_t(pile)]) {
                if (id < 0 || cards_[size_t(id)].gone) continue;
                const Card& c = cards_[size_t(id)];
                drawLook(e, c, c.ghost, now);
                drawLook(e, c, c.look, now);
            }
        }
        drawPiece(e, picture_, captureButtonPicture_, captureButton_.left, captureButton_.top, captureFade_.value(now));
        drawPiece(e, picture_, placeButtonPicture_, placeButton_.left, placeButton_.top, placeFade_.value(now));
        if (revealed_) {
            // (A suit the player took none of holds an empty place in pile 9, and the original writes 0 there.)
            for (size_t i = 0; i < piles_[9].size(); ++i) {
                const int id = piles_[9][i];
                const int value = id < 0 ? 0 : primieraValue(cards_[size_t(id)]);
                drawNumber(e, "primiera" + std::to_string(i), std::to_string(value), textFont_, textColor_, slotRect(10, i));
            }
        }
        if (pointGiven_) {
            const Rect h = slotRect(10, 8), c = slotRect(10, 9);
            if (!h.empty() && !c.empty() && h.right > c.left) {
                if (!rule_) {
                    // (The rule's color, as the original has it: c8 c8 3c.)
                    rule_ = std::make_shared<Surface>(h.right - c.left, 1, rgb(0xC8, 0xC8, 0x3C));
                }
                e.draw({kPuzzleLayer10Z, rule_, rule_->bounds(), c.left, h.top});
            }
            drawNumber(e, "primiera8", std::to_string(primiera_[0]), textFont_, textColor_, h);
            drawNumber(e, "primiera9", std::to_string(primiera_[1]), textFont_, textColor_, c);
        }
    }

    // (Shared by the whole game, as the original has them; see the read.)
    static inline std::string sheetName_;
    static inline uint32_t fadeInMs_ = 0, fadeOutMs_ = 0, tint_ = 0;
    static inline Rect back_;

    std::string key_, image_;
    uint32_t target_ = 11, textFont_ = 0, textColor_ = 0;
    uint16_t noWinnerFlag_ = 0xFFFF, misdealFlag_ = 0xFFFF;
    std::array<Player, 2> players_{};
    Rect captureButtonPicture_, captureButton_, placeButtonPicture_, placeButton_;
    uint32_t thinkMs_ = 2000, dealMs_ = 200, layMs_ = 80, cardInMs_ = 0, cardOutMs_ = 0;
    SpokenSoundBlock dealSound_, placeSound_, flipSound_, sumWrong_, mustCapture_, singleFirst_, lastClears_, primieraShown_, primieraTie_, scopasCounted_;
    std::map<int, std::vector<Rect>> slots_;
    std::vector<Rect> faces_;
    // As it stands.
    std::vector<Card> cards_;
    std::array<std::vector<int>, kPiles> piles_;
    std::deque<Move> moves_;
    std::vector<Wait> waits_;
    int step_ = 0, pass_ = 0, announceStep_ = 0, finishStep_ = 0;
    int leader_ = 0, dealer_ = 1, current_ = 0, lastCapturer_ = -1;
    bool busy_ = true, misdeal_ = false, layingOut_ = false, revealed_ = false, pointGiven_ = false;
    bool placeOn_ = false, captureOn_ = false;
    Fade placeFade_{0, 0, false}, captureFade_{0, 0, false};
    bool saidLastFirst_ = false, saidLastClears_ = false;
    std::array<int, 2> cards_n_{}, coins_n_{}, primiera_{};
    std::array<bool, 2> wonCards_{}, wonCoins_{}, sette_{};
    std::array<std::array<int, 4>, 2> best_{};
    const SpokenSoundBlock* lastHint_ = nullptr;
    std::map<std::string, std::pair<std::string, std::shared_ptr<const Surface>>> numberPictures_;
    std::shared_ptr<const Surface> picture_, sheetPicture_, tinted_, rule_;
    uint32_t tintedBy_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    Rect cardPlace(int pile, size_t i) const;
#endif
};

// A card game for two in the manner of "go fish". The cards are a grid of
// columns (kinds) and rows; three of a column make a set. A side asks the
// other for a column it holds one or two of: the other hands over what it has
// of it, and the asker goes again, or has none, and the asker draws a card and
// the turn passes. When the cards run out the side with more sets wins.
//
// - The deal: for each round the opponent draws, then the player. A drawn card
//   is any card still on the table, but while more cards are left than there
//   are columns, never one that would complete a set.
// - Before asking, a side whose cards are all in finished sets draws a card.
//   After giving cards away, a side left with none, or only finished sets, draws.
// - The opponent asks for any column it holds one or two of, at random. If the
//   record says it thinks, it does not ask again for a column it has asked for
//   since the turn came to it, while it has more columns to ask for than it has
//   asked for.
// - Nothing to hand over: the asker draws. If the record says so and the card
//   drawn is of the column asked for, the asker goes again; otherwise the turn
//   passes.
// - A set is scored when the third card arrives by asking or by that draw, with
//   the scorer's line. Cards that complete a column by any other draw are not
//   scored.
// - When a side reaches for a card and none is left, the higher score wins;
//   equal scores go by the record: 2 the side that reached, 0 the opponent, any
//   other value (255 among them) the player. Equal scores are never a tie, so
//   the record's tie lines, tie scene and tie flag are never used.
// - The winner's line is said; once it is over the winner's marker blinks for
//   two seconds and the game goes to its end scene, setting the record's flag
//   when the player won. When the winner has no line, the end comes only after
//   a line already under way at that moment; otherwise play stays where it is
//   (after the last draw, at the table with nothing left to do but leave).
// - A line is chosen at random among those present. A step that asks for a
//   line the record lacks stays as it is and is taken again at the next moment,
//   except the asking line, which is simply left out.
// - Every line and sound plays on channel 8, at the player's loudness.
// - The exit area leaves by the exit scene at any time except while a line or
//   sound of the game is being heard out, and not once the game is over.
//
// How a card changes hands, in the layout that has the hand pictures. For the
// player, each card: a hand delivers it; it turns face up in the first
// show-place and face down again; it then lies among the player's cards and
// turns face up over its own picture there. For the opponent: the hand plays
// once and a card of its own from that column turns up and down in the first
// show-place; then each card taken leaves the player's cards, turning face down
// where it lay, and turns up and down in a show-place, the first card in the
// first and any other in the second. A turn is the card's picture stepped
// across a strip of frames, then half a second. In this layout no "here you
// are" line is said, and for the player's "go fish" there is a wait of 0.3 s;
// when nothing can be handed to the player a second hand animation plays in
// place of the opponent's "go fish" line, then a 0.3 s wait. While a hand moves,
// the move sound starts again whenever it has ended, as the deal sound does
// while a card turns.
// What is drawn stays on the screen until drawn over or wiped. At every moment
// the player's places are drawn (a card) or wiped (none), and the turn markers
// likewise; once the game is over, the marker place of the side whose turn it
// was, unless it won, is covered with the scene's picture from the other
// marker's place. The hand pictures' places are wiped when a hand animation ends and
// when a card has turned face down in the first show-place; both show-places
// are wiped as a card comes to lie among the player's cards and once the
// opponent has taken its cards.
//
// Filled in: where the opponent holds nothing it can ask for, or every column it
// could ask for has been asked for since the turn came to it, the game would
// search for ever and stop; here, in the first case, play stays as it is when
// the cards have run out and the turn goes to the player otherwise, and in the
// second a column already asked for is asked for again.
// The random choices are equivalent, not the same sequence as the original's.
class CardGamePuzzle : public Puzzle {
public:
    // (The blue arrow over a card or button that can be asked for.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isOver_ || stage_ != Stage::Waiting || turn_ != 1) return -1;
        for (int32_t col = 0; col < cols_; ++col) {
            const int32_t held = boards_[1].count[size_t(col)];
            if (held < 1 || held > 2) continue;
            if (usesButtons_) {
                if (buttons_[size_t(col)].contains(x, y)) return 22;
                continue;
            }
            for (int32_t row = 0; row < std::min<int32_t>(rows_, 3); ++row) {
                if (boards_[1].has[size_t(row)][size_t(col)] && places_[size_t(row)][size_t(col)].contains(x, y)) return 22;
            }
        }
        return -1;
    }
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    void read(In& in) override {
        image_ = in.name();
        thinks_ = in.u8() != 0;
        againOnLuckyDraw_ = in.u8() != 0;
        firstSide_ = in.u8() != 0 ? 1 : 0;
        tieRule_ = in.u8();
        cols_ = in.u16();
        rows_ = in.u16();
        dealRounds_ = in.u16();
        for (Rect& r : turnSource_) r = in.rect();
        for (Rect& r : turnDest_) r = in.rect();
        for (auto& row : faces_) {
            for (Rect& r : row) r = in.rect();
        }
        for (Rect& r : buttonsDown_) r = in.rect();
        setMark_ = in.rect();
        for (auto& side : setMarkDest_) {
            for (Rect& r : side) r = in.rect();
        }
        flipSteps_ = in.u16();
        flipShift_ = in.u16();
        flipStepMs_ = in.u32();
        for (Rect& r : showPlace_) r = in.rect();
        for (Rect& r : buttons_) r = in.rect();
        for (auto& row : places_) {
            for (Rect& r : row) r = in.rect();
        }
        // Two hand animations: a card being delivered, then "no card to give".
        for (Hand& h : hands_) {
            h.frames = in.u16();
            h.loops = in.u16();
            h.frameMs = in.u32();
            for (Rect& r : h.pictures) r = in.rect();
            h.dest = in.rect();
        }
        buttonSound_ = in.name();
        moveSound_ = in.name();
        dealSound_ = in.name();
        drawSound_ = in.name();
        for (int side = 0; side < 2; ++side) {
            Voice& v = voices_[size_t(side)];
            v.volume = in.u16();
            in.skip(2);
            for (std::string& n : v.asks) n = in.name();
            for (std::string& n : v.goFish) n = in.name();
            for (std::string& n : v.handOver) n = in.name();
            for (std::string& n : v.scored) n = in.name();
            for (std::string& n : v.won) n = in.name();
        }
        for (int i = 0; i < 3; ++i) in.name();  // the tie lines, never said
        endScene_ = in.u16();
        in.skip(2);  // the tie scene, never gone to
        endChange_.frame = in.u16();
        endChange_.verticalOffset = in.u16();
        endChange_.continueSound = in.u16() != 0;
        in.skip(14);
        wonFlag_ = in.s16();
        in.skip(2);  // the tie flag, never set
        exit_ = readSceneChange(in);
        in.skip(2);
        exitSpot_ = in.rect();
        if (cols_ < 1 || cols_ > kMostCols || rows_ < 1 || rows_ > kMostRows) throw Error("card game is larger than the record has room for");
        usesButtons_ = !buttons_[0].empty();
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isOver_ || stage_ == Stage::Speaking) return false;
        if (stage_ == Stage::Waiting && turn_ == 1) {
            for (int32_t col = 0; col < cols_; ++col) {
                const int32_t held = boards_[1].count[size_t(col)];
                if (held < 1 || held > 2) continue;
                bool hit = false;
                if (usesButtons_) {
                    hit = buttons_[size_t(col)].contains(x, y);
                } else {
                    for (int32_t row = 0; row < std::min<int32_t>(rows_, 3); ++row) {
                        hit = hit || (boards_[1].has[size_t(row)][size_t(col)] && places_[size_t(row)][size_t(col)].contains(x, y));
                    }
                }
                if (!hit) continue;
                asked_ = col;
                if (usesButtons_) {
                    // The button shows pressed until its sound (or the next line) has been heard out; the asking
                    // follows it.
                    buttonDown_ = col;
                    afterSpeech_ = Stage::Ask;
                    say(e, {&buttonSound_, 1}, 1);
                } else {
                    stage_ = Stage::Ask;
                }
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
            boards_ = {};
            for (auto& row : onTable_) row.fill(false);
            for (int32_t r = 0; r < rows_; ++r) {
                for (int32_t c = 0; c < cols_; ++c) onTable_[size_t(r)][size_t(c)] = true;
            }
            left_ = cols_ * rows_;
            isOver_ = playerWon_ = cardsOut_ = endLogged_ = leaving_ = false;
            turn_ = firstSide_;
            recent_.clear();
            stage_ = Stage::Waiting;
            steps_.clear();
            shown_.clear();
            buttonDown_ = buttonUp_ = -1;
            wipeHands_ = wipeShows_ = false;
            state = State::Run;
            for (uint16_t i = 0; i < dealRounds_; ++i) {
                draw(e, 0);
                draw(e, 1);
            }
            paint(e);
            return;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                e.changeScene(exit_);
            } else if (isOver_) {
                SceneChange to = endChange_;
                to.scene = endScene_;
                e.changeScene(to);
                if (playerWon_) e.setFlag(wonFlag_, 1);
            }
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Waiting:
                if (turn_ == 0) pause(now + 1000, Stage::Ask);
                break;
            case Stage::Ask: {
                drawIfOnlySets(e, turn_);
                if (turn_ == 1) {
                    recent_.assign(1, asked_);
                } else {
                    asked_ = opponentChooses(e);
                    if (asked_ < 0) {
                        if (!cardsOut_) {
                            turn_ = 1;
                            stage_ = Stage::Waiting;
                        }
                        break;
                    }
                }
                afterSpeech_ = Stage::Answer;
                if (!say(e, {&voices_[size_t(turn_)].asks[size_t(asked_)], 1}, 1)) stage_ = Stage::Answer;
                break;
            }
            case Stage::Answer: {
                // Every card of that column the other side holds goes across, one at a time.
                const int other = 1 - turn_;
                const bool animated = hands_[0].frames > 0;
                animated_ = animated;
                tookAny_ = false;
                if (animated && turn_ == 0) {
                    // The opponent first shows a card of its own from the column it asks for.
                    steps_.push_back(Step::hand(0));
                    for (int32_t row = 0; row < rows_; ++row) {
                        if (!boards_[0].has[size_t(row)][size_t(asked_)]) continue;
                        const Rect& own = faces_[size_t(row)][size_t(asked_)];
                        steps_.push_back(Step::flip(true, own, showPlace_[0], 0));
                        steps_.push_back(Step::flip(false, own, showPlace_[0], 0));
                        break;
                    }
                }
                int32_t taken = 0;
                for (int32_t row = 0; row < rows_; ++row) {
                    if (!boards_[size_t(other)].has[size_t(row)][size_t(asked_)]) continue;
                    tookAny_ = true;
                    if (!animated) {
                        give(row, asked_, other, turn_);
                        continue;
                    }
                    const Rect& face = faces_[size_t(row)][size_t(asked_)];
                    const Rect& place = places_[size_t(std::min<int32_t>(row, 2))][size_t(asked_)];
                    if (turn_ == 0) {
                        // It leaves the player's cards, turning face down where it lay, then shows in a show-place:
                        // the first card taken in the first, any other in the second.
                        const int show = taken == 0 ? 0 : 1;
                        steps_.push_back(Step::give(row, asked_, other, turn_));
                        steps_.push_back(Step::flip(false, face, place, -1));
                        steps_.push_back(Step::flip(true, face, showPlace_[size_t(show)], show));
                        steps_.push_back(Step::flip(false, face, showPlace_[size_t(show)], show));
                    } else {
                        // A hand brings each one; it shows, and comes to lie among the player's cards.
                        steps_.push_back(Step::hand(0));
                        steps_.push_back(Step::flip(true, face, showPlace_[0], 0));
                        steps_.push_back(Step::flip(false, face, showPlace_[0], 0));
                        steps_.push_back(Step::wipeShows());
                        steps_.push_back(Step::give(row, asked_, other, turn_));
                        steps_.push_back(Step::flip(true, face, place, -1));
                    }
                    ++taken;
                }
                if (animated && turn_ == 0 && tookAny_) steps_.push_back(Step::wipeShows());
                if (!tookAny_ && turn_ == 1 && hands_[1].frames) {
                    // The opponent shows there is no card, in place of saying so.
                    steps_.push_back(Step::hand(1));
                    steps_.push_back(Step::wait(300));
                } else if (!tookAny_ && turn_ == 0 && animated) {
                    steps_.push_back(Step::wait(300));
                }
                afterSteps_ = Stage::Answered;
                stage_ = steps_.empty() ? Stage::Answered : Stage::Animating;
                stepSinceMs_ = now;
                break;
            }
            case Stage::Animating:
                animate(e, now);
                break;
            case Stage::Answered: {
                const int other = 1 - turn_;
                if (tookAny_) {
                    const Stage next = boards_[size_t(turn_)].count[size_t(asked_)] == 3 ? Stage::Scored : Stage::Waiting;
                    if (animated_) {
                        // With the pictures of a card changing hands, nothing is said as it does.
                        stage_ = next;
                    } else {
                        afterSpeech_ = next;
                        // Without the line, the asking is looked at again: nothing is left to take, so the asker
                        // goes fishing.
                        if (!say(e, {voices_[size_t(other)].handOver.data(), 3}, 3)) stage_ = Stage::Answer;
                    }
                    drawIfEmpty(e, other);
                } else {
                    firstDrawPass_ = true;
                    if ((turn_ == 1 && hands_[1].frames) || (turn_ == 0 && animated_)) {
                        stage_ = Stage::GoFish;  // shown, not said
                    } else {
                        afterSpeech_ = Stage::GoFish;
                        say(e, {voices_[size_t(other)].goFish.data(), 5}, 5);
                    }
                }
                break;
            }
            case Stage::Scored:
                score(e, turn_);
                break;
            case Stage::GoFish: {
                if (firstDrawPass_) {
                    // The drawing sound first; the card is drawn at the next moment.
                    firstDrawPass_ = false;
                    afterSpeech_ = Stage::GoFish;
                    say(e, {&drawSound_, 1}, 1);
                    break;
                }
                const int32_t drawn = draw(e, turn_);
                if (drawn < 0) break;  // the cards ran out
                if (boards_[size_t(turn_)].count[size_t(drawn)] == 3) score(e, turn_);
                else stage_ = Stage::Waiting;
                if (!(againOnLuckyDraw_ && !recent_.empty() && drawn == recent_.back())) {
                    turn_ = 1 - turn_;
                    recent_.clear();
                }
                break;
            }
            case Stage::Speaking:
                if (!e.soundPlaying(kChannel)) {
                    if (buttonDown_ >= 0) {
                        buttonUp_ = buttonDown_;  // its place is wiped once
                        buttonDown_ = -1;
                    }
                    if (afterSpeech_ == Stage::Over) {
                        isOver_ = true;
                        blinkSinceMs_ = now;  // the winner's marker blinks for two seconds
                        pause(now + 2000, Stage::Over);
                    } else {
                        stage_ = afterSpeech_;
                    }
                }
                break;
            case Stage::Pause:
                if (now >= pauseUntilMs_) stage_ = afterPause_;
                break;
            case Stage::Over:
                state = State::Trigger;
                break;
        }
        paint(e);
    }



private:
    enum class Stage { Waiting, Ask, Answer, Animating, Answered, Scored, GoFish, Speaking, Pause, Over };
    static constexpr int32_t kMostCols = 13, kMostRows = 4;
    static constexpr int kChannel = 8;  // every line and sound of this game
    static constexpr int32_t kPuzzleZ = 100;
    struct Board {
        std::array<std::array<bool, kMostCols>, kMostRows> has{};
        std::array<int32_t, kMostCols> count{};
        std::array<bool, kMostCols> complete{};
        int32_t score = 0;
    };
    struct Hand {
        uint16_t frames = 0, loops = 1;
        uint32_t frameMs = 0;
        std::array<Rect, 15> pictures{};
        Rect dest;
    };
    struct Voice {
        uint16_t volume = 100;
        std::array<std::string, kMostCols> asks;
        std::array<std::string, 5> goFish;
        std::array<std::string, 3> handOver;
        std::array<std::string, 2> scored, won;
    };
    struct Lines {
        const std::string* names;
        int count;
    };
    // One thing shown while a card changes hands.
    struct Step {
        enum Kind { kHand, kFlip, kWait, kGive, kWipeShows } kind = kWait;
        int which = 0;         // which hand animation
        bool faceUp = false;   // a turn ends face up, or starts face up and ends face down
        bool turned = false;   // a turn's frames are over; its half second goes on
        Rect face, dest;
        int show = -1;         // the show-place a turn is in, or -1
        int32_t row = -1, col = -1, from = 0, to = 0;
        uint32_t ms = 0;

        static Step hand(int which) {
            Step s;
            s.kind = kHand;
            s.which = which;
            return s;
        }
        static Step flip(bool up, const Rect& face, const Rect& dest, int show) {
            Step s;
            s.kind = kFlip;
            s.faceUp = up;
            s.face = face;
            s.dest = dest;
            s.show = show;
            return s;
        }
        static Step wait(uint32_t ms) {
            Step s;
            s.ms = ms;
            return s;
        }
        static Step give(int32_t row, int32_t col, int from, int to) {
            Step s;
            s.kind = kGive;
            s.row = row;
            s.col = col;
            s.from = from;
            s.to = to;
            return s;
        }
        static Step wipeShows() {
            Step s;
            s.kind = kWipeShows;
            return s;
        }
    };
    // A picture left on the screen: part of the puzzle's picture (or, fromScene, of the scene's own picture), and
    // where it lies.
    struct Shown {
        Rect source;
        int32_t x = 0, y = 0;
        bool fromScene = false;
    };

    static int32_t roll(Engine& e, int32_t below) { return krol::UniformInt<int32_t>(0, below - 1)(e.random()); }

    void give(int32_t row, int32_t col, int from, int to) {
        boards_[size_t(from)].has[size_t(row)][size_t(col)] = false;
        --boards_[size_t(from)].count[size_t(col)];
        boards_[size_t(to)].has[size_t(row)][size_t(col)] = true;
        ++boards_[size_t(to)].count[size_t(col)];
    }

    // A sound of the game, started whenever the channel is free.
    void playIfIdle(Engine& e, const std::string& name) {
        if (!name.empty() && name != "NO SOUND" && !e.soundPlaying(kChannel)) e.playSound(name, kChannel, 1, voices_[1].volume);
    }

    void pause(uint32_t until, Stage next) {
        pauseUntilMs_ = until;
        afterPause_ = next;
        stage_ = Stage::Pause;
    }

    // Says one of the lines, chosen at random among those present; the game then waits for it and goes on to
    // afterSpeech_. With none present nothing changes.
    bool say(Engine& e, Lines lines, int count) {
        if (!sayOneOf(e, count, [&](int i) -> const std::string& { return lines.names[i]; }, kChannel, voices_[1].volume)) return false;
        stage_ = Stage::Speaking;
        return true;
    }

    // The steps of a card changing hands, one after another.
    void animate(Engine& e, uint32_t now) {
        // Cards changing hands and show-places wiped take no time.
        while (!steps_.empty() && (steps_.front().kind == Step::kGive || steps_.front().kind == Step::kWipeShows)) {
            const Step& s = steps_.front();
            if (s.kind == Step::kGive) give(s.row, s.col, s.from, s.to);
            else wipeShows_ = true;
            steps_.pop_front();
            stepSinceMs_ = now;
        }
        if (steps_.empty()) {
            stage_ = afterSteps_;
            return;
        }
        Step& step = steps_.front();
        const uint32_t gone = now - stepSinceMs_;
        bool done = false;
        switch (step.kind) {
            case Step::kHand: {
                const Hand& h = hands_[size_t(step.which)];
                playIfIdle(e, moveSound_);
                done = gone >= uint32_t(h.frames) * h.loops * h.frameMs;
                if (done) wipeHands_ = true;
                break;
            }
            case Step::kFlip:
                if (!step.turned) {
                    playIfIdle(e, dealSound_);
                    if (gone >= uint32_t(flipSteps_) * flipStepMs_) {
                        step.turned = true;
                        // A card turned face down in the first show-place takes the hands' places with it.
                        if (!step.faceUp && step.show == 0) wipeHands_ = true;
                    }
                }
                done = step.turned && gone >= uint32_t(flipSteps_) * flipStepMs_ + 500;
                break;
            case Step::kWait:
                done = gone >= step.ms;
                break;
            case Step::kGive:
            case Step::kWipeShows:
                break;
        }
        if (done) {
            steps_.pop_front();
            stepSinceMs_ = now;
        }
    }

    // A side draws a card from the table. Returns its column, or -1 when none are left, which ends the game.
    int32_t draw(Engine& e, int side) {
        if (left_ <= 0) {
            finishGame(e, side);
            return -1;
        }
        Board& b = boards_[size_t(side)];
        const bool mayComplete = left_ <= cols_;
        for (;;) {
            const int32_t row = roll(e, rows_), col = roll(e, cols_);
            if (!onTable_[size_t(row)][size_t(col)]) continue;
            if (!mayComplete && b.count[size_t(col)] + 1 >= 3) continue;
            b.has[size_t(row)][size_t(col)] = true;
            ++b.count[size_t(col)];
            onTable_[size_t(row)][size_t(col)] = false;
            --left_;
            return col;
        }
    }

    // The cards have run out as `sideDrawing` reached for one: the winner's line, and the end after it.
    void finishGame(Engine& e, int sideDrawing) {
        cardsOut_ = true;
        const int32_t theirs = boards_[0].score, mine = boards_[1].score;
        int winner = 1;
        if (theirs > mine) winner = 0;
        else if (mine > theirs) winner = 1;
        else if (tieRule_ == 2) winner = sideDrawing;
        else if (tieRule_ == 0) winner = 0;
        playerWon_ = winner == 1;
        afterSpeech_ = Stage::Over;
        say(e, {voices_[size_t(winner)].won.data(), 2}, 2);
        if (!endLogged_) {
            endLogged_ = true;
            e.log(std::string("card game: ") + (playerWon_ ? "player won" : "opponent won") + ", " + std::to_string(theirs) +
                  " to " + std::to_string(mine));
        }
    }

    int32_t held(int side) const {
        int32_t total = 0;
        for (int32_t c = 0; c < cols_; ++c) total += boards_[size_t(side)].count[size_t(c)];
        return total;
    }
    void drawIfOnlySets(Engine& e, int side) {
        if (held(side) == boards_[size_t(side)].score * 3) draw(e, side);
    }
    void drawIfEmpty(Engine& e, int side) {
        const int32_t total = held(side);
        if (total == 0 || total == boards_[size_t(side)].score * 3) draw(e, side);
    }

    // A set is counted for a side, with its line; then play goes on.
    void score(Engine& e, int side) {
        Board& b = boards_[size_t(side)];
        afterSpeech_ = Stage::Waiting;
        say(e, {voices_[size_t(side)].scored.data(), 2}, 2);
        ++b.score;
        drawIfOnlySets(e, side);
        for (int32_t c = 0; c < cols_; ++c) b.complete[size_t(c)] = b.complete[size_t(c)] || b.count[size_t(c)] == 3;
        e.log("card game: side " + std::to_string(side) + " completes a set");
    }

    // The column the opponent asks for, or -1 if it holds none it can ask for.
    int32_t opponentChooses(Engine& e) {
        const Board& b = boards_[0];
        int32_t askable = 0;
        for (int32_t c = 0; c < cols_; ++c) askable += b.count[size_t(c)] > 0 && b.count[size_t(c)] < 3 ? 1 : 0;
        if (askable == 0) return -1;
        const int32_t choices = thinks_ ? askable : 0;
        for (int tries = 0;; ++tries) {
            const int32_t col = roll(e, cols_);
            const int32_t n = b.count[size_t(col)];
            const bool recent = choices > 1 && int32_t(recent_.size()) <= choices &&
                                std::find(recent_.begin(), recent_.end(), col) != recent_.end();
            if (recent && tries < 2000) continue;
            if (n < 1 || n > 2) continue;
            recent_.push_back(col);
            return col;
        }
    }

    // Puts a picture on the screen, over what lies there.
    void put(const Rect& source, int32_t x, int32_t y, bool fromScene = false) {
        if (source.empty()) return;
        shown_.erase(std::remove_if(shown_.begin(), shown_.end(),
                                    [&](const Shown& s) { return s.x == x && s.y == y && s.fromScene == fromScene &&
                                                                 s.source.left == source.left && s.source.top == source.top &&
                                                                 s.source.right == source.right && s.source.bottom == source.bottom; }),
                     shown_.end());
        shown_.push_back({source, x, y, fromScene});
    }
    void put(const Rect& source, const Rect& at) { put(source, at.left, at.top); }
    // Wipes an area back to the scene: what lay there goes, what lay partly there keeps its other parts.
    void wipe(const Rect& area) {
        if (area.empty()) return;
        std::vector<Shown> kept;
        for (const Shown& s : shown_) {
            const Rect at{s.x, s.y, s.x + s.source.width(), s.y + s.source.height()};
            const Rect cut = at.clipped(area);
            if (cut.empty()) {
                kept.push_back(s);
                continue;
            }
            const auto piece = [&](const Rect& r) {
                if (r.empty()) return;
                kept.push_back({Rect{s.source.left + r.left - s.x, s.source.top + r.top - s.y, s.source.left + r.right - s.x,
                                     s.source.top + r.bottom - s.y},
                                r.left, r.top, s.fromScene});
            };
            piece({at.left, at.top, at.right, cut.top});
            piece({at.left, cut.bottom, at.right, at.bottom});
            piece({at.left, cut.top, cut.left, cut.bottom});
            piece({cut.right, cut.top, at.right, cut.bottom});
        }
        shown_ = std::move(kept);
    }

    void paint(Engine& e) {
        if (!picture_) return;
        const uint32_t now = e.totalTimeMs();
        // The player's places: a card there drawn, an empty place wiped.
        for (int32_t row = 0; row < std::min<int32_t>(rows_, 3); ++row) {
            for (int32_t col = 0; col < cols_; ++col) {
                const Rect& place = places_[size_t(row)][size_t(col)];
                if (boards_[1].has[size_t(row)][size_t(col)]) put(faces_[size_t(row)][size_t(col)], place);
                else wipe(place);
            }
        }
        if (!setMark_.empty()) {
            for (int32_t col = 0; col < cols_; ++col) {
                for (size_t side = 0; side < 2; ++side) {
                    if (boards_[side].complete[size_t(col)]) put(setMark_, setMarkDest_[side][size_t(col)]);
                }
            }
        }
        if (!turnDest_[0].empty()) {
            if (isOver_) {
                // The winner's marker blinks, ten times a second, starting unlit.
                const int winner = playerWon_ ? 1 : 0;
                // The marker of the side whose turn it was, if not the winner's, is covered by the scene's picture
                // from the other marker's place.
                if (winner != turn_) {
                    const Rect& at = turnDest_[size_t(turn_)];
                    wipe(at);
                    put(turnDest_[size_t(1 - turn_)], at.left, at.top, true);
                }
                if ((now - blinkSinceMs_) / 100 % 2 == 1) put(turnSource_[size_t(winner)], turnDest_[size_t(winner)]);
                else wipe(turnDest_[size_t(winner)]);
            } else {
                put(turnSource_[size_t(turn_)], turnDest_[size_t(turn_)]);
                wipe(turnDest_[size_t(1 - turn_)]);
            }
        }
        if (buttonDown_ >= 0) {
            put(buttonsDown_[size_t(buttonDown_)], buttons_[size_t(buttonDown_)]);
        } else if (buttonUp_ >= 0) {
            wipe(buttons_[size_t(buttonUp_)]);
            buttonUp_ = -1;
        }
        const Step* step = stage_ == Stage::Animating && !steps_.empty() ? &steps_.front() : nullptr;
        const uint32_t gone = now - stepSinceMs_;
        if (step && step->kind == Step::kHand) {
            const Hand& h = hands_[size_t(step->which)];
            if (h.frames && h.frameMs && gone < uint32_t(h.frames) * h.loops * h.frameMs) {
                put(h.pictures[size_t((gone / h.frameMs) % std::min<uint32_t>(h.frames, 15))], h.dest);
            }
        }
        if (wipeHands_) {
            wipe(hands_[0].dest);
            wipe(hands_[1].dest);
            wipeHands_ = false;
        }
        if (step && step->kind == Step::kFlip && !step->turned && flipStepMs_ && flipSteps_ > 0) {
            // The frames of a turn lie in a strip to the left of the card's face, one shift apart.
            const int32_t at = std::min<int32_t>(int32_t(gone / flipStepMs_), flipSteps_ - 1);
            const int32_t away = step->faceUp ? flipSteps_ - 1 - at : at;
            Rect frame = step->face;
            frame.left -= int32_t(flipShift_) * away;
            frame.right -= int32_t(flipShift_) * away;
            put(frame, step->dest);
        }
        if (wipeShows_) {
            wipe(showPlace_[0]);
            wipe(showPlace_[1]);
            wipeShows_ = false;
        }
        for (const Shown& s : shown_) {
            if (s.fromScene) {
                Drawable scene{kPuzzleZ, nullptr, s.source, s.x, s.y};
                scene.background = true;
                e.draw(scene);
            } else {
                e.draw({kPuzzleZ, picture_, s.source, s.x, s.y});
            }
        }
    }

    std::string image_;
    bool thinks_ = false, againOnLuckyDraw_ = false, usesButtons_ = false;
    int firstSide_ = 1;
    uint8_t tieRule_ = 0;
    uint16_t cols_ = 0, rows_ = 0, dealRounds_ = 0, flipSteps_ = 0, flipShift_ = 0;
    uint32_t flipStepMs_ = 0;
    std::array<Rect, 2> turnSource_{}, turnDest_{}, showPlace_{};
    std::array<std::array<Rect, kMostCols>, kMostRows> faces_{};
    std::array<std::array<Rect, kMostCols>, 3> places_{};
    std::array<std::array<Rect, kMostCols>, 2> setMarkDest_{};
    std::array<Rect, kMostCols> buttons_{}, buttonsDown_{};
    Rect setMark_, exitSpot_;
    std::array<Hand, 2> hands_{};
    std::string buttonSound_, moveSound_, dealSound_, drawSound_;
    std::array<Voice, 2> voices_{};
    uint16_t endScene_ = kNoScene;
    SceneChange endChange_, exit_;
    int16_t wonFlag_ = kNoFlag;

    std::shared_ptr<const Surface> picture_;
    std::array<Board, 2> boards_{};
    std::array<std::array<bool, kMostCols>, kMostRows> onTable_{};
    int32_t left_ = 0, asked_ = -1, buttonDown_ = -1, buttonUp_ = -1;
    int turn_ = 1;
    std::deque<Step> steps_;
    std::vector<int32_t> recent_;
    std::vector<Shown> shown_;
    Stage stage_ = Stage::Waiting, afterSpeech_ = Stage::Waiting, afterPause_ = Stage::Waiting, afterSteps_ = Stage::Waiting;
    bool isOver_ = false, playerWon_ = false, cardsOut_ = false, endLogged_ = false, leaving_ = false, tookAny_ = false,
         firstDrawPass_ = false, animated_ = false, wipeHands_ = false, wipeShows_ = false;
    uint32_t pauseUntilMs_ = 0, stepSinceMs_ = 0, blinkSinceMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// A grid of tiles against the clock. Two clicks swap any two tiles; a swap that
// leaves three or more of a kind in a row or column scores, adds time, and
// replaces those tiles. The round is won on reaching the target score. When
// the time runs out the scores are shown and a new round starts.
//
// The record is the same in the first game known to use it (8) and in game 11.
// The steps below emulate game 11's:
// - New tiles are chosen at random among all kinds but the last, avoiding the
//   kind of the tile above and of the tile to the left.
// - Any two tiles can be swapped, neighbors or not. The first click picks a
//   tile and the second swaps; nothing shows which tile is picked.
// - After a swap the first tile is checked for a run, and on the next tick the
//   second.
// - A run of 3, 4 or 5 scores per tile, with a bonus score for 4 and 5 and
//   bonus time for each. The score never passes the target.
// - Matched tiles show for 800 ms, and longer while their sound plays; the sound
//   repeats until then.
// - The shuffle button redeals everything after 250 ms.
// - The round ends when the score reaches the target or when less than half a
//   second is left. The end sound plays, then after the record's two waits the
//   score screen shows, and then the game goes on (won) or starts again.
// The numbers and the score screen are placed as the original
// places them; how they then look has not been compared.
// The words shown when a round ends and the pattern the time is written in are
// the original's own text: they are read from the package.
// Without them the time is shown plainly and no words appear.
// The best five scores are kept while the game runs, as in the original.
class MatchPuzzle : public Puzzle {
public:
    void readWith(In& in, Engine& e) override {
        uncappedScore_ = e.has(Feature::matchUncappedScore);
        read(in);
    }
    // (As the original does: the blue arrow over a tile or the shuffle button. Games 6 to 9: the hand, 1.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || hasWon_ || stage_ != Stage::Playing) return -1;
        const int32_t shape = uncappedScore_ ? 1 : 22;
        if (shuffleSpot_.contains(x, y)) return shape;
        for (int32_t row = 0; row < rows_; ++row) {
            for (int32_t col = 0; col < cols_; ++col) {
                const int32_t left = cellLeft(col), top = cellTop(row);
                if (x >= left && x <= left + cellW_ && y >= top && y <= top + cellH_) return shape;
            }
        }
        return -1;
    }
    // (In game 11: once the round is won the way out shows no shape.)
    Rect exitArea() const override { return state == State::Run && !hasWon_ ? exitSpot_ : Rect{}; }
    void read(In& in) override {
        image_ = in.name();
        scoreImage_ = in.name();
        rows_ = in.s16();
        cols_ = in.s16();
        kinds_ = in.s16();
        shufflePressed_ = in.rect();
        for (Rect& r : tiles_) r = in.rect();
        in.skip(0x40);
        showsMatched_ = in.u8() != 0;
        in.skip(1);
        font_ = uint16_t(in.s16());
        // (Games 6 to 9: the word after the font picks the font's color, 0 its first letters, 1 its second-color
        // ones; game 8's one record says 0.)
        const int16_t color = in.s16();
        secondColor_ = uncappedScore_ && color == 1;
        label_ = in.name();
        for (std::string& n : names_) n = in.name();
        in.skip(132);
        showsNumbers_ = in.u8() != 0;
        limitSeconds_ = in.s16();
        target_ = in.s32();
        perTile_ = in.s16();
        matchedTile_ = in.rect();
        timeFor3_ = in.s16();
        scoreFor4_ = in.s16();
        timeFor4_ = in.s16();
        scoreFor5_ = in.s16();
        timeFor5_ = in.s16();
        gridX_ = in.s16();
        gridY_ = in.s16();
        rowGap_ = in.s16();
        colGap_ = in.s16();
        labelArea_ = in.rect();
        shuffleSpot_ = in.rect();
        goalArea_ = in.rect();
        scoreArea_ = in.rect();
        timeArea_ = in.rect();
        nameArea_ = in.rect();
        matchedArea_ = in.rect();
        for (int32_t& v : scoreScreen_) v = in.s32();
        scoreScreenSeconds_ = in.s16();
        matchSound_.readNormal(in);
        shuffleSound_.readNormal(in);
        clickSound_.readNormal(in);
        won_.read(in);
        beforeScreenSeconds_ = in.s16();
        endSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        if (rows_ < 1 || rows_ > kMostRows || cols_ < 1 || cols_ > kMostCols || kinds_ < 2 || kinds_ > int16_t(tiles_.size()) + 1) {
            throw Error("matching board is larger than the record has room for");
        }
        cellW_ = std::max(tiles_[0].width() - 1, 1);
        cellH_ = std::max(tiles_[0].height() - 1, 1);
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || hasWon_ || stage_ != Stage::Playing || checkFirst_ || checkSecond_) return false;
        const uint32_t now = e.totalTimeMs();
        if (shuffleSpot_.contains(x, y)) {
            play(e, shuffleSound_);
            shuffleAtMs_ = now + 250;
            stage_ = Stage::Shuffling;
            return true;
        }
        for (int32_t row = 0; row < rows_; ++row) {
            for (int32_t col = 0; col < cols_; ++col) {
                const int32_t left = cellLeft(col), top = cellTop(row);
                if (x < left || x > left + cellW_ || y < top || y > top + cellH_) continue;
                play(e, clickSound_);
                if (picksFirst_) {
                    first_ = {row, col};
                } else {
                    std::swap(cell(first_.row, first_.col).kind, cell(row, col).kind);
                    second_ = {row, col};
                    checkFirst_ = checkSecond_ = true;
                }
                picksFirst_ = !picksFirst_;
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
            scorePicture_ = scoreImage_.empty() ? nullptr : e.resources().image(scoreImage_);
            timePattern_ = e.programText("match", "time_format");
            wonText_ = e.programText("match", "won");
            timeUpText_ = e.programText("match", "time_up");
            hasWon_ = leaving_ = false;
            rounds_ = 0;
            startRound(e, now);
            state = State::Run;
            draw(e);
            return;
        }
        if (state == State::Trigger) {
            e.stopSound(matchSound_.channel);
            e.stopSound(shuffleSound_.channel);
            e.stopSound(clickSound_.channel);
            e.stopSound(endSound_.channel);
            if (leaving_) exit_.apply(e);
            else if (hasWon_) won_.apply(e);
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Playing: {
                if (checkFirst_ || checkSecond_) {
                    const Place at = checkFirst_ ? first_ : second_;
                    (checkFirst_ ? checkFirst_ : checkSecond_) = false;
                    if (check(at.row, at.col)) {
                        stage_ = Stage::Matched;
                        untilMs_ = now + 800;
                        shownKind_ = cell(at.row, at.col).kind;
                        e.log("match: run found, score " + std::to_string(score_));
                        showsKind_ = true;
                    }
                    break;
                }
                // The time is worked out as the original does, without a sign: once the deadline has
                // passed it reads as a very long time, so the end is caught in the half second before.
                const uint32_t left = deadlineMs_ - now;
                if (limitSeconds_ != 0) timeText_ = twoNumbers(timePattern_, left / 60000 % 60, left / 1000 % 60);
                if ((limitSeconds_ > 0 && left < 500) || score_ >= target_) {
                    stage_ = Stage::Ended;
                    if (score_ >= target_) {
                        timeText_ = wonText_;
                        hasWon_ = true;
                        e.log("match: won");
                    } else {
                        timeText_ = timeUpText_;
                        e.log("match: time up");
                    }
                }
                break;
            }
            case Stage::Ended:
                if (endSound_.name != "NO SOUND") endSound_.play(e);
                untilMs_ = now + uint32_t(std::max<int16_t>(beforeScreenSeconds_, 0)) * 1000;
                stage_ = Stage::BeforeScreen;
                // (Game 8: with no time limit a won round ends at once, without the score screen.)
                if (uncappedScore_ && limitSeconds_ == 0 && hasWon_) state = State::Trigger;
                break;
            case Stage::Matched:
                if (now >= untilMs_ && !e.soundPlaying(matchSound_.channel)) {
                    stage_ = Stage::Playing;
                    showsKind_ = false;
                    for (int32_t row = 0; row < rows_; ++row) {
                        for (int32_t col = 0; col < cols_; ++col) {
                            if (cell(row, col).matched) deal(e, row, col);
                        }
                    }
                } else if (!e.soundPlaying(matchSound_.channel) && matchSound_.name != "NO SOUND") {
                    matchSound_.play(e);
                }
                break;
            case Stage::Shuffling:
                if (now >= shuffleAtMs_) {
                    dealAll(e);
                    e.log("match: shuffled");
                    stage_ = Stage::Playing;
                }
                break;
            case Stage::BeforeScreen:
                if (now >= untilMs_) stage_ = Stage::ScreenNext;
                break;
            case Stage::ScreenNext:
                if (!e.soundPlaying(endSound_.channel)) e.stopSound(endSound_.channel);
                untilMs_ = now + uint32_t(std::max<int16_t>(scoreScreenSeconds_, 0)) * 1000;
                stage_ = Stage::Screen;
                break;
            case Stage::Screen:
                if (now < untilMs_) break;
                {
                    // The score takes its place among the best five.
                    int32_t placing = score_;
                    for (int i = 0; i < 5; ++i) {
                        int32_t& best = e.remembered(kBest + std::to_string(i));
                        if (best < placing) std::swap(best, placing);
                    }
                }
                if (hasWon_) state = State::Trigger;
                else startRound(e, now);
                break;
        }
        draw(e);
    }



private:
    enum class Stage { Playing, Ended, Matched, Shuffling, ScreenNext, BeforeScreen, Screen };
    struct Cell {
        int16_t kind = 0;
        bool matched = false;
    };
    struct Place {
        int32_t row = 0, col = 0;
    };
    static constexpr int16_t kMostRows = 10, kMostCols = 10;
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr const char* kBest = "match best score ";

    Cell& cell(int32_t row, int32_t col) { return cells_[size_t(row * cols_ + col)]; }
    int32_t cellLeft(int32_t col) const { return col * (colGap_ + cellW_) + gridX_; }
    int32_t cellTop(int32_t row) const { return row * (rowGap_ + cellH_) + gridY_; }
    static void play(Engine& e, const SoundRef& s) {
        if (s.name != "NO SOUND" && !e.soundPlaying(s.channel)) s.play(e);
    }

    // Writes two numbers into a pattern from the game's own text. Only "%d", "%u" and those with a
    // width are understood, which is all the original uses; anything else in the pattern is copied.
    // With no pattern, the numbers are shown as minutes and seconds in the plainest way.
    static std::string twoNumbers(const std::string& pattern, uint32_t a, uint32_t b) {
        char number[16];
        if (pattern.empty()) {
            std::snprintf(number, sizeof number, "%u:%02u", unsigned(a), unsigned(b));
            return number;
        }
        std::string out;
        int used = 0;
        for (size_t i = 0; i < pattern.size(); ++i) {
            if (pattern[i] != '%') {
                out.push_back(pattern[i]);
                continue;
            }
            size_t j = i + 1;
            int width = 0;
            while (j < pattern.size() && pattern[j] >= '0' && pattern[j] <= '9') width = width * 10 + (pattern[j++] - '0');
            if (j < pattern.size() && (pattern[j] == 'd' || pattern[j] == 'u') && used < 2) {
                std::snprintf(number, sizeof number, "%*u", std::min(width, 9), unsigned(used == 0 ? a : b));
                out += number;
                ++used;
                i = j;
            } else {
                out.push_back('%');
            }
        }
        return out;
    }

    void startRound(Engine& e, uint32_t now) {
        ++rounds_;
        score_ = 0;
        checkFirst_ = checkSecond_ = showsKind_ = false;
        picksFirst_ = true;
        deadlineMs_ = now + uint32_t(std::max<int16_t>(limitSeconds_, 0)) * 1000;
        timeText_.clear();
        cells_.assign(size_t(rows_ * cols_), Cell{});
        dealAll(e);
        stage_ = Stage::Playing;
    }

    void dealAll(Engine& e) {
        for (int32_t row = 0; row < rows_; ++row) {
            for (int32_t col = 0; col < cols_; ++col) deal(e, row, col);
        }
    }

    // A new tile: any kind but the last, and not the kind above or to the left.
    void deal(Engine& e, int32_t row, int32_t col) {
        int16_t kind;
        do {
            kind = int16_t(krol::UniformInt<int32_t>(0, kinds_ - 2)(e.random()));
        } while ((row > 0 && cell(row - 1, col).kind == kind) || (col > 0 && cell(row, col - 1).kind == kind));
        cell(row, col) = {kind, false};
    }


    void reward(int32_t length) {
        score_ += perTile_ * length;
        if (length == 3) {
            deadlineMs_ += uint32_t(timeFor3_) * 1000;
        } else if (length == 4) {
            score_ += scoreFor4_;
            deadlineMs_ += uint32_t(timeFor4_) * 1000;
        } else {
            score_ += scoreFor5_;
            deadlineMs_ += uint32_t(timeFor5_) * 1000;
        }
    }

    // Looks for a run through a tile, upright and level; marks and rewards what it finds.
    bool check(int32_t row, int32_t col) {
        const int16_t kind = cell(row, col).kind;
        const RunSpan run = runSpan(row, col, rows_, cols_, [&](int32_t r, int32_t c) { return cell(r, c).kind == kind; });
        const int32_t up = run.up, down = run.down, left = run.left, right = run.right;
        bool found = false;
        if (down - up >= 2) {
            found = true;
            for (int32_t r = up; r <= down; ++r) cell(r, col).matched = true;
            if (uncappedScore_) {
                // (Game 8: a run down and up is rewarded by the run across's span for its 3-run time, and by its own
                // for the 4 and 5 runs: so a lone run of 3 down adds no time.)
                score_ += perTile_ * (down - up + 1);
                if (right - left == 2) {
                    deadlineMs_ += uint32_t(timeFor3_) * 1000;
                } else if (down - up == 3) {
                    score_ += scoreFor4_;
                    deadlineMs_ += uint32_t(timeFor4_) * 1000;
                } else if (down - up == 4) {
                    score_ += scoreFor5_;
                    deadlineMs_ += uint32_t(timeFor5_) * 1000;
                }
            } else {
                reward(down - up + 1);
            }
        }
        if (right - left >= 2) {
            found = true;
            for (int32_t c = left; c <= right; ++c) cell(row, c).matched = true;
            reward(right - left + 1);
        }
        // (Game 8's score is not held at the target.)
        if (!uncappedScore_ && score_ > target_) score_ = target_;
        return found;
    }

    void write(Engine& e, const std::string& text, int32_t x, int32_t y) {
        if (text.empty()) return;
        auto it = written_.find(text);
        if (it == written_.end()) {
            const Fonts& fonts = e.fonts();
            Surface s(std::max(fonts.width(font_, text), 1), std::max((fonts.letterHeight(font_) + 3), 1), 0);
            std::string shown = text;
            if (secondColor_) {
                const std::vector<std::string> lines = fonts.wrap(font_, "<c1>" + text, 1 << 20);
                if (!lines.empty()) shown = lines[0];
            }
            fonts.draw(s, font_, 0, 0, shown, s.bounds());
            if (written_.size() > 400) written_.clear();
            it = written_.emplace(text, std::make_shared<const Surface>(std::move(s))).first;
        }
        e.draw({kPuzzleZ + 1, it->second, it->second->bounds(), x, y});
    }

    // Text in an area sits at the area's left edge with its foot on the area's bottom edge.
    void writeIn(Engine& e, const std::string& text, const Rect& area) {
        if (area.empty()) return;
        write(e, text, area.left, area.bottom - 1 - (e.fonts().letterHeight(font_) + 3));
    }

    void draw(Engine& e) {
        if (!picture_) return;
        if (stage_ == Stage::Screen) {
            if (scorePicture_) e.draw({kPuzzleZ, scorePicture_, scorePicture_->bounds(), 0, 0});
            if (!showsNumbers_) return;
            // The round's score, then the best five, one under the other. The original works these
            // places out from the record's four numbers, a row height of the width of a "T" plus 13,
            // and the viewport's corner counted twice; the same sums are done here.
            const Rect& view = e.boot().viewport;
            const int32_t row = e.fonts().width(font_, "T") + 13, line = (e.fonts().letterHeight(font_) + 3);
            write(e, std::to_string(score_), scoreScreen_[0] + view.left, scoreScreen_[1] - 6 + row + view.top - line);
            int32_t foot = scoreScreen_[3] - 16 + row;
            for (int i = 0; i < 5; ++i) {
                foot += row;
                write(e, std::to_string(e.remembered(kBest + std::to_string(i))), scoreScreen_[2] + view.left, foot + view.top - line);
            }
            return;
        }
        if (stage_ == Stage::Shuffling && !shufflePressed_.empty()) {
            e.draw({kPuzzleZ, picture_, shufflePressed_, shuffleSpot_.left, shuffleSpot_.top});
        }
        for (int32_t row = 0; row < rows_; ++row) {
            for (int32_t col = 0; col < cols_; ++col) {
                const Cell& c = cell(row, col);
                e.draw({kPuzzleZ, picture_, c.matched ? matchedTile_ : tiles_[size_t(c.kind)], cellLeft(col), cellTop(row)});
            }
        }
        if (!showsNumbers_) return;
        writeIn(e, label_, labelArea_);
        writeIn(e, std::to_string(target_), goalArea_);
        writeIn(e, std::to_string(score_), scoreArea_);
        if (limitSeconds_ > 0) writeIn(e, timeText_, timeArea_);
        if (showsMatched_ && showsKind_) {
            if (shownKind_ >= 0 && size_t(shownKind_) < names_.size()) writeIn(e, names_[size_t(shownKind_)], nameArea_);
            if (!matchedArea_.empty()) e.draw({kPuzzleZ, picture_, tiles_[size_t(shownKind_)], matchedArea_.left, matchedArea_.top});
        }
    }

    std::string image_, scoreImage_, label_;
    int16_t rows_ = 0, cols_ = 0, kinds_ = 0, limitSeconds_ = 0, perTile_ = 0;
    int16_t timeFor3_ = 0, scoreFor4_ = 0, timeFor4_ = 0, scoreFor5_ = 0, timeFor5_ = 0;
    int16_t gridX_ = 0, gridY_ = 0, rowGap_ = 0, colGap_ = 0, scoreScreenSeconds_ = 0, beforeScreenSeconds_ = 0;
    int32_t target_ = 0, cellW_ = 1, cellH_ = 1;
    uint16_t font_ = 0;
    bool secondColor_ = false;  // (games 6 to 9) the record's color word is 1 (see read)
    bool showsMatched_ = false, showsNumbers_ = false;
    std::array<Rect, 26> tiles_{};
    std::array<std::string, 26> names_{};
    Rect shufflePressed_, matchedTile_, labelArea_, shuffleSpot_, goalArea_, scoreArea_, timeArea_, nameArea_, matchedArea_, exitSpot_;
    std::array<int32_t, 4> scoreScreen_{};
    SoundRef matchSound_, shuffleSound_, clickSound_, endSound_;
    Outcome won_, exit_;

    std::shared_ptr<const Surface> picture_, scorePicture_;
    std::map<std::string, std::shared_ptr<const Surface>> written_;
    std::vector<Cell> cells_;
    Stage stage_ = Stage::Playing;
    Place first_, second_;
    bool picksFirst_ = true, checkFirst_ = false, checkSecond_ = false, showsKind_ = false, hasWon_ = false, leaving_ = false;
    int16_t shownKind_ = 0;
    int32_t score_ = 0, rounds_ = 0;
    uint32_t deadlineMs_ = 0, untilMs_ = 0, shuffleAtMs_ = 0;
    bool uncappedScore_ = false;  // (game 8's rules: see readWith and check)
    std::string timeText_, timePattern_, wonText_, timeUpText_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    int32_t longestRun(const std::vector<int16_t>& kinds, int32_t row, int32_t col) const;
#endif
};

// Cards laid face down in pairs. Turning two that match leaves them showing; two
// that differ turn back after a moment. Won when enough pairs are found within
// the allowed number of tries, lost when the tries run out first.
//
// This emulates what the original of the first game on this engine
// version does, step for step:
// - Faces are dealt two at a time: the next empty place gets a face not yet
//   used (any face once all are used), and its twin goes to an empty place
//   chosen at random, on the same page unless the record lets pairs span pages.
// - A card answers only within 3 pixels inside its edges.
// - Every second card counts as a try, matching or not.
// - The record carries sounds, each with an optional caption: one for the first
//   card, one for the second, five remarks for a match, ten for a mismatch (one
//   of which is also what plays on losing) and ten for winning. One of those
//   that are present is chosen at random.
// A change of page plays the interface's click (see tap). The random choices are equivalent, not the same sequence
// as the original's.
class MemoryPuzzle : public Puzzle {
public:
    // later: the record of the version after game 11, whose two outcomes give their flag's
    // value in one byte where the earlier record has two.
    // threePages: game 9's record (`memory/index-table`, 1388 bytes): three
    // fixed pages of 6 x 4 places and 36 faces; a match sound, a mismatch sound and a solve sound in place of the
    // remarks; no tries, no lost outcome, no words, no way out of its own; the hand (1) over a card or a page mark;
    // won when the pairs found reach the needed count, the solve sound heard out, then the won outcome.
    explicit MemoryPuzzle(bool byteFlagValue = false, bool threePages = false) : byteFlagValue_(byteFlagValue), threePages_(threePages) {}
    // (As the original does for this puzzle: the glass, lit, over a card that can be turned or a page mark.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Playing || isWon_ || isLost_) return -1;
        const int32_t shape = threePages_ ? 1 : 0;
        if (threePages_ && turningBack_) return -1;
        if (hasPageMarks_) {
            for (int32_t to = 0; to < kMostPages; ++to) {
                if (pageSpots_[size_t(page_)][size_t(to)].contains(x, y)) return shape;
            }
        }
        for (int32_t i = 0; i < perPage_; ++i) {
            const Rect& r = places_[size_t(i)];
            if (x < r.left + 3 || x > r.right - 1 - 3 || y < r.top + 3 || y > r.bottom - 1 - 3) continue;
            const Card& card = cards_[size_t(page_ * perPage_ + i)];
            if (!card.showing && !card.matched) return shape;
        }
        return -1;
    }
    void read(In& in) override { throw Error("memory puzzle read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        image_ = in.name();
        faces_.assign(threePages_ ? 36 : 12, Rect{});
        for (Rect& r : faces_) r = in.rect();
        if (threePages_) {
            for (Rect& r : pageMarks_) r = in.rect();
            for (Rect& r : places_) r = in.rect();
            pageMarkDest_ = in.rect();
            for (auto& row : pageSpots_) {
                for (Rect& r : row) r = in.rect();
            }
            turnBackMs_ = in.u32();
            const int32_t facesPercent = in.s32(), neededPercent = in.s32();
            pointerToCorner_ = in.u8() != 0;  // (+0x4bd: see execute)
            acrossPages_ = in.u8() != 0;
            pages_ = kMostPages;
            perPage_ = 24;
            hasPageMarks_ = true;
            mostTries_ = 0;
            faceKinds_ = std::min(std::max(int32_t(double(facesPercent) / 100.0 * 36.0), 4), 36);
            needed_ = std::min(std::max(int32_t(double(neededPercent) / 100.0 * 36.0), 2), 36);
            matchSound_.readNormal(in);
            mismatchSound_.readNormal(in);
            readOutcome(in, won_, false);
            solveSound_.readNormal(in);
            return;
        }
        for (Rect& r : pageMarks_) r = in.rect();
        for (Rect& r : places_) r = in.rect();
        pageMarkDest_ = in.rect();
        for (auto& row : pageSpots_) {
            for (Rect& r : row) r = in.rect();
        }
        turnBackMs_ = in.u32();
        const int32_t facesPercent = in.s32(), neededPercent = in.s32(), neededCount = in.s32();
        mostTries_ = in.s32();
        pointerToCorner_ = in.u8() != 0;  // (the start puts the pointer at the corner: see execute)
        acrossPages_ = in.u8() != 0;
        pages_ = in.s32();
        const int32_t wide = in.s32(), tall = in.s32(), facesWide = in.s32(), facesTall = in.s32();
        hasPageMarks_ = in.u8() != 0;
        // The original refuses a record beyond these sizes.
        if (pages_ < 1 || pages_ > kMostPages || wide < 1 || wide > 6 || tall < 1 || tall > 4 || facesWide < 1 ||
            facesWide > 6 || facesTall < 1 || facesTall > 2) {
            throw Error("memory puzzle is larger than the original allows");
        }
        perPage_ = wide * tall;
        const int32_t all = perPage_ * pages_, faceCount = facesWide * facesTall;
        faceKinds_ = std::min(std::max(int32_t(double(facesPercent) / 100.0 * double(faceCount)), 4), faceCount);
        needed_ = neededPercent == -1 ? neededCount : int32_t(double(neededPercent) / 100.0 * double(all / 2));
        needed_ = std::min(std::max(needed_, 2), all / 2);
        if (pages_ == 1) acrossPages_ = false;
        for (Remark& r : remarks_) {
            r.sound.readNormal(in);
            r.caption = e.text(in.name(kRemarkSize - 49));
        }
        readOutcome(in, won_, byteFlagValue_);
        readOutcome(in, lost_, byteFlagValue_);
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Playing || isWon_ || isLost_) return false;
        if (hasPageMarks_) {
            for (int32_t to = 0; to < kMostPages; ++to) {
                if (!pageSpots_[size_t(page_)][size_t(to)].contains(x, y)) continue;
                page_ = std::min(to, pages_ - 1);
                // (Games 10 to 12: a change of page plays channel 23 again, the interface's
                // click.)
                if (!threePages_ && e.has(Feature::memoryPageChangeClick)) e.replayChannel(23);
                return true;
            }
        }
        for (int32_t i = 0; i < perPage_; ++i) {
            const Rect& r = places_[size_t(i)];
            // Edges as stored are the last pixel inside; the card answers 3 pixels in from them.
            if (x < r.left + 3 || x > r.right - 1 - 3 || y < r.top + 3 || y > r.bottom - 1 - 3) continue;
            Card& card = cards_[size_t(page_ * perPage_ + i)];
            if (card.showing || card.matched) continue;
            turn(e, card);
            return true;
        }
        return false;
    }


    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            // (Games 8, 9, 11 and 12: with the record's byte set (every record) the start puts the pointer at the
            // screen's top-left corner and its shape back to the plain arrow (the held item's, with one in hand); here
            // the shape follows from the puzzle's own pointer each frame, and the platform makes the move where it has
            // a pointer to move.)
            if (pointerToCorner_) e.askPointerJumpToCorner();
            picture_ = e.resources().image(image_);
            deal(e);
            page_ = 0;
            tries_ = found_ = 0;
            first_ = second_ = nullptr;
            turningBack_ = isWon_ = isLost_ = false;
            stage_ = Stage::Playing;
            said_ = -1;
            state = State::Run;
            draw(e);
            return;
        }
        if (state == State::Trigger) {
            if (isWon_) won_.apply(e);
            else if (isLost_) lost_.apply(e);
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Playing:
                if (turningBack_ && now > turnBackAtMs_) {
                    first_->showing = second_->showing = false;
                    first_ = second_ = nullptr;
                    turningBack_ = false;
                }
                if (isWon_) stage_ = Stage::Won;
                if (isLost_) stage_ = Stage::Lost;
                break;
            case Stage::Won:
            case Stage::Lost:
                if (threePages_) {
                    // (Game 9: the solve sound heard out, then the won outcome.)
                    solveSound_.play(e);
                    stage_ = Stage::LastRemark;
                    break;
                }
                said_ = stage_ == Stage::Won ? say(e, kWinRemarks, 10) : say(e, kMismatchRemarks, 10);
                if (said_ == -1) state = State::Trigger;
                else stage_ = Stage::LastRemark;
                break;
            case Stage::LastRemark:
                if (threePages_) {
                    if (silentName(solveSound_.name) || !e.soundPlaying(solveSound_.channel)) state = State::Trigger;
                    break;
                }
                if (!e.soundPlaying(remarks_[size_t(said_)].sound.channel)) state = State::Trigger;
                break;
        }
        draw(e);
    }


private:
    enum class Stage { Playing, Won, Lost, LastRemark };
    struct Card {
        int32_t face = -1;
        bool showing = false, matched = false;
    };
    struct Remark {
        SoundRef sound;
        std::string caption;
    };
    static constexpr int32_t kMostPages = 3;
    static constexpr size_t kRemarkSize = 0xb6;
    // Where each group of remarks starts among the record's 27.
    static constexpr size_t kFirstCard = 0, kSecondCard = 1, kMatchRemarks = 2, kMismatchRemarks = 7, kWinRemarks = 17;
    static constexpr int32_t kPuzzleZ = 100;

    // An outcome whose flag value takes two bytes.
    static void readOutcome(In& in, Outcome& out, bool byteFlagValue) {
        out.change = readSceneChange(in);
        in.skip(2);
        out.flag.label = in.s16();
        out.flag.value = byteFlagValue ? in.u8() : uint8_t(in.u16());
    }
    bool byteFlagValue_ = false;

    int32_t roll(Engine& e, int32_t below) { return krol::UniformInt<int32_t>(0, below - 1)(e.random()); }

    int32_t nextFace(Engine& e, std::vector<bool>& used) {
        if (std::find(used.begin(), used.end(), false) == used.end()) return roll(e, faceKinds_);
        for (;;) {
            const int32_t face = roll(e, faceKinds_);
            if (used[size_t(face)]) continue;
            used[size_t(face)] = true;
            return face;
        }
    }

    void deal(Engine& e) {
        const int32_t all = perPage_ * pages_;
        cards_.assign(size_t(all), Card{});
        std::vector<bool> used(size_t(faceKinds_), false);
        for (int32_t i = 0; i < all; ++i) {
            if (cards_[size_t(i)].face != -1) continue;
            cards_[size_t(i)].face = nextFace(e, used);
            // The twin goes to an empty place on the same page, or anywhere if pairs may span pages.
            const int32_t from = acrossPages_ ? 0 : i / perPage_ * perPage_, span = acrossPages_ ? all : perPage_;
            for (;;) {
                Card& twin = cards_[size_t(from + roll(e, span))];
                if (twin.face != -1) continue;
                twin.face = cards_[size_t(i)].face;
                break;
            }
        }
    }

    void turn(Engine& e, Card& card) {
        if ((first_ && second_) || turningBack_) return;
        card.showing = true;
        if (threePages_) {
            // (Game 9: a card turned replays channel 23, the interface click's channel, with no sound of the record's
            // own. The second card: the match or the mismatch sound.)
            e.replayChannel(23);
            if (!first_) {
                first_ = &card;
                return;
            }
            second_ = &card;
            if (first_->face == second_->face) {
                ++found_;
                first_->matched = second_->matched = true;
                first_ = second_ = nullptr;
                matchSound_.play(e);
                if (found_ >= needed_) isWon_ = true;
            } else {
                mismatchSound_.play(e);
                turnBackAtMs_ = e.totalTimeMs() + turnBackMs_;
                turningBack_ = true;
            }
            return;
        }
        if (!first_) {
            first_ = &card;
            play(e, kFirstCard);
            return;
        }
        play(e, kSecondCard);
        second_ = &card;
        ++tries_;
        if (first_->face == second_->face) {
            ++found_;
            first_->matched = second_->matched = true;
            first_ = second_ = nullptr;
            judge();
            if (!isWon_) say(e, kMatchRemarks, 5);
        } else {
            judge();
            if (!isLost_) say(e, kMismatchRemarks, 10);
            turnBackAtMs_ = e.totalTimeMs() + turnBackMs_;
            turningBack_ = true;
        }
    }

    void judge() {
        if (found_ >= needed_ && tries_ <= mostTries_) isWon_ = true;
        else if (found_ < needed_ && tries_ >= mostTries_) isLost_ = true;
    }

    void play(Engine& e, size_t remark) {
        const Remark& r = remarks_[remark];
        if (r.sound.name != "NO SOUND") r.sound.play(e);
        if (!r.caption.empty()) e.showSpoken(r.caption);
    }

    // Plays one of a group of remarks, chosen at random among those that have a sound.
    // Returns which, or -1 if the group has none.
    int32_t say(Engine& e, size_t first, int32_t count) {
        bool any = false;
        for (int32_t i = 0; i < count; ++i) any = any || remarks_[first + size_t(i)].sound.name != "NO SOUND";
        if (!any) return -1;
        for (;;) {
            const size_t pick = first + size_t(roll(e, count));
            if (remarks_[pick].sound.name == "NO SOUND") continue;
            play(e, pick);
            return int32_t(pick);
        }
    }

    void draw(Engine& e) {
        if (!picture_) return;
        if (hasPageMarks_) e.draw({kPuzzleZ, picture_, pageMarks_[size_t(page_)], pageMarkDest_.left, pageMarkDest_.top});
        for (int32_t i = 0; i < perPage_; ++i) {
            const Card& card = cards_[size_t(page_ * perPage_ + i)];
            // A card that is face down is simply the scene's own picture.
            if (!card.showing && !card.matched) continue;
            if (card.face < 0 || size_t(card.face) >= faces_.size()) continue;
            e.draw({kPuzzleZ, picture_, faces_[size_t(card.face)], places_[size_t(i)].left, places_[size_t(i)].top});
        }
    }

    bool threePages_ = false;
    SoundRef matchSound_, mismatchSound_, solveSound_;  // (form 9)
    std::string image_;
    std::vector<Rect> faces_;
    std::array<Rect, kMostPages> pageMarks_{};
    std::array<Rect, 24> places_{};
    Rect pageMarkDest_;
    std::array<std::array<Rect, kMostPages>, kMostPages> pageSpots_{};  // [page shown][page to go to]
    uint32_t turnBackMs_ = 0;
    int32_t mostTries_ = 0, pages_ = 1, perPage_ = 0, faceKinds_ = 0, needed_ = 0;
    bool acrossPages_ = false, hasPageMarks_ = false;
    bool pointerToCorner_ = false;  // the start puts the pointer at the screen's top-left corner
    std::array<Remark, 27> remarks_{};
    Outcome won_, lost_;

    std::shared_ptr<const Surface> picture_;
    std::vector<Card> cards_;
    Card* first_ = nullptr;
    Card* second_ = nullptr;
    int32_t page_ = 0, tries_ = 0, found_ = 0, said_ = -1;
    bool turningBack_ = false, isWon_ = false, isLost_ = false;
    uint32_t turnBackAtMs_ = 0;
    Stage stage_ = Stage::Playing;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Bul: a board game for two on a ring of cells. Each side has one piece on
// the board, moving in opposite directions by throws of four corn dice, and
// spare pieces waiting. Landing on the other piece captures it. A side gets
// two throws a turn and may pass the second. Whoever captures all the other's
// pieces wins.
//
// This emulates what the original of the first game on this engine
// version does, step for step:
// - A throw is four dice, each marked or not; the move is the number marked,
//   and none marked counts as five.
// - The piece moves a cell at a time, 200 ms apart (400 for an opponent played
// by the computer), after a wait of 800 ms (1000) from the button.
// - After a capture the board is set up again and the player always moves next.
// - An opponent played by the computer always throws first; for the second throw
//   it passes by position if the record says so (when the gap ahead of it is
//   more than five cells), otherwise on the toss of a coin. It presses the
//   button for 300 ms; the player's press shows for 250.
// - While the original's opponent is moving nothing can be clicked, the exit
//   included, and nothing can be clicked while someone is speaking.
// - Each side has spoken lines for: the start, passing, starting a turn, ending
//   a turn, capturing, winning and giving up. One of those present is chosen
//   at random, and the game waits for it to finish.
// How spare and captured pieces are laid out follows the original's
// drawing of the board.
// The random choices are equivalent, not the same sequence as the original's.
class BulPuzzle : public Puzzle {
public:
    // early: game 6's record (`bul/index-table`, 1689 bytes): no player-count
    // or pass-rule bytes and no spoken lines; a capture sound for each side, separate solved and lost outcomes, each
    // with its wait (x 3000 ms) and sound. No computer player: the player throws and passes for both sides. The move
    // sound once at the end of a move, heard out before the next turn; a capture shown 1000 ms; the way out takes the
    // lost outcome; the hand (1) over the buttons.
    explicit BulPuzzle(bool noComputerPlayer = false) : noComputerPlayer_(noComputerPlayer) {}
    // (As the original does: the blue arrow over a button. In game 11: no shape at all, the exit's included, while the
    // dice roll, or in a one-player game from the second phase on.)
    bool shapesWithheld() const { return stage_ == Stage::Throw || (!twoPlayers_ && phase_ >= 2); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || shapesWithheld()) return -1;
        const int32_t shape = noComputerPlayer_ ? 1 : 22;
        const Rect& roll = buttonDest_[kRoll];
        const Rect& pass = buttonDest_[kPass];
        if (x >= roll.left && x < roll.right && y >= roll.top - 5 && y < roll.bottom + 5) return shape;
        if ((phase_ == 1 || phase_ == 3) && x >= pass.left + 10 && x < pass.right - 10 && y >= pass.top + 5 && y < pass.bottom + 5) return shape;
        return buttonDest_[kReset].contains(x, y) ? shape : -1;
    }
    Rect exitArea() const override { return state == State::Run && !shapesWithheld() ? exitSpot_ : Rect{}; }
    void read(In& in) override {
        image_ = in.name();
        cells_ = in.u16();
        pieces_ = in.u16();
        in.skip(2);  // throws a turn; the original always allows two
        if (noComputerPlayer_) {
            twoPlayers_ = true;  // (both sides played by the player)
        } else {
            twoPlayers_ = in.u8() != 0;
            passByPosition_ = in.u8() != 0;
        }
        start_[0] = in.u16();
        start_[1] = in.u16();
        for (auto& side : diceDest_) {
            for (Rect& r : side) r = in.rect();
        }
        for (Rect& r : cellDest_) r = in.rect();
        for (Rect& r : barracksDest_[0]) r = in.rect();
        for (Rect& r : jailDest_[0]) r = in.rect();
        for (Rect& r : barracksDest_[1]) r = in.rect();
        for (Rect& r : jailDest_[1]) r = in.rect();
        for (Rect& r : buttonDest_) r = in.rect();
        for (Rect& r : lightDest_) r = in.rect();
        for (auto& variant : diceSource_) {
            for (Rect& r : variant) r = in.rect();  // unmarked, marked
        }
        for (Rect& r : pieceSource_) r = in.rect();
        for (Rect& r : capturingSource_) r = in.rect();
        for (Rect& r : barracksSource_) r = in.rect();
        for (Rect& r : jailSource_) r = in.rect();
        for (Rect& r : buttonSource_) r = in.rect();
        for (Rect& r : lightSource_) r = in.rect();
        passDisabledSource_ = in.rect();
        moveSound_.readNormal(in);
        if (noComputerPlayer_) {
            for (SoundRef& s : captureSound_) s.readNormal(in);
            for (SoundRef& s : buttonSound_) s.readNormal(in);
            solvedEnd_.read(in);
            solveDelay_ = in.u16();
            solveSound_.readNormal(in);
            lostEnd_.read(in);
            loseDelay_ = in.u16();
            loseSound_.readNormal(in);
            exitSpot_ = in.rect();
            if (cells_ < 2 || cells_ > kMostCells || pieces_ < 1 || pieces_ > kMostSpare + 1 || start_[0] < 1 || start_[0] > cells_ ||
                start_[1] < 1 || start_[1] > cells_) {
                throw Error("Bul board is not one this engine can lay out");
            }
            return;
        }
        for (SoundRef& s : buttonSound_) s.readNormal(in);
        for (Voice& v : voices_) {
            v.channel = in.u16();
            v.volume = in.u16();
            in.skip(2);
            for (std::string& name : v.lines) name = in.name();
        }
        finished_ = readSceneChange(in);
        in.skip(2);
        wonFlag_.label = in.s16();
        wonFlag_.value = in.u8();
        lostFlag_.label = in.s16();
        lostFlag_.value = in.u8();
        givenUp_.read(in);
        exitSpot_ = in.rect();
        if (cells_ < 2 || cells_ > kMostCells || pieces_ < 1 || pieces_ > kMostSpare + 1 || start_[0] < 1 || start_[0] > cells_ ||
            start_[1] < 1 || start_[1] > cells_) {
            throw Error("Bul board is not one this engine can lay out");
        }
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        // Nothing responds while a button shows pressed, or while the original's opponent has the move.
        if (state != State::Run || pressed_ || (!twoPlayers_ && phase_ >= 2)) return false;
        int button = -1;
        bool leaving = false;
        const Rect& roll = buttonDest_[kRoll];
        const Rect& pass = buttonDest_[kPass];
        if (x >= roll.left && x < roll.right && y >= roll.top - 5 && y < roll.bottom + 5) {
            button = kRoll;
        } else if ((phase_ == 1 || phase_ == 3) && x >= pass.left + 10 && x < pass.right - 10 && y >= pass.top + 5 &&
                   y < pass.bottom + 5) {
            button = kPass;
        } else if (buttonDest_[kReset].contains(x, y)) {
            button = kReset;
        } else if (exitSpot_.contains(x, y)) {
            leaving = true;
        } else {
            return false;
        }
        if (over_ || stage_ != Stage::Idle) return true;
        if (leaving && noComputerPlayer_) {
            state = State::Trigger;  // (game 6: straight to the end, the lost outcome)
            return true;
        }
        if (leaving) {
            e.log("bul: given up");
            if (say(e, 0, kGiveUp, 4)) {
                afterSpeech_ = Stage::Leave;
                waitUntilMs_ = e.totalTimeMs() + 800;
            } else {
                state = State::Trigger;
            }
            return true;
        }
        press(e, button, 250, true);
        return true;
    }


    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            captures_[0] = captures_[1] = 0;
            setUp();
            over_ = isFinished_ = pressed_ = false;
            stage_ = Stage::Idle;
            afterSpeech_ = Stage::Idle;
            state = State::Run;
            say(e, 1, kOpening, 1);
            draw(e);
            return;
        }
        if (state == State::Trigger) {
            for (const SoundRef& s : buttonSound_) e.stopSound(s.channel);
            if (noComputerPlayer_) {
                if (over_) solvedEnd_.apply(e); else lostEnd_.apply(e);
            } else if (!isFinished_) {
                givenUp_.apply(e);
            } else {
                e.changeScene(finished_);
                e.setFlag(over_ ? wonFlag_ : lostFlag_);
            }
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Idle:
                if (pressed_) {
                    if (now > pressedUntilMs_) released(e, now);
                } else if (!twoPlayers_ && phase_ >= 2) {
                    opponentChooses(e);
                }
                break;
            case Stage::TurnStart:
                stage_ = Stage::Idle;
                if (phase_ == 0 && say(e, 0, kTurnStart, 4)) afterSpeech_ = Stage::Idle;
                else if (phase_ == 2 && say(e, 1, kTurnStart, 4)) afterSpeech_ = Stage::Idle;
                break;
            case Stage::Throw:
                stepsDone_ = 0;
                steps_ = throwDice(e, phase_ < 2 ? 0 : 1);
                pressed_ = false;
                stage_ = Stage::Move;
                break;
            case Stage::Move:
                if (now >= waitUntilMs_) move(e, now);
                break;
            case Stage::BetweenSteps:
                if (now > stepAtMs_) stage_ = Stage::Move;
                break;
            case Stage::Capture:
                if (now > captureUntilMs_) {
                    stage_ = Stage::Idle;
                    if (captures_[0] == pieces_) {
                        over_ = isFinished_ = true;
                        stage_ = Stage::PlayerWon;
                        e.log("bul: player won");
                    } else if (captures_[1] == pieces_) {
                        isFinished_ = true;
                        stage_ = Stage::OpponentWon;
                        e.log("bul: opponent won");
                    }
                    setUp();
                }
                break;
            case Stage::MoveSound:
                // (Game 6: the move sound heard out, then the turn goes on.)
                if (!e.soundPlaying(moveSound_.channel)) {
                    stage_ = Stage::Idle;
                    phase_ = phase_ == 3 ? 0 : phase_ + 1;
                }
                break;
            case Stage::EndWait:
                // (Game 6: the record's wait (x 3000 ms), then the sound heard out, then the outcome.)
                if (now >= waitUntilMs_ && !e.soundPlaying(endChannel_)) state = State::Trigger;
                break;
            case Stage::PlayerWon:
            case Stage::OpponentWon:
                if (noComputerPlayer_) {
                    const SoundRef& sound = stage_ == Stage::PlayerWon ? solveSound_ : loseSound_;
                    sound.play(e);
                    endChannel_ = sound.channel;
                    waitUntilMs_ = now + uint32_t(stage_ == Stage::PlayerWon ? solveDelay_ : loseDelay_) * 3000;
                    stage_ = Stage::EndWait;
                    break;
                }
                if (say(e, stage_ == Stage::PlayerWon ? 0 : 1, kWin, 4)) {
                    afterSpeech_ = Stage::Leave;
                    waitUntilMs_ = now + 500;
                } else {
                    state = State::Trigger;
                }
                break;
            case Stage::Reset:
                if (!e.soundPlaying(buttonSound_[kReset].channel)) {
                    captures_[0] = captures_[1] = 0;
                    setUp();
                    stage_ = Stage::Idle;
                }
                break;
            case Stage::Speaking:
                if (!e.soundPlaying(speakingChannel_)) stage_ = afterSpeech_;
                break;
            case Stage::Leave:
                if (now >= waitUntilMs_) state = State::Trigger;
                break;
        }
        draw(e);
    }


private:
    enum class Stage { Idle, TurnStart, Throw, Move, BetweenSteps, Capture, PlayerWon, OpponentWon, Reset, Speaking, Leave, MoveSound, EndWait };
    enum { kRoll, kPass, kReset, kButtons };
    // The tables of spoken lines each side has, with where each starts among its 22 names.
    enum Table { kOpening = 0, kPassing = 1, kTurnStart = 2, kTurnEnd = 6, kCapturing = 10, kWin = 14, kGiveUp = 18 };
    struct Voice {
        uint16_t channel = 0, volume = 100;
        std::array<std::string, 22> lines;
    };
    static constexpr uint16_t kMostCells = 15, kMostSpare = 6;
    static constexpr int32_t kPuzzleZ = 100;

    static int32_t roll(Engine& e, int32_t below) { return krol::UniformInt<int32_t>(0, below - 1)(e.random()); }

    // Says one of `count` lines of a side's table, chosen at random among those present. The game
    // then waits for it. Returns false if the table has none.
    bool say(Engine& e, int side, int first, int count) {
        const Voice& v = voices_[size_t(side)];
        if (!sayOneOf(e, count, [&](int i) -> const std::string& { return v.lines[size_t(first + i)]; }, v.channel, v.volume)) return false;
        speakingChannel_ = v.channel;
        stage_ = Stage::Speaking;
        return true;
    }

    void press(Engine& e, int button, uint32_t forMs, bool withSound) {
        pressed_ = showPressed_ = true;
        button_ = button;
        pressedUntilMs_ = e.totalTimeMs() + forMs;
        const SoundRef& sound = buttonSound_[size_t(button)];
        if (withSound && sound.name != "NO SOUND" && !e.soundPlaying(sound.channel)) sound.play(e);
    }

    // The pressed button comes back up and does its work.
    void released(Engine& e, uint32_t now) {
        showPressed_ = false;
        if (button_ == kRoll) {
            stage_ = Stage::Throw;
            waitUntilMs_ = now + (!twoPlayers_ && phase_ >= 2 ? 1000 : 800);
            return;  // the throw clears "pressed"
        }
        pressed_ = false;
        if (button_ == kPass) {
            stage_ = Stage::TurnStart;
            if (phase_ == 1) {
                phase_ = 2;
                say(e, 0, kPassing, 1);
                afterSpeech_ = Stage::TurnStart;
            } else if (phase_ == 3) {
                phase_ = 0;
                say(e, 1, kPassing, 1);
                afterSpeech_ = Stage::TurnStart;
            }
            e.log("bul: pass");
        } else {
            stage_ = Stage::Reset;
        }
    }

    void opponentChooses(Engine& e) {
        bool pass = false;
        if (phase_ == 3) {
            if (passByPosition_) {
                const int32_t gap = int32_t(position_[1]) - int32_t(position_[0]);
                pass = gap > 5 || (gap < 0 && gap + cells_ > 5);
            } else {
                pass = roll(e, 2) != 0;
            }
        }
        // The original's pass makes no sound.
        press(e, pass ? kPass : kRoll, 300, !pass);
    }

    int32_t throwDice(Engine& e, int side) {
        int32_t marked = 0;
        for (size_t i = 0; i < 4; ++i) {
            const int32_t isMarked = roll(e, 2), variant = roll(e, 4);
            marked += isMarked;
            dice_[size_t(side)][i] = diceSource_[size_t(variant)][size_t(isMarked)];
        }
        e.log("bul: side " + std::to_string(side) + " throws " + std::to_string(marked == 0 ? 5 : marked));
        return marked == 0 ? 5 : marked;
    }

    void move(Engine& e, uint32_t now) {
        const int side = phase_ < 2 ? 0 : 1;
        if (stepsDone_ < steps_) {
            uint16_t& at = position_[size_t(side)];
            if (side == 0) at = at == cells_ ? 1 : uint16_t(at + 1);
            else at = at == 1 ? cells_ : uint16_t(at - 1);
            ++stepsDone_;
            if (!noComputerPlayer_ && moveSound_.name != "NO SOUND" && !e.soundPlaying(moveSound_.channel)) moveSound_.play(e);
            stepAtMs_ = now + (!twoPlayers_ && side == 1 ? 400 : 200);
            stage_ = Stage::BetweenSteps;
            return;
        }
        if (position_[0] == position_[1]) {
            if (noComputerPlayer_) captureSound_[size_t(side)].play(e);
            else say(e, side, kCapturing, 4);
            // Whether or not a line is spoken, the capture is what follows.
            stage_ = Stage::Capture;
            captureUntilMs_ = now + (noComputerPlayer_ ? 1000 : 1200);
            capturing_ = side;
            ++captures_[size_t(side)];
            e.log("bul: side " + std::to_string(side) + " captures");
            return;
        }
        if (noComputerPlayer_) {
            if (!e.soundPlaying(moveSound_.channel)) moveSound_.play(e);
            stage_ = Stage::MoveSound;
            return;
        }
        stage_ = Stage::Idle;
        if (phase_ == 3) {
            if (say(e, 1, kTurnEnd, 4)) afterSpeech_ = Stage::TurnStart;
            else stage_ = Stage::TurnStart;
            phase_ = 0;
        } else {
            if (phase_ == 1) {
                if (say(e, 0, kTurnEnd, 4)) afterSpeech_ = Stage::TurnStart;
                else stage_ = Stage::TurnStart;
            }
            ++phase_;
        }
    }

    // Pieces back to their starting cells, dice unmarked, the player to move.
    void setUp() {
        for (auto& side : dice_) {
            for (size_t i = 0; i < 4; ++i) side[i] = diceSource_[i][0];
        }
        position_[0] = start_[0];
        position_[1] = start_[1];
        phase_ = 0;
        capturing_ = -1;
    }

    void put(Engine& e, const Rect& source, const Rect& dest) { e.draw({kPuzzleZ, picture_, source, dest.left, dest.top}); }

    void draw(Engine& e) {
        if (!picture_) return;
        for (size_t side = 0; side < 2; ++side) {
            for (size_t i = 0; i < 4; ++i) put(e, dice_[side][i], diceDest_[side][i]);
            // Spare pieces wait in the side's barracks; lost ones sit in the other side's jail.
            const int32_t left = int32_t(pieces_) - captures_[1 - side];
            for (int32_t i = 0; i < int32_t(pieces_) - 1 && i < int32_t(kMostSpare); ++i) {
                if (i < left - 1) put(e, barracksSource_[side], barracksDest_[side][size_t(i)]);
                else if (i - left + 1 < int32_t(kMostSpare)) put(e, jailSource_[side], jailDest_[1 - side][size_t(i - left + 1)]);
            }
        }
        put(e, lightSource_[phase_ < 2 ? 0 : 1], lightDest_[phase_ < 2 ? 0 : 1]);
        if (phase_ == 0 || phase_ == 2) put(e, passDisabledSource_, buttonDest_[kPass]);
        if (pressed_ && showPressed_) put(e, buttonSource_[size_t(button_)], buttonDest_[size_t(button_)]);
        if (stage_ == Stage::Capture && capturing_ >= 0) {
            put(e, capturingSource_[size_t(capturing_)], cellDest_[size_t(position_[size_t(capturing_)] - 1)]);
        } else {
            put(e, pieceSource_[0], cellDest_[size_t(position_[0] - 1)]);
            put(e, pieceSource_[1], cellDest_[size_t(position_[1] - 1)]);
        }
    }

    std::string image_;
    uint16_t cells_ = 0, pieces_ = 0;
    bool twoPlayers_ = false, passByPosition_ = false;
    std::array<uint16_t, 2> start_{};
    std::array<std::array<Rect, 4>, 2> diceDest_{};
    std::array<Rect, kMostCells> cellDest_{};
    std::array<std::array<Rect, kMostSpare>, 2> barracksDest_{}, jailDest_{};
    std::array<Rect, kButtons> buttonDest_{}, buttonSource_{};
    std::array<Rect, 2> lightDest_{}, lightSource_{}, pieceSource_{}, capturingSource_{}, barracksSource_{}, jailSource_{};
    std::array<std::array<Rect, 2>, 4> diceSource_{};
    Rect passDisabledSource_, exitSpot_;
    SoundRef moveSound_;
    std::array<SoundRef, kButtons> buttonSound_{};
    std::array<Voice, 2> voices_{};
    SceneChange finished_;
    Flag wonFlag_, lostFlag_;
    Outcome givenUp_;

    std::shared_ptr<const Surface> picture_;
    Stage stage_ = Stage::Idle, afterSpeech_ = Stage::Idle;
    int phase_ = 0, button_ = 0, capturing_ = -1;
    int32_t steps_ = 0, stepsDone_ = 0;
    std::array<int32_t, 2> captures_{};
    std::array<uint16_t, 2> position_{};
    std::array<std::array<Rect, 4>, 2> dice_{};
    bool pressed_ = false, showPressed_ = false, over_ = false, isFinished_ = false;
    uint32_t pressedUntilMs_ = 0, waitUntilMs_ = 0, stepAtMs_ = 0, captureUntilMs_ = 0;
    uint16_t speakingChannel_ = 0;
    // (game 6's form)
    bool noComputerPlayer_ = false;
    std::array<SoundRef, 2> captureSound_{};
    Outcome solvedEnd_, lostEnd_;
    uint16_t solveDelay_ = 0, loseDelay_ = 0, endChannel_ = 0;
    SoundRef solveSound_, loseSound_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/board_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

}  // namespace

void detail::addBoardGamePuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"pegs", made<PegsPuzzle>},
        {"board-game", made<BoardGamePuzzle>},
        {"mind", made<MindPuzzle>},
        {"match/standalone-camera", made<HighScoreMatchPuzzle>},
        {"escape-grid", made<EscapeGridPuzzle>},
        {"escape-grid/interface-panels", made<EscapeGridPuzzle, true>},
        {"fox-geese", made<FoxGeesePuzzle>},
        {"minesweeper", made<MinesweeperPuzzle>},
        {"flash-memory", made<FlashMemoryPuzzle>},
        {"scopa", made<ScopaPuzzle>},
        {"card-game", made<CardGamePuzzle>},
        {"match", made<MatchPuzzle>},
        {"memory", made<MemoryPuzzle>},
        {"memory/raycast-maze", made<MemoryPuzzle, true>},
        {"memory/index-table", made<MemoryPuzzle, false, true>},
        {"bul", made<BulPuzzle>},
        {"bul/index-table", made<BulPuzzle, true>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/board_games.inc"
#endif
