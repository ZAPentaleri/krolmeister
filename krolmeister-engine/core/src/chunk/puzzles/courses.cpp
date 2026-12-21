// Part of the Krolmeister Project (2019-2026).

// The courses over zones (zones.h): a beam steered by mirrors, mini golf, a sewing machine and a car driven about a
// map. Each is a general mechanic driven entirely by its record (DD-012); what each rests on is said with it.

#include "puzzle.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <unordered_set>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

// Mini golf, sewing and driving draw onto the scene's background picture, as the original does (its own labels
// for their drawing say so): the scene's overlays (the gauges, the needle at rest, the big rock) lie over them.
constexpr int32_t kBackgroundLayerZ = -100;

constexpr int kBackspace = 8, kEnter = 13;

// The zones of a puzzle, worked against its moving thing once a frame.
struct ZoneHost {
    std::vector<Zone> zones;
    std::vector<RectWall> blocks;        // one for each zone, used by those that block the way
    std::vector<const Wall*> fixedWalls;  // the puzzle's own walls
    std::map<std::string, std::shared_ptr<const Surface>> pictures;
    // Whether a key or button that a kind of leaving waits for is held now.
    bool spaceHeld = false, enterHeld = false, buttonHeld = false;

    // False if a zone of no kind ended the list (games 16 and 17: see readZones).
    bool read(In& in, bool withDwell = false) {
        bool whole = true;
        zones = readZones(in, withDwell, &whole);
        blocks.resize(zones.size());
        for (size_t i = 0; i < zones.size(); ++i) blocks[i].area = zones[i].area;
        return whole;
    }
    // A zone put on the course after the record was read (game 16's random obstacles).
    void add(Zone z) {
        zones.push_back(std::move(z));
        blocks.resize(zones.size());
        for (size_t i = 0; i < zones.size(); ++i) blocks[i].area = zones[i].area;
    }
    void reset() {
        for (Zone& z : zones) z.on = z.inside = z.shown = false;
        carrying = nullptr;
    }
    void setWalls(MovingThing& thing) const {
        thing.walls = fixedWalls;
        for (size_t i = 0; i < zones.size(); ++i) {
            if (zones[i].kind == Zone::kBlock && zones[i].on) thing.walls.push_back(&blocks[i]);
        }
    }

    // Whether a point is in a zone: in its area and, if it names a picture, on a part of that picture that is
    // not black (the picture lies with its top left at the area's).
    // Game 12: the thing's place cut toward zero must lie in the area; then, with no picture, the thing's whole
    // rectangle (MovingThing::pixelRect) must lie inside the area, and with one, see below.
    bool within(Engine& e, const Zone& z, const MovingThing& thing) {
        if (!e.has(Feature::zonesByThingRect)) return within(e, z, thing.x, thing.y);
        if (!z.shape.empty()) shapeOf(e, z);
        return holdsWholeThing(z, thing);
    }
    // Game 12's place test, with the zone's picture (if it names one) already looked up by shapeOf: the thing's
    // place cut toward zero must lie in the area; then, with no picture, its whole rectangle must lie inside the
    // area, and with one, see clearOfBlack. Engine-free, so a test's search can ask it on a copy of the thing.
    bool holdsWholeThing(const Zone& z, const MovingThing& thing) const {
        const Rect rect = thing.pixelRect(thing.x, thing.y);
        if (!z.area.contains(int32_t(std::trunc(thing.x)), int32_t(std::trunc(thing.y)))) return false;
        if (z.shape.empty()) {
            return rect.left >= z.area.left && rect.top >= z.area.top && rect.right <= z.area.right && rect.bottom <= z.area.bottom;
        }
        const auto found = pictures.find(z.shape);
        const Surface* shape = found == pictures.end() ? nullptr : found->second.get();
        return !shape || clearOfBlack(*shape, rect.moved(-z.area.left, -z.area.top));
    }
    // Game 12: the picture is a wall picture laid with its top left at the area's; the zone holds where the thing's
    // whole rectangle (here in the picture's own terms) touches no black pixel of it, and a rectangle that reaches
    // the picture's edges, or past them, counts as in.
    static bool clearOfBlack(const Surface& shape, const Rect& r) {
        if (r.left < 0 || r.top < 0 || r.right >= shape.width || r.bottom >= shape.height) return true;
        for (int32_t ry = r.top; ry < r.bottom; ++ry) {
            for (int32_t rx = r.left; rx < r.right; ++rx) {
                if ((shape.pixels[size_t(ry) * size_t(shape.width) + size_t(rx)] & 0x00F8FCF8u) == 0) return false;
            }
        }
        return true;
    }
    // The picture a zone names, loaded once (nullptr where the package has none).
    const Surface* shapeOf(Engine& e, const Zone& z) {
        auto found = pictures.find(z.shape);
        if (found == pictures.end()) {
            std::shared_ptr<const Surface> made;
            if (e.resources().has(z.shape)) made = e.resources().image(z.shape);
            found = pictures.emplace(z.shape, made).first;
        }
        return found->second.get();
    }
    bool within(Engine& e, const Zone& z, double px, double py) {
        const int32_t x = int32_t(std::lround(px)), y = int32_t(std::lround(py));
        if (!z.area.contains(x, y)) return false;
        if (z.shape.empty()) return true;
        const Surface* shape = shapeOf(e, z);
        if (!shape) return true;
        const int32_t sx = x - z.area.left, sy = y - z.area.top;
        if (sx < 0 || sy < 0 || sx >= shape->width || sy >= shape->height) return false;
        // (These pictures are black and white: white is the zone, as black is the wall of a wall picture.)
        return (shape->pixels[size_t(sy) * size_t(shape->width) + size_t(sx)] & 0x00F8FCF8u) != 0;
    }

    // A thing swallowed by a zone that carries it elsewhere: hidden and held, then sent out of the zone's
    // other area.
    const Zone* carrying = nullptr;
    uint32_t carryUntilMs = 0;
    double carriedSpeed = 0;
    // How far the last carry moved the thing, until its owner takes it (game 16's obstacles go with the snowmobile).
    bool carried = false;
    double carriedX = 0, carriedY = 0;

    // One frame. Gives back the zone that says the puzzle is to be left, or nullptr.
    const Zone* run(Engine& e, MovingThing& thing, uint32_t now) {
        const Zone* leaves = nullptr;
        bool wallsChanged = false;
        if (carrying && (carrying->delayMs < 0 ? !carrying->sound.playing(e) : now >= carryUntilMs)) {
            const Zone& z = *carrying;
            carrying = nullptr;
            const double fromX = thing.x, fromY = thing.y;
            thing.x = (z.outArea.left + z.outArea.right) / 2.0;
            thing.y = (z.outArea.top + z.outArea.bottom) / 2.0;
            carried = true;
            carriedX = thing.x - fromX;
            carriedY = thing.y - fromY;
            if (z.outAngle == -2) thing.setHeading(thing.heading - kPi);
            else if (z.outAngle != -1) thing.setHeading(z.outAngle * kPi / 180);
            thing.setSpeed(z.outSpeed == -1 ? carriedSpeed : z.outSpeed);
            thing.shown = true;
        }
        for (Zone& z : zones) {
            if (z.kind == Zone::kPointerPicture) {
                runPointer(e, z, thing, now);
                continue;
            }
            bool in = z.allowed(e, thing);
            // (A blocked way does not ask where the thing is.)
            // (A zone with no area of its own is everywhere to a blocked way. Game 12:
            // the point must lie in the area first, so such a zone never acts; only the blocked way ignores place. The
            // original reports a picture zone with no area as a slip of the data.)
            if (in && z.kind != Zone::kBlock && (!z.area.empty() || e.has(Feature::zonesByThingRect))) in = !z.area.empty() && within(e, z, thing);
            // (Game 12: each zone counts as on only once the thing has been in it, without a break, for its wait in
            // ms, which only the leaving after a rest reads from its record (restMs below); once on it stays on
            // while the thing is in it.)
            if (in && !z.inside) z.insideSinceMs = now;
            z.inside = in;
            bool on = in && (z.kind != Zone::kLeaveAfterRest || now - z.insideSinceMs >= uint32_t(std::max(z.restMs, 0)));
            // (Game 16: every zone waits its number in ms, its dwell, once the thing is in it, before it acts, as the
            // pointer zone does.)
            if (e.has(Feature::pointerZoneDelay)) on = on && now - z.insideSinceMs >= uint32_t(std::max(z.number, 0));
            if (z.kind == Zone::kLeaveOnSpace) on = on && spaceHeld;
            if (z.kind == Zone::kLeaveOnEnter) on = on && enterHeld;
            if (z.kind == Zone::kLeaveOnButton) on = on && buttonHeld;
            if (on == z.on) continue;
            z.on = on;
            const double sign = on ? 1 : -1;
            // (Game 12: a remark zone does not start its sound again while its channel still plays.)
            if (on && !(e.has(Feature::zonesByThingRect) && z.kind == Zone::kRemark && z.sound.playing(e))) z.sound.play(e);
            switch (z.kind) {
                case Zone::kSlow:
                    thing.slowing += sign * z.amount;
                    break;
                case Zone::kSlope: {
                    const double way = z.outAngle * kPi / 180;
                    thing.pushX += sign * z.amount * std::cos(way);
                    thing.pushY += sign * z.amount * std::sin(way);
                    break;
                }
                case Zone::kBlock:
                    wallsChanged = true;
                    break;
                default:
                    break;
            }
            if (!on) continue;
            switch (z.kind) {
                case Zone::kHide:
                    thing.shown = !thing.shown;
                    break;
                case Zone::kCarry:
                    carrying = &z;
                    carryUntilMs = now + uint32_t(std::max(z.delayMs, 0));
                    carriedSpeed = thing.speed;
                    thing.shown = false;
                    thing.speed = 0;
                    break;
                case Zone::kSetFlag:
                    if (z.sets.label != kNoFlag) e.setFlag(z.sets);
                    break;
                case Zone::kStopChannel:
                    e.stopSound(z.channel);
                    break;
                case Zone::kChannelVolume:
                    e.mixer().setVolume(z.channel, uint32_t(std::clamp<int>(z.volume, 0, 100)));
                    break;
                case Zone::kDamage:
                    thing.damage += z.mostDamage > z.leastDamage
                                        ? z.leastDamage + krol::UniformInt<int32_t>(0, z.mostDamage - z.leastDamage - 1)(e.random())
                                        : z.leastDamage;
                    break;
                default:
                    if (z.leaves() && !leaves) leaves = &z;
                    break;
            }
        }
        if (wallsChanged) setWalls(thing);
        return leaves;
    }

