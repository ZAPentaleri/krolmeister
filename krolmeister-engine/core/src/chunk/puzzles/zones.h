// Part of the Krolmeister Project (2019-2026).

// What several puzzles of the version after game 11 are built on: a thing that moves
// (a ball, a car, a beam of light), walls it meets, and areas ("zones") that do something while the
// thing is in them. Shared by the source files that implement those puzzles; not for use outside them.
//
// This emulates the original's behavior: time is counted in ticks of 20 ms;
// a speed is in pixels a second; a heading is an angle counter-clockwise from east with y upward (x
// gains its cosine, y loses its sine); movement is tried a pixel or less at a time; at a wall the thing
// stops, bounces (put back two units along the way the wall faces, its heading mirrored about that
// way, its speed kept) or slides (the sideways and the up-and-down parts of the step tried apart).
#pragma once

#include "../records/records_internal.h"

#include <cmath>
#include <cstring>

namespace krol::game::detail {

constexpr double kPi = 3.14159265358979323846;
constexpr uint32_t kTickMs = 20;

inline double readDouble(In& in) {
    uint64_t bits = in.u32();
    bits |= uint64_t(in.u32()) << 32;
    double v = 0;
    std::memcpy(&v, &bits, 8);
    return v;
}

// A sound given as a list of names, one of which is played each time, picked by chance. A name that
// means "no sound" is a fair pick: it is how the records make a sound come only some of the time.
struct SoundBlock {
    std::vector<std::string> names;
    int16_t channel = 0, volume = 100;
    int32_t loops = 1;

    void read(In& in) {
        const int16_t count = in.s16();
        if (count <= 0) return;
        names.resize(size_t(count));
        for (std::string& name : names) name = in.name();
        channel = in.s16();
        loops = in.s32();
        volume = in.s16();
    }
    void play(Engine& e) const {
        if (names.empty()) return;
        const std::string& name = names[krol::UniformInt<size_t>(0, names.size() - 1)(e.random())];
        if (!silentName(name)) e.playSound(name, channel, uint32_t(std::max<int32_t>(loops, 0)), uint32_t(std::max<int16_t>(volume, 0)));
    }
    bool playing(Engine& e) const { return !names.empty() && e.soundPlaying(channel); }
};

struct MovingThing;

// Something a moving thing cannot pass. `area` is the thing's own outline where it would be.
struct Wall {
    enum Hit { kStop = 0, kBounce = 2, kSlide = 3 };
    // Game 12's answers that are not a way: no wall faces the thing there (a lone pixel, a place off the picture,
    // a rectangle the thing does not touch), or the wall cannot say (an odd pattern, the inside of a wall).
    static constexpr double kNoFacing = -1, kNoWay = -2;
    virtual ~Wall() = default;
    virtual bool blocks(double left, double top, double right, double bottom) const = 0;
    // Which way the wall faces where the thing met it (an angle, as a heading is).
    virtual double facing(const MovingThing& thing) const = 0;
    // Game 12's forms: the thing taken as its rectangle in whole pixels.
    virtual bool blocksPixels(const Rect& r) const { return blocks(r.left, r.top, r.right, r.bottom); }
    virtual double facingPixels(const Rect&, const MovingThing& thing) const { return facing(thing); }
    virtual int hit() const { return kStop; }
};

struct MovingThing {
    double x = 0, y = 0;
    bool shown = true;
    double speed = 0;      // pixels a second
    double slowing = 0;    // taken off the speed each tick
    double pushX = 0, pushY = 0;  // steady acceleration (slopes add to it)
    double heading = 0;    // radians, 0 to 2π
    bool hit = false;      // set by a step that met a wall
    int32_t damage = 0;
    bool hasMost = false, hasLeast = false;
    double most = 0, least = 0;
    int mode = Wall::kStop;  // what happens at a wall; if "stop", the wall itself says
    double width = 2, height = 2;
    std::vector<const Wall*> walls;
    // Game 12's rules at a wall (the mini golf ball, the car, the needle): see move.
    bool solidPixels = false;

    // The thing's rectangle where it would stand, as game 12 takes it: its left the place less half its
    // width (the half in whole pixels), cut toward zero, its right that plus its width; the same up and down.
    Rect pixelRect(double px, double py) const {
        const int32_t w = int32_t(width), h = int32_t(height);
        const int32_t left = int32_t(std::trunc(px - double(w / 2))), top = int32_t(std::trunc(py - double(h / 2)));
        return {left, top, left + w, top + h};
    }

