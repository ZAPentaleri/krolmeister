// Part of the Krolmeister Project (2019-2026).

// The mazes and walks: pieces moved through mazes, walks on a grid or a graph, and a robot steered through a room. Each
// is a general mechanic driven entirely by its record (DD-012); what each rests on is said with it.

#include "../../game/leftover.h"
#include "../records/records_internal.h"
#include "puzzle.h"
#include "../ndui.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr int kCannotChannel = 17;  // (the channel of an item's remarks, as the engine's own)

constexpr int32_t kHandShape = 18;  // (the hand, as game 13 numbers its pointer shapes)

// (Game 17's key handlers take the arrow keys by their codes, which a typed character of the same code reaches too.)
constexpr uint8_t kCodeLeft = 0x25, kCodeUp = 0x26, kCodeRight = 0x27, kCodeDown = 0x28;

constexpr int32_t kPuzzleLayer10Z = 10;  // (the layer some of these puzzles draw at: see Feature::puzzleLayer10)

// A picture as walls, as game 18's collision maps work: the game takes a pixel's transparency, which the pictures as
// kept (black and white, without transparency of their own) give by their black: a black pixel is wall, and so is
// everything outside the picture. What meets it slides, faced back the way it came; a thing taken in whole pixels is
// tested as any wall tests it.
struct AlphaWall : PictureWall {
    AlphaWall() {
        kind = kSlide;
        clearIsWall = true;
    }
    bool blocksPixels(const Rect& r) const override { return Wall::blocksPixels(r); }
    double facingPixels(const Rect& r, const MovingThing& thing) const override { return Wall::facingPixels(r, thing); }
    double facing(const MovingThing& thing) const override { return thing.heading + kPi; }
};

// Whether two segments cross, as game 18 reckons it: by their lines' slopes (a segment less than 0.0005 across is
// upright); two upright, or two whose slopes differ by 0.0005 or less, never cross, even lying on one line; else the
// lines' meeting point, in single precision, must lie within both segments' spans, ends included.
bool segmentsCross(double ax, double ay, double bx, double by, double cx, double cy, double dx, double dy) {
    constexpr double kNear = 0.0005;
    const bool upright1 = std::fabs(bx - ax) < kNear, upright2 = std::fabs(dx - cx) < kNear;
    if (upright1 && upright2) return false;
    const float m1 = upright1 ? 0.0f : float((by - ay) / (bx - ax)), m2 = upright2 ? 0.0f : float((dy - cy) / (dx - cx));
    if (!upright1 && !upright2 && std::fabs(m1 - m2) <= float(kNear)) return false;
    const float c1 = float(ay) - m1 * float(ax), c2 = float(cy) - m2 * float(cx);
    const float x = upright1 ? float(ax) : upright2 ? float(cx) : (c2 - c1) / (m1 - m2);
    const float y = upright1 ? m2 * x + c2 : m1 * x + c1;
    const auto within = [](float v, double p, double q) { return v >= float(std::min(p, q)) && v <= float(std::max(p, q)); };
    return within(x, ax, bx) && within(x, cx, dx) && within(y, ay, by) && within(y, cy, dy);
}

// A counter of steps run at so many a second and looped round, in the puzzles' ticks (the time left over kept).
struct LoopCounter {
    uint32_t count = 1;
    double perSecond = 1;
    uint32_t at = 0;
    double remainderMs = 0;
    void advance(uint32_t ticks) {
        if (perSecond <= 0 || count == 0) return;
        const double each = 1000.0 / perSecond;
        const double q = (double(ticks) * 20 + remainderMs) / each;
        const double steps = std::trunc(q);
        remainderMs = std::trunc((q - steps) * each);
        at = uint32_t((uint64_t(at) + uint64_t(steps)) % count);
    }
};

// The kept entry of a sentry puzzle (as game 18's keyed store holds it): the robot's cell and its heading in degrees.
std::string sentryEntry(const Rect& r, uint32_t heading) {
    return std::to_string(r.left) + " " + std::to_string(r.top) + " " + std::to_string(r.right) + " " + std::to_string(r.bottom) + " " + std::to_string(heading);
}

// ── The magnet maze (the petrified wood) ──
// Four metal pieces to be brought home through a maze with the magnet in hand. In game 10: with the record's item in
// hand, the pointer passing over a piece that is not home takes it up (no click), with its sound and words; with
// another item in hand that item's own remark is said, once a piece, and nothing moves. The piece taken up is moved
// each turn toward the pointer (its center on it), at most a third of a pixel for each millisecond since its last
// step and no further than the pointer, nothing under a pixel; the way is tried pixel by pixel against the wall color
// of the record's mask picture, whole, then across only, then up and down only, the one going furthest kept; when
// none moves at all the piece is let go, with its sound and words. A piece meeting its home snaps there with the home
// sound; all four home: the flag, the record's wait, the solve sound heard out and the solved change. The pieces'
// places, which are home and which is held are kept for the whole game. The record's block between its second pair of
// picture names and its first sound, with that sound, is a push button of the game's own kind, the maze's reset
// lever: the pointer over it lights the pointer it has; a click on it (before the way out is looked at) presses it,
// showing its pressed picture and playing its sound; once its press time is past and its sound's channel is free it
// comes up and every piece not home goes back to its start (the piece in hand stays in hand). A state whose picture
// rectangle is empty draws nothing; the button is drawn opaque unless its record says see-through. The color after
// the button is turned into a value the game never uses. The mask
// lies over the view from its corner (outside it Krolmeister counts a wall, where the original reads past the
// mask: the walls keep a piece inside); while the pointer's picture is wholly outside the view the held piece
// waits; the walls are drawn opaque, as every record of the game asks.
class MagnetMazePuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        mask_ = in.name();
        for (Rect& r : wallArt_) r = in.rect();
        for (Rect& r : wallAt_) r = in.rect();
        in.skip(1);  // walls drawn see-through: no record of the game asks it
        wallsHidden_ = in.u8() != 0;
        item_ = in.s16();
        in.skip(1);  // how a piece is found under the pointer (the game's records: the pointer inside it)
        for (Rect& r : pieceArt_) r = in.rect();
        for (Rect& r : startAt_) r = in.rect();
        for (Rect& r : homeAt_) r = in.rect();
        // The reset lever, a push button: its picture, its restore picture (not needed: Krolmeister draws the scene
        // anew each frame), a number, a source rectangle for each of its four states (up, lit, pressed, pressed and
        // lit), a restore area, its place, whether that place is in the view's coordinates, whether the pointer over
        // it lights it, whether it lights the pointer, whether it is drawn see-through, its first state, its press
        // time in milliseconds and its sound.
        lever_.picture = in.name();
        in.name();
        in.u32();
        for (Rect& r : lever_.art) r = in.rect();
        in.rect();
        lever_.place = in.rect();
        lever_.inView = in.u32() != 0;
        lever_.lights = in.u32() != 0;
        lever_.lightsPointer = in.u32() != 0;
        lever_.seeThrough = in.u32() != 0;
        lever_.first = std::min<uint32_t>(in.u32(), 3);
        lever_.pressMs = in.u32();
        lever_.sound.readNormal(in);
        in.skip(3);  // a color the game never uses
        const uint8_t r = in.u8(), g = in.u8(), b = in.u8();
        wall_ = {r, g, b};
        takeSound_.readNormal(in);
        takeKey_ = in.name();
        takeWords_ = in.name(100);
        dropSound_.readNormal(in);
        dropKey_ = in.name();
        dropWords_ = in.name(100);
        moveSound_.readNormal(in);
        homeSound_.readNormal(in);
        solved_.read(in);
        waitMs_ = uint32_t(std::max<int16_t>(in.s16(), 0)) * 1000;
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Play ? exitSpot_ : Rect{}; }
    // Over the lever the pointer keeps its shape and is lit, where the record says the lever lights it.
    int32_t partShape(int32_t x, int32_t y) const override {
        return state == State::Run && stage_ == Stage::Play && lever_.lightsPointer && onLever(x, y) ? 0 : -1;
    }
    bool partLightsOnly() const override { return true; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Play) return false;
        if (onLever(x, y)) {
            if (leverState_ != kLeverDown) {
                leverState_ = kLeverDown;
                leverUpMs_ = e.totalTimeMs() + lever_.pressMs;
                if (!quiet(lever_.sound.name)) lever_.sound.play(e);
            }
            return true;
        }
        if (!exitSpot_.contains(x, y)) return false;
        leaving_ = true;
        state = State::Trigger;
        return true;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            maskPicture_ = e.resources().image(mask_);
            leverPicture_ = lever_.picture.empty() ? nullptr : e.resources().image(lever_.picture, lever_.seeThrough);
            leverAt_ = lever_.place;
            if (!lever_.inView) {
                const Rect& view = e.boot().viewport;
                leverAt_ = {leverAt_.left - view.left, leverAt_.top - view.top, leverAt_.right - view.left, leverAt_.bottom - view.top};
            }
            leverState_ = lever_.first;
            restore(e);
            remarked_.clear();
            leaving_ = false;
            stage_ = Stage::Play;
            lastStepMs_ = now;
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (stage_ == Stage::Play) {
            leverStep(e, now);
            play(e, now);
        } else if (stage_ == Stage::Waiting && now >= untilMs_) {
            if (quiet(solveSound_.name)) {
                state = State::Trigger;
            } else {
                solveSound_.play(e);
                stage_ = Stage::Sound;
            }
        } else if (stage_ == Stage::Sound && !e.soundPlaying(solveSound_.channel)) {
            state = State::Trigger;
        }
        draw(e);
    }