    // Game 16's pointer zone, a tick of it, as in the original: it acts while its flag and the thing's speed allow and
    // the thing is not in its area (the area it points toward), once that has held for the zone's number in ms (the
    // original's dwell, which its other zones share, see run). On beginning to act its sound plays
    // and its picture is shown from the first frame; the picture goes when the zone stops acting, or once it has
    // shown its rounds of frames (if it names any and has more than one frame). Each tick the frame moves on once the
    // round has run 66 ms for each frame shown before it, and a round ends back at the first frame.
    void runPointer(Engine& e, Zone& z, const MovingThing& thing, uint32_t now) {
        const bool base = z.allowed(e, thing) && !within(e, z, thing.x, thing.y);
        if (base && !z.inside) z.insideSinceMs = now;
        z.inside = base;
        const bool on = base && now - z.insideSinceMs >= uint32_t(std::max(z.number, 0));
        const bool changed = on != z.on;
        z.on = on;
        if (changed && on) {
            z.sound.play(e);
            z.shown = true;
            z.frameNow = 0;
            z.roundsDone = 0;
            z.roundSinceMs = now;
        }
        if (!z.shown) return;
        if ((changed && !on) || (z.frames.size() > 1 && z.loops != 0 && z.roundsDone >= z.loops)) {
            z.shown = false;
            return;
        }
        if (z.frames.size() > 1 && now - z.roundSinceMs >= uint32_t(z.frameNow) * 66) {
            if (++z.frameNow >= int32_t(z.frames.size())) {
                z.frameNow = 0;
                ++z.roundsDone;
                z.roundSinceMs = now;
            }
        }
    }

    // Leaves the puzzle the way a zone says: its screen effect, its scene, and its flag if it has one.
    static void leave(Engine& e, const Zone& z) {
        if (z.effect != 0xFF) e.startEffect(z.effect, z.effectMs, z.effectHoldMs, z.effectArea);
        if (z.kind == Zone::kLeaveWithFlag && z.sets.label != kNoFlag) e.setFlag(z.sets);
        SceneChange to;
        to.scene = z.scene;
        e.changeScene(to);
    }

    // Draws the pictures of the zones that are on, of one layer (0 under the moving thing, 1 over it), moved by
    // an offset from the puzzle's own space to the viewport.
    void draw(Engine& e, int32_t layer, int32_t z, int32_t dx, int32_t dy, uint32_t now) {
        for (const Zone& zone : zones) {
            if (!zone.on || zone.frames.empty() || zone.layer != layer || (zone.kind != Zone::kPicture && zone.kind != Zone::kPictureTimed)) continue;
            auto found = pictures.find(zone.picture);
            if (found == pictures.end()) {
                std::shared_ptr<const Surface> made;
                if (e.resources().has(zone.picture)) made = e.resources().image(zone.picture);
                found = pictures.emplace(zone.picture, made).first;
            }
            if (!found->second) continue;
            if (zone.place.right + dx < 0 || zone.place.bottom + dy < 0 || zone.place.left + dx > 2000 || zone.place.top + dy > 2000) continue;
            const size_t frame = size_t((now - zone.insideSinceMs) / 66) % zone.frames.size();
            e.draw({z, found->second, zone.frames[frame], zone.place.left + dx, zone.place.top + dy});
        }
    }
};

// A beam of light and mirrors that can be turned to steer it. The beam leaves its starting point at its
// starting angle and bounces off each mirror it meets; where it comes to rest, the puzzle's zones are
// tried against it, and one of them leaves the puzzle once the beam has rested on it for its time.
//
// As the original does: the beam is traced as a moving thing of 2 by 2 at 8 pixels a
// step, each meeting adding a corner to the drawn path, for 10,000 steps at most; a mirror is a line
// through its middle, facing the way of its angle; holding the left button on a mirror turns it one way
// and the right button the other, after a first 200 ms in which nothing moves, by 0.18 degrees a tick;
// at a limit the turning goes back the other way; the angles are kept from visit to visit (here, while
// the game runs).
// In game 12: the mirror's picture shown at an angle is the nearest of those round the turn,
// and the beam is shaded evenly between its middle and its edge.
class MirrorLightPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        startAngle_ = in.s16();
        startX_ = in.s32();
        startY_ = in.s32();
        in.skip(1);  // a switch for the makers
        const uint8_t blue = in.u8(), green = in.u8(), red = in.u8();
        color_ = rgb(red, green, blue) & 0x00FFFFFFu;
        halfWidth_ = std::max<uint16_t>(in.u16(), 1);
        middleShade_ = readDouble(in);
        edgeShade_ = readDouble(in);
        looks_.resize(in.u16());
        for (Rect& r : looks_) r = in.rect();
        mirrors_.resize(in.u16());
        for (Mirror& m : mirrors_) {
            m.wall.area = in.rect();
            m.start = in.s16();
            in.skip(16);  // limits for dragging: not used
            m.least = in.s16();
            m.most = in.s16();
        }
        host_.read(in);
    }
    bool tap(Engine&, int32_t x, int32_t y) override { return state == State::Run && mirrorAt(x, y) >= 0; }
    bool rightTap(Engine&, int32_t x, int32_t y) override { return state == State::Run && mirrorAt(x, y) >= 0; }
    bool pressed(Engine&, int32_t x, int32_t y) override { return state == State::Run && mirrorAt(x, y) >= 0; }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            host_.fixedWalls.clear();
            const std::string key = "mirrors " + std::to_string(e.currentScene().scene) + " ";
            for (size_t i = 0; i < mirrors_.size(); ++i) {
                Mirror& m = mirrors_[i];
                const int32_t kept = e.remembered(key + std::to_string(i));
                m.angle = kept != 0 ? (kept - 1) / 100.0 : m.start;
                m.wall.way = m.angle * kPi / 180;
                host_.fixedWalls.push_back(&m.wall);
            }
            host_.reset();
            beam_ = MovingThing{};
            beam_.x = startX_;
            beam_.y = startY_;
            host_.run(e, beam_, now);  // (so that ways blocked from the start are walls before the first tracing)
            trace(e);
            lastMs_ = now;
            carry_ = 0;
            turning_ = -1;
            e.setHeldItem(-1);
            state = State::Run;
        }
        // A button held on a mirror that can turn.
        int32_t x = 0, y = 0;
        const bool left = e.pointerPressed(), right = e.rightPressed();
        int over = (left || right) && e.pointerInView(x, y) ? mirrorAt(x, y) : -1;
        if (over >= 0 && mirrors_[size_t(over)].least == mirrors_[size_t(over)].most) over = -1;
        if (over != turning_) {
            if (turning_ >= 0) keep(e);
            turning_ = over;
            heldSinceMs_ = now;
            way_ = left ? 1 : -1;
        }
        carry_ += now - lastMs_;
        lastMs_ = now;
        const uint32_t ticks = carry_ / kTickMs;
        carry_ %= kTickMs;
        if (turning_ >= 0 && now - heldSinceMs_ >= kHoldMs && ticks > 0) {
            Mirror& m = mirrors_[size_t(turning_)];
            for (uint32_t t = 0; t < ticks; ++t) {
                double to = m.angle + way_ * kStepDegrees;
                if (to < m.least || to > m.most) {
                    way_ = -way_;
                    to = m.angle + way_ * kStepDegrees;
                }
                m.angle = to;
            }
            m.wall.way = m.angle * kPi / 180;
            trace(e);
        }
        if (const Zone* leaves = host_.run(e, beam_, now)) {
            keep(e);
            ZoneHost::leave(e, *leaves);
            finish();
            return;
        }
        for (const Mirror& m : mirrors_) {
            if (looks_.empty()) break;
            const double step = 360.0 / double(looks_.size());
            const size_t look = size_t(std::lround(std::fmod(m.angle + 360.0, 360.0) / step)) % looks_.size();
            e.draw({kPuzzleZ, picture_, looks_[look], m.wall.area.left, m.wall.area.top});
        }
        host_.draw(e, 0, kPuzzleZ + 1, 0, 0, now);
        if (light_) e.draw({kPuzzleZ + 2, light_, light_->bounds(), lightX_, lightY_});
        host_.draw(e, 1, kPuzzleZ + 3, 0, 0, now);
    }