    void setHeading(double h) {
        heading = std::fmod(h, 2 * kPi);
        if (heading < 0) heading += 2 * kPi;
    }
    void setSpeed(double s) {
        if (hasMost && s > most) s = most;
        if (hasLeast && s < least) s = least;
        speed = std::fabs(s) < 0.01 ? 0 : s;
    }
    // (A wall the thing stands in already does not hold it, unless holdsInside: game 16's snowmobile
    // has each step's place tested against every boundary it carries (its obstacles' among them) whatever
    // the place it leaves, so one it stands in holds it while the step would still touch it.)
    bool holdsInside = false;
    const Wall* wallAt(double px, double py) const {
        if (solidPixels) {
            const Rect there = pixelRect(px, py), here = pixelRect(x, y);
            for (const Wall* wall : walls) {
                if (wall->blocksPixels(there) && !wall->blocksPixels(here)) return wall;
            }
            return nullptr;
        }
        for (const Wall* wall : walls) {
            if (wall->blocks(px - width / 2, py - height / 2, px + width / 2, py + height / 2) &&
                (holdsInside || !wall->blocks(x - width / 2, y - height / 2, x + width / 2, y + height / 2))) {
                return wall;
            }
        }
        return nullptr;
    }

    // One step of time, t ticks long.
    void tick(double t) {
        // The steady push changes speed and heading together. (A slow thing already going the push's way, and
        // not pushed harder than it is slowed, is left alone: that is what lets a ball rest on a slope.)
        const double push = std::hypot(pushX, pushY);
        if (push > 0) {
            const bool rests = speed <= 30 && push <= slowing && std::fabs(std::remainder(heading - std::atan2(pushY, pushX), 2 * kPi)) < 0.01;
            if (!rests) {
                const double vx = speed * std::cos(heading) + pushX * t, vy = speed * std::sin(heading) + pushY * t;
                setSpeed(std::hypot(vx, vy));
                if (speed != 0) setHeading(std::atan2(vy, vx));
            }
        }
        if (std::fabs(speed) > 0.00001) {
            const double less = slowing * t;
            speed = speed > 0 ? std::max(speed - less, 0.0) : std::min(speed + less, 0.0);
        }
        move(t);
    }

private:
    void move(double t) {
        const double dx = speed * std::cos(heading) * t / 50, dy = -speed * std::sin(heading) * t / 50;
        if (std::fabs(dx) > 1 || std::fabs(dy) > 1) {
            move(t / 2);
            if (speed != 0) move(t / 2);
            return;
        }
        if (dx == 0 && dy == 0) return;
        const Wall* wall = wallAt(x + dx, y + dy);
        if (!wall) {
            x += dx;
            y += dy;
            return;
        }
        const int how = mode != Wall::kStop ? mode : wall->hit();
        if (solidPixels && how == Wall::kBounce) {
            // Game 12: the thing is put at its new place first; each wall in turn is asked
            // which way it faces there, the first that can answer taken. With none, the thing stays where it now is,
            // in the wall, its heading kept and no hit marked. A wall that cannot say gives the thing's own
            // heading: it is turned back and put two units on from where it was, along the way it went.
            const double fromX = x, fromY = y;
            x += dx;
            y += dy;
            const Rect at = pixelRect(x, y);
            double way = Wall::kNoFacing;
            for (const Wall* one : walls) {
                way = one->facingPixels(at, *this);
                if (way != Wall::kNoFacing) break;
            }
            if (way == Wall::kNoFacing) return;
            if (way < 0) way = heading;
            hit = true;
            x = fromX + 2 * std::cos(way);
            y = fromY - 2 * std::sin(way);
            setHeading(2 * way - heading + kPi);
            return;
        }
        hit = true;
        if (how == Wall::kBounce) {
            const double way = wall->facing(*this);
            x += 2 * std::cos(way);
            y -= 2 * std::sin(way);
            setHeading(2 * way - heading + kPi);
        } else if (how == Wall::kSlide) {
            const bool xClear = dx != 0 && !wallAt(x + dx, y), yClear = dy != 0 && !wallAt(x, y + dy);
            if (xClear) x += dx;
            else if (yClear) y += dy;
            else speed = 0;
        } else {
            speed = 0;
        }
    }
};

// A plain rectangle as a wall.
struct RectWall : Wall {
    Rect area;
    int kind = kStop;
    bool blocks(double left, double top, double right, double bottom) const override {
        return left < area.right && right > area.left && top < area.bottom && bottom > area.top;
    }
    double facing(const MovingThing& thing) const override {
        // The side the thing is nearest to, from outside.
        const double l = std::fabs(thing.x - area.left), r = std::fabs(thing.x - area.right);
        const double t = std::fabs(thing.y - area.top), b = std::fabs(thing.y - area.bottom);
        const double least = std::min(std::min(l, r), std::min(t, b));
        return least == l ? kPi : least == r ? 0 : least == t ? kPi / 2 : 3 * kPi / 2;
    }
    // Game 12 (a blocking zone's wall; the rectangle already one past its right and bottom
    // edges, as the record's rectangles are read): blocked where the thing's rectangle meets it; it faces by the edge
    // the thing's rectangle lies across, asked in the order right (east), left (west), bottom (south), top (north),
    // and not at all where the thing is clear of it. (Games 12 and 13 alike: the last
    // question is whether the thing's rectangle reaches the wall's top with its own top below it, so a thing coming
    // down across the top is not stopped there; one already within is put back up.) Game 13's pachinko gives its
    // walls the zone's rectangle as written.
    bool blocksPixels(const Rect& r) const override {
        return r.left < area.right && r.right > area.left && r.top < area.bottom && r.bottom > area.top;
    }
    double facingPixels(const Rect& r, const MovingThing&) const override {
        if (!blocksPixels(r)) return kNoFacing;
        if (r.left <= area.right && r.right > area.right) return 0;
        if (r.right >= area.left && r.left < area.left) return kPi;
        if (r.top <= area.bottom && r.bottom > area.bottom) return 3 * kPi / 2;
        if (r.bottom >= area.top && r.top > area.top) return kPi / 2;
        return kNoFacing;
    }
    int hit() const override { return kind; }
};

// A straight line as a wall, within a rectangle: a mirror. The line runs through the rectangle's middle at
// a right angle to the way the wall faces. Game 12: the middle is taken on the mirror's
// own rectangle (right and bottom on its last pixel) and cut toward zero; the test is against the rectangle one
// past its right and bottom (as the record's rectangles are read); an empty rectangle makes the line unbounded.
struct LineWall : Wall {
    Rect area;
    double way = 0;  // radians
    bool blocks(double left, double top, double right, double bottom) const override {
        const bool unbounded = area.empty();
        if (!unbounded && !(left < area.right && right > area.left && top < area.bottom && bottom > area.top)) return false;
        const int32_t lastX = unbounded ? area.right : area.right - 1, lastY = unbounded ? area.bottom : area.bottom - 1;
        const double cx = std::trunc(area.left + (lastX - area.left) * 0.5), cy = std::trunc(area.top + (lastY - area.top) * 0.5);
        const double nx = std::cos(way), ny = -std::sin(way);
        bool before = false, behind = false;
        for (const auto& [px, py] : {std::pair{left, top}, std::pair{right, top}, std::pair{left, bottom}, std::pair{right, bottom}}) {
            const double side = (px - cx) * nx + (py - cy) * ny;
            before = before || side >= 0;
            behind = behind || side <= 0;
        }
        return before && behind;
    }
    mutable uint32_t bounces = 0;  // how many times something has bounced off it
    double facing(const MovingThing&) const override {
        ++bounces;
        return way;
    }
    int hit() const override { return kBounce; }
};

// A picture as walls: a plan in which a pixel that is black is wall and any other is open. Which way a
// wall faces at a pixel is worked out from which of the pixel's eight neighbors are wall too, by the
// original's own table (kept as it is, with its one odd entry and the one slip in its corners).
struct PictureWall : Wall {
    int32_t width = 0, height = 0;
    std::vector<uint8_t> solid;
    int kind = kStop;
    bool clearIsWall = false;  // a fully transparent pixel is wall as well as a black one
    mutable int32_t hitX = 0, hitY = 0;

