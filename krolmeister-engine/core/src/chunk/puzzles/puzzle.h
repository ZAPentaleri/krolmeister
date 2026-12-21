// Part of the Krolmeister Project (2019-2026).

// What the puzzle records share: their ways out, and the common steps of solving, leaving and finding what a point
// is over.
#pragma once

#include "../records/records_internal.h"

#include <algorithm>
#include <cmath>

namespace krol::game::detail {

// A puzzle's ways out as its record lists them (see readExitZones). The first is the puzzle's way out: the area the
// pointer shows it over, with that way's pointer shape, and the outcome leaving by it brings about.
struct ExitZones : std::vector<ExitZone> {
    void read(In& in) { std::vector<ExitZone>::operator=(readExitZones(in)); }
    // The first way's area; empty when there is none.
    Rect area() const { return empty() ? Rect{} : front().area; }
    // The first way's pointer shape; the back arrow when there is none.
    int32_t shape() const { return empty() ? 9 : front().shape; }
    // The first way (of them all) whose area holds a point; nullptr when none does.
    const ExitZone* at(int32_t x, int32_t y) const {
        for (const ExitZone& z : *this) {
            if (z.area.contains(x, y)) return &z;
        }
        return nullptr;
    }
    // Whether a point is in the first way's area.
    bool contains(int32_t x, int32_t y) const { return !empty() && front().area.contains(x, y); }
    // Brings about the first way's outcome, if there is one.
    void apply(Engine& e) const {
        if (!empty()) front().outcome.apply(e);
    }
#ifdef KROL_ENGINE_QUERY
    // For planning: what leaving by the first way brings about (see exitFacts).
    void facts(std::vector<Fact>& out) const {
        if (!empty()) exitFacts(out, front().outcome);
    }
#endif
};

// A scene change and a flag, as several puzzles keep an outcome. Brought about flag first, then the scene.
struct SceneAndFlag {
    SceneChange change;
    Flag flag;

    void apply(Engine& e) const {
        e.setFlag(flag);
        e.changeScene(change);
    }
};

// Reads an outcome as many puzzles keep it: the scene, its frame (the change letting the sound playing go on), the flag
// and its value.
template <class Result>
inline void readSceneFrameFlag(In& in, Result& outcome) {
    outcome.change.scene = in.u16();
    outcome.change.frame = in.u16();
    outcome.change.continueSound = true;
    outcome.flag.label = in.s16();
    outcome.flag.value = in.u8();
}

// An ending as many puzzles keep one: a scene change, a flag and a sound.
struct SoundedEnding {
    SceneChange change;
    Flag flag;
    SpokenSoundBlock sound;
};
// Reads one: the scene, its frame, the flag and its value (see readSceneFrameFlag), then the sound.
inline SoundedEnding readEnding(In& in) {
    SoundedEnding o;
    readSceneFrameFlag(in, o);
    o.sound.read(in);
    return o;
}

// The same, a scene of 32767 taken as none.
struct SoundedOutcome : SoundedEnding {
    void read(In& in) {
        readSceneFrameFlag(in, *this);
        if (change.scene == 0x7FFF) change.scene = kNoScene;
        sound.read(in);
    }
};

// A picture turned a quarter turn clockwise, as a puzzle piece is turned.
inline std::shared_ptr<const Surface> turnedClockwise(const Surface& s) {
    auto out = std::make_shared<Surface>(s.height, s.width, 0u);
    for (int32_t y = 0; y < s.height; ++y) {
        for (int32_t x = 0; x < s.width; ++x) {
            out->pixels[size_t(x) * size_t(out->width) + size_t(s.height - 1 - y)] = s.pixels[size_t(y) * size_t(s.width) + size_t(x)];
        }
    }
    return out;
}

// A picture turned clockwise by a number of quarter turns.
inline Surface turned(const Surface& from, const Rect& part, int quarters) {
    const int32_t w = part.width(), h = part.height();
    const bool swaps = (quarters & 1) != 0;
    Surface out(swaps ? h : w, swaps ? w : h, 0);
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const int32_t sx = part.left + x, sy = part.top + y;
            if (sx < 0 || sy < 0 || sx >= from.width || sy >= from.height) continue;
            int32_t dx = x, dy = y;
            switch (quarters & 3) {
                case 1: dx = h - 1 - y; dy = x; break;
                case 2: dx = w - 1 - x; dy = h - 1 - y; break;
                case 3: dx = y; dy = w - 1 - x; break;
                default: break;
            }
            out.pixels[size_t(dy) * out.width + dx] = from.pixels[size_t(sy) * from.width + sx];
        }
    }
    return out;
}

