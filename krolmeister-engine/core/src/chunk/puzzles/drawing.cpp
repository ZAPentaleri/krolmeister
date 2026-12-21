// Part of the Krolmeister Project (2019-2026).

// The drawing puzzles: regions painted with colors and dots joined by lines. Each is a general mechanic driven entirely
// by its record (DD-012); what each rests on is said with it.

#include "../../game/leftover.h"
#include "../records/records_internal.h"
#include "puzzle.h"
#include "../ndui.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <sstream>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr int32_t kPuzzleLayer10Z = 10;  // (the layer some of these puzzles draw at: see Feature::puzzleLayer10)

Rect centerOf(const Rect& r) { return {(r.left + r.right) / 2, (r.top + r.bottom) / 2, 0, 0}; }

// ── Connect the dots (the petroglyph map) ──
// Dots to be joined by lines into the record's path, drawn from either end. In game 10: a first click picks a dot as
// the end; a click on a dot no line has yet draws a line from the end to it, which becomes the end; a click on the
// end takes the last line back (or, with none, lets go of the dot). Every click plays the line sound; the first
// line, when it is the path's first or its last drawn backward, plays the right-start sound once; every dot joined
// plays its own sound. With as many lines as the path, the lines are tested in order against the path or against it
// reversed: solved, the flag, the record's wait, the solve sound heard out and the solved change; otherwise, when
// every dot of the path is used, the wrong-order sound. Lines run from dot center to dot center as a band 2 x width
// + 1 wide; the dots are drawn over them, only the current end lit.
class DotConnectPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        for (Rect& r : dotAt_) r = in.rect();
        for (Rect& r : litArt_) r = in.rect();
        const uint8_t r = in.u8(), g = in.u8(), b = in.u8();
        color_ = rgb(r, g, b);
        width_ = std::clamp<int32_t>(in.s16(), 0, 16);
        for (auto& p : path_) {
            p.first = in.s32();
            p.second = in.s32();
        }
        lineSound_.readNormal(in);
        firstSound_.readNormal(in);
        in.skip(49);  // a sound the game never plays
        allSound_.readNormal(in);
        orderSound_.readNormal(in);
        solved_.read(in);
        waitMs_ = uint32_t(std::max<int16_t>(in.s16(), 0)) * 1000;
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Play ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Play) return -1;
        const int32_t d = dotAt(x, y);
        return d >= 0 && (d == end_ || !used(d)) ? 0 : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Play) return false;
        const int32_t d = dotAt(x, y);
        if (d >= 0) {
            if (d == end_) {
                if (lines_.empty()) {
                    end_ = -1;
                } else {
                    end_ = lines_.back().first;
                    lines_.pop_back();
                }
            } else if (used(d)) {
                return true;
            } else if (end_ < 0) {
                end_ = d;
            } else if (lines_.size() < kMostLines) {
                lines_.push_back({end_, d});
                end_ = d;
            }
            lineSound_.play(e);
            if (!lines_.empty() && !firstPlayed_) {
                const auto& l = lines_[0];
                const auto& last = path_[kPath - 1];
                if (l == path_[0] || (l.first == last.second && l.second == last.first)) {
                    firstSound_.play(e);
                    firstPlayed_ = true;
                }
            }
            if (lines_.size() == kMostLines) allSound_.play(e);
            if (lines_.size() == kPath) test(e);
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
            lines_.clear();
            end_ = -1;
            firstPlayed_ = leaving_ = false;
            stage_ = Stage::Play;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (stage_ == Stage::Waiting && now >= untilMs_) {
            if (silentName(solveSound_.name)) {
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
    static constexpr int32_t kDots = 17;
    static constexpr size_t kPath = 11, kMostLines = 16;

    int32_t dotAt(int32_t x, int32_t y) const {
        for (int32_t i = 0; i < kDots; ++i) {
            if (dotAt_[size_t(i)].contains(x, y)) return i;
        }
        return -1;
    }
    bool used(int32_t d) const {
        for (const auto& l : lines_) {
            if (l.first == d || l.second == d) return true;
        }
        return false;
    }
    void test(Engine& e) {
        bool forward = true, backward = true;
        for (size_t i = 0; i < kPath; ++i) {
            const auto& l = lines_[i];
            const auto& back = path_[kPath - 1 - i];
            forward = forward && l == path_[i];
            backward = backward && l.first == back.second && l.second == back.first;
        }
        if (forward || backward) {
            if (solved_.flag.label != kNoFlag) e.setFlag(solved_.flag);
            untilMs_ = e.totalTimeMs() + waitMs_;
            stage_ = Stage::Waiting;
            return;
        }
        for (const auto& p : path_) {
            if (!used(p.first) || !used(p.second)) return;
        }
        orderSound_.play(e);
    }
    void draw(Engine& e) {
        if (!e.drawing() || !picture_) return;
        if (!lines_.empty()) {
            const Rect& view = e.boot().viewport;
            const int32_t w = std::max(view.width(), 1), h = std::max(view.height(), 1);
            auto lines = std::make_shared<Surface>(w, h, 0u);
            for (const auto& l : lines_) {
                if (l.first < 0 || l.first >= kDots || l.second < 0 || l.second >= kDots) continue;
                drawLine(*lines, centerOf(dotAt_[size_t(l.first)]), centerOf(dotAt_[size_t(l.second)]));
            }
            e.draw({kPuzzleZ, lines, lines->bounds(), 0, 0});
        }
        // (Over the lines every dot's place is drawn again from the puzzle's picture, and only the current end with its
        // lit picture.)
        for (int32_t d = 0; d < kDots; ++d) {
            const Rect& at = dotAt_[size_t(d)];
            e.draw({kPuzzleZ + 1, picture_, at, at.left, at.top});
        }
        if (end_ >= 0 && end_ < kDots) {
            e.draw({kPuzzleZ + 2, picture_, litArt_[size_t(end_)], dotAt_[size_t(end_)].left, dotAt_[size_t(end_)].top});
        }
    }
    // A line in the record's color (its bytes red, green, blue): one-pixel lines from each point to the other shifted
    // by every dx and dy from -width to width, which is a square of side 2 x width + 1 stamped on every pixel of the
    // one line. That line's pixels are the original's own run-length slice line: drawn top to bottom (the ends swapped
    // so y grows), straight when level, upright or at 45 degrees; otherwise in runs along the longer axis, each the
    // whole step (long / short) or one more, the first and last runs whole step / 2 + 1 (the first one less when the
    // step divides evenly and is even), the error starting at the remainder less twice the short side (plus the short
    // side when the step is odd), rising by twice the remainder each run and a run growing by one, and the error
    // falling by twice the short side, whenever it goes above 0.
    void drawLine(Surface& s, const Rect& from, const Rect& to) const {
        const auto stamp = [&](int32_t x, int32_t y) { fill(s, Rect{x - width_, y - width_, x + width_ + 1, y + width_ + 1}, color_); };
        int32_t x = from.left, y = from.top, x1 = to.left, y1 = to.top;
        if (y > y1) {
            std::swap(x, x1);
            std::swap(y, y1);
        }
        const int32_t across = x1 >= x ? 1 : -1;
        const int32_t dx = std::abs(x1 - x), dy = y1 - y;
        if (dx == 0 || dy == 0 || dx == dy) {
            const int32_t n = std::max(dx, dy);
            const int32_t sx = dx == 0 ? 0 : across, sy = dy == 0 ? 0 : 1;
            for (int32_t i = 0; i <= n; ++i) stamp(x + sx * i, y + sy * i);
            return;
        }
        const bool xMajor = dx >= dy;
        const int32_t longSide = xMajor ? dx : dy, shortSide = xMajor ? dy : dx;
        const int32_t whole = longSide / shortSide, rest = longSide % shortSide;
        const int32_t up = rest * 2, down = shortSide * 2;
        int32_t error = rest - shortSide * 2;
        int32_t first = whole / 2 + 1;
        const int32_t last = first;
        if (up == 0 && whole % 2 == 0) --first;
        if (whole % 2 != 0) error += shortSide;
        // A run: so many pixels along the longer axis, then one step along the shorter.
        const auto run = [&](int32_t length) {
            for (int32_t i = 0; i < length; ++i) {
                stamp(x, y);
                if (xMajor) x += across;
                else ++y;
            }
            if (xMajor) ++y;
            else x += across;
        };
        run(first);
        for (int32_t i = 0; i < shortSide - 1; ++i) {
            int32_t length = whole;
            if ((error += up) > 0) {
                ++length;
                error -= down;
            }
            run(length);
        }
        run(last);
    }

    std::string image_;
    std::array<Rect, kDots> dotAt_{}, litArt_{};
    uint32_t color_ = 0xFFFFFFFFu;
    int32_t width_ = 1;
    std::array<std::pair<int32_t, int32_t>, kPath> path_{};
    SoundRef lineSound_, firstSound_, allSound_, orderSound_, solveSound_;
    Outcome solved_, exit_;
    uint32_t waitMs_ = 0, untilMs_ = 0;
    Rect exitSpot_;
    std::shared_ptr<const Surface> picture_;
    std::vector<std::pair<int32_t, int32_t>> lines_;
    int32_t end_ = -1;
    bool firstPlayed_ = false, leaving_ = false;
    Stage stage_ = Stage::Play;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/drawing.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Painting by regions: a color is taken from its swatch (a sound), and a click on a region of the picture paints it
// (another sound): the region's own shape, filled with the color and keeping the shape's soft edges, drawn over the
// scene's outline. A region is hit where its shape is, not just within its rectangle. Solved when every region has its
// color; with no scene for solving, the flag is set and the puzzle stays. The held color is shown as its brush at the
// pointer. (Layout of game 14; game 15's behavior, game 14's: a
// click is taken only on the canvas, painting a region or taking a swatch, and a way out only by a click that does
// neither; the brush shows only over the canvas, the held color's, or with none held the swatch's under the pointer,
// with the record's pointer over it on a swatch and no pointer elsewhere on the canvas; the solve is tested every step
// (no regions solves), takes the brush away and, with no scene for solving, leaves the puzzle taking nothing more.)
// Game 15's (colorObjects) adds: a thing for each color (a jar, a brush) drawn at its swatch except while it
// is held, and a flag for each color set while any region has it; regions that may be painted only once; a solution
// in which each wanted color need only be on some region, whichever; and a color held is put back by clicking its
// swatch again or anywhere off the canvas, and a way out is taken only by a click that does nothing else.
class PaintPuzzle : public Puzzle {
public:
    explicit PaintPuzzle(bool colorObjects = false) : colorObjects_(colorObjects) {}
    void read(In& in) override {
        image_ = in.name();
        if (colorObjects_) objectsImage_ = in.name();
        shape_ = in.u16();
        offsetX_ = in.s32();
        offsetY_ = in.s32();
        canvas_ = in.rect();
        colors_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Color& c : colors_) {
            const uint8_t r = in.u8(), g = in.u8(), b = in.u8();
            c.rgb = rgb(r, g, b);
            c.swatch = in.rect();
            c.brush = in.rect();
            if (colorObjects_) {
                c.object = in.rect();
                c.flag = in.s16();
            }
        }
        regions_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Region& r : regions_) {
            r.image = in.name();
            r.at = in.rect();
            r.start = in.s16();
            r.want = in.s16();
        }
        if (colorObjects_) {
            anyOrder_ = in.u8() != 0;
            paintOnce_ = in.u8() != 0;
            offCanvasClicks_ = in.u8() != 0;  // (set in the game's one record)
            litOverRegion_ = in.u8() != 0;    // (see partShape; clear in the game's one record)
        }
        takeSound_.read(in);
        paintSound_.read(in);
        readSceneFrameFlag(in, solved_);
        solveSound_.read(in);
        ways_ = readWaysOut(in);
    }
    // (Game 14: once solved the record is ending, and the ways out are offered only to a running one.)
    Rect exitArea() const override {
        if (!colorObjects_ && isSolved_) return {};
        return state == State::Run && !ways_.empty() ? ways_[0].area : Rect{};
    }
    int32_t exitShape() const override { return !ways_.empty() && ways_[0].shape != 0 ? ways_[0].shape : 9; }
    // (Its pointers are numbers of its record's: see Record::partShapeFromData.)
    bool partShapeFromData() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (!colorObjects_) {
            // (Game 14: the record's pointer only over the canvas: the record's own (lit) over a swatch, else the plain
            // shape 24 (unlit) while a color is held. Once solved the swatch under the pointer is no longer looked for
            // and the brush is dropped, so the held color's 24 stays over the canvas while the solve sound plays and
            // after.)
            if ((state != State::Run && state != State::Trigger) || !canvas_.contains(x, y)) return -1;
            for (const Color& c : colors_) {
                if (!isSolved_ && !c.swatch.empty() && c.swatch.contains(x, y)) return shape_;
            }
            return held_ >= 0 ? 24 : -1;
        }
        // (Game 15: asked before its way out, and only over the canvas unless clicks off it count: the record's
        // pointer, lit, over a swatch; with a color held, over a region that color may paint the record's pointer, lit,
        // when the record's fourth byte asks, else everywhere else the empty shape 23, unlit; with none held nothing of
        // its own.)
        if (state != State::Run || (!offCanvasClicks_ && !canvas_.contains(x, y))) return -1;
        if (overSwatch(x, y)) return shape_;
        if (held_ < 0) return -1;
        return litOverRegion_ && regionAtNoEngine(x, y) >= 0 ? int32_t(shape_) : kEmptyShape;
    }
    bool partBeforeExit() const override { return colorObjects_; }
    // (Game 14: the record's own pointer lit, the held color's 24 not. Game 15: the record's own
    // lit, the empty one not.)
    bool partLit(int32_t x, int32_t y) const override {
        if (colorObjects_) return overSwatch(x, y) || (held_ >= 0 && litOverRegion_ && regionAtNoEngine(x, y) >= 0);
        if (isSolved_) return false;
        return overSwatch(x, y);
    }
    bool overSwatch(int32_t x, int32_t y) const {
        return std::any_of(colors_.begin(), colors_.end(), [&](const Color& c) { return !c.swatch.empty() && c.swatch.contains(x, y); });
    }
    static constexpr int32_t kEmptyShape = 23;
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || (isSolved_ && (!solveDone_ || !colorObjects_))) return false;
        const auto takeWayOut = [&] {
            for (size_t i = 0; i < ways_.size(); ++i) {
                if (ways_[i].area.empty() || !ways_[i].area.contains(x, y)) continue;
                way_ = int(i);
                state = State::Trigger;
                return true;
            }
            return false;
        };
        // (Game 15: the ways out are taken only when the click itself does nothing: no region painted, no swatch taken,
        // no color put back.)
        return clickPaint(e, x, y) || takeWayOut();
    }
    // The click on the picture and its swatches; whether it did anything.
    bool clickPaint(Engine& e, int32_t x, int32_t y) {
        // (Game 15: with the record's "clicks off the canvas count" clear, a click off the canvas does nothing.)
        // (Game 14: no click off the canvas is taken.)
        if ((!colorObjects_ || !offCanvasClicks_) && !canvas_.contains(x, y)) return false;
        const int region = held_ >= 0 ? regionAt(e, x, y) : -1;
        if (region >= 0) {
            regions_[size_t(region)].now = int16_t(held_ + 1);
            regions_[size_t(region)].painted.reset();
            paintSound_.play(e);
            colorFlags(e);
            if (isRight()) isSolved_ = true;
            return true;
        }
        for (size_t i = 0; i < colors_.size(); ++i) {
            if (colors_[i].swatch.empty() || !colors_[i].swatch.contains(x, y)) continue;
            // (Game 15: only a swatch other than the held color is taken; the held color's own swatch puts it back only
            // as a click off the canvas, below.)
            if (colorObjects_ && held_ == int(i)) break;
            held_ = int(i);
            takeSound_.play(e);
            return true;
        }
        if (colorObjects_ && held_ >= 0 && !canvas_.contains(x, y)) {
            held_ = -1;
            takeSound_.play(e);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            for (Region& r : regions_) {
                r.now = r.start;
                r.painted.reset();
                if (!r.image.empty() && e.resources().has(r.image)) r.shapePicture = e.resources().image(r.image);
            }
            held_ = way_ = -1;
            isSolved_ = solveDone_ = false;
            state = State::Run;
        }
        // (game 14: every step)
        if (state == State::Run && !colorObjects_ && !isSolved_ && isRight()) isSolved_ = true;
        if (state == State::Run && isSolved_ && !solveDone_) {
            solveSound_.play(e);
            if (solved_.change.scene == kNoScene) {
                // No scene for solving: the flag is set and the puzzle stays, for the scene's records to take up.
                solveDone_ = true;
                e.setFlag(solved_.flag);
            } else {
                state = State::Trigger;
            }
        } else if (state == State::Run && solveDone_ && colorObjects_) {
            // (Game 15: solved with no scene for solving, every step sets the flag and plays the solve sound again from
            // its start, its words written only the first time; so it stutters until the scene is left.)
            e.setFlag(solved_.flag);
            solveSound_.play(e, false);
        }
        if (state == State::Trigger) {
            if (way_ < 0 && solveSound_.playing(e)) {
                draw(e);
                return;
            }
            held_ = -1;
            if (way_ >= 0) {
                flagThenScene(e, ways_[size_t(way_)]);
            } else {
                flagThenScene(e, solved_);
            }
            finish();
            return;
        }
        draw(e);
    }