    void load(const Surface& plan) {
        width = plan.width;
        height = plan.height;
        solid.resize(size_t(width) * size_t(height));
        // (Black as a picture of 16-bit color has it: no red or blue under 8, no green under 4.)
        for (size_t i = 0; i < solid.size(); ++i) {
            solid[i] = (clearIsWall && (plan.pixels[i] >> 24) == 0) || (plan.pixels[i] & 0x00F8FCF8u) == 0 ? 1 : 0;
        }
    }
    bool wall(int32_t x, int32_t y) const { return x < 0 || y < 0 || x >= width || y >= height || solid[size_t(y) * size_t(width) + size_t(x)] != 0; }
    bool blocks(double left, double top, double right, double bottom) const override {
        for (int32_t y = int32_t(std::floor(top)); y < int32_t(std::ceil(bottom)); ++y) {
            for (int32_t x = int32_t(std::floor(left)); x < int32_t(std::ceil(right)); ++x) {
                if (!wall(x, y)) continue;
                hitX = x;
                hitY = y;
                return true;
            }
        }
        return false;
    }
    // Game 12: a rectangle that reaches the picture's edges, or past them, is clear even
    // where part of it lies on the picture; otherwise it is blocked by any wall pixel under it.
    bool onPicture(const Rect& r) const { return r.left >= 0 && r.top >= 0 && r.right < width && r.bottom < height; }
    bool solidAt(int32_t x, int32_t y) const { return x >= 0 && y >= 0 && x < width && y < height && solid[size_t(y) * size_t(width) + size_t(x)] != 0; }
    bool blocksPixels(const Rect& r) const override {
        if (!onPicture(r)) return false;
        for (int32_t y = r.top; y < r.bottom; ++y) {
            for (int32_t x = r.left; x < r.right; ++x) {
                if (solidAt(x, y)) return true;
            }
        }
        return false;
    }
    // The pixel the way is taken from: the rectangle's corners first, top left, top right, bottom left, bottom
    // right (the right and bottom ones a pixel past it), then its rows from the top, each from the left.
    double facingPixels(const Rect& r, const MovingThing& thing) const override {
        if (!onPicture(r)) return kNoFacing;
        const std::pair<int32_t, int32_t> corners[4] = {{r.left, r.top}, {r.right, r.top}, {r.left, r.bottom}, {r.right, r.bottom}};
        for (const auto& [x, y] : corners) {
            if (solidAt(x, y)) return facingAt(x, y, thing, true);
        }
        for (int32_t y = r.top; y < r.bottom; ++y) {
            for (int32_t x = r.left; x < r.right; ++x) {
                if (solidAt(x, y)) return facingAt(x, y, thing, true);
            }
        }
        return kNoFacing;
    }
    double facing(const MovingThing& thing) const override { return facingAt(hitX, hitY, thing, false); }
    // (solidPixels: neighbors off the picture are open; a lone pixel faces nowhere; a pattern the table does not hold,
    // and the inside of a wall, cannot say.)
    double facingAt(int32_t x, int32_t y, const MovingThing& thing, bool solidPixels) const {
        int pattern = 0;
        const auto at = [&](int32_t px, int32_t py) { return solidPixels ? solidAt(px, py) : wall(px, py); };
        if (at(x - 1, y - 1)) pattern |= 0x01;
        if (at(x, y - 1)) pattern |= 0x02;
        if (at(x + 1, y - 1)) pattern |= 0x04;
        if (at(x - 1, y)) pattern |= 0x08;
        if (at(x + 1, y)) pattern |= 0x10;
        if (at(x - 1, y + 1)) pattern |= 0x20;
        if (at(x, y + 1)) pattern |= 0x40;
        if (at(x + 1, y + 1)) pattern |= 0x80;
        if (solidPixels && pattern == 0) return kNoFacing;
        // In eighths of a half turn; by pattern of neighbors.
        static const struct { uint8_t pattern, eighths; } known[] = {
            {0x03, 13}, {0x06, 11}, {0x07, 12}, {0x0f, 13}, {0x14, 9}, {0x17, 11}, {0x1f, 12}, {0x28, 1}, {0x29, 0}, {0x2b, 15},
            {0x2e, 14}, {0x2f, 14}, {0x3f, 13}, {0x5f, 12}, {0x60, 3}, {0x69, 1}, {0x6b, 0}, {0x6f, 15}, {0x7b, 0}, {0x7f, 14},
            {0x90, 7}, {0x94, 8}, {0x96, 9}, {0x97, 10}, {0x9f, 11}, {0xbf, 12}, {0xc0, 5}, {0xd4, 7}, {0xd6, 8}, {0xd7, 9},
            {0xde, 8}, {0xdf, 10}, {0xe0, 4}, {0xe8, 3}, {0xe9, 2}, {0xeb, 1}, {0xef, 0}, {0xf0, 5}, {0xf4, 6}, {0xf6, 7},
            {0xf7, 8}, {0xf8, 4}, {0xf9, 3}, {0xfa, 4}, {0xfb, 2}, {0xfc, 5}, {0xfd, 4}, {0xfe, 6}};
        for (const auto& one : known) {
            if (one.pattern == pattern) return one.eighths * kPi / 8;
        }
        if (pattern == 0x09) return 0.102808;
        // A sharp corner: by the quarter the thing is heading into. 0: up to a quarter turn; 1: to a half; 2: to
        // three quarters; 3: to the full turn.
        const double h = thing.heading;
        const int quarter = h > 0 && h <= kPi / 2 ? 0 : h > kPi / 2 && h <= kPi ? 1 : h > kPi && h <= 3 * kPi / 2 ? 2 : 3;
        static const double corner45[4] = {kPi / 4, 0, kPi / 4, 3 * kPi / 2};
        static const double corner135[4] = {kPi, 3 * kPi / 4, kPi / 2, 3 * kPi / 4};
        static const double corner225[4] = {5 * kPi / 4, 3 * kPi / 2, 5 * kPi / 4, kPi};
        static const double corner315[4] = {3 * kPi / 2, 7 * kPi / 4, 0, 7 * kPi / 4};
        if (pattern == 0x68) return corner45[quarter];
        if (pattern == 0xD0) return corner135[quarter];
        if (pattern == 0x16) return corner225[quarter];
        if (pattern == 0x0B) return corner315[quarter];
        if (solidPixels) return kNoWay;
        // A pattern the original calls invalid, a lone pixel, or the inside of a wall: the engine's own choice
        // for the later versions is to send the thing back the way it came.
        return thing.heading + kPi;
    }
    int hit() const override { return kind; }
};

// An area that does something while the moving thing is in it, at a speed within its limits, and while
// its flag (if it names one) has the value it asks for.
struct Zone {
    enum Kind : int32_t {
        kLeave = 0x00, kHide = 0x01, kCarry = 0x02, kSlow = 0x03, kSlope = 0x04, kSound = 0x05, kSetFlag = 0x0B,
        kLeaveWithFlag = 0x0C, kPicture = 0x0D, kStopChannel = 0x0E, kChannelVolume = 0x0F, kRemark = 0x10,
        kLeaveOnSpace = 0x11, kLeaveOnEnter = 0x12, kLeaveOnButton = 0x13, kBlock = 0x14, kLeaveAfterRest = 0x15,
        kPictureTimed = 0x16, kDamage = 0x17,
        // Game 16's own (its numbers 22 to 25; its 21 is the damage above): kept apart here.
        kIndex = 0x116, kTiledPicture = 0x117, kPointerPicture = 0x118, kNoObstacles = 0x119,
        // Game 17's (its number 26): the pointer's shape while the point is in it.
        kPointer = 0x11A
    };
    int32_t kind = 0;
    Rect area;
    std::string shape;  // a picture that is the zone's true outline, if named
    double least = 0, most = 0;
    Flag when;
    SoundBlock sound;
    // What each kind adds.
    uint16_t scene = kNoScene;
    uint8_t effect = 0xFF;
    uint16_t effectMs = 0, effectHoldMs = 0;
    Rect effectArea;
    Flag sets;
    Rect outArea;
    int32_t delayMs = 0, restMs = 0, leastDamage = 0, mostDamage = 0, number = 0;
    int16_t outAngle = 0, outSpeed = 0, channel = 0, volume = 0;
    double amount = 0;
    std::string picture;
    std::vector<Rect> frames;
    Rect place;
    uint8_t drawMode = 0;
    int32_t layer = 0;
    int32_t loops = 0;  // (withDwell) how many rounds of its frames a picture shows; 0 for no end
    // As it stands.
    bool on = false, inside = false;
    uint32_t insideSinceMs = 0;
    // (withDwell, the pointer zone) whether its picture is shown, its frame, when that round of frames began, rounds
    // shown.
    bool shown = false;
    int32_t frameNow = 0, roundsDone = 0;
    uint32_t roundSinceMs = 0;