// The base of the puzzle records: helpers for the steps they share.
class Puzzle : public Record {
protected:
    // Brings about an outcome (anything with a `flag` and a `change`) flag first, then the scene.
    template <class Result>
    static void flagThenScene(Engine& e, const Result& outcome) {
        e.setFlag(outcome.flag);
        e.changeScene(outcome.change);
    }
#ifdef KROL_ENGINE_QUERY
    // Test aids: ends a running puzzle with an outcome (anything with apply) brought about, as testSolve does for most
    // puzzles. False when the puzzle is not running.
    template <class Result>
    bool solveWith(Engine& e, const Result& outcome) {
        if (state != State::Run) return false;
        outcome.apply(e);
        finish();
        return true;
    }
    // The same, the outcome (anything with a `flag` and a `change`) brought about flag first, then the scene.
    template <class Result>
    bool solveFlagThenScene(Engine& e, const Result& outcome) {
        if (state != State::Run) return false;
        flagThenScene(e, outcome);
        finish();
        return true;
    }
#endif
    // Leaves the puzzle by the first of these ways (anything with an `area` and an `outcome`) whose area holds the
    // point: its outcome is brought about and the puzzle ends. False when no area holds the point.
    template <class Ways>
    bool leaveBy(Engine& e, const Ways& ways, int32_t x, int32_t y) {
        for (const auto& w : ways) {
            if (w.area.contains(x, y)) {
                w.outcome.apply(e);
                finish();
                return true;
            }
        }
        return false;
    }
    // Reads the ways out (see readWaysOut) and keeps the first in `way`, left as it was when there is none.
    static void readFirstWayOut(In& in, WayOut& way) {
        const std::vector<WayOut> ways = readWaysOut(in);
        if (!ways.empty()) way = ways[0];
    }
    // Whether any of these areas holds the point.
    template <class Areas>
    static bool anyContains(const Areas& areas, int32_t x, int32_t y) {
        for (const Rect& r : areas) {
            if (r.contains(x, y)) return true;
        }
        return false;
    }
};

// ── Helpers several puzzle files share ──

inline bool silent(const std::string& name) { return silentName(name); }

inline bool quiet(const std::string& name) { return silentName(name) || lowerAscii(name) == "silence"; }

// The run of like cells through a cell of a grid (rows by cols), upright and level: the first and last row of the run
// down through the cell's column and the first and last column of the run across its row. `like(row, col)` says
// whether a cell belongs to the run.
struct RunSpan {
    int32_t up = 0, down = 0, left = 0, right = 0;
};
template <class Like>
inline RunSpan runSpan(int32_t row, int32_t col, int32_t rows, int32_t cols, Like like) {
    RunSpan s{row, row, col, col};
    while (s.up > 0 && like(s.up - 1, col)) --s.up;
    while (s.down < rows - 1 && like(s.down + 1, col)) ++s.down;
    while (s.left > 0 && like(row, s.left - 1)) --s.left;
    while (s.right < cols - 1 && like(row, s.right + 1)) ++s.right;
    return s;
}

// Steps a film that plays once from startMs: the frame for now becomes its picture when drawing (and not yet shown);
// at its end the film and its picture are dropped, and a frame that cannot be read drops the film. False once it has
// stopped.
inline bool stepFilmOnce(Engine& e, std::unique_ptr<Video>& film, std::shared_ptr<const Surface>& picture, uint32_t startMs,
                         int64_t& shown) {
    const uint32_t at = (e.totalTimeMs() - startMs) / std::max<uint32_t>(film->frameTimeMs(), 1);
    if (at >= film->frameCount()) {
        film.reset();
        picture.reset();
        return false;
    }
    if (int64_t(at) != shown && e.drawing()) {
        try {
            picture = std::make_shared<const Surface>(toSurface(film->frame(at), true));
        } catch (const Error&) {
            film.reset();
            return false;
        }
        shown = at;
    }
    return true;
}