private:
    static constexpr uint32_t kHoldMs = 200;
    static constexpr double kStepDegrees = 0.18, kBeamSpeed = 400;
    struct Mirror {
        LineWall wall;
        int16_t start = 0, least = 0, most = 0;
        double angle = 0;
    };

    int mirrorAt(int32_t x, int32_t y) const {
        for (size_t i = 0; i < mirrors_.size(); ++i) {
            if (mirrors_[i].wall.area.contains(x, y)) return int(i);
        }
        return -1;
    }

    // For the test's search only. The beam sent out over copies of the mirrors at given angles; gives which
    // mirrors it met, in order, and where it came to rest (stopping once it is well off the picture).
    struct Flight {
        std::vector<int> met;
        double x = 0, y = 0;
    };
    mutable std::vector<double> wanted_;
    void keep(Engine& e) {
        const std::string key = "mirrors " + std::to_string(e.currentScene().scene) + " ";
        for (size_t i = 0; i < mirrors_.size(); ++i) e.remembered(key + std::to_string(i)) = int32_t(std::lround(mirrors_[i].angle * 100)) + 1;
    }
    // Sends the beam out afresh and draws its path.
    void trace(Engine& e) {
        beam_.x = startX_;
        beam_.y = startY_;
        beam_.setHeading(startAngle_ * kPi / 180);
        beam_.speed = kBeamSpeed;
        beam_.mode = Wall::kStop;
        host_.setWalls(beam_);
        path_.assign(1, {beam_.x, beam_.y});
        const Rect view = e.boot().viewport;
        for (int step = 0; step < 10000 && beam_.speed != 0; ++step) {
            beam_.hit = false;
            beam_.tick(1.0);
            if (beam_.hit) path_.push_back({beam_.x, beam_.y});
        }
        path_.push_back({beam_.x, beam_.y});
        if (!e.drawing()) {
            light_.reset();
            return;
        }
        // The light: strongest along the path's middle, fading evenly to its edge.
        const int32_t w = view.width(), h = view.height();
        auto shade = std::make_shared<Surface>(w, h, 0u);
        std::vector<float> strength(size_t(w) * size_t(h), 0.0f);
        for (size_t i = 0; i + 1 < path_.size(); ++i) {
            const double ax = path_[i].first, ay = path_[i].second, bx = path_[i + 1].first, by = path_[i + 1].second;
            const int32_t x0 = std::max(int32_t(std::floor(std::min(ax, bx))) - halfWidth_, 0), x1 = std::min(int32_t(std::ceil(std::max(ax, bx))) + halfWidth_, w - 1);
            const int32_t y0 = std::max(int32_t(std::floor(std::min(ay, by))) - halfWidth_, 0), y1 = std::min(int32_t(std::ceil(std::max(ay, by))) + halfWidth_, h - 1);
            const double lx = bx - ax, ly = by - ay, length2 = lx * lx + ly * ly;
            for (int32_t y = y0; y <= y1; ++y) {
                for (int32_t x = x0; x <= x1; ++x) {
                    double along = length2 > 0 ? ((x - ax) * lx + (y - ay) * ly) / length2 : 0;
                    along = std::clamp(along, 0.0, 1.0);
                    const double d = std::hypot(x - (ax + along * lx), y - (ay + along * ly));
                    if (d >= halfWidth_) continue;
                    const float s = float(middleShade_ + (edgeShade_ - middleShade_) * d / halfWidth_);
                    float& cell = strength[size_t(y) * size_t(w) + size_t(x)];
                    cell = std::max(cell, s);
                }
            }
        }
        for (size_t i = 0; i < strength.size(); ++i) {
            const uint32_t a = uint32_t(std::clamp(strength[i], 0.0f, 1.0f) * 255.0f);
            if (a != 0) shade->pixels[i] = (a << 24) | color_;
        }
        light_ = shade;
        lightX_ = 0;
        lightY_ = 0;
    }

    std::string image_;
    int16_t startAngle_ = 0;
    int32_t startX_ = 0, startY_ = 0, halfWidth_ = 1;
    uint32_t color_ = 0x00FFFFFFu;
    double middleShade_ = 0.4, edgeShade_ = 0;
    std::vector<Rect> looks_;
    std::vector<Mirror> mirrors_;
    ZoneHost host_;
    std::shared_ptr<const Surface> picture_, light_;
    int32_t lightX_ = 0, lightY_ = 0;
    MovingThing beam_;
    std::vector<std::pair<double, double>> path_;
    uint32_t lastMs_ = 0, carry_ = 0, heldSinceMs_ = 0;
    int turning_ = -1, way_ = 1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/courses.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool search() const;
    bool settle(std::vector<double>& angles, std::vector<bool>& settled, int depth) const;
    Flight fly(const std::vector<double>& angles) const;
    bool onTarget(const Flight& f) const;
    mutable bool searched_ = false, found_ = false;
#endif
};

// Mini golf. The course is a flat plan (its walls a picture, its sand, slopes, pipes and cup zones); what
// is seen is that plan turned an eighth of a turn and squashed to half its height.
//
// As the original does: the ball is set down on the tee (held within it), then aimed by
// the pointer: it goes away from the pointer, as hard as the pointer is far, up to the record's greatest
// speed (reached at 200 away); each strike adds one to the kept number the record names, which starts at
// zero; the ball bounces off walls without losing speed, is slowed each tick by the record's amount and
// by any sand it is in, and can be aimed again when it has stopped; a record that starts with the ball
// already placed starts it rolling; while aiming, three fainter balls are drawn along the line of aim.
// In game 12: the turning and squashing of the plan, the
// ball's size against the walls (2 by 2), where the three fainter balls lie and how faint they are, that
// the ball's picture sits with its middle on its place, and that a picture named by a zone of the course
// is given in the viewport's own places.
class MiniGolfPuzzle : public Puzzle {
public:
    void read(In& in) override {
        ballImage_ = in.name();
        planImage_ = in.name();
        most_ = in.s32();
        slowing_ = readDouble(in);
        startMode_ = in.u8();
        tee_ = in.rect();
        startSpeed_ = in.s16();
        startAngle_ = in.s16();
        strokesValue_ = in.s16();
        placeShape_ = in.u16();  // the pointer while the ball is set down
        aimShape_ = in.u16();    // the pointer while it is aimed and while it rolls
        slanted_ = in.u8() != 0;
        looks_.resize(in.u16());
        for (Rect& r : looks_) r = in.rect();
        strokeSound_.read(in);
        wallSound_.read(in);
        host_.read(in);
    }
    // (In game 12: the record's own pointer over the view, by its stage: the first while the ball is set down, the
    // second while it is aimed, lit, and while it rolls. Unlit while it is set down and while it rolls: the original
    // leaves the lit mark off.)
    int32_t partShape(int32_t, int32_t) const override {
        if (state != State::Run) return -1;
        return stage_ == Stage::Placing ? int32_t(placeShape_) : int32_t(aimShape_);
    }
    bool partLit(int32_t, int32_t) const override { return stage_ == Stage::Aiming; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        double px = 0, py = 0;
        toPlan(x, y, px, py);
        if (stage_ == Stage::Placing) {
            place(px, py);
            ball_.mode = Wall::kBounce;
            stage_ = Stage::Aiming;
            return true;
        }
        if (stage_ == Stage::Aiming) {
            strike(ball_, ball_.x - px, ball_.y - py);
            ++strokes_;
            // (In game 12: each strike adds 1 to the kept number; index -1 writes nothing.)
            if (strokesValue_ >= 0) e.setValue(size_t(strokesValue_), strokes_);
            strokeSound_.play(e);
            stage_ = Stage::Moving;
            return true;
        }
        return true;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            sheet_ = e.resources().image(ballImage_);
            if (walls_.solid.empty() && e.resources().has(planImage_)) walls_.load(*e.resources().image(planImage_));
            viewW_ = e.boot().viewport.width();
            viewH_ = e.boot().viewport.height();
            host_.fixedWalls.assign(1, &walls_);
            host_.reset();
            ball_ = MovingThing{};
            ball_.solidPixels = e.has(Feature::movingThingsPixelWalls);
            ball_.hasMost = ball_.hasLeast = true;
            ball_.most = most_;
            ball_.slowing = slowing_;
            ball_.mode = Wall::kBounce;
            host_.setWalls(ball_);
            strokes_ = 0;
            // (In game 12: set-up sets the kept number to 0 unless its index is -1, which writes nothing; index 0
            // is a real index.)
            if (strokesValue_ >= 0) e.setValue(size_t(strokesValue_), 0);
            ball_.x = (tee_.left + tee_.right) / 2.0;
            ball_.y = (tee_.top + tee_.bottom) / 2.0;
            if (startMode_ == 2) {
                ball_.setHeading(startAngle_ * kPi / 180);
                ball_.setSpeed(startSpeed_);
                stage_ = Stage::Moving;
            } else {
                stage_ = Stage::Placing;
            }
            lastMs_ = now;
            carry_ = 0;
            rolled_ = 0;
            look_ = 0;
            e.setHeldItem(-1);
            state = State::Run;
        }
        int32_t sx = 0, sy = 0;
        double px = 0, py = 0;
        const bool pointing = e.pointerInView(sx, sy);
        if (pointing) toPlan(sx, sy, px, py);
        carry_ += now - lastMs_;
        lastMs_ = now;
        uint32_t ticks = carry_ / kTickMs;
        carry_ %= kTickMs;
        if (stage_ == Stage::Placing) {
            if (pointing) place(px, py);
        } else if (stage_ == Stage::Moving) {
            for (; ticks > 0; --ticks) {
                const double fromX = ball_.x, fromY = ball_.y;
                ball_.hit = false;
                ball_.tick(1.0);
                rolled_ += std::hypot(ball_.x - fromX, ball_.y - fromY);
                if (rolled_ >= 1.0) {
                    rolled_ = 0;
                    if (!looks_.empty()) look_ = size_t(krol::UniformInt<int>(0, 359)(e.random())) * looks_.size() / 360;
                }
                if (ball_.hit) wallSound_.play(e);
                if (const Zone* leaves = host_.run(e, ball_, now)) {
                    ZoneHost::leave(e, *leaves);
                    finish();
                    return;
                }
            }
            if (ball_.speed == 0 && ball_.shown && !host_.carrying) stage_ = Stage::Aiming;
        }
        if (const Zone* leaves = host_.run(e, ball_, now)) {
            ZoneHost::leave(e, *leaves);
            finish();
            return;
        }
        host_.draw(e, 0, kBackgroundLayerZ, 0, 0, now);
        if (ball_.shown && !looks_.empty()) {
            drawBall(e, ball_.x, ball_.y, kBackgroundLayerZ + 1, 255);
            if (stage_ == Stage::Aiming && pointing) {
                // Three fainter balls along the line of aim.
                double ax = ball_.x - px, ay = ball_.y - py;
                const double length = std::hypot(ax, ay);
                if (length > most_ && length > 0) {
                    ax *= most_ / length;
                    ay *= most_ / length;
                }
                if (e.has(Feature::movingThingsPixelWalls)) {
                    // (In game 12: at three quarters, a half and a quarter of the aim, the farthest the faintest, a
                    // quarter, a half and three quarters opaque.)
                    for (int k = 1; k <= 3; ++k) {
                        drawBall(e, ball_.x + ax * (4 - k) / 4, ball_.y + ay * (4 - k) / 4, kBackgroundLayerZ + 1, std::min(k * 64, 191));
                    }
                } else {
                    static const int faint[3] = {150, 100, 50};
                    for (int k = 1; k <= 3; ++k) drawBall(e, ball_.x + ax * k / 3, ball_.y + ay * k / 3, kBackgroundLayerZ + 1, faint[k - 1]);
                }
            }
        }
        host_.draw(e, 1, kBackgroundLayerZ + 2, 0, 0, now);
    }

