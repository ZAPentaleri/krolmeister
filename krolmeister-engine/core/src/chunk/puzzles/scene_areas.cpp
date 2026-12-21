// Part of the Krolmeister Project (2019-2026).

// Records acting on areas of the scene: flags set by a click with an item, a picture dragged about, and a turn of the
// view. Each is a general mechanic driven entirely by its record (DD-012); what each rests on is said with it.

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

namespace krol::game {

using namespace detail;

namespace {

// Flags set by a click with an item (type 28), game 17's: areas of the scene, each at one of its background's frames,
// the pointer's shape over them, and a flag for a click with nothing held, one for each item named, and one for any
// other item. A click there sets the flag for what is held (a flag of -1: none), the item staying in hand. As in the
// original, the flag a click with an item sets takes the place of the one for nothing held, until the scene is come to
// again.
class ItemClickFlags : public Puzzle {
public:
    void read(In& in) override {
        shape_ = in.u32();
        empty_.label = in.s16();
        empty_.value = uint8_t(in.u16() != 0);
        const int16_t items = in.s16();
        for (int16_t i = 0; i < items; ++i) {
            const uint16_t item = uint16_t(in.u32());
            // (In game 17: with DebugOutput on, an item named twice gives the error routine's warning (see ReadWarning)
            // and the reading stops there, so the loader's size check drops the record too.)
            if (in.warningsDebug() && byItem_.count(item) != 0) {
                in.warn("item_twice", "item_twice_module");
                return;
            }
            Flag& f = byItem_[item];
            f.label = in.s16();
            f.value = uint8_t(in.u16() != 0);
        }
        other_.label = in.s16();
        other_.value = uint8_t(in.u16() != 0);
        areas_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Area& a : areas_) {
            a.frame = in.u16();
            a.area = rectAsWritten(in);
        }
        readEmpty_ = empty_;
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || !engine_ || !hit(*engine_, x, y)) return -1;
        return int32_t(shape_ & 0xFFFF);
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || !hit(e, x, y)) return false;
        const int16_t held = e.heldItem();
        if (held >= 0) {
            const auto f = byItem_.find(uint16_t(held));
            empty_ = f != byItem_.end() ? f->second : other_;
        }
        if (empty_.label != kNoFlag) e.setFlag(empty_);
        return true;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            empty_ = readEmpty_;
            state = State::Run;
        }
    }

private:
    struct Area {
        uint16_t frame = 0;
        Rect area;
    };
    bool hit(const Engine& e, int32_t x, int32_t y) const {
        for (const Area& a : areas_) {
            if (a.frame == e.currentScene().frame && a.area.contains(x, y)) return true;
        }
        return false;
    }
    uint32_t shape_ = 0;
    Flag empty_, readEmpty_, other_;
    std::map<uint16_t, Flag> byItem_;
    std::vector<Area> areas_;
    const Engine* engine_ = nullptr;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/scene_areas.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// The drag surface (type 207), game 17's: a picture larger than its place, part of it shown there and moved by
// dragging, one for one, each way only as far as the picture goes (the point where the drag was held up is kept, so it
// moves again only once the pointer is back past it). Zones lie on the picture: the pointer's shape over some, a press
// over others changing the scene. A press over a way out takes it rather than dragging. The part shown is kept under
// the record's name between visits and in saved games, as in the original.
class DragSurfacePuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        firstView_ = view_ = rectAsWritten(in);
        screen_ = rectAsWritten(in);
        key_ = in.name();
        overShape_ = in.u16();
        dragShape_ = in.u16();
        // (As in the original: a zone of no kind ends the zones' list and the reading there, before the ways out, so
        // the loader's size check follows; see readZones.)
        bool whole = true;
        zones_ = readZones(in, true, &whole);
        if (!whole) return;
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        const int32_t ix = view_.left + x, iy = view_.top + y;
        for (const Zone& z : zones_) {
            if (z.kind == Zone::kPointer && allowed(z) && z.area.contains(ix, iy)) return z.channel;
        }
        if (dragging_) return dragShape_;
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return screen_.contains(x, y) ? overShape_ : -1;
    }
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || overExit(x, y)) return false;
        // (The held point is where the button went down: a zone it enters there fires.)
        if (testZones(e, view_.left + x, view_.top + y, true)) return true;
        if (!screen_.contains(x, y)) return false;
        dragging_ = true;
        lastX_ = x;
        lastY_ = y;
        return true;
    }
    void moved(Engine& e, int32_t x, int32_t y) override {
        if (!dragging_ || state != State::Run) return;
        const int32_t dx = lastX_ - x, dy = lastY_ - y;
        if (view_.left + dx >= 0 && view_.right + dx < width_) {
            view_.left += dx, view_.right += dx;
            lastX_ = x;
        }
        if (view_.top + dy >= 0 && view_.bottom + dy < height_) {
            view_.top += dy, view_.bottom += dy;
            lastY_ = y;
        }
        keep(e);
        // (As in the original: the held point follows the pointer, on the picture, while the button is held, and the
        // zones are tested against it each frame, so a drag brought onto a zone takes it.)
        testZones(e, view_.left + x, view_.top + y, true);
    }
    void released(Engine& e, int32_t x, int32_t y) override {
        (void)x, (void)y;
        dragging_ = false;
        // (The held point stays where it was; a zone that wants the button held no longer holds there.)
        if (state == State::Run) testZones(e, heldX_, heldY_, false);
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            width_ = picture_ ? picture_->width : 0;
            height_ = picture_ ? picture_->height : 0;
            view_ = firstView_;
            const std::string& kept = e.keptText("view " + key_);
            Rect r;
            if (!key_.empty() && std::sscanf(kept.c_str(), "%d,%d,%d,%d", &r.left, &r.top, &r.right, &r.bottom) == 4) view_ = r;
            dragging_ = false;
            for (Zone& z : zones_) z.inside = false;
            state = State::Run;
        }
        if (state != State::Run || !picture_) return;
        e.draw({puzzleZ(e), picture_, view_, screen_.left, screen_.top});
    }