// A line played on a channel, its words shown where the game has any.
inline void playWithWords(Engine& e, const std::string& name, int channel, uint32_t loops, uint32_t volume) {
    e.playSound(name, channel, loops, volume);
    const std::string words = e.text(name);
    if (!words.empty()) e.showSpoken(words);
}

// One of `count` lines (`nameAt(i)` the i-th) picked at random among those present (a name not empty and not
// "NO SOUND") and played once on a channel with its words (playWithWords): an absent one picked, another is picked,
// until every one has been tried. False, nothing played, when none is present.
template <class NameAt>
inline bool sayOneOf(Engine& e, int count, NameAt nameAt, int channel, uint32_t volume) {
    std::vector<bool> tried(size_t(count), false);
    for (;;) {
        const int pick = count > 1 ? krol::UniformInt<int32_t>(0, count - 1)(e.random()) : 0;
        const std::string& name = nameAt(pick);
        if (!name.empty() && name != "NO SOUND") {
            playWithWords(e, name, channel, 1, volume);
            return true;
        }
        tried[size_t(pick)] = true;
        if (std::find(tried.begin(), tried.end(), false) == tried.end()) return false;
    }
}

// A record's step clock, in game 15: the first step sets the mark; each step after is handed the whole 20 ms ticks
// since it, the mark moved on by those only (the remainder carried). While the engine holds the records' ticks (see
// Engine::recordTicksHeld) a step is handed none and the mark, set or not, stays as it is.
struct StepTicks {
    static constexpr uint32_t kTickMs = 20;
    uint32_t mark = 0;
    bool marked = false;
    void restart() { marked = false; }
    int32_t take(const Engine& e) {
        if (e.recordTicksHeld()) return 0;
        if (!marked) {
            marked = true;
            mark = e.totalTimeMs();
            return 0;
        }
        const uint32_t ticks = (e.totalTimeMs() - mark) / kTickMs;
        mark += ticks * kTickMs;
        return int32_t(ticks);
    }
};

// (Game 18 draws these classes at layer 10.)
inline int32_t puzzleZ(const Engine& e) { return e.has(Feature::puzzleLayer10) ? 10 : 100; }

// Game 17's puzzles take a rectangle's right and bottom as just outside it, as the original draws and tests them
// (pictures 70 wide lie a pixel apart); the engine's reader, after the earlier games, takes them as inside, but for
// game 17's records (In::rectsAsWritten) as written too.
inline Rect rectAsWritten(In& in) {
    Rect r;
    r.left = in.s32();
    r.top = in.s32();
    r.right = in.s32();
    r.bottom = in.s32();
    return r;
}

// (Game 17, as the original ends a puzzle by an outcome: the flag set and the sound begun, the change of scene is
// handed to the scene at once, so that a change asked after it is dropped, and is made once that sound's channel has
// gone silent; with no sound begun (none named, or a silent name such as "NO SOUND") it is a plain change, whatever
// else plays on that channel. Called as the ending begins, after the sound is started. The
// puzzles that end so: the whack-it, skee-ball, shovel, safe dial, rotating lock, rollover, quiz, flash memory, escape,
// build and book sort; the rotating lock, quiz and rollover hand the change over in their own files.)
inline void handOverEnding(Engine& e, const SceneChange& change, const SpokenSoundBlock& sound) {
    if (!e.has(Feature::changeWaitsForSound)) return;
    e.changeSceneAfterSound(change, sound.waitChannel(e));
}

// (The other engines whose games use these puzzles change the scene once the sound is over, where they did.)
inline void makeEnding(Engine& e, const SceneChange& change) {
    if (!e.has(Feature::changeWaitsForSound)) e.changeScene(change);
}