private:
    struct Color {
        uint32_t rgb = 0;
        Rect swatch, brush, object;
        int16_t flag = kNoFlag;
    };
    struct Region {
        std::string image;
        Rect at;
        int16_t start = 0, want = 0, now = 0;
        std::shared_ptr<const Surface> shapePicture;
        std::shared_ptr<Surface> painted;  // the shape in the color it was painted
    };
    bool isRight() const {
        if (regions_.empty()) return !colorObjects_;
        if (anyOrder_) {
            // Each wanted color on a region of its own, whichever.
            std::vector<bool> used(regions_.size(), false);
            for (const Region& wanted : regions_) {
                bool found = false;
                for (size_t j = 0; j < regions_.size() && !found; ++j) {
                    if (!used[j] && regions_[j].now == wanted.want) used[j] = found = true;
                }
                if (!found) return false;
            }
            return true;
        }
        for (const Region& r : regions_) {
            if (r.now != r.want) return false;
        }
        return true;
    }
    // (colorObjects) Each color's flag says whether any region has that color.
    void colorFlags(Engine& e) const {
        for (size_t i = 0; i < colors_.size(); ++i) {
            if (colors_[i].flag == kNoFlag) continue;
            const bool used = std::any_of(regions_.begin(), regions_.end(), [&](const Region& r) { return r.now == int16_t(i + 1); });
            e.setFlag(colors_[i].flag, used ? 1 : 0);
        }
    }
    int regionAtNoEngine(int32_t x, int32_t y) const {
        for (size_t i = 0; i < regions_.size(); ++i) {
            const Region& r = regions_[i];
            if (r.at.empty() || !r.at.contains(x, y) || !r.shapePicture) continue;
            if (paintOnce_ && r.now > 0) continue;  // (painted once, it stays)
            const int32_t px = x - r.at.left, py = y - r.at.top;
            if (px >= r.shapePicture->width || py >= r.shapePicture->height) continue;
            if ((r.shapePicture->pixels[size_t(py) * size_t(r.shapePicture->width) + size_t(px)] >> 24) != 0) return int(i);
        }
        return -1;
    }
    int regionAt(Engine&, int32_t x, int32_t y) const { return regionAtNoEngine(x, y); }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        for (Region& r : regions_) {
            if (r.now <= 0 || size_t(r.now - 1) >= colors_.size() || !r.shapePicture) continue;
            if (!r.painted) {
                // The shape recolored, each pixel keeping its own see-through amount.
                r.painted = std::make_shared<Surface>(r.shapePicture->width, r.shapePicture->height, 0);
                const uint32_t color = colors_[size_t(r.now - 1)].rgb & 0x00FFFFFFu;
                for (size_t k = 0; k < r.painted->pixels.size(); ++k) {
                    const uint32_t alpha = r.shapePicture->pixels[k] & 0xFF000000u;
                    r.painted->pixels[k] = alpha ? (alpha | color) : 0;
                }
            }
            e.draw({kPuzzleZ, r.painted, r.painted->bounds(), r.at.left, r.at.top});
        }
        if (colorObjects_ && !objectsImage_.empty() && e.resources().has(objectsImage_)) {
            if (!objects_) objects_ = e.resources().image(objectsImage_);
            for (size_t i = 0; i < colors_.size(); ++i) {
                if (int(i) == held_ || colors_[i].object.empty()) continue;
                e.draw({kPuzzleZ, objects_, colors_[i].object, colors_[i].swatch.left, colors_[i].swatch.top});
            }
        }
        int32_t x = 0, y = 0;
        overSwatch_ = false;
        if (held_ >= 0 && e.pointerInView(x, y)) {
            for (const Color& c : colors_) overSwatch_ = overSwatch_ || (!c.swatch.empty() && c.swatch.contains(x, y));
        }
        // (Game 15: with the record's "clicks off the canvas count" clear, a swatch under the pointer while no color is
        // held shows its brush.)
        int shown = held_;
        inCanvas_ = e.pointerInView(x, y) && canvas_.contains(x, y);
        // (Game 14: the brush is put on the pointer only over the canvas and before the solve; with no color held, a
        // swatch under the pointer shows its own brush.)
        if (!colorObjects_) {
            if (!inCanvas_ || isSolved_) shown = -1;
            overSwatch_ = false;
            for (size_t i = 0; inCanvas_ && !isSolved_ && i < colors_.size(); ++i) {
                if (colors_[i].swatch.empty() || !colors_[i].swatch.contains(x, y)) continue;
                overSwatch_ = true;
                if (shown < 0) shown = int(i);
                break;
            }
        }
        if (colorObjects_ && shown < 0 && !offCanvasClicks_ && e.pointerInView(x, y)) {
            for (size_t i = 0; i < colors_.size() && shown < 0; ++i) {
                if (!colors_[i].swatch.empty() && colors_[i].swatch.contains(x, y)) shown = int(i);
            }
        }
        if (shown >= 0 && e.pointerInView(x, y) && e.resources().has(image_)) {
            if (!picture_) picture_ = e.resources().image(image_);
            const Rect& brush = colors_[size_t(shown)].brush;
            e.draw({kPuzzleZ + 1, picture_, brush, x - brush.width() / 2 - offsetX_, y - brush.height() / 2 - offsetY_});
        }
    }

    // (Game 14: while a color is held the brush is the pointer, the ordinary one hidden.) (Game 15, by its pointer art:
    // the pointer chosen while a color is held is wholly blank, so only the brush shows, but over a swatch, where the
    // record's own pointer is chosen. The record's byte for a pointer over regions is not used by the game.)
    // (Game 14: over the canvas with a color held the pointer is blank, so only the brush shows; over a swatch the
    // record's pointer is drawn over the brush; off the canvas the ordinary pointer.)
    bool drawsPointer() const override {
        if (!colorObjects_) return state == State::Run && !isSolved_ && held_ >= 0 && inCanvas_ && !overSwatch_;
        return state == State::Run && held_ >= 0 && !overSwatch_;
    }

    bool colorObjects_;
    bool overSwatch_ = false;  // the pointer was over a swatch when last drawn
    bool inCanvas_ = false;    // (game 14) the pointer was over the canvas when last drawn
    std::string image_, objectsImage_;
    uint16_t shape_ = 0;
    int32_t offsetX_ = 0, offsetY_ = 0;
    Rect canvas_;
    bool anyOrder_ = false, paintOnce_ = false;
    bool offCanvasClicks_ = true;  // (colorObjects) the record's "clicks off the canvas count"
    bool litOverRegion_ = false;   // (colorObjects) the record's pointer, lit, over a region the held color may paint
    std::vector<Color> colors_;
    std::vector<Region> regions_;
    SpokenSoundBlock takeSound_, paintSound_, solveSound_;
    SceneAndFlag solved_;
    std::vector<WayOut> ways_;
    int held_ = -1, way_ = -1;
    bool isSolved_ = false, solveDone_ = false;
    std::shared_ptr<const Surface> picture_, objects_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/drawing.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// ── the paint puzzle (type 181) ──