private:
    enum class Stage { Play, Waiting, Sound };
    static constexpr const char* kKey = "magnet maze 10";
    static constexpr uint32_t kLeverUp = 0, kLeverLit = 1, kLeverDown = 2;
    struct Lever {
        std::string picture;
        std::array<Rect, 4> art{};
        Rect place;
        bool inView = false, lights = false, lightsPointer = false, seeThrough = false;
        uint32_t first = 0, pressMs = 0;
        SoundRef sound;
    };

    // (The button's place counts its right and bottom edges as inside it.)
    bool onLever(int32_t x, int32_t y) const {
        return !leverAt_.empty() && x >= leverAt_.left && x <= leverAt_.right && y >= leverAt_.top && y <= leverAt_.bottom;
    }
    // The lever's turn: lit while the pointer is over it (where the record says so); pressed, it comes up once its
    // press time is past and its sound is over, and sends every piece not home back to its start.
    void leverStep(Engine& e, uint32_t now) {
        if (leverState_ == kLeverDown) {
            if (now <= leverUpMs_ || (!quiet(lever_.sound.name) && e.soundPlaying(lever_.sound.channel))) return;
            leverState_ = kLeverUp;
            for (size_t i = 0; i < pieces_.size(); ++i) {
                if (pieces_[i].home) continue;
                pieces_[i].x = startAt_[i].left;
                pieces_[i].y = startAt_[i].top;
            }
            keep(e);
            return;
        }
        int32_t px = 0, py = 0;
        const bool over = e.pointerInView(px, py) && onLever(px, py);
        if (over && lever_.lights) leverState_ = kLeverLit;
        else if (!over && leverState_ == kLeverLit) leverState_ = kLeverUp;
    }
    struct Piece {
        double x = 0, y = 0;
        bool home = false;
    };

    Rect pieceRect(size_t i, double x, double y) const {
        const int32_t left = int32_t(std::lround(x)), top = int32_t(std::lround(y));
        return {left, top, left + pieceArt_[i].width(), top + pieceArt_[i].height()};
    }
    void restore(Engine& e) {
        std::istringstream in(e.keptTextOf(kKey));
        held_ = -1;
        bool kept = false;
        if (in.good() && !e.keptTextOf(kKey).empty()) {
            kept = true;
            for (Piece& p : pieces_) {
                int32_t x = 0, y = 0, home = 0;
                if (!(in >> x >> y >> home)) kept = false;
                p = {double(x), double(y), home != 0};
            }
            if (!(in >> held_)) kept = false;
        }
        if (!kept) {
            for (size_t i = 0; i < pieces_.size(); ++i) pieces_[i] = {double(startAt_[i].left), double(startAt_[i].top), false};
            held_ = -1;
        }
        if (held_ < -1 || held_ >= int(pieces_.size())) held_ = -1;
    }
    void keep(Engine& e) const {
        std::ostringstream out;
        for (const Piece& p : pieces_) out << std::lround(p.x) << ' ' << std::lround(p.y) << ' ' << (p.home ? 1 : 0) << ' ';
        out << held_;
        e.keptText(kKey) = out.str();
    }
    // Whether a pixel of the mask has the record's wall color (the color compared as the original's 16-bit screen
    // has it; a wall of the key color is where the picture is see-through).
    bool wallPixel(int32_t x, int32_t y) const {
        if (!maskPicture_ || x < 0 || y < 0 || x >= maskPicture_->width || y >= maskPicture_->height) return true;
        const uint32_t p = maskPicture_->pixels[size_t(y) * size_t(maskPicture_->width) + size_t(x)];
        const uint32_t r5 = wall_[0] & 31u, g5 = wall_[1] & 31u, b5 = wall_[2] & 31u;
        if ((p >> 24) == 0) return r5 == 0 && g5 == 31 && b5 == 0;
        return ((p & 0xFFu) >> 3) == r5 && (((p >> 8) & 0xFFu) >> 3) == g5 && (((p >> 16) & 0xFFu) >> 3) == b5;
    }
    bool hitsWall(const Rect& r) const {
        for (int32_t y = r.top; y < r.bottom; ++y) {
            for (int32_t x = r.left; x < r.right; ++x) {
                if (wallPixel(x, y)) return true;
            }
        }
        return false;
    }
    // How far a piece goes along (vx, vy), pixel by pixel, before the mask's walls stop it; where it ends in (x, y).
    double tryMove(size_t i, double vx, double vy, double& x, double& y) const {
        const double length = std::hypot(vx, vy);
        const int32_t steps = int32_t(std::ceil(length));
        x = pieces_[i].x;
        y = pieces_[i].y;
        for (int32_t k = 1; k <= steps; ++k) {
            const double nx = pieces_[i].x + vx * k / steps, ny = pieces_[i].y + vy * k / steps;
            if (hitsWall(pieceRect(i, nx, ny))) break;
            x = nx;
            y = ny;
        }
        return std::hypot(x - pieces_[i].x, y - pieces_[i].y);
    }
    void sayWords(Engine& e, const std::string& key, const std::string& words) const {
        const std::string fromTable = key.empty() ? std::string() : e.text(key);
        const std::string& said = fromTable.empty() ? words : fromTable;
        if (!said.empty()) e.showSpoken(said);
    }
    void letGo(Engine& e) {
        held_ = -1;
        dropSound_.play(e);
        sayWords(e, dropKey_, dropWords_);
        keep(e);
    }
    // The held item's own remark, as a place that wants another item says it (one of its sounds, picked by chance).
    void itemRemark(Engine& e, int16_t item) const {
        const auto& items = e.boot().items;
        if (item < 0 || size_t(item) >= items.size() || e.soundPlaying(kCannotChannel)) return;
        const ItemInfo& info = items[size_t(item)];
        size_t count = 0;
        while (count < 3 && !silentName(info.cannotSounds[count])) ++count;
        if (count == 0) return;
        const size_t pick = krol::UniformInt<size_t>(0, count - 1)(e.random());
        const std::string listed = e.text(info.cannotSounds[pick]);
        e.showSpoken(listed.empty() ? info.cannotTexts[pick] : listed);
        e.playSound(info.cannotSounds[pick], kCannotChannel, 1, 100);
    }
    void play(Engine& e, uint32_t now) {
        int32_t px = 0, py = 0;
        const bool inView = e.pointerInView(px, py);
        if (held_ < 0) {
            lastStepMs_ = now;
            if (!inView) return;
            for (size_t i = 0; i < pieces_.size(); ++i) {
                if (pieces_[i].home || !pieceRect(i, pieces_[i].x, pieces_[i].y).contains(px, py)) continue;
                const int16_t inHand = e.heldItem();
                if (inHand == item_) {
                    held_ = int(i);
                    takeSound_.play(e);
                    sayWords(e, takeKey_, takeWords_);
                    keep(e);
                } else if (inHand != -1 && remarked_.insert(i).second) {
                    itemRemark(e, inHand);
                }
                break;
            }
            return;
        }
        // (While the pointer's picture lies wholly outside the view the game runs none of the puzzle's pointer
        // handling, so the held piece is neither moved nor let go: it waits and follows again as the pointer comes
        // back.)
        const Rect& view = e.boot().viewport;
        Rect drawn;
        const bool meets = e.pointerPictureInView(drawn) ? drawn.left < view.width() && drawn.right > 0 && drawn.top < view.height() && drawn.bottom > 0
                                                         : inView;
        if (!meets) return;
        const size_t i = size_t(held_);
        const double tx = px - pieceArt_[i].width() / 2.0, ty = py - pieceArt_[i].height() / 2.0;
        const double dx = tx - pieces_[i].x, dy = ty - pieces_[i].y;
        const double distance = std::hypot(dx, dy);
        const double most = double(now - lastStepMs_) / 3.0;
        const double step = std::min(most, distance);
        if (step < 1.0 || (std::fabs(dx) < 0.001 && std::fabs(dy) < 0.001)) return;
        lastStepMs_ = now;
        const double vx = dx / distance * step, vy = dy / distance * step;
        double bestX = pieces_[i].x, bestY = pieces_[i].y, best = 0;
        const std::array<std::pair<double, double>, 3> tries = {{{vx, vy}, {dx > 0 ? std::min(step, dx) : -std::min(step, -dx), 0.0},
                                                                 {0.0, dy > 0 ? std::min(step, dy) : -std::min(step, -dy)}}};
        for (const auto& [ax, ay] : tries) {
            if (std::fabs(ax) < 0.001 && std::fabs(ay) < 0.001) continue;
            double x = 0, y = 0;
            const double gone = tryMove(i, ax, ay, x, y);
            if (gone > best) {
                best = gone;
                bestX = x;
                bestY = y;
            }
        }
        if (best <= 0) {
            letGo(e);
            return;
        }
        pieces_[i].x = bestX;
        pieces_[i].y = bestY;
        if (!quiet(moveSound_.name) && !e.soundPlaying(moveSound_.channel)) moveSound_.play(e);
        const Rect at = pieceRect(i, bestX, bestY);
        const Rect& home = homeAt_[i];
        if (at.left < home.right && home.left < at.right && at.top < home.bottom && home.top < at.bottom) {
            // (The home's middle less half the piece's width, each half cut on its own; likewise down.)
            pieces_[i].x = home.left + home.width() / 2 - pieceArt_[i].width() / 2;
            pieces_[i].y = home.top + home.height() / 2 - pieceArt_[i].height() / 2;
            pieces_[i].home = true;
            held_ = -1;
            homeSound_.play(e);
            if (std::all_of(pieces_.begin(), pieces_.end(), [](const Piece& p) { return p.home; })) {
                if (solved_.flag.label != kNoFlag) e.setFlag(solved_.flag);
                untilMs_ = now + waitMs_;
                stage_ = Stage::Waiting;
            }
        }
        keep(e);
    }
    void draw(Engine& e) const {
        if (!e.drawing() || !picture_) return;
        if (!wallsHidden_) {
            for (size_t i = 0; i < wallArt_.size(); ++i) e.draw({kPuzzleZ, picture_, wallArt_[i], wallAt_[i].left, wallAt_[i].top});
        }
        const Rect& leverArt = lever_.art[leverState_];
        if (leverPicture_ && leverArt.right != leverArt.left) e.draw({kPuzzleZ, leverPicture_, leverArt, leverAt_.left, leverAt_.top});
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Rect at = pieceRect(i, pieces_[i].x, pieces_[i].y);
            e.draw({kPuzzleZ + 1 + int32_t(int(i) == held_), picture_, pieceArt_[i], at.left, at.top});
        }
    }

    std::string image_, mask_;
    std::array<Rect, 6> wallArt_{}, wallAt_{};
    bool wallsHidden_ = false;
    int16_t item_ = -1;
    std::array<Rect, 4> pieceArt_{}, startAt_{}, homeAt_{};
    std::array<uint8_t, 3> wall_{};
    SoundRef takeSound_, dropSound_, moveSound_, homeSound_, solveSound_;
    std::string takeKey_, takeWords_, dropKey_, dropWords_;
    Outcome solved_, exit_;
    uint32_t waitMs_ = 0, untilMs_ = 0, lastStepMs_ = 0;
    Rect exitSpot_;
    std::shared_ptr<const Surface> picture_, maskPicture_, leverPicture_;
    Lever lever_;
    Rect leverAt_;
    uint32_t leverState_ = kLeverUp, leverUpMs_ = 0;
    std::array<Piece, 4> pieces_{};
    int held_ = -1;
    std::set<size_t> remarked_;
    bool leaving_ = false;
    Stage stage_ = Stage::Play;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;

private:
    mutable std::vector<uint8_t> openCells_;  // (test aids: where the held piece's corner may stand, see testPoint)
    mutable int openFor_ = -1;
    mutable std::string leadInfo_;

public:
    std::string testText(const std::string& name) const override;
#endif
};

// The maze chase: the player's piece is moved a cell at a time by four buttons through a grid with walls (a cell's
// number says which of its sides has one); after each move every pursuer steps toward the player, down or up first,
// then across, never into a wall or another pursuer (as in the original: up, down, left, right, the first that brings
// it nearer on its line, one pursuer after the other). A move is drawn sliding over the record's number of frames,
// starting a quarter of a second after the click with its sound (as in the original). Caught, the fail sound plays and
// everything goes back to its start; the reset button does that too. On the exit cell the player's piece stays,
// vanishes or slides off, the solved sound plays, and after the record's wait (counted in steps of three seconds,
// in game 14: the word times 3000 ms) the solved scene follows; the frames are counted at sixty a second.
//
// (Games 10 and 11: the pursuers move only once the player's piece has slid its whole way, one after the other, each
// sliding its own full frames (one that cannot move hands on at once); the caught test follows each slide.)
class MazeChasePuzzle : public Puzzle {
public:
    // early: the form of games 5 to 9 (`maze-chase/title-strings`, 666 bytes): no byte for what
    // the player's piece does on the exit cell; the hand (1) over a button. Game 5's run rules: games 10 and 11's order
    // (animateInTurn); the move and fail sounds only on a quiet channel; once solved, the player's piece slides right
    // during the record's wait, a cell / frames a frame for frames + 3 frames, whatever side the exit is on
    // (slideOffRight). Games 6 to 9 (no records) keep the built rules, sliding off left when
    // the exit is in the first column.
    explicit MazeChasePuzzle(bool noExitByte = false) : noExitByte_(noExitByte) {}
    void readWith(In& in, Engine& e) override {
        turnByTurn_ = e.has(Feature::mazeChaseTurnByTurn);
        ownPointerShapes_ = e.has(Feature::mazeChaseOwnPointers);
        slidesOffRight_ = noExitByte_ && e.has(Feature::mazeChaseSlidesOff);
        read(in);
    }
    void read(In& in) override {
        image_ = in.name();
        const uint16_t width = std::min<uint16_t>(in.u16(), 8), height = std::min<uint16_t>(in.u16(), 8);
        const uint16_t chasers = std::min<uint16_t>(in.u16(), 2);
        exitX_ = in.u16();
        exitY_ = in.u16();
        const uint8_t leaving = slidesOffRight_ ? uint8_t(kSlideRight) : noExitByte_ ? uint8_t(exitX_ == 0 ? kSlideLeft : kSlideRight) : in.u8();
        leaving_ = leaving <= kSlideRight ? leaving : kStay;
        grid_.assign(height, std::vector<uint16_t>(width, 0));
        for (uint16_t y = 0; y < 8; ++y) {
            for (uint16_t x = 0; x < 8; ++x) {
                const uint16_t v = in.u16();
                if (y < height && x < width) grid_[y][x] = v;
            }
        }
        starts_.resize(size_t(chasers) + 1);
        for (size_t i = 0; i < 3; ++i) {
            const int32_t x = in.u16(), y = in.u16();
            if (i < starts_.size()) starts_[i] = {x, y};
        }
        playerArt_ = in.rect();
        chaserArt_ = in.rect();
        wallUpright_ = in.rect();
        wallAcross_ = in.rect();
        lightArt_ = in.rect();
        for (Rect& r : buttonArt_) r = in.rect();  // up, right, down, left, reset
        gridX_ = int32_t(in.u32());
        gridY_ = int32_t(in.u32());
        lightAt_ = in.rect();
        for (Rect& r : buttonAt_) r = in.rect();
        line_ = in.u16();
        framesPerMove_ = std::max<uint16_t>(in.u16(), 1);
        failSound_.readNormal(in);
        moveSound_.readNormal(in);
        solved_.read(in);
        solveWait_ = in.u16();
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && !isSolved_ ? exitSpot_ : Rect{}; }
    // (Game 14: the hover sets the pointer itself, 27, lit, over a button that can be pressed (the reset always) and
    // 10, lit, over the way out; numbers of its own table.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_ || frame_ >= 0) return -1;
        for (size_t b = 0; b < buttonAt_.size(); ++b) {
            if (inner(buttonAt_[b]).contains(x, y) && (b == kReset || canMove(0, kDirection[b]))) return noExitByte_ ? 1 : ownPointerShapes_ ? 27 : kHandShape;
        }
        return -1;
    }
    bool partShapeUntranslated() const override { return ownPointerShapes_; }
    int32_t exitShape() const override { return ownPointerShapes_ ? 10 : 9; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        if (exitSpot_.contains(x, y)) {
            leavingNow_ = true;
            state = State::Trigger;
            return true;
        }
        if (frame_ >= 0) return false;
        for (size_t b = 0; b < buttonAt_.size(); ++b) {
            if (!inner(buttonAt_[b]).contains(x, y)) continue;
            if (b == kReset) {
                resetting_ = true;
            } else {
                if (!canMove(0, kDirection[b])) return false;
                step(pieces_[0].at, kDirection[b]);
            }
            frame_ = 0;
            mover_ = 0;
            pressed_ = int(b);
            // (Game 14: the press sound plays only while the main-rendering word is set and its channel is not
            // playing already. Games 10 and 11 the same; there every puzzle sets that word as it starts and only a
            // record of type 102 clears it (game 10 has none), so for games 10 and 11 it is taken as set here.)
            // (Game 5: only while its channel is not playing.)
            const bool marked = e.has(Feature::soundsNeedRendering) ? e.mainRendering() : true;
            const bool quietOnly = e.has(Feature::mazeChaseQuietChannelSounds) || slidesOffRight_;
            if (!quietOnly || (marked && !e.soundPlaying(moveSound_.channel))) moveSound_.play(e);
            moveAtMs_ = e.totalTimeMs() + 250;
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            // (Game 10: every start names this scene in the multi-build's game-wide slot, so a kept cake mixing starts
            // afresh after a maze chase; see MultiBuildPuzzle.)
            if (!noExitByte_ && e.has(Feature::multiBuildSlotScene)) e.keptText("multi-build slot scene") = std::to_string(e.currentScene().scene);
            pieces_.clear();
            for (const Cell& c : starts_) pieces_.push_back({c, c});
            frame_ = -1;
            mover_ = 0;
            pressed_ = -1;
            resetting_ = isSolved_ = leavingNow_ = false;
            solveAtMs_ = 0;
            slideSteps_ = 0;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (isSolved_) {
                if (slidesOffRight_) slideOffRight(now);
                if (solveSound_.name != "NO SOUND" && e.soundPlaying(solveSound_.channel)) {
                    if (!slidesOffRight_) animate(e, now);
                    draw(e);
                    return;
                }
                if (solveAtMs_ == 0) solveAtMs_ = now + uint32_t(solveWait_) * 1000;
                if (now < solveAtMs_) {
                    draw(e);
                    return;
                }
                solved_.apply(e);
            } else {
                exit_.apply(e);
            }
            for (const SoundRef* s : {&solveSound_, &moveSound_, &failSound_}) e.stopSound(s->channel);
            finish();
            return;
        }
        if (frame_ >= 0) {
            animate(e, now);
        } else if (pieces_[0].at == Cell{exitX_, exitY_}) {
            if (leaving_ == kGone) hidden_ = true;
            else if (slidesOffRight_) slideSteps_ = 0;  // (see slideOffRight)
            else if (leaving_ == kSlideLeft || leaving_ == kSlideRight) {
                pieces_[0].at.x += leaving_ == kSlideLeft ? -1 : 1;
                frame_ = 0;
            }
            solveSound_.play(e);
            isSolved_ = true;
            solveAtMs_ = now + uint32_t(solveWait_) * 3000;  // (the wait runs with the sound,
                                                             // in steps of three seconds)
            state = State::Trigger;
        } else {
            for (size_t i = 1; i < pieces_.size(); ++i) {
                if (pieces_[i].at != pieces_[0].at) continue;
                failSound_.play(e);
                frame_ = 0;
                resetting_ = true;
            }
        }
        draw(e);
    }