// (Game 17: the pictures it turns and scales go through Direct3D with the device's texture filter, which it sets to
// linear wherever the card offers it (any card of today): a pixel is the four nearest of the picture's, blended by
// distance channel by channel, the picture's own edge held. x and y are in the picture's pixels, a pixel's middle at
// one half.)
inline uint32_t sampleLinear(const Surface& from, double x, double y) {
    if (from.width <= 0 || from.height <= 0) return 0;
    const double fx = x - 0.5, fy = y - 0.5;
    const int32_t x0 = int32_t(std::floor(fx)), y0 = int32_t(std::floor(fy));
    const double ax = fx - x0, ay = fy - y0;
    const auto at = [&](int32_t px, int32_t py) {
        px = std::clamp(px, 0, from.width - 1);
        py = std::clamp(py, 0, from.height - 1);
        return from.pixels[size_t(py) * size_t(from.width) + size_t(px)];
    };
    const uint32_t p00 = at(x0, y0), p10 = at(x0 + 1, y0), p01 = at(x0, y0 + 1), p11 = at(x0 + 1, y0 + 1);
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const double top = double((p00 >> shift) & 255u) * (1 - ax) + double((p10 >> shift) & 255u) * ax;
        const double low = double((p01 >> shift) & 255u) * (1 - ax) + double((p11 >> shift) & 255u) * ax;
        out |= uint32_t(std::clamp<long>(std::lround(top * (1 - ay) + low * ay), 0, 255)) << shift;
    }
    return out;
}

// A piece of a picture scaled (by scaleX, scaleY) and turned by an angle (radians, clockwise on the screen, as the
// original's turn about the z axis draws it) about a point within the piece (in the piece's own pixels): a new
// picture, and where its top-left corner falls from that point. Its pixels inside the piece are sampled as the
// original's texture filter does (sampleLinear); outside the piece it is clear.
inline std::shared_ptr<Surface> turned(const Surface& from, const Rect& piece, double angle, double pivotX, double pivotY, int32_t& offsetX,
                                       int32_t& offsetY, double scaleX = 1, double scaleY = 1) {
    const double c = std::cos(angle), s = std::sin(angle);
    const double w = piece.width(), h = piece.height();
    scaleX = scaleX > 0 ? scaleX : 1;
    scaleY = scaleY > 0 ? scaleY : 1;
    double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
    for (const auto& [px, py] : {std::pair<double, double>{0, 0}, {w, 0}, {0, h}, {w, h}}) {
        const double qx = (px - pivotX) * scaleX, qy = (py - pivotY) * scaleY;
        const double x = qx * c - qy * s, y = qx * s + qy * c;
        minX = std::min(minX, x), maxX = std::max(maxX, x), minY = std::min(minY, y), maxY = std::max(maxY, y);
    }
    offsetX = int32_t(std::floor(minX));
    offsetY = int32_t(std::floor(minY));
    const int32_t outW = std::max(int32_t(std::ceil(maxX)) - offsetX, 1), outH = std::max(int32_t(std::ceil(maxY)) - offsetY, 1);
    auto out = std::make_shared<Surface>(outW, outH, 0u);
    for (int32_t y = 0; y < outH; ++y) {
        for (int32_t x = 0; x < outW; ++x) {
            const double dx = x + offsetX + 0.5, dy = y + offsetY + 0.5;
            const double sx = (dx * c + dy * s) / scaleX + pivotX, sy = (-dx * s + dy * c) / scaleY + pivotY;
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            out->pixels[size_t(y) * size_t(outW) + size_t(x)] = sampleLinear(from, piece.left + sx, piece.top + sy);
        }
    }
    return out;
}

inline std::vector<Rect> rectListAsWritten(In& in) {
    std::vector<Rect> out(size_t(std::max<int16_t>(in.s16(), 0)));
    for (Rect& r : out) r = rectAsWritten(in);
    return out;
}

// The outcome game 18's puzzles end by (as in the original): its flag set, its sound played and the change to its
// scene asked for at once, the sound going on through it. (Scene 32767: none.)
struct ImmediateOutcome : SoundedOutcome {
    void apply(Engine& e) const {
        e.setFlag(flag);
        sound.play(e);
        if (change.scene != kNoScene) e.changeScene(change);
    }
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (at the end of this file).
    void facts(std::vector<Fact>& out) const;
#endif
};

// The puzzles' clock, in whole fiftieths of a second since the last update (the rest kept), as the original's.
struct PuzzleTicks {
    uint32_t lastMs = 0;
    bool started = false;
    uint32_t take(uint32_t now) {
        if (!started) {
            started = true;
            lastMs = now;
            return 0;
        }
        const uint32_t ticks = (now - lastMs) / 20;
        lastMs += ticks * 20;
        return ticks;
    }
};

#ifdef KROL_ENGINE_QUERY
inline void ImmediateOutcome::facts(std::vector<Fact>& out) const {
    sceneFact(out, change);
    flagFact(out, flag);
}
#endif

}  // namespace krol::game::detail