// As in the original: a board of areas and a row of colors. A click on a color's swatch picks it up; a click on an
// area while a color is held paints the area with it (drawn as the color's chip from the sheet, with its tint); the
// held color stays held. After every paint each color's flag says whether some area has it, two values count the
// areas still blank and the areas right, and the board is checked: each area its own right color (or, with the
// record's switch, the colors matched one to one wherever they lie); right, the outcome follows. With "whole screen"
// on, a click on nothing while a color is held puts the color down. The board is kept between visits under the
// record's key. Nothing moves by itself; there is no losing. (The pointer's chip is not drawn yet.)
class TintPaintPuzzle : public Puzzle {
public:
    void read(In& in) override {
        key_ = in.name();
        pointerImage_ = in.name();
        image_ = in.name();
        holdShape_ = in.u16();
        swatchShape_ = in.u16();
        chipOffsetX_ = in.s32();
        chipOffsetY_ = in.s32();
        board_ = rectAsWritten(in);
        blankValue_ = in.u16();
        rightValue_ = in.u16();
        colors_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Color& c : colors_) {
            c.tint = 0;
            for (int i = 0; i < 4; ++i) c.tint = (c.tint << 8) | in.u8();
            c.swatch = rectAsWritten(in);
            c.chip = rectAsWritten(in);
            c.picture = rectAsWritten(in);
            c.flag = in.s16();
        }
        authoring_ = in.u8() != 0;
        areas_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Area& a : areas_) {
            a.place = rectAsWritten(in);
            if (!authoring_) {
                a.start = in.s16();
                a.right = in.s16();
            }
            a.current = a.start;
        }
        anyArrangement_ = in.u8() != 0;
        paintOnce_ = in.u8() != 0;
        wholeScreen_ = in.u8() != 0;
        pickSound_.read(in);
        paintSound_.read(in);
        solved_.read(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || !(wholeScreen_ || inside(board_, x, y))) return -1;
        if (swatchAt(x, y) >= 0) return swatchShape_;
        if (held_ >= 0) return holdShape_;
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool partLit(int32_t x, int32_t y) const override { return swatchAt(x, y) >= 0 || held_ < 0 || targetAt(x, y) >= 0; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || !(wholeScreen_ || inside(board_, x, y))) return tapExit(e, x, y);
        const int target = targetAt(x, y);
        if (target >= 0) {
            areas_[size_t(target)].current = int16_t(held_);
            paintSound_.play(e);
            for (const Color& c : colors_) {
                if (c.flag != kNoFlag) e.setFlag(c.flag, 0);
            }
            for (const Area& a : areas_) {
                if (a.current >= 0 && size_t(a.current) < colors_.size() && colors_[size_t(a.current)].flag != kNoFlag) e.setFlag(colors_[size_t(a.current)].flag, 1);
            }
            keep(e);
            if (isSolved(e)) {
                solved_.apply(e);
                finish();
            }
            return true;
        }
        const int swatch = swatchAt(x, y);
        if (swatch >= 0 && swatch != held_) {
            held_ = swatch;
            pickSound_.play(e);
            return true;
        }
        if (held_ >= 0 && wholeScreen_ && !inside(board_, x, y)) {
            held_ = -1;
            pickSound_.play(e);
            return true;
        }
        return tapExit(e, x, y);
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            load(e);
            held_ = -1;
            state = State::Run;
        }
        if (state != State::Run || !picture_) return;
        for (const Area& a : areas_) {
            if (a.current < 0 || size_t(a.current) >= colors_.size()) continue;
            const Color& c = colors_[size_t(a.current)];
            e.draw({kPuzzleLayer10Z, tinted(c), c.chip, a.place.left, a.place.top});
        }
        for (size_t i = 0; i < colors_.size(); ++i) {
            const Color& c = colors_[i];
            if (int(i) == held_ || c.picture.empty() || c.picture.left < 0) continue;
            e.draw({kPuzzleLayer10Z, picture_, c.picture, c.swatch.left, c.swatch.top});
        }
        drawChip(e);
    }
    // The chip at the pointer, as the original's hover and pointer picture have it: off outside the board (unless the
    // whole screen is the board); over a swatch, that color's, shown when no color is held; holding a color, the held
    // one's, on the tile the pointer is over when there is one that takes it, else centered on the pointer and moved by
    // the record's offset; the chip's own picture from the pointer sheet at 180 of 255.
    void drawChip(Engine& e) {
        int32_t x = 0, y = 0;
        if (e.pointerInView(x, y)) {
            if (!wholeScreen_ && !inside(board_, x, y)) {
                chipOn_ = false;
            } else if (const int swatch = swatchAt(x, y); swatch >= 0) {
                hovered_ = swatch;
                target_ = -1;
                if (held_ < 0 && !wholeScreen_) chipOn_ = true;
            } else {
                hovered_ = -1;
                if (held_ < 0) chipOn_ = false;
                if (held_ >= 0) {
                    chipOn_ = true;
                    target_ = targetAt(x, y);
                }
            }
        }
        const int shown = hovered_ >= 0 ? hovered_ : held_;
        if (!chipOn_ || shown < 0 || size_t(shown) >= colors_.size()) return;
        if (!pointerPicture_ && !pointerImage_.empty() && e.resources().has(pointerImage_)) pointerPicture_ = e.resources().image(pointerImage_);
        if (!pointerPicture_) return;
        const Rect& chip = colors_[size_t(shown)].chip;
        auto& faded = fadedChips_[size_t(shown)];
        if (!faded) faded = fadedPiece(*pointerPicture_, chip, 180);
        int32_t left = x - chip.width() / 2 - chipOffsetX_, top = y - chip.height() / 2 - chipOffsetY_;
        if (target_ >= 0 && size_t(target_) < areas_.size()) {
            left = areas_[size_t(target_)].place.left;
            top = areas_[size_t(target_)].place.top;
        }
        e.draw({kChipZ, faded, Rect{0, 0, chip.width(), chip.height()}, left, top});
    }