private:
    enum Wall : uint16_t { kLeft = 1, kUp = 2, kRight = 3, kDown = 4, kLeftRight = 5, kUpDown = 6 };
    enum Leaving : uint8_t { kGone = 0, kSlideLeft = 1, kSlideRight = 2, kStay = 3 };
    static constexpr size_t kReset = 4;
    static constexpr Wall kDirection[4] = {kUp, kRight, kDown, kLeft};
    static constexpr uint32_t kFrameMs = 1000 / 60;
    struct Cell {
        int32_t x = 0, y = 0;
        bool operator==(const Cell& o) const { return x == o.x && y == o.y; }
        bool operator!=(const Cell& o) const { return !(*this == o); }
    };
    struct Piece {
        Cell at, from;
    };
    static Rect inner(const Rect& r) { return {r.left + 10, r.top + 10, r.right - 10, r.bottom - 10}; }
    static void step(Cell& c, Wall w) {
        if (w == kUp) --c.y;
        else if (w == kDown) ++c.y;
        else if (w == kLeft) --c.x;
        else if (w == kRight) ++c.x;
    }
    uint16_t wallAt(int32_t x, int32_t y) const { return grid_[size_t(y)][size_t(x)]; }
    bool canMoveFrom(const std::vector<Cell>& at, size_t who, Wall w) const {
        const Cell c = at[who];
        if (grid_.empty() || c.y < 0 || c.y >= int32_t(grid_.size()) || c.x < 0 || c.x >= int32_t(grid_[0].size())) return false;
        const int32_t width = int32_t(grid_[0].size()), height = int32_t(grid_.size());
        Cell to = c;
        step(to, w);
        const uint16_t here = wallAt(c.x, c.y);
        if (w == kLeft && (c.x == 0 || wallAt(c.x - 1, c.y) == kRight || wallAt(c.x - 1, c.y) == kLeftRight || here == kLeft || here == kLeftRight)) return false;
        if (w == kRight && (c.x == width - 1 || wallAt(c.x + 1, c.y) == kLeft || wallAt(c.x + 1, c.y) == kLeftRight || here == kRight || here == kLeftRight)) return false;
        if (w == kUp && (c.y == 0 || wallAt(c.x, c.y - 1) == kDown || wallAt(c.x, c.y - 1) == kUpDown || here == kUp || here == kUpDown)) return false;
        if (w == kDown && (c.y == height - 1 || wallAt(c.x, c.y + 1) == kUp || wallAt(c.x, c.y + 1) == kUpDown || here == kDown || here == kUpDown)) return false;
        if (who != 0) {
            for (size_t i = 1; i < at.size(); ++i) {
                if (at[i] == to) return false;
            }
        }
        return true;
    }
    bool canMove(size_t who, Wall w) const {
        std::vector<Cell> at;
        for (const Piece& p : pieces_) at.push_back(p.at);
        return canMoveFrom(at, who, w);
    }
    // A pursuer's step toward the player: down or up first, then across.
    void chase(std::vector<Cell>& at, size_t who) const {
        const int32_t dy = at[0].y - at[who].y, dx = at[0].x - at[who].x;
        if (dy != 0) {
            const Wall w = dy > 0 ? kDown : kUp;
            if (canMoveFrom(at, who, w)) {
                step(at[who], w);
                return;
            }
        }
        if (dx != 0) {
            const Wall w = dx > 0 ? kRight : kLeft;
            if (canMoveFrom(at, who, w)) step(at[who], w);
        }
    }
    Rect placeOf(Cell c) const {
        const int32_t w = playerArt_.width() - 1, h = playerArt_.height() - 1;
        Rect r{gridX_ + c.x * line_ + c.x * w, gridY_ + c.y * line_ + c.y * h, 0, 0};
        // (off the grid: among the dancers)
        if (c.x < 0 || (!grid_.empty() && c.x >= int32_t(grid_[0].size()))) r.left += 12;
        r.right = r.left + w + 1;
        r.bottom = r.top + h + 1;
        return r;
    }
    // (Games 10 and 11: the player's slide, then each pursuer's in turn, the caught test after each.)
    void animateInTurn(Engine& e, uint32_t now) {
        if (now < moveAtMs_) return;
        if (failSound_.name != "NO SOUND" && e.soundPlaying(failSound_.channel)) return;
        if (now < nextFrameMs_) return;
        nextFrameMs_ = now + kFrameMs;
        if (resetting_) {
            for (size_t i = 0; i < pieces_.size(); ++i) pieces_[i] = {starts_[i], starts_[i]};
            frame_ = -1;
            mover_ = 0;
            pressed_ = -1;
            resetting_ = false;
            return;
        }
        while (frame_ == 0 && mover_ > 0) {
            if (mover_ >= pieces_.size()) {
                frame_ = -1;
                mover_ = 0;
                return;
            }
            std::vector<Cell> at;
            for (const Piece& p : pieces_) at.push_back(p.at);
            chase(at, mover_);
            if (at[mover_] != pieces_[mover_].at) {
                pieces_[mover_].at = at[mover_];
                break;
            }
            ++mover_;
        }
        ++frame_;
        if (frame_ == 1 && mover_ == 0) pressed_ = -1;
        if (frame_ < int(framesPerMove_)) return;
        pieces_[mover_].from = pieces_[mover_].at;
        frame_ = 0;
        for (size_t i = 1; i < pieces_.size(); ++i) {
            if (pieces_[i].at != pieces_[0].at) continue;
            if (!e.soundPlaying(failSound_.channel)) failSound_.play(e);
            resetting_ = true;
            return;
        }
        if (++mover_ >= pieces_.size()) {
            frame_ = -1;
            mover_ = 0;
        }
    }
    // (Game 5: once solved, the player's piece moves right a cell / frames a frame for frames + 3 frames, only while
    // the record's wait runs.)
    void slideOffRight(uint32_t now) {
        if (now >= solveAtMs_ || slideSteps_ >= int(framesPerMove_) + 3 || now < nextFrameMs_) return;
        nextFrameMs_ = now + kFrameMs;
        ++slideSteps_;
    }
    void animate(Engine& e, uint32_t now) {
        if (turnByTurn_ || slidesOffRight_) {
            animateInTurn(e, now);
            return;
        }
        if (now < moveAtMs_) return;
        if (failSound_.name != "NO SOUND" && e.soundPlaying(failSound_.channel)) return;
        if (now < nextFrameMs_) return;
        nextFrameMs_ = now + kFrameMs;
        ++frame_;
        if (resetting_) {
            for (size_t i = 0; i < pieces_.size(); ++i) pieces_[i] = {starts_[i], starts_[i]};
            frame_ = -1;
            pressed_ = -1;
            resetting_ = false;
            return;
        }
        if (frame_ > 0 && !isSolved_) {
            bool caught = false;
            for (size_t i = 1; i < pieces_.size(); ++i) caught = caught || pieces_[0].at == pieces_[i].at;
            // Each pursuer steps one frame after the one before.
            if (!caught && size_t(frame_) < pieces_.size()) {
                std::vector<Cell> at;
                for (const Piece& p : pieces_) at.push_back(p.at);
                chase(at, size_t(frame_));
                pieces_[size_t(frame_)].at = at[size_t(frame_)];
            }
        }
        if (frame_ == 1) pressed_ = -1;
        if (frame_ >= int(framesPerMove_) + 1) {
            for (Piece& p : pieces_) p.from = p.at;
            frame_ = -1;
        }
    }
    // Where a piece is drawn now: sliding from where it was toward where it is going.
    Rect drawnAt(size_t i) const {
        const Piece& p = pieces_[i];
        const Rect from = placeOf(p.from), to = placeOf(p.at);
        if (slidesOffRight_ && i == 0 && isSolved_) {
            const int32_t dx = slideSteps_ * ((playerArt_.width() - 1) / int32_t(framesPerMove_));
            return {to.left + dx, to.top, to.right + dx, to.bottom};
        }
        const bool inTurn = turnByTurn_ || slidesOffRight_;
        if (frame_ < 0 || p.from == p.at || (inTurn && i != mover_)) return to;
        const int f = std::clamp(i == 0 || inTurn ? frame_ : frame_ - 1, 0, int(framesPerMove_));
        Rect r = from;
        const int32_t dx = (to.left - from.left) * f / int32_t(framesPerMove_), dy = (to.top - from.top) * f / int32_t(framesPerMove_);
        r = {from.left + dx, from.top + dy, from.right + dx, from.bottom + dy};
        return r;
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (!picture_) picture_ = e.resources().image(image_);
        if (e.flag(solved_.flag.label, solved_.flag.value) && solved_.flag.label != kNoFlag) {
            e.draw({kPuzzleZ, picture_, lightArt_, lightAt_.left, lightAt_.top});
        }
        for (size_t y = 0; y < grid_.size(); ++y) {
            for (size_t x = 0; x < grid_[y].size(); ++x) {
                const uint16_t w = grid_[y][x];
                const Rect c = placeOf({int32_t(x), int32_t(y)});
                if (w == kUp || w == kUpDown) e.draw({kPuzzleZ, picture_, wallAcross_, c.left, c.top - line_});
                if (w == kDown || w == kUpDown) e.draw({kPuzzleZ, picture_, wallAcross_, c.left, c.top + c.height() - 1});
                if (w == kLeft || w == kLeftRight) e.draw({kPuzzleZ, picture_, wallUpright_, c.left - line_, c.top});
                if (w == kRight || w == kLeftRight) e.draw({kPuzzleZ, picture_, wallUpright_, c.left + c.width() - 1, c.top});
            }
        }
        for (size_t i = 0; i < pieces_.size(); ++i) {
            if (i == 0 && hidden_) continue;
            const Rect at = drawnAt(i);
            e.draw({kPuzzleZ + 1 + int32_t(i), picture_, i == 0 ? playerArt_ : chaserArt_, at.left, at.top});
        }
        if (pressed_ >= 0) e.draw({kPuzzleZ + 5, picture_, buttonArt_[size_t(pressed_)], buttonAt_[size_t(pressed_)].left, buttonAt_[size_t(pressed_)].top});
    }

    std::string image_;
    int32_t exitX_ = 0, exitY_ = 0, gridX_ = 0, gridY_ = 0;
    uint8_t leaving_ = kStay;
    std::vector<std::vector<uint16_t>> grid_;
    std::vector<Cell> starts_;
    Rect playerArt_, chaserArt_, wallUpright_, wallAcross_, lightArt_, lightAt_, exitSpot_;
    std::array<Rect, 5> buttonArt_{}, buttonAt_{};
    int32_t line_ = 0;
    uint16_t framesPerMove_ = 1, solveWait_ = 0;
    SoundRef failSound_, moveSound_, solveSound_;
    Outcome solved_, exit_;

    std::vector<Piece> pieces_;
    int frame_ = -1, pressed_ = -1;
    bool resetting_ = false, isSolved_ = false, leavingNow_ = false, hidden_ = false;
    uint32_t nextFrameMs_ = 0, solveAtMs_ = 0, moveAtMs_ = 0;
    bool turnByTurn_ = false;   // (games 10 and 11: see animateInTurn)
    bool ownPointerShapes_ = false;   // (game 14: see partShape)
    bool noExitByte_ = false;  // (games 5 to 9: see the constructor)
    bool slidesOffRight_ = false;     // (game 5: see the constructor)
    int slideSteps_ = 0;  // (game 5) the frames the solved piece has moved right (slideOffRight)
    size_t mover_ = 0;   // (games 10 and 11) the piece sliding now: 0 the player's, then each pursuer
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    int firstMoveOut() const;
#endif
};

// The wolf's commands (type 198), as in the original: the name the commands are
// left under (the wolf's film, or the maze, takes them from there), the interface panel of the commands, the control
// copied for each command's button and the text that lists the commands chosen; the most that may be chosen; what is
// put after each in that text; a flag set once they are given; then the commands, each a film's name (also its
// button's name) with the command's name, the sound of choosing it and the sound of giving it; and the sounds of
// beginning to give them, of the end of giving them, and of there being no room for more.
// The panel is shown with a button for each command, named after its film and showing the command's name. Its
// buttons and its own controls send their actions to "Engine_WolfCommand": 11 a command chosen (added to the list,
// its name to the text, its sound played; with the list full, the full sound, unless the list was given since, when
// it starts over), 12 the list cleared, 13 the list given. Giving disables the panel and plays the beginning sound,
// then each command's sound in turn and the ending sound, each when the one before has finished; then the list is
// left under the record's name, the flag is set and the panel enabled again. The list is kept after it is given:
// commands chosen next are added to it. Leaving the scene hides the panel, clears the text and takes the buttons away.
class WolfCommandsPuzzle : public Puzzle {
public:
    void read(In& in) override {
        listName_ = in.name();
        dialog_ = in.name();
        button_ = in.name();
        text_ = in.name();
        most_ = in.u32();
        after_ = in.name();
        given_.label = in.s16();
        given_.value = in.u8();
        const int16_t count = in.s16();
        for (int16_t i = 0; i < count; ++i) {
            Command c;
            c.film = in.name();
            c.name = in.name();
            c.chosenSound.read(in);
            c.givenSound.read(in);
            commands_.push_back(std::move(c));
        }
        startSound_.read(in);
        endSound_.read(in);
        fullSound_.read(in);
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            state = State::Run;
            engine_ = &e;
            e.handlePanelActions(kHandler, [this, &e](const ndui::Action& a, const std::string& sender) { act(e, a, sender); });
            std::vector<std::string> films;
            for (const Command& c : commands_) {
                if (!e.panels().create(c.film, button_, dialog_)) {
                    e.log("wolf commands: no button could be made for " + c.film + " from " + button_);
                    // (As in the original: a button the interface library cannot copy from its template gives the error
                    // routine's warning, its words and module, always; the reading goes on.)
                    e.programWarning(e.placedText("program-error", "button_template"),
                                     e.placedText("program-error", "buttons_module"));
                    continue;
                }
                films.push_back(c.film);
                e.panelCommand(ndui::kSet, c.film, c.name, 0);
            }
            e.panelCommand(ndui::kShow, dialog_, "", 1);
            e.panelCommand(ndui::kEnable, dialog_, "", 1);
            Engine* engine = &e;
            const std::string dialog = dialog_, text = text_;
            e.onSceneLeft([engine, dialog, text, films] {
                engine->panelCommand(ndui::kHide, dialog, "", 1);
                engine->panelCommand(ndui::kSet, text, "", 0);
                for (const std::string& f : films) engine->panels().destroy(f);
            });
        }
        if (state != State::Run || done_) return;
        // Giving: each sound waited for (once it has begun) before the next.
        if (sound_) {
            if (sound_->playing(e)) return;
            sound_ = nullptr;
        }
        ++index_;
        if (index_ < int(list_.size())) {
            const Command* c = find(list_[size_t(index_)]);
            if (c) play(e, c->givenSound);
            return;
        }
        if (index_ == int(list_.size())) {
            play(e, endSound_);
            return;
        }
        index_ = -1;
        e.leaveList(listName_, list_);
        e.setFlag(given_);
        e.panelCommand(ndui::kEnable, dialog_, "", 1);
        justGiven_ = true;
        done_ = true;
    }