    bool leaves() const {
        return kind == kLeave || kind == kLeaveWithFlag || kind == kLeaveOnSpace || kind == kLeaveOnEnter || kind == kLeaveOnButton ||
               kind == kLeaveAfterRest;
    }

    // withDwell: game 16's, as in the original: a number of four bytes before the sound (the zone's dwell in ms), a
    // leaving with only its scene and a byte (taken as the effect, none in its records), pictures without the
    // drawing mode, and its own kinds from 21 on (21 the damage; 22 an index, 23 a picture tiled across the view, 24
    // a picture turned to point from the moving thing toward its area's middle, 25 an area kept clear of the puzzle's
    // random obstacles).
    // False, with nothing taken, for a zone of no kind in games 16 and 17 (see below); true otherwise.
    bool read(In& in, bool withDwell = false) {
        kind = in.s32();
        // (Games 16 and 17: the zone maker goes by the kind's low byte, taken with its
        // sign; one of no kind (6 to 10, below 0, or above 25 in 16 and 26 in 17) gives the zone loader's warning
        // with that number, always, takes nothing (the kind's four bytes are left to be read again) and makes no
        // zone. What follows is the list reader's: see readZones.)
        if (const WarningsForm game = in.warningsGame(); game == WarningsForm::journalModuleForBoth || game == WarningsForm::moduleForEachList) {
            const int32_t low = int8_t(uint8_t(kind & 0xFF));
            if (low < 0 || low > (game == WarningsForm::journalModuleForBoth ? 25 : 26) || (low >= 6 && low <= 10)) {
                in.warn("zone_kind", "zone_module", {low});
                in.seek(in.pos() - 4);
                return false;
            }
            kind = low;
        }
        if (withDwell) {
            if (kind == 0x15) kind = kDamage;
            else if (kind >= 0x16 && kind <= 0x1A) kind += 0x100;
        }
        // (Game 17: the zone's area is read as written and tested as a rectangle whose right
        // and bottom lie just outside it.)
        if (in.warningsGame() == WarningsForm::moduleForEachList) {
            area.left = in.s32();
            area.top = in.s32();
            area.right = in.s32();
            area.bottom = in.s32();
        } else {
            area = in.rect();
        }
        shape = in.name();
        least = readDouble(in);
        most = readDouble(in);
        when.label = in.s16();
        when.value = in.u8();
        if (withDwell) number = in.s32();
        sound.read(in);
        // (Games 16 and 17: with DebugOutput on, a zone that names an outline picture and
        // has an empty area gives the zone loader's warning, with the picture's name (see ReadWarning).)
        if (!shape.empty() && area.empty() && in.warningsDebug()) in.warn("zone_empty_area", "zone_module", {}, {shape});
        const auto readEffect = [&]() {
            scene = in.u16();
            effect = in.u8();
            if (withDwell || effect == 0xFF) {
                if (withDwell) effect = 0xFF;
                return;
            }
            effectMs = in.u16();
            effectHoldMs = in.u16();
            effectArea = in.rect();
        };
        const auto readPicture = [&]() {
            picture = in.name();
            frames.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : frames) r = in.rect();
            place = in.rect();
            if (withDwell) {
                loops = in.s32();
                layer = in.s32();
                return;
            }
            in.skip(4);  // (game 12: kept by the zone and never used)
            drawMode = in.u8();
            layer = in.s32();
        };
        switch (kind) {
            case kLeave: case kLeaveOnSpace: case kLeaveOnEnter: case kLeaveOnButton:
                readEffect();
                break;
            case kCarry:
                outArea = in.rect();
                delayMs = in.s32();
                outAngle = in.s16();
                outSpeed = in.s16();
                break;
            case kSlow:
                amount = readDouble(in);
                break;
            case kSlope:
                amount = readDouble(in);
                outAngle = in.s16();
                break;
            case kSetFlag:
                sets.label = in.s16();
                sets.value = in.u8();
                break;
            case kLeaveWithFlag:
                readEffect();
                sets.label = in.s16();
                sets.value = in.u8();
                break;
            case kPicture:
                readPicture();
                break;
            case kStopChannel:
                channel = in.s16();
                break;
            case kChannelVolume:
                channel = in.s16();
                volume = in.s16();
                break;
            case kLeaveAfterRest:
                readEffect();
                restMs = in.s32();
                break;
            case kPictureTimed:
                readPicture();
                number = in.s32();
                break;
            case kDamage:
                leastDamage = in.s32();
                mostDamage = in.s32();
                // (Games 16 and 17: with DebugOutput on, the two given the wrong way round are warned of;
                // then swapped.)
                if (withDwell && leastDamage > mostDamage && in.warningsGame() != WarningsForm::none && in.warningsDebug()) {
                    in.warn("damage_reversed", "damage_module");
                }
                if (withDwell && leastDamage > mostDamage) std::swap(leastDamage, mostDamage);
                break;
            case kIndex:
                in.skip(4);  // (two bytes and a number of two: not used)
                break;
            case kTiledPicture:
            case kPointerPicture:
                readPicture();
                break;
            case kNoObstacles:
                break;
            case kPointer:
                channel = int16_t(in.u16());  // (the shape)
                in.u8();  // (lit)
                break;
            case kHide: case kSound: case kRemark: case kBlock:
                break;
            default:
                throw Error("a zone of a kind the engine does not know (" + std::to_string(kind) + ")");
        }
        if (in.warningsGame() != WarningsForm::none) makerChecks(in);
        return true;
    }