private:
    enum class Stage { Placing, Aiming, Moving };
    static constexpr double kTurn = 0.70710678, kSquash = 0.35355339;

    void toScreen(double px, double py, int32_t& x, int32_t& y) const {
        if (!slanted_) {
            x = int32_t(std::lround(px));
            y = int32_t(std::lround(py));
            return;
        }
        const double u = px - walls_.width / 2.0, v = py - walls_.height / 2.0;
        x = int32_t(std::lround(viewW_ / 2.0 + kTurn * (u - v)));
        y = int32_t(std::lround(viewH_ / 2.0 + kSquash * (u + v)));
    }
    void toPlan(int32_t x, int32_t y, double& px, double& py) const {
        if (!slanted_) {
            px = x;
            py = y;
            return;
        }
        const double a = (x - viewW_ / 2.0) / kTurn, b = (y - viewH_ / 2.0) / kSquash;
        px = (a + b) / 2 + walls_.width / 2.0;
        py = (b - a) / 2 + walls_.height / 2.0;
    }
    // The ball set down: at the pointer, 12 up and to the left of it, and never off the tee.
    void place(double px, double py) {
        ball_.x = std::clamp(px - 12, double(tee_.left), double(std::max(tee_.right - 1, tee_.left)));
        ball_.y = std::clamp(py - 12, double(tee_.top), double(std::max(tee_.bottom - 1, tee_.top)));
    }
    void strike(MovingThing& ball, double ax, double ay) const {
        const double length = std::min(std::hypot(ax, ay), double(most_));
        ball.setHeading(std::atan2(-ay, ax));
        ball.setSpeed(length * 0.005 * most_);
    }
    void drawBall(Engine& e, double px, double py, int32_t z, int strength) {
        const Rect& look = looks_[std::min(look_, looks_.size() - 1)];
        int32_t x = 0, y = 0;
        toScreen(px, py, x, y);
        if (strength >= 255) {
            e.draw({z, sheet_, look, x - look.width() / 2, y - look.height() / 2});
            return;
        }
        auto& faint = faint_[strength];
        if (!faint) faint = fadedPiece(*sheet_, sheet_->bounds(), uint32_t(strength));
        e.draw({z, faint, look, x - look.width() / 2, y - look.height() / 2});
    }

    std::string ballImage_, planImage_;
    int32_t most_ = 0, viewW_ = 0, viewH_ = 0;
    double slowing_ = 0;
    uint8_t startMode_ = 1;
    Rect tee_;
    int16_t startSpeed_ = 0, startAngle_ = 0, strokesValue_ = 0;
    uint16_t placeShape_ = 0, aimShape_ = 0;
    bool slanted_ = false;
    std::vector<Rect> looks_;
    SoundBlock strokeSound_, wallSound_;
    ZoneHost host_;
    PictureWall walls_;
    std::shared_ptr<const Surface> sheet_;
    std::map<int, std::shared_ptr<const Surface>> faint_;
    MovingThing ball_;
    Stage stage_ = Stage::Placing;
    int strokes_ = 0;
    uint32_t lastMs_ = 0, carry_ = 0;
    double rolled_ = 0;
    size_t look_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/courses.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    double tryStrike(double ax, double ay) const;
    double farFromCup(const Zone& cup, double x, double y) const;
    mutable std::pair<double, double> fineFor_{-1e9, -1e9};
    mutable int32_t fineX_ = -1, fineY_ = -1;
    mutable std::vector<int32_t> ground_;
#endif
};

// A sewing machine: a long cloth passes under a needle that stays where it is on the screen. Holding the
// button runs the machine, which feeds the cloth at its own speed; moving the pointer sideways steers.
// The cloth's zones mark the seam to keep to and the cloth's end.
//
// As the original does: the needle's place on the cloth is the moving thing; the button
// held gives it the feed's speed and starts the machine's sound, and letting go stops both; while held,
// the needle's sideways place follows the pointer the other way (the cloth follows the pointer); it
// slides along walls; the thread is drawn as stitches of the record's length with the record's gap.
// In game 12: the first of the record's two areas is the part of the cloth shown at the
// start and the second where it is shown; the thread is pure black and one pixel wide; and a feed of no sideways
// part runs straight down.
class SewingPuzzle : public Puzzle {
public:
    // (Game 12: while the pointer is over the part of the screen the cloth is shown in, its right and bottom edges
    // outside, the pointer is the record's own, lit.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || !pointerOverCloth_) return -1;
        return x >= shown_.left && x < shown_.right && y >= shown_.top && y < shown_.bottom ? clothShape_ : -1;
    }
    void readWith(In& in, Engine& e) override {
        pointerOverCloth_ = e.has(Feature::sewingPointerOverCloth);
        blackThread_ = e.has(Feature::sewingBlackThread);
        read(in);
    }
    void read(In& in) override {
        image_ = in.name();
        clothPart_ = in.rect();
        shown_ = in.rect();
        const int32_t feedAlong = in.s32(), feedAcross = in.s32();
        feed_ = std::hypot(double(feedAlong), double(feedAcross));
        way_ = 3 * kPi / 2 + std::atan2(double(feedAcross), double(feedAlong));
        startX_ = in.s32();
        startY_ = in.s32();
        clothShape_ = in.s16();
        stitch_ = std::max<int16_t>(in.s16(), 1);
        gap_ = std::max<int16_t>(in.s16(), 0);
        machine_.read(in);
        host_.read(in);
    }

    bool tap(Engine&, int32_t x, int32_t y) override { return state == State::Run && shown_.contains(x, y); }
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || !shown_.contains(x, y)) return false;
        running_ = true;
        needle_.setSpeed(feed_);
        downX_ = pointerX_ = x;
        needleAtDown_ = needle_.x;
        machine_.play(e);
        return true;
    }
    void moved(Engine&, int32_t x, int32_t) override { pointerX_ = x; }
    void released(Engine& e, int32_t, int32_t) override {
        running_ = false;
        needle_.speed = 0;
        if (!machine_.names.empty()) e.stopSound(machine_.channel);
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            cloth_ = std::make_shared<Surface>(*e.resources().image(image_));
            host_.fixedWalls.clear();
            host_.reset();
            needle_ = MovingThing{};
            needle_.solidPixels = e.has(Feature::movingThingsPixelWalls);
            needle_.x = startX_;
            needle_.y = startY_;
            needle_.setHeading(way_);
            needle_.mode = Wall::kSlide;
            host_.run(e, needle_, now);  // (so that the cloth's walls stand before the machine first runs)
            host_.setWalls(needle_);
            lastStitchX_ = needle_.x;
            lastStitchY_ = needle_.y;
            inGap_ = false;
            running_ = false;
            lastMs_ = now;
            carry_ = 0;
            e.setHeldItem(-1);
            state = State::Run;
        }
        carry_ += now - lastMs_;
        lastMs_ = now;
        uint32_t ticks = carry_ / kTickMs;
        carry_ %= kTickMs;
        for (; ticks > 0 && running_; --ticks) {
            // Sideways, the needle goes against the pointer, a pixel at a time and never through a wall.
            const double wanted = needleAtDown_ - (pointerX_ - downX_);
            while (std::fabs(wanted - needle_.x) >= 1) {
                const double to = needle_.x + (wanted > needle_.x ? 1 : -1);
                if (needle_.wallAt(to, needle_.y)) break;
                needle_.x = to;
                sew();
            }
            needle_.tick(1.0);
            sew();
            if (const Zone* leaves = host_.run(e, needle_, now)) {
                released(e, 0, 0);
                ZoneHost::leave(e, *leaves);
                finish();
                return;
            }
        }
        if (const Zone* leaves = host_.run(e, needle_, now)) {
            released(e, 0, 0);
            ZoneHost::leave(e, *leaves);
            finish();
            return;
        }
        // The cloth is shown so that the needle keeps its place on the screen.
        const int32_t dx = int32_t(std::lround(needle_.x)) - startX_, dy = int32_t(std::lround(needle_.y)) - startY_;
        e.draw({kBackgroundLayerZ, cloth_, clothPart_.moved(dx, dy), shown_.left, shown_.top});
    }

private:
    // The thread: a stitch is drawn once the needle is a stitch's length from where the last one ended; then
    // nothing for the gap's length.
    void sew() {
        const double far = std::hypot(needle_.x - lastStitchX_, needle_.y - lastStitchY_);
        if (inGap_) {
            if (far < gap_) return;
            inGap_ = false;
            lastStitchX_ = needle_.x;
            lastStitchY_ = needle_.y;
            return;
        }
        if (far < stitch_) return;
        const int steps = std::max(int(std::ceil(far)) * 2, 1);
        for (int i = 0; i <= steps; ++i) {
            const int32_t x = int32_t(std::lround(lastStitchX_ + (needle_.x - lastStitchX_) * i / steps));
            const int32_t y = int32_t(std::lround(lastStitchY_ + (needle_.y - lastStitchY_) * i / steps));
            // (Game 12: the thread is pure black, one pixel wide.)
            const int32_t widths = blackThread_ ? 1 : 2;
            for (int32_t wide = 0; wide < widths; ++wide) {
                if (x + wide >= 0 && y >= 0 && x + wide < cloth_->width && y < cloth_->height) {
                    cloth_->pixels[size_t(y) * size_t(cloth_->width) + size_t(x + wide)] = blackThread_ ? kBlackThread : kThread;
                }
            }
        }
        lastStitchX_ = needle_.x;
        lastStitchY_ = needle_.y;
        inGap_ = gap_ > 0;
    }

    static constexpr uint32_t kThread = 0xFF201820u, kBlackThread = 0xFF000000u;
    bool pointerOverCloth_ = false, blackThread_ = false;
    std::string image_;
    Rect clothPart_, shown_;
    int32_t clothShape_ = -1;
    double feed_ = 0, way_ = 0;
    int32_t startX_ = 0, startY_ = 0, stitch_ = 5, gap_ = 3;
    SoundBlock machine_;
    ZoneHost host_;
    std::shared_ptr<Surface> cloth_;
    MovingThing needle_;
    bool running_ = false, inGap_ = false;
    int32_t downX_ = 0, pointerX_ = 0;
    double needleAtDown_ = 0, lastStitchX_ = 0, lastStitchY_ = 0;
    uint32_t lastMs_ = 0, carry_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/courses.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Driving a car about a map seen from above, which scrolls under it; and, in a second form, a chase,