private:
    static constexpr const char* kHandler = "Engine_WolfCommand";
    struct Command {
        std::string film, name;
        SpokenSoundBlock chosenSound, givenSound;
    };
    const Command* find(const std::string& film) const {
        for (const Command& c : commands_) {
            if (c.film == film) return &c;
        }
        return nullptr;
    }
    void play(Engine& e, const SpokenSoundBlock& s) {
        s.play(e);
        sound_ = &s;
    }
    // The maze that takes these commands (the scene record that takes lists under the same name), and the shortest
    // list of these films that gets its wolf out (defined after the maze).
    void act(Engine& e, const ndui::Action& a, const std::string& sender) {
        if (a.type == ndui::kCommit) {
            e.panelCommand(ndui::kDisable, dialog_, "", 1);
            play(e, startSound_);
            done_ = false;
        } else if (a.type == ndui::kSet) {
            e.panelCommand(ndui::kSet, text_, "", 0);
            list_.clear();
        } else if (a.type == ndui::kScroll) {
            if (list_.size() >= most_) {
                if (!justGiven_) {
                    fullSound_.play(e);
                    return;
                }
                e.panelCommand(ndui::kSet, text_, "", 0);
                list_.clear();
            }
            const Command* c = find(sender);
            if (!c) return;
            list_.push_back(c->film);
            c->chosenSound.play(e);
            e.panelCommand(ndui::kScroll, text_, c->name + after_, 0);
        } else {
            return;
        }
        justGiven_ = false;
    }

    std::string listName_, dialog_, button_, text_, after_;
    uint32_t most_ = 0;
    Flag given_;
    std::vector<Command> commands_;
    SpokenSoundBlock startSound_, endSound_, fullSound_;
    Engine* engine_ = nullptr;
    std::vector<std::string> list_;
    const SpokenSoundBlock* sound_ = nullptr;
    int index_ = -1;
    bool done_ = true, justGiven_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool nextClickPoint(int32_t& x, int32_t& y) const;
    std::vector<std::string> findAnswer(Engine& e) const;
    mutable bool solved_ = false;
    mutable std::vector<std::string> answer_;
#endif
};

// The wolf maze (type 199), as in the original: the name the wolf's commands are
// taken from (the wolf commands record's), the pointer shape over the puzzle, the maze as rows of letters (' ' empty,
// '*' path, 'L' a light, 'P' a pit, 'B' a barricade, 'S' a switch, 'E' the exit), the places of the first square
// and of the squares beside it and below it, the picture of the lights and where a light is in it, the barricades'
// flags (each a square, a flag and the value at which it is open) and the switches' (each a square, and the flag and
// value a paw sets), the wolf's square and the square it faces, the seconds a step takes and the seconds a step back
// takes, the films the commands were given with and each one's command, the sounds of a command taken, of the wolf
// blocked, of a command it cannot do and of its running, the outcomes of its coming back and of its getting out, and
// the shared ways out.
// A path square with more than two squares beside it across or down is a junction. A barricade is upright where it
// has squares above and below it, else lying (squares left and right); it stops only a wolf going along it, and only
// while its flag does not have its value. Lights passed by the wolf are lit (the only thing drawn).
// The commands are done one by one, each when the wolf stands still. Right, Left, Forward and Backward turn the wolf
// (a right angle, none, or round) and set it running, if the square ahead then is not a pit, a switch or empty; Jump
// sets it running over a pit ahead; Paw sets the flag of a switch ahead; Bark and Around do nothing. A command it
// cannot do is whined at and the rest are dropped. Running, the wolf steps on each step's time, following its path
// round bends (the first way on, in the order N, NE, E, SE, S, SW, W, NW, that is not back), and stops on a junction,
// before a pit, a switch or nothing, or before a closed barricade (blocked: the rest are dropped). With no commands
// left the wolf goes back the way it came, a step each step-back time, and the record ends with its outcome; reaching
// the exit ends it with the other.
class WolfMazePuzzle : public Puzzle {
public:
    void read(In& in) override {
        listName_ = in.name();
        shape_ = in.u16();
        const int16_t rows = in.s16();
        std::vector<std::string> lines;
        for (int16_t i = 0; i < rows; ++i) lines.push_back(in.name(50));
        const Rect first = in.rect(), right = in.rect(), below = in.rect();
        image_ = in.name();
        lightArt_ = in.rect();
        height_ = int(lines.size());
        width_ = lines.empty() ? 0 : int(lines[0].size());
        cells_.assign(size_t(width_ * height_), Cell{});
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                Cell& c = at(x, y);
                const char ch = x < int(lines[size_t(y)].size()) ? char(std::toupper(uint8_t(lines[size_t(y)][size_t(x)]))) : ' ';
                c.kind = ch == '*' ? Path : ch == 'L' ? Light : ch == 'P' ? Pit : ch == 'B' ? HBarricade : ch == 'S' ? Switch : ch == 'E' ? Exit : Empty;
                c.place = first.moved(x * (right.left - first.left), y * (below.top - first.top));
            }
        }
        for (int list = 0; list < 2; ++list) {
            const int16_t count = in.s16();
            for (int16_t i = 0; i < count; ++i) {
                const int32_t x = in.s32(), y = in.s32();
                Flag f;
                f.label = in.s16();
                f.value = in.u8();
                if (!inside(x, y)) continue;
                (list == 0 ? at(x, y).barricade : at(x, y).lever) = f;
            }
        }
        start_ = {in.s32(), in.s32()};
        const Point facing{in.s32(), in.s32()};
        stepTicks_ = int32_t(in.f32() * 50.0f);
        backTicks_ = int32_t(in.f32() * 50.0f);  // (truncated, as the original's conversion does)
        const int16_t mapped = in.s16();
        for (int16_t i = 0; i < mapped; ++i) {
            const std::string film = in.name();
            commandOf_[film] = commandNamed(in.name());
        }
        takenSound_.read(in);
        blockedSound_.read(in);
        invalidSound_.read(in);
        runningSound_.read(in);
        returned_ = readEnding(in);
        exited_ = readEnding(in);
        exits_.read(in);
        // Junctions, then which way each barricade lies (as in the original).
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                if (at(x, y).kind != Path) continue;
                int ways = 0;
                for (int d = 0; d < 8; d += 2) {
                    const Point n = ahead({x, y}, d);
                    if (inside(n.x, n.y) && at(n.x, n.y).kind != Empty) ++ways;
                }
                if (ways > 2) at(x, y).kind = Junction;
            }
        }
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                if (at(x, y).kind != HBarricade) continue;
                const auto has = [&](int d) {
                    const Point n = ahead({x, y}, d);
                    return inside(n.x, n.y) && at(n.x, n.y).kind != Empty;
                };
                if (has(kN) && has(kS)) at(x, y).kind = VBarricade;
            }
        }
        wolf_ = start_;
        heading_ = kN;
        for (int d = 0; d < 8; ++d) {
            if (ahead(start_, d) == facing) heading_ = d;
        }
        if (inside(wolf_.x, wolf_.y)) {
            trail_.push_back(wolf_);
            ++at(wolf_.x, wolf_.y).visits;
        }
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        (void)x, (void)y;
        return state == State::Run ? int32_t(shape_) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            takeCommands(e);
            lastMs_ = e.totalTimeMs();
            state = State::Run;
        }
        if (state != State::Run) return;
        // (The original's puzzles count time in fiftieths of a second.)
        const uint32_t ticks = (e.totalTimeMs() - lastMs_) / 20;
        lastMs_ += ticks * 20;
        tick(e, int32_t(ticks));
        if (state == State::Run) draw(e);
    }

private:
    enum Kind { Empty, Path, Junction, Pit, VBarricade, HBarricade, Light, Switch, Exit };
    enum Command { None = 0, Right = 1, Left = 2, Forward = 3, Backward = 4, Around = 5, Bark = 6, Jump = 9, Paw = 10, Return = 11 };
    enum Result { Done, Running, Exited, Returned, Blocked };
    // Headings in the order the original looks round: N, NE, E, SE, S, SW, W, NW.
    static constexpr int kN = 0, kE = 2, kS = 4, kW = 6;
    struct Point {
        int32_t x = 0, y = 0;
        bool operator==(const Point& o) const { return x == o.x && y == o.y; }
    };
    struct Cell {
        Kind kind = Empty;
        Rect place;
        Flag barricade, lever;
        int visits = 0;
    };
    static Command commandNamed(const std::string& name) {
        static const std::pair<const char*, Command> names[] = {{"Right", Right}, {"Left", Left}, {"Forward", Forward},
                                                                {"Backward", Backward}, {"Around", Around}, {"Bark", Bark},
                                                                {"Jump", Jump}, {"Paw", Paw}, {"Return", Return}};
        for (const auto& [n, c] : names) {
            if (name == n) return c;
        }
        return None;
    }
    // The commands left by the wolf commands record. (The original takes them as it reads the record; here it is done
    // as the record begins, the engine reading a scene's records ahead to ready its films.)
    void takeCommands(Engine& e) {
        std::vector<std::string> films;
        if (!e.takeList(listName_, films)) {
            e.log("wolf maze: no commands were left under " + listName_);
            return;
        }
        for (const std::string& f : films) {
            const auto found = commandOf_.find(f);
            if (found == commandOf_.end()) {
                e.log("wolf maze: the film " + f + " is not mapped to a wolf command");
                continue;
            }
            commands_.push_back(found->second);
        }
    }
    // A flag as the maze sees it: a copy tried for the aid keeps the switches it pawed to itself.
    bool holds(Engine& e, const Flag& f) const {
        if (simulating_) {
            const auto found = simFlags_.find(f.label);
            if (found != simFlags_.end()) return found->second == f.value;
        }
        return e.flag(f.label, f.value);
    }
    void setLever(Engine& e, const Flag& f) {
        if (simulating_) simFlags_[f.label] = f.value;
        else e.setFlag(f);
    }
    bool inside(int32_t x, int32_t y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
    Cell& at(int32_t x, int32_t y) { return cells_[size_t(y * width_ + x)]; }
    const Cell& at(int32_t x, int32_t y) const { return cells_[size_t(y * width_ + x)]; }
    static Point ahead(Point p, int heading) {
        static const int dx[8] = {0, 1, 1, 1, 0, -1, -1, -1}, dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
        return {p.x + dx[heading], p.y + dy[heading]};
    }
    Kind kindAhead(int heading, Point& n) const {
        n = ahead(wolf_, heading);
        return inside(n.x, n.y) ? at(n.x, n.y).kind : Empty;
    }
    void stepTo(Point n) {
        wolf_ = n;
        trail_.push_back(n);
        ++at(n.x, n.y).visits;
    }
    // A command (the original's): true if the wolf can do it.
    bool command(Engine& e, Command c) {
        Point n;
        switch (c) {
            case Bark:
            case Around:
                return true;
            case Jump:
                if (!inside(ahead(wolf_, heading_).x, ahead(wolf_, heading_).y) || kindAhead(heading_, n) != Pit) return false;
                running_ = jumping_ = true;
                return true;
            case Paw:
                if (!inside(ahead(wolf_, heading_).x, ahead(wolf_, heading_).y) || kindAhead(heading_, n) != Switch) return false;
                setLever(e, at(n.x, n.y).lever);
                return true;
            case Return:
                backing_ = true;
                return true;
            default: {
                // (Turns as the original makes them: right a quarter clockwise, left a quarter the other way.)
                const int turn = c == Right ? 2 : c == Left ? 6 : c == Backward ? 4 : 0;
                const int heading = (heading_ + turn) % 8;
                const Point a = ahead(wolf_, heading);
                if (!inside(a.x, a.y)) return false;
                const Kind k = kindAhead(heading, n);
                if (k == Pit || k == Switch || k == Empty) return false;
                heading_ = heading;
                running_ = true;
                return true;
            }
        }
    }
    // A running wolf meeting nothing ahead turns to the first way on that is not back.
    void followBend() {
        Point n;
        if (kindAhead(heading_, n) != Empty) return;
        const int back = (heading_ + 4) % 8;
        for (int d = 0; d < 8; ++d) {
            if (d == back) continue;
            if (kindAhead(d, n) != Empty) {
                heading_ = d;
                return;
            }
        }
    }
    Result update(Engine& e, int32_t ticks) {
        if (running_) {
            timer_ += ticks;
            if (timer_ < stepTicks_) return Running;
            timer_ = 0;
            followBend();
            Point n;
            const Point a = ahead(wolf_, heading_);
            if (!inside(a.x, a.y)) {
                running_ = false;
                return Done;
            }
            const Kind k = kindAhead(heading_, n);
            if (k == Light || k == Path || (k == Pit && jumping_)) {
                jumping_ = false;
                stepTo(n);
                return Running;
            }
            if (k == Junction) {
                stepTo(n);
                running_ = false;
                return Done;
            }
            if (k == Exit) {
                stepTo(n);
                running_ = false;
                return Exited;
            }
            if (k == HBarricade || k == VBarricade) {
                const bool along = k == HBarricade ? (heading_ == kE || heading_ == kW) : (heading_ == kN || heading_ == kS);
                if (along && !holds(e, at(n.x, n.y).barricade)) {
                    running_ = false;
                    return Blocked;
                }
                stepTo(n);
                return Running;
            }
            running_ = false;  // (a pit, a switch or nothing ahead)
            return Done;
        }
        if (backing_) {
            timer_ += ticks;
            if (timer_ < backTicks_) return Running;
            timer_ = 0;
            if (trail_.empty()) {
                backing_ = false;
                return Returned;
            }
            wolf_ = trail_.back();
            trail_.pop_back();
            --at(wolf_.x, wolf_.y).visits;
            return Running;
        }
        return trail_.empty() ? Returned : Done;
    }
    void tick(Engine& e, int32_t ticks) {
        switch (update(e, ticks)) {
            case Done:
                if (commands_.empty()) {
                    command(e, Return);
                    return;
                }
                {
                    const Command c = commands_.front();
                    commands_.pop_front();
                    if (command(e, c)) {
                        takenSound_.play(e);
                    } else {
                        invalidSound_.play(e);
                        commands_.clear();
                    }
                }
                return;
            case Running:
                if (!runningSound_.playing(e)) runningSound_.play(e);
                return;
            case Exited:
                end(e, exited_);
                return;
            case Blocked:
                blockedSound_.play(e);
                commands_.clear();
                command(e, Return);
                return;
            case Returned:
                if (commands_.empty()) end(e, returned_);
                return;
        }
    }
    void end(Engine& e, const SoundedEnding& o) {
        e.setFlag(o.flag);
        o.sound.play(e);
        e.changeScene(o.change);
        finish();
    }
    void draw(Engine& e) {
        if (!picture_) return;
        for (const Cell& c : cells_) {
            if (c.kind == Light && c.visits > 0) e.draw({kPuzzleZ, picture_, lightArt_, c.place.left, c.place.top});
        }
    }

    std::string listName_, image_;
    uint16_t shape_ = 0;
    int width_ = 0, height_ = 0;
    std::vector<Cell> cells_;
    Rect lightArt_;
    Point start_;
    int32_t stepTicks_ = 25, backTicks_ = 17;
    std::map<std::string, Command> commandOf_;
    SpokenSoundBlock takenSound_, blockedSound_, invalidSound_, runningSound_;
    SoundedEnding returned_, exited_;
    ExitZones exits_;
    std::deque<Command> commands_;
    std::shared_ptr<const Surface> picture_;
    Point wolf_;
    int heading_ = kN;
    std::vector<Point> trail_;
    bool running_ = false, backing_ = false, jumping_ = false;
    int32_t timer_ = 0;
    uint32_t lastMs_ = 0;
    bool simulating_ = false;
    std::map<int16_t, uint8_t> simFlags_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    std::string testText(const std::string& name) const override;
    bool reachesNextTo(Point to, const std::vector<Point>& gates, uint32_t mask) const;
    const std::string& listName() const;
    std::vector<std::string> solveFilms(Engine& e, const std::vector<std::string>& films, size_t most) const;
    bool pawsNewSwitch(Engine& e, const std::vector<Command>& commands) const;
    bool getsOut(Engine& e, const std::vector<Command>& commands) const;
#endif
};