    // (Games 16 and 17, the same in both) The zone makers' other checks, each a warning of
    // the error routine (see ReadWarning): with DebugOutput on, a picture zone (plain, tiled or turned toward its area)
    // whose first frame and place differ in size (its outline's name and the two in the game's form of a
    // rectangle), and a blocking zone that names an outline picture (its area so, and the name); and always, a turned
    // picture with an empty area.
    void makerChecks(In& in) const {
        const bool isPicture = kind == kPicture || kind == kTiledPicture || kind == kPointerPicture;
        if (in.warningsDebug() && isPicture && !frames.empty() &&
            (frames[0].width() != place.width() || frames[0].height() != place.height())) {
            in.warn("overlay_size", "overlay_module", {}, {shape, rectText(frames[0]), rectText(place)});
        }
        if (in.warningsDebug() && kind == kBlock && !shape.empty()) {
            in.warn("block_outline", "block_module", {}, {rectText(area), shape});
        }
        if (kind == kPointerPicture && area.empty()) in.warn("pointer_area", "pointer_module");
    }
    // A rectangle in the game's form, kept as its numbers (left, top, right, bottom, width, height, the right and
    // bottom as stored: see In::rect) for the engine to fill (see Engine::firstRunRefused).
    static std::string rectText(const Rect& r) {
        const int32_t right = r.empty() ? r.right : r.right - 1, bottom = r.empty() ? r.bottom : r.bottom - 1;
        return "\x01" + std::to_string(r.left) + "," + std::to_string(r.top) + "," + std::to_string(right) + "," +
               std::to_string(bottom) + "," + std::to_string(right - r.left + 1) + "," + std::to_string(bottom - r.top + 1);
    }

    // Whether the zone's flag and the thing's speed let it act at all (a blocked way asks no more than this).
    bool allowed(Engine& e, const MovingThing& thing) const {
        if (when.label != kNoFlag && !e.flag(when.label, when.value)) return false;
        const double speed = std::fabs(thing.speed);
        return speed >= least && speed <= most;
    }
};

// A count and that many zones. (Games 16 and 17: a zone of no kind (see Zone::read) ends
// the list there, and `whole`, if given, is set false; but where `pastUnknown` is set (game 16's random obstacles'
// lists, whose reader measures each zone and keeps its bytes) the list goes on, each later zone read again from the
// same place.)
inline std::vector<Zone> readZones(In& in, bool withDwell = false, bool* whole = nullptr, bool pastUnknown = false) {
    const int16_t count = in.s16();
    std::vector<Zone> zones;
    if (whole) *whole = true;
    for (int16_t i = 0; i < count; ++i) {
        Zone zone;
        if (zone.read(in, withDwell)) {
            zones.push_back(std::move(zone));
        } else if (!pastUnknown) {
            if (whole) *whole = false;
            break;
        }
    }
    return zones;
}

}  // namespace krol::game::detail