private:
    struct Color {
        uint32_t tint = 0xFFFFFFFFu;
        Rect swatch, chip, picture;
        int16_t flag = kNoFlag;
        mutable std::shared_ptr<const Surface> drawn;
    };
    struct Area {
        Rect place;
        int16_t start = -1, right = -1, current = -1;
    };
    static bool inside(const Rect& r, int32_t x, int32_t y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    int swatchAt(int32_t x, int32_t y) const {
        for (size_t i = 0; i < colors_.size(); ++i) {
            if (inside(colors_[i].swatch, x, y)) return int(i);
        }
        return -1;
    }
    int targetAt(int32_t x, int32_t y) const {
        if (held_ < 0) return -1;
        for (size_t i = 0; i < areas_.size(); ++i) {
            if (inside(areas_[i].place, x, y) && (!paintOnce_ || areas_[i].current < 0)) return int(i);
        }
        return -1;
    }
    bool tapExit(Engine& e, int32_t x, int32_t y) {
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    bool isSolved(Engine& e) const {
        if (anyArrangement_) {
            std::vector<bool> matched(areas_.size(), false);
            for (const Area& x : areas_) {
                bool found = false;
                for (size_t y = 0; y < areas_.size() && !found; ++y) {
                    if (!matched[y] && areas_[y].right == x.current) matched[y] = found = true;
                }
                if (!found) return false;
            }
            return true;
        }
        size_t right = 0, blank = 0;
        for (const Area& a : areas_) {
            right += a.current == a.right ? 1 : 0;
            blank += a.current == -1 ? 1 : 0;
        }
        if (rightValue_ != 0xFFFC) e.setValue(rightValue_, double(right));
        if (blankValue_ != 0xFFFC) e.setValue(blankValue_, double(blank));
        return right == areas_.size();
    }
    // (The color's chip with the tint laid on it, its alpha kept: the board's tints are all white so far.)
    std::shared_ptr<const Surface> tinted(const Color& c) const {
        if (c.tint == 0xFFFFFFFFu) return picture_;
        if (c.drawn) return c.drawn;
        auto out = std::make_shared<Surface>(*picture_);
        const uint32_t r = (c.tint >> 16) & 0xFF, g = (c.tint >> 8) & 0xFF, b = c.tint & 0xFF;
        for (uint32_t& p : out->pixels) {
            p = (p & 0xFF000000u) | ((((p >> 16) & 0xFF) * b / 255) << 16) | ((((p >> 8) & 0xFF) * g / 255) << 8) | ((p & 0xFF) * r / 255);
        }
        c.drawn = out;
        return out;
    }
    // The board as kept between visits, under the record's key in the game's kept texts (as the original's keyed
    // store, which type 108 clears): each area's color.
    void keep(Engine& e) const {
        if (key_.empty()) return;
        std::string out = std::to_string(areas_.size());
        for (const Area& a : areas_) out += " " + std::to_string(a.current);
        e.keptText("kept " + key_) = out;
    }
    void load(Engine& e) {
        if (key_.empty()) return;
        const auto& all = e.keptTexts();
        const auto found = all.find("kept " + key_);
        if (found == all.end()) return;
        std::stringstream in(found->second);
        size_t count = 0;
        in >> count;
        if (count != areas_.size()) return;  // (as the original, which loads nothing from a board of another size)
        for (Area& a : areas_) in >> a.current;
    }
    std::string key_, pointerImage_, image_;
    uint16_t holdShape_ = 0, swatchShape_ = 0;
    Rect board_;
    uint16_t blankValue_ = 0xFFFC, rightValue_ = 0xFFFC;
    std::vector<Color> colors_;
    bool authoring_ = false, anyArrangement_ = false, paintOnce_ = false, wholeScreen_ = false;
    std::vector<Area> areas_;
    SpokenSoundBlock pickSound_, paintSound_;
    ImmediateOutcome solved_;
    ExitZones exits_;
    int held_ = -1;
    int hovered_ = -1, target_ = -1;
    bool chipOn_ = false;
    int32_t chipOffsetX_ = 0, chipOffsetY_ = 0;
    std::shared_ptr<const Surface> pointerPicture_;
    std::map<size_t, std::shared_ptr<const Surface>> fadedChips_;
    static constexpr int32_t kChipZ = 100000;  // (the pointer system's picture, over everything the scene draws)
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/drawing.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool testSolve(Engine& e) override;
#endif
};

}  // namespace

void detail::addDrawingPuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"dots/inventory-controls", made<DotConnectPuzzle>},
        {"paint", made<PaintPuzzle>},
        {"paint/two-characters", made<PaintPuzzle, true>},
        {"paint/flat-archive", made<TintPaintPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/drawing.inc"
#endif