// The shovel measure (type 205), game 17's: a shovel walked over a grid of graves, along a hidden path of compass steps
// from a starting cell. The four buttons (and the arrow keys) turn it to north, south, east or west, the go button (and
// Enter) steps it one cell where the cell is walkable; its key handler takes the arrows' codes as typed characters too
// ('%' west, '&' north, an apostrophe east, '(' south), and no other key, so the cheat keys stay free; each turn or
// step takes the
// record's time, input waiting until it is over, with its sound. A step ending on the run of the path's step now walked
// sets the count of steps off the path back to zero, any other adds one; ending on that step's end goes on to the next.
// More steps off than the record allows takes the losing way out; the path's end, the winning one. A tape shows a
// number for the way the shovel faces, as the original works it out: the cells ahead counted, at most as many as its
// pictures, stopping at a corner of the path reached going that way or at the place it last showed, where it is right;
// else a number drawn by chance (one most often) and that place kept. The compass and the shovel turn smoothly at an
// even pace, the shortest way round (a half turn between north and south by the east, between east and west by the
// south, as the original's turn between the two facings works out); the shovel steps on a straight line; the tape draws
// in as a turn or step starts and out with the
// new number. The ways out are the shared ones besides.
class ShovelMeasurePuzzle : public Puzzle {
public:
    void read(In& in) override {
        buttonShape_ = in.u16();
        limit_ = in.u32();
        seconds_ = readDouble(in);
        image_ = in.name();
        for (Rect& r : turnButtons_) r = rectAsWritten(in);  // (north, south, east, west)
        dialPiece_ = rectAsWritten(in);
        dialPlace_ = rectAsWritten(in);
        pivotX_ = readDouble(in) - dialPlace_.left;
        pivotY_ = readDouble(in) - dialPlace_.top;
        goPiece_ = rectAsWritten(in);
        goPlace_ = rectAsWritten(in);
        start_.x = in.s32();
        start_.y = in.s32();
        startFacing_ = direction(in.name());
        shovelPiece_ = rectAsWritten(in);
        tapePlace_ = rectAsWritten(in);
        const int16_t lists = in.s16();
        for (int16_t i = 0; i < lists; ++i) {
            const int16_t count = in.s16();
            std::vector<Rect>& frames = tape_[count];
            frames.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : frames) r = rectAsWritten(in);
        }
        cell0_ = rectAsWritten(in);
        cellAcross_ = rectAsWritten(in);
        cellDown_ = rectAsWritten(in);
        rows_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::string& row : rows_) row = in.name();
        Point at = start_;
        const int16_t steps = in.s16();
        for (int16_t i = 0; i < steps; ++i) {
            Step s;
            s.facing = direction(in.name());
            const uint32_t count = in.u32();
            s.from = at;
            s.to = {at.x + kDx[s.facing] * int32_t(count), at.y + kDy[s.facing] * int32_t(count)};
            corners_[{s.to.x, s.to.y}].insert(s.facing);
            path_.push_back(s);
            at = s.to;
        }
        turnSound_.read(in);
        stepSound_.read(in);
        won_.read(in);
        lost_.read(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (anyContains(turnButtons_, x, y)) return buttonShape_;
        if (goPlace_.contains(x, y)) return buttonShape_;
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_) return false;
        for (size_t b = 0; b < turnButtons_.size(); ++b) {
            if (turnButtons_[b].contains(x, y)) {
                turn(e, kButtonFacing[b]);
                return true;
            }
        }
        if (goPlace_.contains(x, y)) {
            go(e);
            return true;
        }
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            at_ = target_ = start_;
            facing_ = newFacing_ = startFacing_;
            turning_ = moving_ = false;
            step_ = 0;
            off_ = 0;
            decoy_ = {0, 0};
            clock_ = 0;
            began_ = -2 * seconds_;
            value_ = shown_ = measure(e, at_, facing_);
            lastMs_ = now;
            ending_ = nullptr;
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (ending_->sound.playing(e)) return;
            makeEnding(e, ending_->change);
            finish();
            return;
        }
        e.requestArrows();
        e.requestKeyCodes({13, kCodeLeft, kCodeUp, kCodeRight, kCodeDown});
        Engine::Key arrow;
        while (e.takeArrow(arrow)) {
            turn(e, arrow == Engine::Key::Up ? kN : arrow == Engine::Key::Down ? kS : arrow == Engine::Key::Right ? kE : kW);
        }
        for (int key = e.takeKey(); key >= 0; key = e.takeKey()) {
            if (key == 13) go(e);
            else if (key == kCodeUp) turn(e, kN);
            else if (key == kCodeDown) turn(e, kS);
            else if (key == kCodeRight) turn(e, kE);
            else if (key == kCodeLeft) turn(e, kW);
        }
        // (The puzzles' time goes in fiftieths of a second, as in the original.)
        const uint32_t ticks = (now - lastMs_) / 20;
        lastMs_ += ticks * 20;
        clock_ += ticks / 50.0;
        if (turning_ && began_ + seconds_ <= clock_) {
            facing_ = newFacing_;
            turning_ = false;
            shown_ = value_;
        }
        if (moving_ && began_ + seconds_ <= clock_) {
            at_ = target_;
            shown_ = value_;
            moving_ = false;
            if (step_ < path_.size()) {
                const Step& s = path_[step_];
                bool on = false;
                for (Point p = s.from;; p = {p.x + kDx[s.facing], p.y + kDy[s.facing]}) {
                    on = on || (p.x == at_.x && p.y == at_.y);
                    if (p.x == s.to.x && p.y == s.to.y) break;
                }
                off_ = on ? 0 : off_ + 1;
                if (at_.x == s.to.x && at_.y == s.to.y) ++step_;
            }
        }
        if (off_ > limit_) {
            end(e, lost_);
            return;
        }
        if (step_ >= path_.size() && !path_.empty()) {
            end(e, won_);
            return;
        }
        draw(e);
    }

private:
    struct Point {
        int32_t x = 0, y = 0;
    };
    struct Step {
        int facing = 0;
        Point from, to;
    };
    static constexpr int kN = 0, kE = 1, kS = 2, kW = 3;
    static constexpr int kDx[4] = {0, 1, 0, -1}, kDy[4] = {-1, 0, 1, 0};
    static constexpr int kButtonFacing[4] = {kN, kS, kE, kW};  // (the buttons as the record gives them)
    static int direction(const std::string& name) {
        if (name == "N") return kN;
        if (name == "E") return kE;
        if (name == "S") return kS;
        if (name == "W") return kW;
        throw Error("a direction that is not a compass point: " + name);
    }
    bool idle() const { return clock_ >= began_ + seconds_; }
    bool walkable(Point p) const {
        if (p.y < 0 || size_t(p.y) >= rows_.size() || p.x < 0 || size_t(p.x) >= rows_[size_t(p.y)].size()) return false;
        return rows_[size_t(p.y)][size_t(p.x)] == ' ';
    }
    Rect cellRect(Point p) const {
        const int32_t left = cell0_.left + (cellAcross_.left - cell0_.left) * p.x, top = cell0_.top + (cellDown_.top - cell0_.top) * p.y;
        return {left, top, left + cell0_.width(), top + cell0_.height()};
    }
    int measure(Engine& e, Point p, int facing) {
        const int most = tape_.empty() ? 0 : tape_.rbegin()->first;
        int k = 0;
        for (;;) {
            const Point ahead{p.x + kDx[facing], p.y + kDy[facing]};
            if (!walkable(ahead) || k >= most) break;
            ++k;
            const auto corner = corners_.find({ahead.x, ahead.y});
            if ((ahead.x == decoy_.x && ahead.y == decoy_.y) || (corner != corners_.end() && corner->second.count(facing) != 0)) return k;
            p = ahead;
        }
        if (k == 0) return 0;
        const int drawn = std::max(krol::UniformInt<int>(0, std::min(most, k))(e.random()), 1);
        // (The decoy is counted from where the pose began, as the original does.)
        decoy_ = {pose_.x + kDx[facing] * drawn, pose_.y + kDy[facing] * drawn};
        return drawn;
    }
    void turn(Engine& e, int facing) {
        if (!idle() || facing == facing_) return;
        newFacing_ = facing;
        turning_ = true;
        turnSound_.play(e);
        began_ = clock_;
        pose_ = at_;
        value_ = measure(e, at_, newFacing_);
    }
    void go(Engine& e) {
        if (!idle()) return;
        const Point ahead{at_.x + kDx[facing_], at_.y + kDy[facing_]};
        if (!walkable(ahead)) return;
        target_ = ahead;
        moving_ = true;
        stepSound_.play(e);
        began_ = clock_;
        pose_ = target_;
        value_ = measure(e, target_, facing_);
    }
    void end(Engine& e, const SoundedOutcome& o) {
        if (o.flag.label != kNoFlag) e.setFlag(o.flag);
        o.sound.play(e);
        ending_ = &o;
        handOverEnding(e, o.change, o.sound);
    }
    void draw(Engine& e) {
        if (!picture_) return;
        const double p = seconds_ > 0 ? std::clamp((clock_ - began_) / seconds_, 0.0, 1.0) : 1.0;
        const double kQuarter = 1.5707963267948966;
        double angle = facing_ * kQuarter;
        if (turning_) {
            double turn = std::remainder((newFacing_ - facing_) * kQuarter, 4 * kQuarter);
            angle += turn * p;
        }
        int32_t ox = 0, oy = 0;
        // The compass, turned about its pivot.
        if (!dialPiece_.empty()) {
            auto dial = turned(*picture_, dialPiece_, angle, pivotX_, pivotY_, ox, oy);
            e.draw({puzzleZ(e), dial, {0, 0, dial->width, dial->height}, int32_t(std::lround(dialPlace_.left + pivotX_)) + ox,
                    int32_t(std::lround(dialPlace_.top + pivotY_)) + oy});
        }
        // The shovel, turned about its middle, at its cell's middle (between two cells while it steps).
        if (!shovelPiece_.empty()) {
            const Rect from = cellRect(at_), to = cellRect(moving_ ? target_ : at_);
            const double cx = from.left + (to.left - from.left) * (moving_ ? p : 0) + cell0_.width() / 2.0;
            const double cy = from.top + (to.top - from.top) * (moving_ ? p : 0) + cell0_.height() / 2.0;
            auto shovel = turned(*picture_, shovelPiece_, angle, shovelPiece_.width() / 2, shovelPiece_.height() / 2, ox, oy);
            e.draw({puzzleZ(e) + 1, shovel, {0, 0, shovel->width, shovel->height}, int32_t(std::lround(cx)) + ox, int32_t(std::lround(cy)) + oy});
        }
        if (moving_ && !goPiece_.empty()) e.draw({puzzleZ(e), picture_, goPiece_, goPlace_.left, goPlace_.top});
        // The tape, as the original draws it: in as a turn or step begins, out with the new number. A count's list of n
        // frames shows frame n x (1 - 2p) over the first half of the time and n x (2p - 1) over the second, cut to a
        // whole frame and kept within the list, and its last frame at rest; a count of zero shows list 1's first.
        const auto frameOf = [&](int count, double part) -> const Rect* {
            const auto list = tape_.find(count == 0 ? 1 : count);
            if (list == tape_.end() || list->second.empty()) return nullptr;
            const int n = int(list->second.size());
            const size_t at = count == 0 ? 0 : size_t(std::clamp(int(n * part), 0, n - 1));
            return &list->second[at];
        };
        const Rect* frame = nullptr;
        if (idle()) frame = frameOf(shown_, 1.0);
        else if (p < 0.5) frame = frameOf(shown_, 1 - 2 * p);
        else frame = frameOf(value_, 2 * p - 1);
        if (frame) e.draw({puzzleZ(e), picture_, *frame, tapePlace_.left, tapePlace_.top});
    }

    uint16_t buttonShape_ = 0;
    uint32_t limit_ = 0, lastMs_ = 0;
    double seconds_ = 0.8, pivotX_ = 0, pivotY_ = 0, clock_ = 0, began_ = 0;
    std::string image_;
    std::array<Rect, 4> turnButtons_{};
    Rect dialPiece_, dialPlace_, goPiece_, goPlace_, shovelPiece_, tapePlace_, cell0_, cellAcross_, cellDown_;
    Point start_, at_, target_, decoy_, pose_;
    int startFacing_ = kN, facing_ = kN, newFacing_ = kN;
    std::map<int, std::vector<Rect>> tape_;
    std::vector<std::string> rows_;
    std::vector<Step> path_;
    std::map<std::pair<int32_t, int32_t>, std::set<int>> corners_;
    SpokenSoundBlock turnSound_, stepSound_;
    SoundedOutcome won_, lost_;
    ExitZones exits_;
    bool turning_ = false, moving_ = false;
    size_t step_ = 0;
    uint32_t off_ = 0;
    int value_ = 0, shown_ = 0;
    std::shared_ptr<const Surface> picture_;
    const SoundedOutcome* ending_ = nullptr;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    static int buttonFor(int facing);