// in which another car follows a path recorded beforehand.
//
// As the original does: the left button or the Up arrow drives forward and the right
// button or the Down arrow backward, each tick adding a fiftieth of the top speed forward or a twentieth
// of it backward; the car slows by a hundred-and-fiftieth of its top speed a tick, and more in mud; with
// the pointer it faces the pointer, and once an arrow key is used the Left and Right arrows turn it by
// 3.6 degrees a tick until the pointer moves again; it travels and is drawn along the nearest of its
// pictures' headings; it slides along walls; the distance covered uses up fuel, and with none left the
// car answers no more; potholes add damage, and at 100 the tire bursts, its sound is heard out and the
// record's scene follows; a parking place is entered by being in it with the space bar down; the H key
// sounds the horn. In the chase: the other car is put, by the time gone, at the point its path gives;
// the record's second list of zones is tried against it; coming within 60 of it lowers the player's top
// speed by 5 for each pixel nearer; the three stages and what ends each are the record's five numbers.
// The view follows the car as games 12 and 16 make it follow (see follow); other games keep it centered on the car
// within the map. In game 12: the car's size against the walls (2 by 2); which picture is which heading (the first
// faces east and they go round counter-clockwise); the view a camera of the viewport's size. This project's own, for
// want of a key held down: a typed space counts as the space bar held for
// a third of a second, as does a tap on the car itself; an arrow key counts as held for 150 ms from each
// time it is reported, and for 250 ms when the report is a repeat (one within half a second of the last).
class DrivingPuzzle : public Puzzle {
public:
    // scrollingCourse: game 16's snowmobile course (and its chase), as in the original: no map or plan
    // picture (the scene's own picture lies under the course, which scrolls with the snowmobile); no "keeps its place"
    // byte; random obstacles laid on the course in squares as it comes into view; and, in the chase, its own end (see
    // pacedChaseTick).
    explicit DrivingPuzzle(bool chase, bool scrollingCourse = false) : chase_(chase), scrollingCourse_(scrollingCourse) {}
    void read(In& in) override {
        if (scrollingCourse_) {
            readScrollingCourse(in);
            return;
        }
        mapImage_ = in.name();
        planImage_ = in.name();
        carImage_ = in.name();
        startX_ = in.s32();
        startY_ = in.s32();
        startHeading_ = in.s32();
        forward_ = in.s32();
        reverse_ = in.s32();
        fuel_ = in.s16();
        in.skip(2);
        perFuel_ = in.s32();
        keeps_ = in.u8() != 0;
        burstScene_ = in.u16();
        burstSound_.read(in);
        hornSound_.read(in);
        engineSound_.read(in);
        looks_.resize(in.u16());
        for (Rect& r : looks_) r = in.rect();
        if (chase_) {
            firstFlag_ = in.s16();
            lostScene_ = in.u16();
            lostFlag_ = in.s16();
            secondFlag_ = in.s16();
            wonScene_ = in.u16();
            otherImage_ = in.name();
            otherLooks_.resize(in.u16());
            for (Rect& r : otherLooks_) r = in.rect();
        }
        host_.read(in);
        if (chase_) {
            otherHost_.read(in);
            for (std::vector<PathPoint>* path : {&pathA_, &pathB_}) {
                path->resize(in.u16());
                for (PathPoint& p : *path) {
                    p.ms = in.u32();
                    p.x = in.s16();
                    p.y = in.s16();
                    p.heading = readDouble(in);
                }
            }
        }
        if (looks_.empty()) throw Error("the car has no pictures");
    }
    void readScrollingCourse(In& in) {
        in.name();  // (a name, empty in the game's records)
        mapImage_ = in.name();
        planImage_ = in.name();
        carImage_ = in.name();
        startX_ = in.s32();
        startY_ = in.s32();
        startHeading_ = in.s32();
        forward_ = in.s32();
        reverse_ = in.s32();
        fuel_ = in.s16();
        in.skip(2);
        perFuel_ = in.s32();
        burstScene_ = in.u16();
        burstSound_.read(in);
        hornSound_.read(in);
        engineSound_.read(in);
        looks_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : looks_) r = in.rect();
        if (chase_) {
            readings_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Reading& r : readings_) {
                r.a = in.u16();
                r.b = in.u16();
                r.c = in.u16();
                r.flag = in.s16();
                r.value = in.s16();
            }
            lostScene_ = in.u16();
            lostFlag_ = in.s16();
            otherImage_ = in.name();
            otherLooks_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : otherLooks_) r = in.rect();
        }
        // (Game 16: a zone of no kind in the puzzle's own list ends that list and the whole reading, so the
        // loader's size check follows; one in an obstacle's list is passed over, the list going on from the same
        // place; one in the chase's other list ends that list and the reading goes on after it. See readZones.)
        if (!host_.read(in, true)) {
            if (looks_.empty()) throw Error("the snowmobile has no pictures");
            return;
        }
        obstacleSquare_ = in.s32();
        obstacleChance_ = in.s32();
        obstacleKinds_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        // (Game 16: the weights are summed as they are read, the sum kept a whole number, cut toward zero after
        // each; a list whose sum is above 0 and not 100 gives the error routine's warning (see ReadWarning).)
        int32_t total = 0;
        for (ObstacleKind& k : obstacleKinds_) {
            const uint32_t bits = in.u32();
            float weight = 0;
            std::memcpy(&weight, &bits, sizeof weight);
            k.weight = weight;
            total = int32_t(double(total) + double(weight));
            k.zones = readZones(in, true, nullptr, true);
        }
        if (!obstacleKinds_.empty() && total > 0 && total != 100) in.warn("zone_total", "zone_list_module");
        if (chase_) {
            otherHost_.read(in, true);
            pathA_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (PathPoint& p : pathA_) {
                p.ms = in.u32();
                p.x = in.s16();
                p.y = in.s16();
                p.heading = readDouble(in);
            }
        }
        if (looks_.empty()) throw Error("the snowmobile has no pictures");
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // (This project's own: a tap on the car stands for the space bar.)
        if (std::abs(x - (int32_t(std::lround(car_.x)) - viewX_)) <= 20 && std::abs(y - (int32_t(std::lround(car_.y)) - viewY_)) <= 20) {
            spaceUntilMs_ = e.totalTimeMs() + kSpaceMs;
        }
        return true;
    }
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        leftHeld_ = true;
        pressedMs_ = e.totalTimeMs();
        // (This project's own: a short press on the car stands for the space bar.)
        pressedOnCar_ = std::abs(x - (int32_t(std::lround(car_.x)) - viewX_)) <= 20 && std::abs(y - (int32_t(std::lround(car_.y)) - viewY_)) <= 20;
        return true;
    }
    void released(Engine& e, int32_t, int32_t) override {
        leftHeld_ = false;
        if (pressedOnCar_ && e.totalTimeMs() - pressedMs_ < kSpaceMs) spaceUntilMs_ = e.totalTimeMs() + kSpaceMs;
        pressedOnCar_ = false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            begin(e, now);
            state = State::Run;
        }
        engine_ = &e;
        e.requestArrows();
        e.requestPlainKeys();
        e.requestSpace();  // (parking takes the space bar: a platform without a keyboard offers one)
        Engine::Key arrow;
        while (e.takeArrow(arrow)) {
            // A key reported again soon after its last report is a key being held (keyboards and the app's own
            // arrows both repeat): it then counts as down a little longer, so that the repeats join up.
            const bool repeated = arrowAtMs_[size_t(arrow)] != 0 && now - arrowAtMs_[size_t(arrow)] < kRepeatWithinMs;
            arrowAtMs_[size_t(arrow)] = std::max<uint32_t>(now, 1);
            arrowUntilMs_[size_t(arrow)] = now + (repeated ? kArrowHeldMs : kArrowMs);
            byPointer_ = false;
        }
        for (int key = e.takeKey(); key >= 0; key = e.takeKey()) {
            if (key == ' ') spaceUntilMs_ = now + kSpaceMs;
            if (key == kEnter) enterUntilMs_ = now + kSpaceMs;
            if (key == 'h' || key == 'H') hornSound_.play(e);
        }
        int32_t px = 0, py = 0;
        const bool pointing = e.pointerInView(px, py);
        if (pointing && (px != lastPointerX_ || py != lastPointerY_)) {
            byPointer_ = true;
            lastPointerX_ = px;
            lastPointerY_ = py;
        }
        const auto held = [&](Engine::Key k) { return now < arrowUntilMs_[size_t(k)]; };
        // (A press that begins on the car is the space bar's stand-in and does not drive.)
        const bool forward = (leftHeld_ && !pressedOnCar_ && e.pointerPressed()) || held(Engine::Key::Up);
        const bool backward = e.rightPressed() || held(Engine::Key::Down);
        host_.spaceHeld = now < spaceUntilMs_;
        // (Game 12: a zone that waits for Enter acts while the Enter key is down.)
        host_.enterHeld = e.has(Feature::zonesByThingRect) && now < enterUntilMs_;
        host_.buttonHeld = e.pointerPressed() || e.rightPressed();

        if (scrollingCourse_) layObstacles(e);
        carry_ += now - lastMs_;
        lastMs_ = now;
        uint32_t ticks = carry_ / kTickMs;
        carry_ %= kTickMs;
        const double turn = 2 * kPi / double(looks_.size());
        for (; ticks > 0; --ticks) {
            if (answering_ && !bursting_) {
                if (byPointer_ && pointing) {
                    const double dx = px - (car_.x - viewX_), dy = py - (car_.y - viewY_);
                    if (std::hypot(dx, dy) > 4) steer_ = std::atan2(-dy, dx);
                } else if (!byPointer_) {
                    if (held(Engine::Key::Left)) steer_ += kTurnStep;
                    if (held(Engine::Key::Right)) steer_ -= kTurnStep;
                }
                // (game 16's snowmobile turns freely: its heading has no step, as in the original.)
                car_.setHeading(scrollingCourse_ ? steer_ : std::lround(steer_ / turn) * turn);
                if (forward) car_.setSpeed(car_.speed + forward_ / 1.0 * 0.02);
                if (backward) car_.setSpeed(car_.speed - forward_ / 0.4 * 0.02);
            }
            const double fromX = car_.x, fromY = car_.y;
            car_.tick(1.0);
            if (scrollingCourse_ || car_.solidPixels) follow();
            const double gone = std::hypot(car_.x - fromX, car_.y - fromY);
            if (perFuel_ > 0 && e.hasResources()) {
                fuelNow_ = std::max(e.resource(size_t(fuel_)) - gone / perFuel_, 0.0);
                // (Game 14: the fuel is changed by the resources' own adjusting, after which a value above the
                // resource's most also becomes 0.)
                if (e.has(Feature::resourceOverMostZero) && gone != 0 && size_t(fuel_) < e.boot().resources.size() &&
                    fuelNow_ > double(e.boot().resources[size_t(fuel_)].most)) {
                    fuelNow_ = 0;
                }
                e.setResource(size_t(fuel_), fuelNow_);
                if (fuelNow_ <= 0.00001 && !bursting_) answering_ = false;
            }
            if (chase_ && (scrollingCourse_ ? pacedChaseTick(e, now) : chaseTick(e, now))) return;
            if (const Zone* leaves = host_.run(e, car_, now)) {
                leave(e);
                ZoneHost::leave(e, *leaves);
                finish();
                return;
            }
            if (host_.carried) {
                host_.carried = false;
                if (scrollingCourse_) carryObstacles(host_.carriedX, host_.carriedY);
            }
            if (car_.damage >= 100 && !bursting_) {
                car_.damage = 0;
                bursting_ = true;
                car_.speed = 0;
                burstSound_.play(e);
            }
        }
        if (bursting_ && !burstSound_.playing(e)) {
            leave(e);
            SceneChange to;
            to.scene = burstScene_;
            e.changeScene(to);
            finish();
            return;
        }
        if (keeps_) remember(e);
        draw(e, now);
    }