private:
    bool allowed(const Zone& z) const {
        if (z.when.label != kNoFlag && (!engine_ || !engine_->flag(z.when.label, z.when.value))) return false;
        return z.least <= 0 && z.most >= 0;  // (the point does not move of itself: its speed is zero)
    }
    // (As in the original: each zone that leaves (with no condition, or on the button held) is tested against the held
    // point on the picture: its flag, the point's speed (zero) within its limits, the point in its area (right and
    // bottom outside), its outline (always passed by the held point, which has no size), and the button for one that
    // wants it. A zone fires as its test comes to hold, its sound played and its scene changed to; while the test keeps
    // holding it is not fired again, whether or not it changes the scene, and only once the test has failed (the point
    // out of it, or the button let go) can it fire again. Game 17's zones wait no time.)
    bool testZones(Engine& e, int32_t ix, int32_t iy, bool held) {
        heldX_ = ix;
        heldY_ = iy;
        for (Zone& z : zones_) {
            if (z.kind != Zone::kLeaveOnButton && z.kind != Zone::kLeave) continue;
            const bool holds = allowed(z) && z.area.contains(ix, iy) && (z.kind != Zone::kLeaveOnButton || held);
            if (z.inside) {
                if (!holds) z.inside = false;
                continue;
            }
            if (!holds) continue;
            z.inside = true;
            z.sound.play(e);
            if (z.scene != kNoScene) {
                SceneChange to;
                to.scene = z.scene;
                e.changeScene(to);
                dragging_ = false;
                finish();
                return true;
            }
        }
        return false;
    }
    bool overExit(int32_t x, int32_t y) const {
        if (exits_.at(x, y)) return true;
        return false;
    }
    void keep(Engine& e) const {
        if (key_.empty()) return;
        e.keptText("view " + key_) = std::to_string(view_.left) + "," + std::to_string(view_.top) + "," + std::to_string(view_.right) + "," +
                                     std::to_string(view_.bottom);
    }
    std::string image_, key_;
    Rect firstView_, view_, screen_;
    uint16_t overShape_ = 0, dragShape_ = 0;
    std::vector<Zone> zones_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_;
    int32_t width_ = 0, height_ = 0, lastX_ = 0, lastY_ = 0, heldX_ = 0, heldY_ = 0;
    bool dragging_ = false;
    const Engine* engine_ = nullptr;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/scene_areas.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// ── the U-turn (type 31) ──
// As in the original: a place at the foot of a turning view that turns it half way round, the view's frame going to
// (frame + 10) mod 20 (both numbers fixed in the original). It is live on the frames listed only (or every frame when
// the list is empty), or, with its switch on, on every frame but those listed. Its pointer shape shows over it while
// live. It draws nothing, plays nothing and sets nothing; it runs while its conditions hold.
class UTurnPuzzle : public Puzzle {
public:
    void read(In& in) override {
        area_ = rectAsWritten(in);
        shape_ = in.u16();
        except_ = in.u8() != 0;
        frames_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (int16_t& f : frames_) f = in.s16();
        std::sort(frames_.begin(), frames_.end());
    }
    void execute(Engine& e) override {
        state = State::Run;
        const bool live = isLive(e.currentScene().frame);
        hasHotspot = live;
        hotspot = area_;
        cursor = shape_;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (!isLive(e.currentScene().frame) || !inside(x, y)) return false;
        e.setViewFrame(uint16_t((e.currentScene().frame + 10) % 20));
        return true;
    }

private:
    bool isLive(uint16_t frame) const {
        const bool listed = std::binary_search(frames_.begin(), frames_.end(), int16_t(frame));
        return except_ ? !listed : (frames_.empty() || listed);
    }
    bool inside(int32_t x, int32_t y) const { return x >= area_.left && x < area_.right && y >= area_.top && y < area_.bottom; }
    Rect area_;
    uint16_t shape_ = 19;
    bool except_ = false;
    std::vector<int16_t> frames_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/scene_areas.inc).
    void places(std::vector<Place>& out) const override;
#endif
};

}  // namespace

void detail::addSceneAreaPuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"item-click-flags", made<ItemClickFlags>},
        {"drag-surface", made<DragSurfacePuzzle>},
        {"u-turn", made<UTurnPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/scene_areas.inc"
#endif