#endif
};

// The escape puzzle (type 204), game 17's: a board of cells from rows of text ('*' a wall, and off the board), and
// pieces on it, kept and moved in the order of their names: the player, walked by the arrows (four places on the
// screen, or the arrow keys, whose codes as typed characters press them too: '%' west, '&' north, an apostrophe east,
// '(' south; a press waits, one deep, for the step under way to end); boxes, which
// a push moves one cell; balls, which roll on until stopped; lasers, whose beams run from them to the next wall or
// piece, and which the player cannot cross (a box or ball can). A step takes the piece's time; the player walks into
// a free cell, pushes a piece in the way (staying put) or bumps, each with its sound. When a named piece rests on its
// goal's cell the puzzle ends by that goal's outcome. The ways out are the shared ones.
class BoxPushPuzzle : public Puzzle {
public:
    void read(In& in) override {
        litSeconds_ = readDouble(in);
        static constexpr int kArrowOrder[4] = {kN, kS, kW, kE};
        for (int i = 0; i < 4; ++i) {
            Arrow& a = arrows_[size_t(kArrowOrder[i])];
            a.pressedPicture = rectAsWritten(in);
            a.place = rectAsWritten(in);
        }
        arrowShape_ = in.u16();
        cell0_ = rectAsWritten(in);
        cellAcross_ = rectAsWritten(in);
        cellDown_ = rectAsWritten(in);
        image_ = in.name();
        rows_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::string& row : rows_) row = in.name(50);
        kinds_[kPlayer].seconds = readDouble(in);
        kinds_[kPlayer].walk = readFacings(in);
        kinds_[kPlayer].push = readFacings(in);
        for (SpokenSoundBlock& s : kinds_[kPlayer].sounds) s.read(in);
        for (int kind : {kBall, kBox}) {
            kinds_[kind].seconds = readDouble(in);
            kinds_[kind].walk = readFacings(in);
            kinds_[kind].sounds[0].read(in);
        }
        kinds_[kLaser].walk = readFacings(in);
        kinds_[kLaser].push = readFacings(in);
        const int16_t pieces = in.s16();
        for (int16_t i = 0; i < pieces; ++i) {
            Piece p;
            p.name = in.name();
            const std::string kind = in.name();
            p.kind = kind == "Player" ? kPlayer : kind == "Ball" ? kBall : kind == "Box" ? kBox : kind == "Laser" ? kLaser : -1;
            if (p.kind < 0) throw Error("a piece of a kind the escape puzzle does not know: " + kind);
            p.x = int32_t(in.u32());
            p.y = int32_t(in.u32());
            p.facing = direction(in.name());
            first_.push_back(p);
        }
        // (Kept in the order of their names, as the original keeps them: it moves and draws them in that order.)
        std::stable_sort(first_.begin(), first_.end(), [](const Piece& a, const Piece& b) { return a.name < b.name; });
        goals_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Goal& g : goals_) {
            g.piece = in.name();
            g.x = int32_t(in.u32());
            g.y = int32_t(in.u32());
            g.outcome.read(in);
        }
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        for (const Arrow& a : arrows_) {
            if (a.litFor < 0 && a.place.contains(x, y)) return arrowShape_;
        }
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_) return false;
        for (size_t d = 0; d < arrows_.size(); ++d) {
            if (arrows_[d].place.contains(x, y)) {
                press(int(d));
                return true;
            }
        }
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            pieces_ = first_;
            for (Arrow& a : arrows_) a.litFor = -1;
            ending_ = nullptr;
            lastMs_ = now;
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (ending_->outcome.sound.playing(e)) return;
            makeEnding(e, ending_->outcome.change);
            finish();
            return;
        }
        e.requestArrows();
        e.requestKeyCodes({kCodeLeft, kCodeUp, kCodeRight, kCodeDown});
        Engine::Key arrow;
        while (e.takeArrow(arrow)) {
            press(arrow == Engine::Key::Up ? kN : arrow == Engine::Key::Down ? kS : arrow == Engine::Key::Right ? kE : kW);
        }
        for (int key = e.takeKey(); key >= 0; key = e.takeKey()) {
            if (key == kCodeUp) press(kN);
            else if (key == kCodeDown) press(kS);
            else if (key == kCodeRight) press(kE);
            else if (key == kCodeLeft) press(kW);
        }
        // (The puzzles' time goes in fiftieths of a second, as in the original.)
        const uint32_t ticks = (now - lastMs_) / 20;
        lastMs_ += ticks * 20;
        if (ticks > 0) {
            for (Arrow& a : arrows_) {
                if (a.litFor < 0) continue;
                a.litFor += ticks / 50.0;
                if (a.litFor > litSeconds_) a.litFor = -1;
            }
            bool changed = update(e, ticks / 50.0);
            for (int pass = 0; changed && pass < 100; ++pass) changed = update(e, 0);
            for (const Goal& g : goals_) {
                const Piece* p = find(g.piece);
                if (!p || p->x != g.x || p->y != g.y || p->request >= 0 || !done(*p)) continue;
                if (g.outcome.flag.label != kNoFlag) e.setFlag(g.outcome.flag);
                g.outcome.sound.play(e);
                ending_ = &g;
                handOverEnding(e, g.outcome.change, g.outcome.sound);
                return;
            }
        }
        draw(e);
    }

private:
    static constexpr int kN = 0, kS = 1, kE = 2, kW = 3;  // (the order of the original's pictures for a piece)
    static constexpr int kDx[4] = {0, 0, 1, -1}, kDy[4] = {-1, 1, 0, 0};
    static constexpr int kPlayer = 0, kBall = 1, kBox = 2, kLaser = 3;
    enum class At { Free, Piece, Beam, Wall };
    enum class Doing { Nothing, Move, Push };
    using Facings = std::array<std::vector<Rect>, 4>;
    struct Arrow {
        Rect pressedPicture, place;
        double litFor = -1;  // (time since pressed; -1 while not lit)
    };
    struct Kind {
        double seconds = 0;
        Facings walk, push;
        std::array<SpokenSoundBlock, 3> sounds;  // (the player's: a step, a push, a bump; the others' first: a step)
    };
    struct Piece {
        std::string name;
        int kind = 0, facing = kN, request = -1;
        int32_t x = 0, y = 0;
        Doing doing = Doing::Nothing;
        double elapsed = 1e9;
        std::vector<std::pair<std::pair<int32_t, int32_t>, int>> beam;  // (a laser's: cells and their direction)
    };
    struct Goal {
        std::string piece;
        int32_t x = 0, y = 0;
        SoundedOutcome outcome;
    };
    static Facings readFacings(In& in) {
        Facings f;
        for (std::vector<Rect>& list : f) {
            list.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : list) r = rectAsWritten(in);
        }
        return f;
    }
    static int direction(const std::string& name) {
        if (name == "N") return kN;
        if (name == "S") return kS;
        if (name == "E") return kE;
        if (name == "W") return kW;
        throw Error("a direction that is not a compass point: " + name);
    }
    bool wall(int32_t x, int32_t y) const {
        if (y < 0 || size_t(y) >= rows_.size() || x < 0 || size_t(x) >= rows_[size_t(y)].size()) return true;
        return rows_[size_t(y)][size_t(x)] == '*';
    }
    static At at(const std::vector<Piece>& pieces, int32_t x, int32_t y, bool walled) {
        if (walled) return At::Wall;
        for (const Piece& p : pieces) {
            if (p.x == x && p.y == y) return At::Piece;
            for (const auto& [cell, d] : p.beam) {
                if (cell.first == x && cell.second == y) return At::Beam;
            }
        }
        return At::Free;
    }
    At at(int32_t x, int32_t y) const { return at(pieces_, x, y, wall(x, y)); }
    double seconds(const Piece& p) const { return kinds_[size_t(p.kind)].seconds; }
    bool done(const Piece& p) const { return p.elapsed >= seconds(p); }
    const Piece* find(const std::string& name) const {
        for (const Piece& p : pieces_) {
            if (p.name == name) return &p;
        }
        return nullptr;
    }
    void press(int d) {
        Arrow& a = arrows_[size_t(d)];
        if (a.litFor >= 0) return;
        for (Piece& p : pieces_) {
            if (p.kind == kPlayer) p.request = d;
        }
        a.litFor = 0;
    }
    static void beamOf(const std::vector<Piece>& pieces, Piece& laser, const BoxPushPuzzle& board) {
        laser.beam.clear();
        int32_t x = laser.x + kDx[laser.facing], y = laser.y + kDy[laser.facing];
        for (;;) {
            if (board.wall(x, y)) break;
            bool piece = false;
            for (const Piece& p : pieces) piece = piece || (p.x == x && p.y == y);
            if (piece) break;
            const std::pair<std::pair<int32_t, int32_t>, int> here{{x, y}, laser.facing};
            if (std::find(laser.beam.begin(), laser.beam.end(), here) != laser.beam.end()) break;
            laser.beam.push_back(here);
            x += kDx[laser.facing], y += kDy[laser.facing];
        }
    }
    // One pass over the pieces, in order: whether any moved or pushed.
    bool update(Engine& e, double dt) {
        bool changed = false;
        for (Piece& p : pieces_) {
            p.elapsed += dt;
            if (p.kind == kLaser) {
                beamOf(pieces_, p, *this);
                continue;
            }
            if (p.request < 0 || !done(p)) continue;
            const int d = p.request;
            const int32_t tx = p.x + kDx[d], ty = p.y + kDy[d];
            const At there = at(tx, ty);
            const Kind& kind = kinds_[size_t(p.kind)];
            p.facing = d;
            if (p.kind == kPlayer) {
                p.request = -1;
                p.doing = Doing::Nothing;
                if (there == At::Free) {
                    p.x = tx, p.y = ty;
                    p.doing = Doing::Move;
                    p.elapsed = 0;
                    kind.sounds[0].play(e);
                    changed = true;
                } else if (there == At::Piece) {
                    kind.sounds[1].play(e);
                    p.doing = Doing::Push;
                    for (Piece& q : pieces_) {
                        if (q.x == tx && q.y == ty && q.kind != kLaser) q.request = d;
                    }
                    p.elapsed = 0;
                    changed = true;
                } else {
                    kind.sounds[2].play(e);
                }
            } else if (p.kind == kBox) {
                p.request = -1;
                p.doing = Doing::Nothing;
                if (there == At::Free || there == At::Beam) {
                    p.x = tx, p.y = ty;
                    p.doing = Doing::Move;
                    p.elapsed = 0;
                    kind.sounds[0].play(e);
                    changed = true;
                }
            } else if (p.kind == kBall) {
                if (there == At::Free || there == At::Beam) {
                    p.x = tx, p.y = ty;
                    p.doing = Doing::Move;
                    p.elapsed = 0;
                    kind.sounds[0].play(e);
                    changed = true;
                } else {
                    p.doing = Doing::Nothing;
                    p.request = -1;
                    p.elapsed = 0;
                }
            }
        }
        return changed;
    }
    Rect cellRect(int32_t x, int32_t y) const {
        const int32_t left = cell0_.left + (cellAcross_.left - cell0_.left) * x, top = cell0_.top + (cellDown_.top - cell0_.top) * y;
        return {left, top, left + cell0_.width(), top + cell0_.height()};
    }
    void drawFrame(Engine& e, const std::vector<Rect>& list, size_t frame, int32_t x, int32_t y) {
        if (list.empty()) return;
        e.draw({puzzleZ(e), picture_, list[std::min(frame, list.size() - 1)], x, y});
    }
    void draw(Engine& e) {
        if (!picture_) return;
        for (const Piece& p : pieces_) {
            const Kind& kind = kinds_[size_t(p.kind)];
            const Rect here = cellRect(p.x, p.y);
            if (p.kind == kLaser) {
                drawFrame(e, kind.walk[size_t(p.facing)], 0, here.left, here.top);
                for (const auto& [cell, d] : p.beam) {
                    const std::vector<Rect>& list = kind.push[size_t(d)];
                    const size_t count = std::max<size_t>(kind.push[kN].size(), 1);
                    const Rect c = cellRect(cell.first, cell.second);
                    drawFrame(e, list, size_t(std::max(p.elapsed, 0.0) * 15) % count, c.left, c.top);
                }
                continue;
            }
            const double t = seconds(p) > 0 ? std::clamp(p.elapsed / seconds(p), 0.0, 1.0) : 1.0;
            if (p.doing == Doing::Move) {
                const size_t n = std::max<size_t>(kind.walk[kN].size(), 1);
                const Rect from = cellRect(p.x - kDx[p.facing], p.y - kDy[p.facing]);
                drawFrame(e, kind.walk[size_t(p.facing)], std::min(size_t(double(n) * t), n - 1), int32_t(from.left + (here.left - from.left) * t),
                          int32_t(from.top + (here.top - from.top) * t));
            } else if (p.doing == Doing::Push) {
                const size_t n = std::max<size_t>(kind.push[kN].size(), 1);
                drawFrame(e, kind.push[size_t(p.facing)], std::min(size_t(double(n) * t), n - 1), here.left, here.top);
            } else {
                drawFrame(e, kind.walk[size_t(p.facing)], 0, here.left, here.top);
            }
        }
        for (const Arrow& a : arrows_) {
            if (a.litFor >= 0) e.draw({puzzleZ(e) + 1, picture_, a.pressedPicture, a.place.left, a.place.top});
        }
    }
    double litSeconds_ = 0.08;
    std::array<Arrow, 4> arrows_{};
    uint16_t arrowShape_ = 0;
    Rect cell0_, cellAcross_, cellDown_;
    std::string image_;
    std::vector<std::string> rows_;
    std::array<Kind, 4> kinds_{};
    std::vector<Piece> first_, pieces_;
    std::vector<Goal> goals_;
    ExitZones exits_;
    const Goal* ending_ = nullptr;
    uint32_t lastMs_ = 0;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool still() const;
    int nextStep() const;
    mutable std::map<std::string, std::pair<int32_t, int>> planned_;  // (state -> the push's cell and
                                                                      // way; -1: walk to the goal)