private:
    static constexpr uint32_t kSpaceMs = 300, kArrowMs = 150, kArrowHeldMs = 250, kRepeatWithinMs = 500;
    static constexpr double kTurnStep = 2 * kPi * 0.5 * 0.02;

    Engine* engine_ = nullptr;
    struct PathPoint {
        uint32_t ms = 0;
        int16_t x = 0, y = 0;
        double heading = 0;
    };
    // Whether the other snowmobile's trail, laps and all, crosses column COL within the row band ROW - 1 to ROW + 1
    // (squares SIZE across): its height over the column's width, from its first point there through the first at or
    // past the column's far side, the lap being the one that reaches the column (as the original works it out).
    bool trailNear(int32_t col, int32_t row, int32_t size) const {
        if (pathA_.empty()) return false;
        const PathPoint &first = pathA_.front(), &last = pathA_.back();
        const int32_t xlo = col * size, xhi = (col + 1) * size;
        const int32_t lapX = last.x - first.x, lapY = last.y - first.y;
        const int32_t laps = lapX != 0 ? (xlo - first.x) / lapX : 0;
        const int32_t offX = laps * lapX, offY = laps * lapY;
        bool any = false;
        int32_t lo = 0, hi = 0;
        for (const PathPoint& p : pathA_) {
            const int32_t px = p.x + offX, py = p.y + offY;
            if (px < xlo) continue;
            lo = any ? std::min(lo, py) : py;
            hi = any ? std::max(hi, py) : py;
            any = true;
            if (px >= xhi) break;
        }
        return any && hi >= (row - 1) * size && lo < (row + 2) * size;
    }

    void begin(Engine& e, uint32_t now) {
        if (!mapImage_.empty()) map_ = e.resources().image(mapImage_);
        sheet_ = e.resources().image(carImage_);
        if (chase_ && e.resources().has(otherImage_)) otherSheet_ = e.resources().image(otherImage_);
        if (walls_.solid.empty() && e.resources().has(planImage_)) walls_.load(*e.resources().image(planImage_));
        viewW_ = e.boot().viewport.width();
        viewH_ = e.boot().viewport.height();
        if (scrollingCourse_) {
            host_.fixedWalls.clear();
            // (Obstacles laid on an earlier visit are cleared: the course is laid again, as the original does on
            // entering the puzzle.)
            host_.zones.resize(fixedZones_ == size_t(-1) ? host_.zones.size() : fixedZones_);
            host_.blocks.resize(host_.zones.size());
            fixedZones_ = host_.zones.size();
            obstacleSquares_.clear();
            obstaclesBegun_ = false;
            clearAreas_.clear();
            for (const Zone& z : host_.zones) {
                if (z.kind == Zone::kNoObstacles) clearAreas_.push_back(z.area);
            }
        } else {
            host_.fixedWalls.assign(1, &walls_);
        }
        host_.reset();
        otherHost_.reset();
        car_ = MovingThing{};
        car_.solidPixels = e.has(Feature::movingThingsPixelWalls);
        car_.holdsInside = scrollingCourse_;  // (game 16's snowmobile: see MovingThing::wallAt)
        car_.x = startX_;
        car_.y = startY_;
        steer_ = startHeading_ * kPi / 180;
        // A place kept from an earlier visit, or given by a record of another scene, comes first.
        if (!scrollingCourse_ && e.remembered("car placed") == 1 && keeps_) {
            car_.x = e.remembered("car x");
            car_.y = e.remembered("car y");
            steer_ = e.remembered("car heading") / 10.0 * kPi / 180;
            car_.damage = e.remembered("car damage");
        }
        car_.setHeading(steer_);
        followX_ = car_.x;
        followY_ = car_.y;
        car_.mode = Wall::kSlide;
        car_.hasMost = car_.hasLeast = true;
        car_.most = forward_;
        car_.least = -double(reverse_);
        car_.slowing = forward_ / 3.0 * 0.02;
        host_.setWalls(car_);
        other_ = MovingThing{};
        stage_ = 0;
        startMs_ = pathStartMs_ = now;
        onPathB_ = false;
        pathAt_ = 0;
        pathDone_ = false;
        answering_ = true;
        bursting_ = false;
        leftHeld_ = false;
        byPointer_ = true;
        fuelNow_ = e.hasResources() ? e.resource(size_t(fuel_)) : 0;
        lastMs_ = now;
        carry_ = 0;
        e.setHeldItem(-1);
        engineSound_.play(e);
        place(e);
        if (chase_ && !scrollingCourse_) placeOther(now);
        if (chase_ && scrollingCourse_) {
            pathMs_ = 0;
            pathAt_ = 0;
            for (Reading& r : readingsKept_.empty() ? readings_ : readingsKept_) r.near = false;
            if (readingsKept_.empty()) readingsKept_ = readings_;
            readings_ = readingsKept_;
            if (!pathA_.empty()) {
                other_.x = pathA_[0].x;
                other_.y = pathA_[0].y;
                other_.heading = pathA_[0].heading;
            }
        }
    }
    void leave(Engine& e) {
        if (!engineSound_.names.empty()) e.stopSound(engineSound_.channel);
        if (keeps_) remember(e);
    }
    void remember(Engine& e) {
        e.remembered("car placed") = 1;
        e.remembered("car x") = int32_t(std::lround(car_.x));
        e.remembered("car y") = int32_t(std::lround(car_.y));
        e.remembered("car heading") = int32_t(std::lround(car_.heading * 180 / kPi * 10));
        e.remembered("car damage") = car_.damage;
    }
    // Games 12's and 16's view: it is the place of a thing of the puzzle's own (the follower) less half the
    // viewport, each cut toward zero. The follower starts where the car (or snowmobile) does and the size of the
    // viewport; each tick, after the car has moved, it tries the car's place across, then down, keeping each only
    // where the whole of it would still lie within the map (when the course has a map picture; the map's edges
    // taken one pixel wider, as the originals' bounds are), so with no map it is always where the car is.
    void follow() {
        const auto free = [&](double x, double y) {
            if (!map_) return true;
            const int32_t left = int32_t(std::trunc(x - double(viewW_ / 2))), top = int32_t(std::trunc(y - double(viewH_ / 2)));
            return left >= 0 && top >= 0 && left + viewW_ <= map_->width + 1 && top + viewH_ <= map_->height + 1;
        };
        const double x = free(car_.x, followY_) ? car_.x : followX_;
        const double y = free(followX_, car_.y) ? car_.y : followY_;
        followX_ = x;
        followY_ = y;
    }
    void place(Engine&) {
        if (scrollingCourse_ || car_.solidPixels) {
            viewX_ = int32_t(std::trunc(followX_ + double(-(viewW_ / 2))));
            viewY_ = int32_t(std::trunc(followY_ + double(-(viewH_ / 2))));
            return;
        }
        if (!map_) {
            // (No map: the view keeps the car in its middle.)
            viewX_ = int32_t(std::lround(car_.x)) - viewW_ / 2;
            viewY_ = int32_t(std::lround(car_.y)) - viewH_ / 2;
            return;
        }
        viewX_ = std::clamp(int32_t(std::lround(car_.x)) - viewW_ / 2, 0, std::max(map_->width - viewW_, 0));
        viewY_ = std::clamp(int32_t(std::lround(car_.y)) - viewH_ / 2, 0, std::max(map_->height - viewH_, 0));
    }
    // Game 16's obstacles: the course is cut into squares of the record's size, and the squares within the view's reach
    // of the snowmobile's square (the view's size in squares, rounded up, each way) hold obstacles. As the puzzle
    // begins, every square in reach but those next to the snowmobile's own is tried; then, each time the snowmobile's
    // square changes, the obstacles of squares now out of reach are taken away, and only the column coming into reach
    // (when the square changed across, at the new row) and the row coming into reach (when it changed down, at the new
    // column) are tried, each range leaving out its last square, and a square an area kept clear touches is passed over
    // there. A square tried is laid with the record's chance in a hundred and, in the chase, not where the other
    // snowmobile's trail runs (see trailNear); one of the kinds is picked by its weight and its zones put at a place in
    // the square picked by chance. A square left and come back to is tried anew. The snowmobile's square: its place
    // divided by the square's size, cut toward zero, as it begins; after, the middle of its rectangle in whole pixels
    // divided so.
    void layObstacles(Engine& e) {
        if (!scrollingCourse_ || obstacleSquare_ <= 0 || obstacleKinds_.empty()) return;
        const int32_t size = obstacleSquare_;
        const int32_t reachX = (viewW_ + size - 1) / size, reachY = (viewH_ + size - 1) / size;
        const auto lay = [&](int32_t x, int32_t y) {
            if (krol::UniformInt<int32_t>(0, 99)(e.random()) >= obstacleChance_) return;
            // (In the chase, never on the other snowmobile's trail: not in a square whose row, or the row above
            // or below it, the trail crosses in that column; as in the original.)
            if (chase_ && trailNear(x, y, size)) return;
            const int32_t pick = krol::UniformInt<int32_t>(0, 99)(e.random());
            const ObstacleKind* kind = &obstacleKinds_.back();
            double sum = 0;
            for (const ObstacleKind& k : obstacleKinds_) {
                sum += k.weight;
                if (pick < sum) {
                    kind = &k;
                    break;
                }
            }
            const int32_t ox = x * size + krol::UniformInt<int32_t>(0, size - 1)(e.random());
            const int32_t oy = y * size + krol::UniformInt<int32_t>(0, size - 1)(e.random());
            // (Each zone of the obstacle is centered on the point, as in the original: a picture with no area
            // of its own by its place's middle.)
            for (Zone z : kind->zones) {
                const Rect& by = z.area.empty() ? z.place : z.area;
                const int32_t dx = ox - (by.left + by.right) / 2, dy = oy - (by.top + by.bottom) / 2;
                if (!z.area.empty()) z.area = z.area.moved(dx, dy);
                if (!z.place.empty()) z.place = z.place.moved(dx, dy);
                host_.add(std::move(z));
                obstacleSquares_.push_back({x, y});
            }
        };
        const auto clearOf = [&](int32_t x, int32_t y) {
            const Rect square{x * size, y * size, (x + 1) * size, (y + 1) * size};
            for (const Rect& r : clearAreas_) {
                if (r.left < square.right && square.left < r.right && r.top < square.bottom && square.top < r.bottom) return false;
            }
            return true;
        };
        if (!obstaclesBegun_) {
            obstaclesBegun_ = true;
            obstacleCellX_ = int32_t(std::trunc(car_.x / size));
            obstacleCellY_ = int32_t(std::trunc(car_.y / size));
            for (int32_t x = obstacleCellX_ - reachX; x <= obstacleCellX_ + reachX; ++x) {
                for (int32_t y = obstacleCellY_ - reachY; y <= obstacleCellY_ + reachY; ++y) {
                    if (std::abs(x - obstacleCellX_) < 2 && std::abs(y - obstacleCellY_) < 2) continue;
                    lay(x, y);
                }
            }
            host_.setWalls(car_);
            return;
        }
        const Rect body = car_.pixelRect(car_.x, car_.y);
        const int32_t cx = int32_t(std::trunc(double(body.left) + double(body.width()) * 0.5)) / size;
        const int32_t cy = int32_t(std::trunc(double(body.top) + double(body.height()) * 0.5)) / size;
        if (cx == obstacleCellX_ && cy == obstacleCellY_) return;
        // (The obstacles of squares out of reach of the new square go.)
        size_t kept = fixedZones_;
        for (size_t i = fixedZones_; i < host_.zones.size(); ++i) {
            const std::pair<int32_t, int32_t> at = obstacleSquares_[i - fixedZones_];
            if (std::abs(at.first - cx) > reachX || std::abs(at.second - cy) > reachY) continue;
            if (kept != i) {
                host_.zones[kept] = std::move(host_.zones[i]);
                obstacleSquares_[kept - fixedZones_] = at;
            }
            ++kept;
        }
        host_.zones.resize(kept);
        obstacleSquares_.resize(kept - fixedZones_);
        host_.blocks.resize(host_.zones.size());
        for (size_t i = 0; i < host_.zones.size(); ++i) host_.blocks[i].area = host_.zones[i].area;
        if (cx != obstacleCellX_) {
            const int32_t x = cx > obstacleCellX_ ? cx + reachX : cx - reachX;
            for (int32_t y = cy - reachY; y < cy + reachY; ++y) {
                if (clearOf(x, y)) lay(x, y);
            }
        }
        if (cy != obstacleCellY_) {
            const int32_t y = cy > obstacleCellY_ ? cy + reachY : cy - reachY;
            for (int32_t x = cx - reachX; x < cx + reachX; ++x) {
                if (clearOf(x, y)) lay(x, y);
            }
        }
        obstacleCellX_ = cx;
        obstacleCellY_ = cy;
        host_.setWalls(car_);
    }
    // (Game 16: when a zone carries the snowmobile elsewhere, every obstacle laid is moved by the same distance, cut
    // toward zero, and its square by that distance in squares, cut toward zero; the snowmobile's square is then taken
    // anew from its place, so nothing is laid or taken away for the move.)
    void carryObstacles(double dx, double dy) {
        if (!obstaclesBegun_ || obstacleSquare_ <= 0) return;
        const int32_t mx = int32_t(std::trunc(dx)), my = int32_t(std::trunc(dy));
        const int32_t sx = int32_t(std::trunc(dx / obstacleSquare_)), sy = int32_t(std::trunc(dy / obstacleSquare_));
        for (size_t i = fixedZones_; i < host_.zones.size(); ++i) {
            Zone& z = host_.zones[i];
            if (!z.area.empty()) z.area = z.area.moved(mx, my);
            if (!z.place.empty()) z.place = z.place.moved(mx, my);
            host_.blocks[i].area = z.area;
            obstacleSquares_[i - fixedZones_].first += sx;
            obstacleSquares_[i - fixedZones_].second += sy;
        }
        obstacleCellX_ = int32_t(std::trunc(car_.x / obstacleSquare_));
        obstacleCellY_ = int32_t(std::trunc(car_.y / obstacleSquare_));
        host_.setWalls(car_);
    }
    // The pictures of the zones that tile across the view (the start and the finish), of one layer.
    void drawTiledZones(Engine& e, int32_t layer, int32_t z) {
        for (const Zone& zone : host_.zones) {
            if (zone.kind == Zone::kPointerPicture && zone.shown && zone.layer == layer && !zone.frames.empty()) {
                drawPointer(e, zone, z);
                continue;
            }
            if (zone.kind != Zone::kTiledPicture || zone.layer != layer || zone.frames.empty()) continue;
            std::shared_ptr<const Surface> picture = e.resources().has(zone.picture) ? e.resources().image(zone.picture) : nullptr;
            if (!picture) continue;
            const Rect& source = zone.frames[0];
            const int32_t w = std::max(zone.place.width(), 1);
            int32_t x = (zone.place.left - viewX_) % w;
            if (x > 0) x -= w;
            for (; x < viewW_; x += w) e.draw({z, picture, source, x, zone.place.top - viewY_});
        }
    }
    // Game 16's pointer zone's picture, as in the original: its frame at the zone's place, which does not move with
    // the view, turned about the middle of the viewport so that the frame's rightward way points along the line from
    // the snowmobile to the middle of the zone's area (that middle cut toward zero), sampled at the nearest pixel.
    // In game 16: the picture turned by minus the angle, about the viewport's middle, in
    // the viewport's own figures
    void drawPointer(Engine& e, const Zone& zone, int32_t z) {
        std::shared_ptr<const Surface> picture = e.resources().has(zone.picture) ? e.resources().image(zone.picture) : nullptr;
        if (!picture) return;
        const Rect& source = zone.frames[size_t(std::clamp<int32_t>(zone.frameNow, 0, int32_t(zone.frames.size()) - 1))];
        const int32_t fw = source.width(), fh = source.height();
        if (fw <= 0 || fh <= 0) return;
        const double tx = std::trunc(zone.area.left + zone.area.width() * 0.5), ty = std::trunc(zone.area.top + zone.area.height() * 0.5);
        const double a = std::atan2(-(ty - car_.y), tx - car_.x);
        const double c = std::cos(a), s = std::sin(a);
        const double cx = std::trunc(viewW_ * 0.5), cy = std::trunc(viewH_ * 0.5);
        // The frame's corners, from the middle, turned: x' = x cos + y sin, y' = y cos - x sin (y downward).
        const double x0 = zone.place.left - cx, y0 = zone.place.top - cy;
        double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
        for (const auto& [px, py] : {std::pair{x0, y0}, std::pair{x0 + fw, y0}, std::pair{x0, y0 + fh}, std::pair{x0 + fw, y0 + fh}}) {
            const double qx = px * c + py * s, qy = py * c - px * s;
            minX = std::min(minX, qx);
            maxX = std::max(maxX, qx);
            minY = std::min(minY, qy);
            maxY = std::max(maxY, qy);
        }
        const int32_t left = int32_t(std::floor(minX + cx)), top = int32_t(std::floor(minY + cy));
        const int32_t w = int32_t(std::ceil(maxX + cx)) - left, h = int32_t(std::ceil(maxY + cy)) - top;
        if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return;
        auto out = std::make_shared<Surface>(w, h, 0u);
        for (int32_t y = 0; y < h; ++y) {
            for (int32_t x = 0; x < w; ++x) {
                const double qx = left + x + 0.5 - cx, qy = top + y + 0.5 - cy;
                const int32_t sx = int32_t(std::floor(qx * c - qy * s - x0)), sy = int32_t(std::floor(qx * s + qy * c - y0));
                if (sx < 0 || sy < 0 || sx >= fw || sy >= fh) continue;
                const int32_t px = source.left + sx, py = source.top + sy;
                if (px < 0 || py < 0 || px >= picture->width || py >= picture->height) continue;
                out->pixels[size_t(y) * size_t(w) + size_t(x)] = picture->pixels[size_t(py) * size_t(picture->width) + size_t(px)];
            }
        }
        e.draw({z, out, out->bounds(), left, top});
    }
    void placeOther(uint32_t now) {
        const std::vector<PathPoint>& path = onPathB_ ? pathB_ : pathA_;
        if (path.empty()) return;
        const uint32_t gone = now - pathStartMs_;
        while (pathAt_ + 1 < path.size() && path[pathAt_ + 1].ms <= gone) ++pathAt_;
        other_.x = path[pathAt_].x;
        other_.y = path[pathAt_].y;
        other_.heading = path[pathAt_].heading;
        pathDone_ = pathAt_ + 1 >= path.size();
    }
    // The chase's own part of a tick. True if it ended the puzzle.
    bool chaseTick(Engine& e, uint32_t now) {
        placeOther(now);
        if (const Zone* leaves = otherHost_.run(e, other_, now)) {
            leave(e);
            ZoneHost::leave(e, *leaves);
            finish();
            return true;
        }
        const double apart = std::hypot(car_.x - other_.x, car_.y - other_.y);
        car_.most = apart < 60 ? std::max(forward_ - (60 - apart) * 5, 0.0) : forward_;
        const auto goTo = [&](uint16_t scene) {
            leave(e);
            SceneChange to;
            to.scene = scene;
            e.changeScene(to);
            finish();
        };
        if (stage_ == 0) {
            if (firstFlag_ != kNoFlag && e.flag(firstFlag_, 0)) {
                stage_ = 1;
            } else {
                // The other car must stay in sight.
                place(e);
                // (Game 12: the picture for the other car's heading now gives the size.)
                const Rect look = otherLooks_.empty() ? Rect{0, 0, 30, 30}
                                  : e.has(Feature::movingThingsPixelWalls) ? lookFor(otherLooks_, other_.heading) : otherLooks_[0];
                const double x = other_.x - viewX_, y = other_.y - viewY_;
                if (x + look.width() / 2.0 < 0 || y + look.height() / 2.0 < 0 || x - look.width() / 2.0 > viewW_ || y - look.height() / 2.0 > viewH_) {
                    if (lostFlag_ != kNoFlag) e.setFlag(lostFlag_, 1);
                    goTo(lostScene_);
                    return true;
                }
            }
        }
        if (stage_ == 1 && secondFlag_ != kNoFlag && e.flag(secondFlag_, 1)) {
            stage_ = 2;
            onPathB_ = true;
            pathAt_ = 0;
            pathStartMs_ = now;
            pathDone_ = false;
        } else if (stage_ == 2 && pathDone_) {
            goTo(wonScene_);
            return true;
        }
        return false;
    }
    Rect lookFor(const std::vector<Rect>& looks, double heading) const {
        if (looks.empty()) return {};
        const double turn = 2 * kPi / double(looks.size());
        double h = std::fmod(heading, 2 * kPi);
        if (h < 0) h += 2 * kPi;
        return looks[size_t(std::lround(h / turn)) % looks.size()];
    }
    void draw(Engine& e, uint32_t now) {
        place(e);
        if (map_) e.draw({kBackgroundLayerZ, map_, {viewX_, viewY_, viewX_ + viewW_, viewY_ + viewH_}, 0, 0});
        if (scrollingCourse_) drawTiledZones(e, 0, kBackgroundLayerZ + 1);
        host_.draw(e, 0, kBackgroundLayerZ + 1, -viewX_, -viewY_, now);
        if (chase_ && otherSheet_) {
            const Rect look = lookFor(otherLooks_, other_.heading);
            e.draw({kBackgroundLayerZ + 2, otherSheet_, look, int32_t(std::lround(other_.x)) - viewX_ - look.width() / 2, int32_t(std::lround(other_.y)) - viewY_ - look.height() / 2});
        }
        if (car_.shown) {
            const Rect look = lookFor(looks_, car_.heading);
            e.draw({kBackgroundLayerZ + 3, sheet_, look, int32_t(std::lround(car_.x)) - viewX_ - look.width() / 2, int32_t(std::lround(car_.y)) - viewY_ - look.height() / 2});
        }
        host_.draw(e, 1, kBackgroundLayerZ + 4, -viewX_, -viewY_, now);
        if (scrollingCourse_) drawTiledZones(e, 1, kBackgroundLayerZ + 5);
    }

    // One of the chase's stages: keep within its distance of the other snowmobile for its time (seconds); its first
    // flag is set once, on first coming within reach, its second while within reach (as in the original).
    struct Reading {
        uint16_t a = 0, b = 0, c = 0;
        int16_t flag = kNoFlag, value = 0;
        int32_t distance() const { return int16_t(a); }
        uint32_t seconds() const { return uint32_t(b) | (uint32_t(c) << 16); }
        bool near = false;
        uint32_t sinceMs = 0;
    };
    // Game 16's chase, a tick of it: the other snowmobile goes along its path, faster when the
    // player is ahead or close behind and slower when far behind it; the stages are passed in turn, and the last ends
    // the chase with its flag and scene (as in the original). True if it ended the puzzle.
    bool pacedChaseTick(Engine& e, uint32_t now) {
        if (pathA_.empty()) return false;
        const double apart = std::hypot(car_.x - other_.x, car_.y - other_.y);
        const double ahead = other_.x - car_.x;
        const int32_t nextReach = stage_ + 1 < int(readings_.size()) ? readings_[size_t(stage_ + 1)].distance() : 60;
        double rate = 1;
        if (ahead <= 0) rate = 5.0;
        else if (ahead < 60) rate = 1 + (60 - ahead) / 60;
        else if (nextReach > apart) rate = 1.2;
        else if (ahead >= viewW_) rate = 0.2;
        else if (ahead >= viewW_ / 2.0) rate = 0.6;
        pathMs_ += uint32_t(std::lround(double(kTickMs) * rate));
        // (The path goes round again when it ends, each lap shifted on by its last point less its first, as in the
        // original.)
        const PathPoint &first = pathA_.front(), &last = pathA_.back();
        const uint32_t lapMs = last.ms > first.ms ? last.ms - first.ms : 0;
        uint32_t t = pathMs_;
        int32_t lap = 0;
        if (lapMs > 0 && t > first.ms) {
            lap = int32_t((t - first.ms) / lapMs);
            t = first.ms + (t - first.ms) % lapMs;
        }
        pathAt_ = size_t(std::upper_bound(pathA_.begin(), pathA_.end(), t, [](uint32_t ms, const PathPoint& p) { return ms < p.ms; }) - pathA_.begin());
        pathAt_ = pathAt_ > 0 ? pathAt_ - 1 : 0;
        other_.x = pathA_[pathAt_].x + double(lap) * (last.x - first.x);
        other_.y = pathA_[pathAt_].y + double(lap) * (last.y - first.y);
        other_.heading = pathA_[pathAt_].heading;
        if (const Zone* leaves = otherHost_.run(e, other_, now)) {
            leave(e);
            ZoneHost::leave(e, *leaves);
            finish();
            return true;
        }
        if (stage_ >= int(readings_.size())) return false;
        Reading& r = readings_[size_t(stage_)];
        bool passed = false;
        if (r.distance() > apart) {
            if (!r.near) {
                if (r.flag != kNoFlag) e.setFlag(r.flag, 1);
                r.flag = kNoFlag;
                if (r.value != kNoFlag) e.setFlag(r.value, 1);
                r.near = true;
                r.sinceMs = now;
            }
            passed = now - r.sinceMs >= r.seconds() * 1000;
        } else if (r.near) {
            if (r.value != kNoFlag) e.setFlag(r.value, 0);
            r.near = false;
        }
        if (!passed || ++stage_ < int(readings_.size())) return false;
        leave(e);
        if (lostFlag_ != kNoFlag) e.setFlag(lostFlag_, 1);
        SceneChange to;
        to.scene = lostScene_;
        e.changeScene(to);
        finish();
        return true;
    }
    struct ObstacleKind {
        double weight = 0;
        std::vector<Zone> zones;
    };
    bool scrollingCourse_ = false;
    std::vector<Reading> readings_, readingsKept_;
    uint32_t pathMs_ = 0;
    int32_t obstacleSquare_ = 0, obstacleChance_ = 0;
    std::vector<ObstacleKind> obstacleKinds_;
    std::vector<std::pair<int32_t, int32_t>> obstacleSquares_;  // each laid obstacle zone's
                                                                // square, after the fixed zones
    bool obstaclesBegun_ = false;
    int32_t obstacleCellX_ = 0, obstacleCellY_ = 0;  // the snowmobile's square as last seen
    std::vector<Rect> clearAreas_;
    size_t fixedZones_ = size_t(-1);

    bool chase_;
    std::string mapImage_, planImage_, carImage_, otherImage_;
    int32_t startX_ = 0, startY_ = 0, startHeading_ = 0, forward_ = 0, reverse_ = 0, perFuel_ = 0;
    int16_t fuel_ = 0, firstFlag_ = kNoFlag, lostFlag_ = kNoFlag, secondFlag_ = kNoFlag;
    uint16_t burstScene_ = kNoScene, lostScene_ = kNoScene, wonScene_ = kNoScene;
    bool keeps_ = false;
    SoundBlock burstSound_, hornSound_, engineSound_;
    std::vector<Rect> looks_, otherLooks_;
    ZoneHost host_, otherHost_;
    std::vector<PathPoint> pathA_, pathB_;
    PictureWall walls_;
    std::shared_ptr<const Surface> map_, sheet_, otherSheet_;
    MovingThing car_, other_;
    double steer_ = 0, fuelNow_ = 0, followX_ = 0, followY_ = 0;
    int32_t viewW_ = 0, viewH_ = 0, viewX_ = 0, viewY_ = 0, lastPointerX_ = -1, lastPointerY_ = -1;
    uint32_t lastMs_ = 0, carry_ = 0, startMs_ = 0, pathStartMs_ = 0, spaceUntilMs_ = 0, enterUntilMs_ = 0;
    uint32_t pressedMs_ = 0;
    bool pressedOnCar_ = false;
    std::array<uint32_t, 4> arrowUntilMs_{}, arrowAtMs_{};
    size_t pathAt_ = 0;
    int stage_ = 0;
    bool onPathB_ = false, pathDone_ = false, answering_ = true, bursting_ = false, leftHeld_ = false, byPointer_ = true;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/courses.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool wayTo(double gx, double gy, const Rect& goal, int32_t& x, int32_t& y) const;
    bool flagNow_(const Flag& f) const;
    mutable int avoidOther_ = 0;  // (for the test's "to:": the scene being driven to; other places that lead
                                  // off the map are gone round)
    mutable size_t pothole_ = size_t(-1);  // (for the test's "pothole": the one being driven to)
    mutable bool nearWhenSlow_ = false;
    mutable size_t potholeBefore_ = size_t(-1);
    mutable int32_t blockMargin_ = 0;
    mutable bool relaxNear_ = false;
    mutable bool avoidDamage_ = false;  // (for the chase's "lead" on game 16's course: what
                                        // harms the car is gone round)
#endif
};

}  // namespace

void detail::addCoursePuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"mirror-light", made<MirrorLightPuzzle>},
        {"mini-golf", made<MiniGolfPuzzle>},
        {"sewing", made<SewingPuzzle>},
        {"driving", made<DrivingPuzzle, false>},
        {"driving:chase", made<DrivingPuzzle, true>},
        {"driving/interface-panels", made<DrivingPuzzle, false, true>},
        {"driving:chase/interface-panels", made<DrivingPuzzle, true, true>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/courses.inc"
#endif