#endif
};

// ── the graph (type 213) ──
// As in the original: no puzzle the player handles, but one step of a walk on a graph. Two of the game's values hold
// nodes (numbered from 1): the mover's, and one to keep away from. Run once, the record takes an edge of the mover's
// node by chance, drawing again while it leads to the node kept away from (or, with the record's switch, to a node next
// to it, while any other is left), writes the node reached into the mover's value and sets the record's three flags to
// say which kind of edge it was (0, 1 or 2). Then it is done. (The original's way of drawing again, which writes the
// new pick over the first pick's place in the list, is kept, as it changes later draws.)
class GraphWalk : public Puzzle {
public:
    void read(In& in) override {
        avoidValue_ = in.u16();
        moverValue_ = in.u16();
        notNext_ = in.u8() != 0;
        for (uint16_t& f : kindFlags_) f = in.u16();
        nodes_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::vector<Edge>& edges : nodes_) {
            in.s16();  // (its number, which the game does not use: nodes go by their place in the list)
            edges.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Edge& d : edges) {
                d.to = int32_t(in.u32());
                d.kind = in.u8();
            }
        }
    }
    void execute(Engine& e) override {
        const int cur = int(e.value(moverValue_)) - 1, avoid = int(e.value(avoidValue_)) - 1;
        if (cur < 0 || size_t(cur) >= nodes_.size() || nodes_[size_t(cur)].empty()) {
            finish();
            return;
        }
        const auto pick = [&](size_t n) { return krol::UniformInt<size_t>(0, n - 1)(e.random()); };
        std::vector<Edge> list = nodes_[size_t(cur)];
        size_t r = pick(list.size());
        const size_t first = r;
        Edge chosen = list[r];
        bool notNext = notNext_;
        for (int guard = 0; guard < 1000; ++guard) {
            bool reject = chosen.to - 1 == avoid;
            if (!reject && notNext && avoid >= 0 && size_t(avoid) < nodes_.size()) {
                for (const Edge& d : nodes_[size_t(avoid)]) reject = reject || d.to == chosen.to;
            }
            if (!reject) break;
            list.erase(list.begin() + std::ptrdiff_t(r));
            if (list.empty()) {
                notNext = false;
                list = nodes_[size_t(cur)];
            }
            r = pick(list.size());
            chosen = list[r];
            if (first < list.size()) list[first] = chosen;  // (as the original writes it: over the first pick's place)
        }
        e.setValue(moverValue_, double(chosen.to));
        for (int k = 0; k < 3; ++k) {
            if (int16_t(kindFlags_[size_t(k)]) != kNoFlag) e.setFlag(int16_t(kindFlags_[size_t(k)]), chosen.kind == k ? 1 : 0);
        }
        finish();
    }

private:
    struct Edge {
        int32_t to = 0;
        uint8_t kind = 0;
    };
    uint16_t avoidValue_ = 0, moverValue_ = 0;
    bool notNext_ = false;
    std::array<uint16_t, 3> kindFlags_{};
    std::vector<std::vector<Edge>> nodes_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// As in the original: a room of 32-point cells seen from above, walls given by a picture's transparency. The player's
// robot is steered from cell to cell by the arrow keys or by holding the button down toward a cell: it runs at its top
// speed to the next cell's middle and, let go, slows over the last half cell and stops on it; a cell its body would not
// fit in refuses the move.
// Sentries patrol their paths (to the end, round, or to and fro, at their speeds), each sweeping a beam round so many
// turns a second in so many steps (the first step drawn by chance), the beam stopping at walls. A beam that crosses
// the robot's body catches it: the robot stops for good, the caught sentry shows its other frames and stops, and
// the record's flag is set every tick; the scene's records do the rest. Zones set flags as the robot enters them
// (kind 11) or wall off their area while their flag holds (kind 20); the scene's records take the player on by them.
// The robot's cell and heading are kept under the record's key between visits (not once caught), and a type-168 record
// may put the robot at a door before the room is entered. (As in the original, a heading kept in degrees is taken back
// as radians, so the robot is drawn turned so until it first moves.) The record never ends by itself and has no ways
// out but the shared ones. (The beam's end caps are drawn as the original draws them, and the robot turned by its exact
// angle.)
class SentryPuzzle : public Puzzle {
public:
    void read(In& in) override { readWith(in, nullptr); }
    void readWith(In& in, Engine& e) override { readWith(in, &e); }
    void readWith(In& in, Engine* e) {
        key_ = in.name();
        image_ = in.name();
        collision_ = in.name();
        caughtFlag_ = in.u16();
        start_ = rectAsWritten(in);
        startHeading_ = in.u32();
        topSpeed_ = double(in.u32());
        cell_ = std::max<int32_t>(int32_t(in.u32()), 1);
        frames_ = rectListAsWritten(in);
        sentries_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Guard& g : sentries_) {
            g.image = in.name();
            g.patrol = rectListAsWritten(in);
            g.caughtFrames = rectListAsWritten(in);
            for (Beam* b : {&g.look, &g.caughtLook}) {
                b->columns = in.u32();
                b->strip = rectAsWritten(in);
                b->cap = rectAsWritten(in);
            }
            g.mode = in.u8();
            for (const Rect& r : rectListAsWritten(in)) g.points.push_back({double(r.left + (r.right - r.left) / 2), double(r.top + (r.bottom - r.top) / 2)});
            g.speed = double(in.u32());
            g.turns = readDouble(in);
            g.steps = std::max<uint32_t>(in.u32(), 1);
            g.sweep.count = g.steps;
            g.sweep.perSecond = g.steps * g.turns;
            g.sweep.at = e ? krol::UniformInt<uint32_t>(0, g.steps - 1)(e->random()) : 0;
            g.film.count = uint32_t(std::max<size_t>(g.patrol.size(), 1));
            g.film.perSecond = double(g.film.count) * g.turns;
            // (as the original sets it)
            g.film.at = std::min<uint32_t>(g.steps / g.film.count * g.sweep.at, g.film.count - 1);
        }
        zones_ = readZones(in, true);
        blocks_.resize(zones_.size());
        for (size_t i = 0; i < zones_.size(); ++i) blocks_[i].area = zones_[i].area;
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) begin(e);
        if (state != State::Run) return;
        e.requestArrows();
        Engine::Key arrow;
        while (e.takeArrow(arrow)) {
            if (arrow == Engine::Key::Left) left_ = true;
            if (arrow == Engine::Key::Right) right_ = true;
            if (arrow == Engine::Key::Up) up_ = true;
            if (arrow == Engine::Key::Down) down_ = true;
        }
        const uint32_t ticks = clock_.take(e.totalTimeMs());
        if (ticks > 0) update(e, ticks);
        runZones(e);
        draw(e);
    }

private:
    struct Beam {
        uint32_t columns = 0;
        Rect strip, cap;
    };
    struct Guard {
        std::string image;
        std::vector<Rect> patrol, caughtFrames;
        Beam look, caughtLook;
        uint8_t mode = 0;
        std::vector<std::pair<double, double>> points;
        double speed = 0, turns = 0;
        uint32_t steps = 1;
        LoopCounter sweep, film;
        // As it stands.
        double x = 0, y = 0, endX = 0, endY = 0;
        size_t segment = 0;
        double segmentMs = 0;
        bool started = false, stopped = false, caught = false;
        std::shared_ptr<const Surface> picture;
    };

    void begin(Engine& e) {
        if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
        if (!collision_.empty() && e.resources().has(collision_)) wall_.load(*e.resources().image(collision_));
        for (Guard& g : sentries_) {
            if (!g.image.empty() && e.resources().has(g.image)) g.picture = e.resources().image(g.image);
        }
        Rect at = start_;
        uint32_t heading = startHeading_;
        const auto& kept = e.keptTexts();
        const auto found = kept.find("kept " + key_);
        if (found != kept.end()) {
            std::stringstream in(found->second);
            Rect r;
            uint32_t h = 0;
            if (in >> r.left >> r.top >> r.right >> r.bottom >> h) at = r, heading = h;
        }
        const Rect frame0 = frames_.empty() ? Rect{0, 0, 26, 30} : frames_[0];
        robot_ = MovingThing{};
        robot_.width = std::max(frame0.width() - 4, 2);
        robot_.height = std::max(frame0.height() - 4, 2);
        robot_.x = at.left + (at.right - at.left) / 2;
        robot_.y = at.top + (at.bottom - at.top) / 2;
        robot_.mode = Wall::kSlide;
        robot_.hasMost = robot_.hasLeast = true;
        robot_.most = topSpeed_;
        robot_.least = 0;
        robot_.heading = double(heading);  // (as the original: degrees taken as they are)
        robot_.walls = {&wall_};
        targetX_ = robot_.x;
        targetY_ = robot_.y;
        caught_ = false;
        zoneSince_.assign(zones_.size(), 0);
        // (As the original sets its zones up with the robot placed: one the robot already stands in, its waiting time
        // over (none), counts as entered without setting its flag; it acts only once left and come into again.)
        const uint32_t now = e.totalTimeMs();
        for (size_t i = 0; i < zones_.size(); ++i) {
            Zone& z = zones_[i];
            if (z.kind == Zone::kBlock) continue;
            const int32_t x = int32_t(robot_.x), y = int32_t(robot_.y);
            const bool in = z.allowed(e, robot_) && x >= z.area.left && x < z.area.right && y >= z.area.top && y < z.area.bottom;
            if (!in) continue;
            zoneSince_[i] = now == 0 ? 1 : now;
            if (z.number <= 0) z.inside = true;
        }
        clock_ = PuzzleTicks{};
        state = State::Run;
    }
    double snap(double v) const { return double(int32_t(std::trunc(v + cell_ / 2.0)) / cell_ * cell_ + cell_ / 2); }
    bool canStand(double x, double y) const {
        const double l = x - robot_.width / 2, t = y - robot_.height / 2;
        if (l < 0 || t < 0 || l + robot_.width > wall_.width || t + robot_.height > wall_.height) return false;
        for (const Wall* w : robot_.walls) {
            if (w->blocks(l, t, l + robot_.width, t + robot_.height)) return false;
        }
        return true;
    }
    // The player's step: where the robot is bound for, from the keys pressed and the button held.
    void step(Engine& e) {
        // (As the original reads the keys: their state each tick, held or not; a press since the last step counts too.)
        bool right = right_ || e.arrowHeld(Engine::Key::Right), left = left_ || e.arrowHeld(Engine::Key::Left);
        bool up = up_ || e.arrowHeld(Engine::Key::Up), down = down_ || e.arrowHeld(Engine::Key::Down);
        right_ = left_ = up_ = down_ = false;
        int32_t px = 0, py = 0;
        if (e.pointerPressed() && e.pointerInView(px, py)) {
            const double dx = px - robot_.x, dy = py - robot_.y, half = cell_ / 2.0;
            right = right || dx > half;
            left = left || dx < -half;
            up = up || dy < -half;
            down = down || dy > half;
        }
        bool moved = false;
        if (right || left) {
            const double tx = right ? snap(robot_.x + 0.1) : snap(robot_.x - 0.1) - cell_;
            if (canStand(tx, robot_.y)) targetX_ = tx, moved = true;
        }
        if (up || down) {
            const double ty = up ? snap(robot_.y - 0.1) - cell_ : snap(robot_.y + 0.1);
            if (canStand(robot_.x, ty)) targetY_ = ty, moved = true;
        }
        const double dx = targetX_ - robot_.x, dy = targetY_ - robot_.y, length = std::hypot(dx, dy);
        if (length <= 1 && !moved) {
            robot_.x = targetX_;
            robot_.y = targetY_;
            robot_.setSpeed(0);
        } else {
            robot_.setHeading(std::atan2(-dy, dx));
            robot_.setSpeed(moved ? topSpeed_ : topSpeed_ * length / (cell_ / 2.0));
        }
    }
    void update(Engine& e, uint32_t ticks) {
        if (!caught_) step(e);
        robot_.tick(double(ticks));
        // (The walking film: frames but the last, fifteen a second, while the robot moves; else the last.)
        const size_t walking = frames_.size() > 1 ? frames_.size() - 1 : 1;
        if (std::fabs(robot_.speed) > 0.00001) {
            walkMs_ += ticks * 20;
            walkFrame_ = size_t(walkMs_ / (1000 / 15)) % walking;
        } else {
            walkMs_ = 0;
            walkFrame_ = frames_.empty() ? 0 : frames_.size() - 1;
        }
        // (The robot's body for the beams, as the original takes it: whole pixels, the position cut to a whole number
        // less half the size, each edge then tested as the first of the two segments.)
        const int32_t bw = int32_t(robot_.width), bh = int32_t(robot_.height);
        const double rl = double(int32_t(robot_.x) - bw / 2), rt = double(int32_t(robot_.y) - bh / 2), rr = rl + bw, rb = rt + bh;
        bool caught = false;
        for (Guard& g : sentries_) {
            g.film.advance(ticks);
            if (!g.caught) {
                walk(g, ticks);
                g.sweep.advance(ticks);
                const double a = g.sweep.at * 2 * kPi / g.steps;
                const double fx = g.x + 1000 * std::cos(a), fy = g.y - 1000 * std::sin(a);
                g.endX = fx;
                g.endY = fy;
                for (int d = 1; d < 1000; ++d) {
                    const double bx = g.x + d * std::cos(a), by = g.y - d * std::sin(a);
                    if (bx - 1 < 0 || by - 1 < 0 || bx + 1 > wall_.width || by + 1 > wall_.height || wall_.blocks(bx - 1, by - 1, bx + 1, by + 1)) {
                        g.endX = bx;
                        g.endY = by;
                        break;
                    }
                }
                g.caught = segmentsCross(rl, rt, rr, rt, g.x, g.y, g.endX, g.endY) || segmentsCross(rr, rt, rr, rb, g.x, g.y, g.endX, g.endY) ||
                           segmentsCross(rl, rb, rr, rb, g.x, g.y, g.endX, g.endY) || segmentsCross(rl, rt, rl, rb, g.x, g.y, g.endX, g.endY);
            }
            if (g.caught) g.film.count = uint32_t(std::max<size_t>(g.caughtFrames.size(), 1)), g.film.at %= g.film.count;
            caught = caught || g.caught;
        }
        if (caught) {
            caught_ = true;
            robot_.setSpeed(0);
            if (caughtFlag_ != 0xFFFF) e.setFlag(int16_t(caughtFlag_), 1);
        } else {
            // (Kept as the scene's records are put away, in the original; here as it goes, not once caught.)
            const Rect body{int32_t(robot_.x - robot_.width / 2), int32_t(robot_.y - robot_.height / 2),
                            int32_t(robot_.x - robot_.width / 2) + int32_t(robot_.width), int32_t(robot_.y - robot_.height / 2) + int32_t(robot_.height)};
            e.keptText("kept " + key_) = sentryEntry(body, uint32_t(std::max(0.0, robot_.heading * 57.2958)));
        }
    }
    // A sentry along its path at its speed: straight from point to point; at a point reached, the next leg begins
    // (what was left of the step dropped); at the last, as its mode says.
    void walk(Guard& g, uint32_t ticks) {
        if (g.points.empty()) return;
        if (!g.started) {
            g.started = true;
            g.x = g.points[0].first;
            g.y = g.points[0].second;
            g.segment = 0;
            g.segmentMs = 0;
            return;
        }
        if (g.stopped || g.points.size() < 2 || g.speed <= 0) return;
        g.segmentMs += ticks * 20.0;
        const auto& a = g.points[g.segment];
        const auto& b = g.points[(g.segment + 1) % g.points.size()];
        const double length = std::hypot(b.first - a.first, b.second - a.second);
        const double duration = length / g.speed * 1000;
        if (g.segmentMs >= duration) {
            g.x = b.first;
            g.y = b.second;
            g.segmentMs = 0;
            ++g.segment;
            if (g.segment + 1 >= g.points.size() + (g.mode == 1 ? 1 : 0)) {
                if (g.mode == 0) g.stopped = true;
                else if (g.mode == 1) g.segment = 0;
                else {
                    std::reverse(g.points.begin(), g.points.end());
                    g.segment = 0;
                }
            }
            return;
        }
        const double f = duration > 0 ? g.segmentMs / duration : 1;
        g.x = a.first + (b.first - a.first) * f;
        g.y = a.second + (b.second - a.second) * f;
    }
    void runZones(Engine& e) {
        bool wallsChanged = false;
        for (size_t i = 0; i < zones_.size(); ++i) {
            Zone& z = zones_[i];
            const bool allowed = z.allowed(e, robot_);
            if (z.kind == Zone::kBlock) {
                if (allowed != z.on) z.on = allowed, wallsChanged = true;
                continue;
            }
            const int32_t x = int32_t(robot_.x), y = int32_t(robot_.y);
            const bool in = allowed && x >= z.area.left && x < z.area.right && y >= z.area.top && y < z.area.bottom;
            // (As the original's zones: one is entered once the robot has been in it, without a break, for its
            // waiting time (the zone's number, in milliseconds); out of it, the waiting starts again.)
            if (zoneSince_.size() != zones_.size()) zoneSince_.assign(zones_.size(), 0);
            if (!in) {
                zoneSince_[i] = 0;
                z.inside = false;
                continue;
            }
            if (z.inside) continue;
            const uint32_t now = e.totalTimeMs();
            if (zoneSince_[i] == 0) zoneSince_[i] = now == 0 ? 1 : now;
            if (int64_t(now) - int64_t(zoneSince_[i]) < int64_t(z.number)) continue;
            z.inside = true;
            z.sound.play(e);
            if (z.kind == Zone::kSetFlag && z.sets.label != kNoFlag) e.setFlag(z.sets);
        }
        if (wallsChanged) {
            robot_.walls = {&wall_};
            for (size_t i = 0; i < zones_.size(); ++i) {
                if (zones_[i].kind == Zone::kBlock && zones_[i].on) robot_.walls.push_back(&blocks_[i]);
            }
        }
    }
    // A frame of the robot turned by an angle about its middle (nearest neighbors), kept by frame and exact angle.
    std::shared_ptr<const Surface> turned(size_t frame, double angle) {
        // (Turned by the angle itself, as the original turns it, picked point by point.)
        const std::pair<size_t, double> key{frame, angle};
        auto found = turned_.find(key);
        if (found != turned_.end()) return found->second;
        if (turned_.size() > 64) turned_.clear();
        const Rect& s = frames_[frame];
        const int32_t w = s.width(), h = s.height(), size = int32_t(std::ceil(std::hypot(w, h)));
        auto out = std::make_shared<Surface>(size, size, 0u);
        const double c = std::cos(angle), sn = std::sin(angle);
        for (int32_t y = 0; y < size; ++y) {
            for (int32_t x = 0; x < size; ++x) {
                // (Turned counterclockwise on the screen: the source point is the destination's turned back.)
                const double dx = x - size / 2.0, dy = y - size / 2.0;
                const double sx = dx * c - dy * sn + w / 2.0, sy = dx * sn + dy * c + h / 2.0;
                const int32_t ix = int32_t(std::floor(sx)), iy = int32_t(std::floor(sy));
                if (ix < 0 || iy < 0 || ix >= w || iy >= h) continue;
                const int32_t px = s.left + ix, py = s.top + iy;
                if (px < 0 || py < 0 || px >= picture_->width || py >= picture_->height) continue;
                out->pixels[size_t(y) * size_t(size) + size_t(x)] = picture_->pixels[size_t(py) * size_t(picture_->width) + size_t(px)];
            }
        }
        turned_[key] = out;
        return out;
    }
    void draw(Engine& e) {
        if (picture_ && walkFrame_ < frames_.size()) {
            const std::shared_ptr<const Surface> t = turned(walkFrame_, robot_.heading + kPi / 2);
            e.draw({kPuzzleLayer10Z, t, Rect{0, 0, t->width, t->height}, int32_t(robot_.x) - t->width / 2, int32_t(robot_.y) - t->height / 2});
        }
        for (Guard& g : sentries_) {
            if (!g.picture) continue;
            const std::vector<Rect>& frames = g.caught && !g.caughtFrames.empty() ? g.caughtFrames : g.patrol;
            if (!frames.empty()) {
                const Rect& f = frames[g.film.at % frames.size()];
                e.draw({kPuzzleLayer10Z, g.picture, f, int32_t(g.x) - f.width() / 2, int32_t(g.y) - f.height() / 2});
            }
            drawBeam(e, g);
        }
    }
    // The beam, as the original draws it: the look's strip stretched from the sentry to the beam's end and turned to
    // it, drawn twice, the second mirrored across the beam, over the first; when the beam is longer than twice the
    // cap's height, the strip is shortened by that much and the cap is drawn at each end, mirrored at the far one.
    // (The look's further 1-pixel columns are 0 in every record and not drawn.)
    void drawBeam(Engine& e, Guard& g) {
        const Beam& look = g.caught ? g.caughtLook : g.look;
        if (look.strip.empty() || !g.picture) return;
        const double dx = g.endX - g.x, dy = g.endY - g.y, length = std::hypot(dx, dy);
        if (length < 1) return;
        const int32_t width = look.strip.width();
        const int32_t capH = look.cap.height();
        const bool caps = !look.cap.empty() && length > 2.0 * capH;
        const int32_t left = int32_t(std::floor(std::min(g.x, g.endX))) - width, top = int32_t(std::floor(std::min(g.y, g.endY))) - width;
        const int32_t w = int32_t(std::ceil(std::fabs(dx))) + 2 * width + 1, h = int32_t(std::ceil(std::fabs(dy))) + 2 * width + 1;
        auto band = std::make_shared<Surface>(w, h, 0u);
        const double ux = dx / length, uy = dy / length, nx = -uy, ny = ux;
        auto source = [&](int32_t sx, int32_t sy) -> uint32_t {
            if (sx < 0 || sy < 0 || sx >= g.picture->width || sy >= g.picture->height) return 0u;
            return g.picture->pixels[size_t(sy) * size_t(g.picture->width) + size_t(sx)];
        };
        auto over = [](uint32_t below, uint32_t above) -> uint32_t {
            const uint32_t a = above >> 24;
            if (a == 255 || (below >> 24) == 0) return a ? above : below;
            if (a == 0) return below;
            auto mix = [&](int shift) { return ((((above >> shift) & 0xFF) * a + ((below >> shift) & 0xFF) * (255 - a)) / 255) << shift; };
            const uint32_t outA = a + ((below >> 24) * (255 - a)) / 255;
            return (outA << 24) | mix(16) | mix(8) | mix(0);
        };
        for (double d = 0; d < length; d += 0.5) {
            // (Which picture, and which row of it, this stretch of the beam takes.)
            bool cap = false;
            int32_t row = look.strip.top;
            if (caps && d < capH) {
                cap = true;
                row = look.cap.top + int32_t(d);
            } else if (caps && d >= length - capH) {
                cap = true;
                row = look.cap.top + (capH - 1 - std::min(capH - 1, int32_t(d - (length - capH))));
            }
            const Rect& part = cap ? look.cap : look.strip;
            for (int32_t k = 0; k < width; ++k) {
                const double off = k - (width - 1) / 2.0;
                const int32_t x = int32_t(std::lround(g.x + ux * d + nx * off)) - left, y = int32_t(std::lround(g.y + uy * d + ny * off)) - top;
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                const int32_t col = std::min(k, part.width() - 1);
                uint32_t c = source(part.left + col, row);
                if (!cap) c = over(c, source(part.left + (part.width() - 1 - col), row));  // (the mirrored second)
                band->pixels[size_t(y) * size_t(w) + size_t(x)] = c;
            }
        }
        e.draw({kPuzzleLayer10Z, band, Rect{0, 0, w, h}, left, top});
    }

    std::string key_, image_, collision_;
    uint16_t caughtFlag_ = 0xFFFF;
    Rect start_;
    uint32_t startHeading_ = 0;
    double topSpeed_ = 75;
    int32_t cell_ = 32;
    std::vector<Rect> frames_;
    std::vector<Guard> sentries_;
    std::vector<Zone> zones_;
    std::vector<uint32_t> zoneSince_;  // (each zone: when the robot came into it, 0 while it is out)
    std::vector<RectWall> blocks_;
    ExitZones exits_;
    AlphaWall wall_;
    MovingThing robot_;
    double targetX_ = 0, targetY_ = 0;
    bool caught_ = false, left_ = false, right_ = false, up_ = false, down_ = false;
    uint32_t walkMs_ = 0;
    size_t walkFrame_ = 0;
    PuzzleTicks clock_;
    std::shared_ptr<const Surface> picture_;
    std::map<std::pair<size_t, double>, std::shared_ptr<const Surface>> turned_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/mazes.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// As in the original: once run, puts a sentry puzzle's robot at a cell with a heading (in degrees), by writing that
// puzzle's kept entry under its key, so that the room walked into next starts with the robot at its door.
class SentryMover : public Puzzle {
public:
    void read(In& in) override {
        key_ = in.name();
        cell_ = rectAsWritten(in);
        heading_ = in.u32();
    }
    void execute(Engine& e) override {
        if (!key_.empty()) e.keptText("kept " + key_) = sentryEntry(cell_, heading_);
        finish();
    }

private:
    std::string key_;
    Rect cell_;
    uint32_t heading_ = 0;
};

}  // namespace

void detail::addMazePuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"magnet-maze/inventory-controls", made<MagnetMazePuzzle>},
        {"maze-chase", made<MazeChasePuzzle>},
        {"maze-chase/title-strings", made<MazeChasePuzzle, true>},
        {"wolf-commands", made<WolfCommandsPuzzle>},
        {"wolf-maze", made<WolfMazePuzzle>},
        {"shovel-measure", made<ShovelMeasurePuzzle>},
        {"escape/character-boot-files", made<BoxPushPuzzle>},
        {"graph", made<GraphWalk>},
        {"sentry", made<SentryPuzzle>},
        {"sentry-mover", made<SentryMover>},
        {"raycast", [] { return makeRaycastPuzzle(); }},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/mazes.inc"
#endif
