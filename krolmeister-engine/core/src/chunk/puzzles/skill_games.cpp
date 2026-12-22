// Part of the Krolmeister Project (2019-2026).

// The games of timing and aim: pachinko, skee ball, whack-it, fishing, cooking, sparring, a dance, a stake-out, a
// brick-breaking arcade game, a whale game and throws judged by power and angle. Each is a general mechanic driven
// entirely by its record (DD-012); what each rests on is said with it.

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
#include <unordered_set>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr double kNoValue = 9999;  // (a value of the game's table never set, as the engine keeps it)

constexpr int32_t kPuzzleLayer10Z = 10;  // (the layer some of these puzzles draw at: see Feature::puzzleLayer10)

constexpr int32_t kDanceZ = 12;  // (the dance's layer: its move buttons are drawn over the layer-10 and layer-11 pictures)

// A picture's piece scaled, as a new picture, sampled as the original's texture filter does (sampleLinear).
std::shared_ptr<Surface> scaledPiece(const Surface& from, const Rect& piece, double sx, double sy) {
    const int32_t w = std::max(int32_t(std::lround(piece.width() * sx)), 1), h = std::max(int32_t(std::lround(piece.height() * sy)), 1);
    const double fx = double(piece.width()) / w, fy = double(piece.height()) / h;
    auto out = std::make_shared<Surface>(w, h, 0u);
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            out->pixels[size_t(y) * size_t(w) + size_t(x)] = sampleLinear(from, piece.left + (x + 0.5) * fx, piece.top + (y + 0.5) * fy);
        }
    }
    return out;
}

// A pachinko board where two climbers race up a mountain: each click on the launcher sends a ball into the board,
// where it falls under gravity among the pins; a ball that drops into a hole moves that hole's climber on or back,
// and the first climber to reach the top ends the game with its own outcome (one wins, the other loses); a ball
// that misses the holes is taken away at the board's foot. Entering sets the record's flag, and the end clears it.
//
// The layout is game 13's (in order: the fixed part, the launch sound, the two climbers, the pins, the zones, the
// ways out); the game's one record reads to the byte, its zones as readZone says. The ball and the launch behave as
// in the original:
// - time runs in ticks of 20 ms; a speed is in pixels a second (a tick moves a ball a fiftieth of it);
// - each tick the record's gravity is added to the velocity straight down, then the record's drag is taken off the
//   speed, then the ball moves in steps halved until no step goes more than a pixel either way;
// - the ball (the size of its picture) must stay wholly inside the record's board, and its center must stay further
//   than its width from every pin's center; a step that breaks either is not taken: the ball goes back two pixels
//   along the wall's or pin's normal (a pin's turned by up to a tenth of a radian at random) and its heading is
//   mirrored on that normal, and after a tick with any bounce 85% of its speed is kept;
// - a ball is sent when the launcher is let go, from the middle of the record's entry, with a strength of 0.95 times
//   the share of the record's window it was held for (all of it past the window) plus up to 0.05 at random, its speed
//   that share of the way from the record's least to its most, its heading at random in the record's range.
// The climb, as in the original: each climber walks a straight path from the middle of its bottom rectangle to the
// middle of its top one at its record's speed (pixels a second) from the start, and wins when its figure covers the
// path's end. A hole names a game value (a climber's store, by the number in the climber's block) and an amount,
// which may be less than zero: the amount is added to that value as a ball comes into the hole, and each tick a
// climber takes at most 5 from its value and is moved on (or back) by a fifth of a pixel for each (see zonesStep). A
// zone that hides (kind 1), one across the board's foot among them, takes away a ball that comes into it; no other zone
// does. The result, as in the original: the winner's film and sound, then the climbers set back,
// then the end (see execute).
class PachinkoPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && stage_ == Stage::Running ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        image_ = in.name();
        ballSource_ = in.rect();
        entry_ = in.rect();
        speedLeast_ = in.s32();
        speedMost_ = in.s32();
        headingLeast_ = in.s32();
        headingMost_ = in.s32();
        in.s32();  // (not used by the ball)
        gravity_ = in.s32();
        drag_ = in.s32();
        board_ = in.rect();
        playingFlag_ = in.s16();
        ballImage_ = in.name();
        plungerSource_ = in.rect();
        plungerPlace_ = in.rect();
        launcher_ = in.rect();
        windowLeast_ = in.s32();
        windowMost_ = in.s32();
        launchSound_.read(in);
        for (Climber& c : climbers_) {
            c.image = in.name();
            c.rate = in.s32();
            c.frames.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : c.frames) r = in.rect();
            c.bottom = in.rect();
            c.top = in.rect();
            c.speed = in.s32();
            c.winchSound.read(in);
            c.id = in.u8();
            c.film = in.name();
            c.filmPlace = in.rect();
            c.filmBack = in.u8() != 0;
            c.result.change.scene = in.u16();
            c.result.flag.label = in.s16();
            c.result.flag.value = in.u8();
            c.resultSound.read(in);
            c.goesBack = in.u8() != 0;
            c.backSpeed = in.s32();
            c.fastSound.read(in);
        }
        pins_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : pins_) r = in.rect();
        const int16_t zones = in.s16();
        for (int16_t i = 0; i < zones; ++i) readZone(in);
        exits_.read(in);
    }
    // (Game 13: each climber's game value is zeroed as the record is read, at the scene's load.)
    void readWith(In& in, Engine& e) override {
        read(in);
        for (const Climber& c : climbers_) e.setValue(c.id, 0.0);
    }
    // (Game 13: over the launcher, while the puzzle's stage is its start or its running one (the start passing to
    // running in the same frame), the plain pointer of its own table (0), lit, passed on untranslated.)
    int32_t partShape(int32_t x, int32_t y) const override {
        return state == State::Run && stage_ == Stage::Running && launcher_.contains(x, y) ? 0 : -1;
    }
    bool partShapeUntranslated() const override { return true; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Running) return false;
        if (launcher_.contains(x, y)) {
            launch(e, 0);
            return true;
        }
        if (exits_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }
    // (As in the original: the launcher is held, and the ball goes when it is let go.)
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Running || !launcher_.contains(x, y)) return false;
        pressMs_ = e.totalTimeMs();
        pulling_ = true;
        plungerPull_ = plungerRest();
        return true;
    }
    void released(Engine& e, int32_t, int32_t) override {
        if (pulling_) plungerPull_ = plungerRest();
        pulling_ = false;
        if (state == State::Run && stage_ == Stage::Running) launch(e, e.totalTimeMs() - pressMs_);
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            balls_.clear();
            ballPicture_ = e.resources().has(ballImage_) ? e.resources().image(ballImage_) : picture_;
            pulling_ = false;
            plungerPull_ = plungerRest();
            for (Climber& c : climbers_) {
                c.pathMs = 0;
                c.goingBack = false;
                c.frame = 0;
                c.picture = e.resources().has(c.image) ? e.resources().image(c.image) : nullptr;
                // (Game 13: each climber's winch sound is started as the game starts.)
                c.winchSound.play(e);
            }
            for (Picture& p : pictures_) {
                p.image = !p.name.empty() && e.resources().has(p.name) ? e.resources().image(p.name) : nullptr;
                p.ballIn = p.lit = false;
                p.frame = 0;
            }
            for (Hole& h : holes_) h.ballIn = false;
            for (WallZone& w : wallZones_) w.entered = false;
            if (playingFlag_ > 0) e.setFlag(playingFlag_, 1);
            stage_ = Stage::Running;
            winner_ = -1;
            leaving_ = false;
            filmBackward_ = false;
            lastMs_ = now;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_ || winner_ < 0) {
                exits_.apply(e);
            } else {
                const Outcome& r = climbers_[size_t(winner_)].result;
                flagThenScene(e, r);
            }
            finish();
            return;
        }
        // (The original's clock: whole ticks of 20 ms, the rest kept for the next frame.)
        const uint32_t ticks = std::min<uint32_t>((now - lastMs_) / kTickMs, 5);
        lastMs_ = ticks == 5 ? now : lastMs_ + ticks * kTickMs;
        // (Game 13: each frame, in every stage, the balls are stepped at the top of the stage machine for any time
        // passed, then the stage's own step, then the zones are run with the balls (a zone that hides taking a ball
        // away), the balls taken away then let go.)
        for (Ball& b : balls_) {
            if (b.live && ticks > 0) update(e, b, double(ticks));
        }
        if (stage_ == Stage::Running) {
            for (Climber& c : climbers_) {
                if (!c.frames.empty() && c.rate > 0 && now >= c.nextFrameMs) {
                    c.frame = (c.frame + 1) % c.frames.size();
                    c.nextFrameMs = now + uint32_t(1000 / c.rate);
                }
            }
            for (Climber& c : climbers_) {
                if (ticks == 0) break;
                // (Game 13: each step a climber takes at most 5, either sign, from the game value its number names,
                // 9999 or 0 giving nothing, and the part taken is subtracted from that value.)
                const double stored = e.value(c.id);
                const int32_t take = stored == 9999.0 ? 0 : std::clamp<int32_t>(int32_t(stored), -5, 5);
                if (take != 0) addToValue(e, c.id, -double(take));
                c.pathMs += double(ticks) * kTickMs + (c.speed > 0 ? double(take) * 200.0 / c.speed : 0.0);
            }
            for (size_t i = 0; i < 2; ++i) {
                if (climberCovers(climbers_[i])) {
                    winner_ = int(i);
                    stage_ = Stage::Result;
                    if (playingFlag_ > 0) e.setFlag(playingFlag_, 0);
                    // (Game 13: the winch sounds are stopped as the result stage begins.)
                    for (const Climber& k : climbers_) {
                        if (!k.winchSound.names.empty()) e.stopSound(k.winchSound.channel);
                    }
                    climbers_[i].resultSound.play(e);
                    film_ = !climbers_[i].film.empty() && e.resources().hasVideo(climbers_[i].film) ? e.resources().video(climbers_[i].film) : nullptr;
                    // (Game 13: the winner's film is opened and played at once, its track with it. Played back to its
                    // first frame later, it is not given its track again here: game 13's one film with a track, its
                    // win film, is never played back.)
                    if (film_) e.playPuzzleFilmTrack(climbers_[i].film);
                    resultMs_ = now;
                    filmFrame_ = -1;
                    break;
                }
            }
        } else if (stage_ == Stage::Result) {
            const Climber& c = climbers_[size_t(winner_)];
            const uint32_t frame = film_ ? (now - resultMs_) / std::max<uint32_t>(film_->frameTimeMs(), 1) : 0;
            const bool filmDone = !film_ || frame >= film_->frameCount();
            if (!filmDone && int32_t(frame) != filmFrame_ && e.drawing()) {
                filmShown_ = std::make_shared<const Surface>(toSurface(film_->frame(frame), true));
                filmFrame_ = int32_t(frame);
            }
            // (Game 13: once the film and the sound are over, each climber whose "goes back" byte is set is sent back
            // toward its path's start at its own speed going back, its return sound started; its picture from a frame
            // at random and then still; the stage then waits. With a film and the winner's "film back" byte set,
            // the film plays again from its last frame back to its first as the stage begins;
            // otherwise its last frame stays.)
            if (filmDone && !c.resultSound.playing(e)) {
                for (Climber& k : climbers_) {
                    if (!k.frames.empty()) k.frame = krol::UniformInt<size_t>(0, k.frames.size() - 1)(e.random());
                    k.goingBack = k.goesBack;
                    if (!k.goesBack) continue;
                    k.pathMs = std::min(k.pathMs, k.speed > 0 ? pathLength(k) * 1000.0 / double(k.speed) : 0.0);
                    k.fastSound.play(e);
                }
                filmBackward_ = film_ && c.filmBack && film_->frameCount() > 0;
                resultMs_ = now;
                stage_ = Stage::Settle;
            }
        } else if (stage_ == Stage::Settle) {
            // (Game 13: the balls left go on falling until the board's foot takes them, the holes and pictures running
            // every frame as in every stage; each climber going back moves toward its path's start, and arrives (its
            // return sound stopped) once there; one that does not go back counts as arrived at once. The record ends
            // once the film is done, both climbers have arrived and no ball is left, both return sounds then stopped.)
            for (Climber& k : climbers_) {
                if (!k.goingBack || ticks == 0) continue;
                const double length = pathLength(k);
                double gone = k.speed > 0 ? std::clamp(k.pathMs * 0.001 * double(k.speed), 0.0, length) : 0.0;
                gone -= double(k.backSpeed) * double(ticks) * kTickMs * 0.001;
                if (gone <= 0 || k.speed <= 0) {
                    k.pathMs = 0;
                    k.goingBack = false;
                    if (!k.fastSound.names.empty()) e.stopSound(k.fastSound.channel);
                } else {
                    k.pathMs = gone * 1000.0 / double(k.speed);
                }
            }
            // (The film played backward at its frame rate, from its last frame to its first; the stage's "the film is
            // done" waits for it.)
            if (filmBackward_) {
                const uint32_t step = (now - resultMs_) / std::max<uint32_t>(film_->frameTimeMs(), 1);
                if (step >= film_->frameCount()) {
                    filmBackward_ = false;
                } else {
                    const uint32_t frame = film_->frameCount() - 1 - step;
                    if (int32_t(frame) != filmFrame_ && e.drawing()) {
                        filmShown_ = std::make_shared<const Surface>(toSurface(film_->frame(frame), true));
                        filmFrame_ = int32_t(frame);
                    }
                }
            }
            const bool arrived = std::none_of(climbers_.begin(), climbers_.end(), [](const Climber& k) { return k.goingBack; });
            if (balls_.empty() && !filmBackward_ && arrived) {
                for (const Climber& k : climbers_) {
                    if (!k.fastSound.names.empty()) e.stopSound(k.fastSound.channel);
                }
                state = State::Trigger;
            }
        }
        // (Game 13: a hide zone asks of each ball apart, and each ball inside it has its "taken" mark turned over, so
        // the balls are let go at the frame's end.)
        for (Ball& b : balls_) {
            for (const Hide& h : hides_) {
                if (holds(e, h.area, h.terms, b)) b.live = !b.live;
            }
        }
        zonesStep(e, now);
        balls_.erase(std::remove_if(balls_.begin(), balls_.end(), [](const Ball& b) { return !b.live; }), balls_.end());
        draw(e, now);
    }

private:
    // (Game 13: each zone, every frame, looks for a ball inside it; on the change from none to one it plays its own
    // sound and calls its entry: a hole with the byte 0 adds its amount to the game value its number names, or with
    // the byte set writes its amount into the value it names (through the game's one table of values); a picture zone
    // lights, from its first frame. The ball is not taken away by either. A lit picture of several frames steps a
    // frame every 66 ms, counting its loops, and goes dark once more than its record's time has passed since the
    // entry; with no time given, on the frame the ball leaves, or while a ball stays, for a picture of several frames
    // with a count of loops, once that many loops are done.)
    // (Game 13: a zone takes a ball in only while its flag holds its value (none: always) and the ball's speed, either
    // way, is within its least and most; when that stops holding with a ball inside, the ball has left it. The speed
    // is compared in Krolmeister's measure of a ball's speed, pixels a second, taken to be the original's; every zone
    // of the game's record allows 0 to 10000. A zone of no picture of its own (every zone of
    // the game's record) holds a ball whose middle, cut toward zero, lies in its rectangle as written and whose own
    // rectangle lies wholly within it; a wall zone (kind 0x14) holds every ball, wherever it is. A ball a hide zone
    // has taken in this frame is still seen by the zones after it.)
    struct ZoneTerms;
    struct Ball;
    bool holds(const Engine& e, const Rect& area, const ZoneTerms& terms, const Ball& b, bool anywhere = false) const {
        if (terms.flag.label != kNoFlag && !e.flag(terms.flag.label, terms.flag.value)) return false;
        const double speed = std::fabs(b.speed);
        if (speed < terms.leastSpeed || speed > terms.mostSpeed) return false;
        if (anywhere) return true;
        const Rect w = asWritten(area), r = ballAt(b.x, b.y);
        const int32_t x = int32_t(b.x), y = int32_t(b.y);
        return w.contains(x, y) && r.left >= w.left && r.top >= w.top && r.right <= w.right && r.bottom <= w.bottom;
    }
    bool ballIn(const Engine& e, const Rect& area, const ZoneTerms& terms, bool anywhere = false) const {
        return std::any_of(balls_.begin(), balls_.end(), [&](const Ball& b) { return holds(e, area, terms, b, anywhere); });
    }
    // A record's rectangle as the original keeps it (In::rect puts its right and bottom one past).
    static Rect asWritten(const Rect& r) { return r.empty() ? r : Rect{r.left, r.top, r.right - 1, r.bottom - 1}; }
    // (Game 13: a climber's store is the game value its number names; adding to it counts a value of 9999 as 0
    // first.)
    static void addToValue(Engine& e, size_t index, double amount) {
        const double was = e.value(index);
        e.setValue(index, (was == 9999.0 ? 0.0 : was) + amount);
    }
    void zonesStep(Engine& e, uint32_t now) {
        for (Hole& h : holes_) {
            const bool in = ballIn(e, h.area, h.terms);
            if (in && !h.ballIn) {
                h.sound.play(e);
                if (h.value >= 0) e.setValue(size_t(h.value), double(h.amount));
                else if (h.feeds >= 0) addToValue(e, size_t(h.feeds), double(h.amount));
            }
            h.ballIn = in;
        }
        // (Game 13: a wall zone, as the first ball comes in, plays its sound and adds its rectangle as written to
        // the board's walls, which every ball meets after the pins and the board's sides. The original's leaving,
        // given no ball by the board's zone runner, marks the zone as still taken and leaves the wall in place, so
        // it stays until the record ends.)
        for (WallZone& w : wallZones_) {
            if (w.entered || !ballIn(e, w.wall.area, w.terms, true)) continue;
            w.sound.play(e);
            w.entered = true;
        }
        for (Picture& p : pictures_) {
            const bool in = ballIn(e, p.area, p.terms);
            const bool leftNow = !in && p.ballIn;
            if (in && !p.ballIn) {
                p.sound.play(e);
                p.lit = true;
                p.litAtMs = p.stepAtMs = now;
                p.frame = 0;
                p.loopsDone = 0;
            }
            p.ballIn = in;
            if (!p.lit) continue;
            if (p.sources.size() > 1) {
                while (now - p.stepAtMs >= kPictureStepMs) {
                    p.stepAtMs += kPictureStepMs;
                    if (++p.frame >= p.sources.size()) {
                        p.frame = 0;
                        ++p.loopsDone;
                    }
                }
            }
            const bool done = p.durationMs > 0 ? now - p.litAtMs > p.durationMs
                                               : leftNow || (p.ballIn && p.sources.size() > 1 && p.loops > 0 && p.loopsDone >= p.loops);
            if (done) p.lit = false;
        }
    }
    enum class Stage { Running, Result, Settle };
    static constexpr double kBounceKept = 0.85, kTicksPerSecond = 50.0;
    static constexpr uint32_t kTickMs = 20, kPictureStepMs = 66;
    struct Climber {
        std::string image, film;
        int32_t rate = 0, speed = 1;
        double pathMs = 0;  // how far along its path, in its own time
        uint8_t id = 0;
        std::vector<Rect> frames;
        Rect bottom, top, filmPlace;
        bool filmBack = false;  // (game 13: the film plays back to its first frame as the settle stage begins)
        // (Game 13: whether it goes back to its path's start at the settle stage, and its speed going back, pixels a
        // second; fastSound is its sound going back. goingBack: on its way back now.)
        bool goesBack = false, goingBack = false;
        int32_t backSpeed = 0;
        SpokenSoundBlock winchSound, resultSound, fastSound;
        Outcome result;
        std::shared_ptr<const Surface> picture;
        size_t frame = 0;
        uint32_t nextFrameMs = 0;
    };
    struct ZoneTerms {
        double leastSpeed = 0, mostSpeed = 0;
        Flag flag;
    };
    struct Hole {
        Rect area;
        ZoneTerms terms;
        SpokenSoundBlock sound;
        int feeds = -1, amount = 0;  // (the game value the amount is added to, a climber's store, where the byte is 0)
        int value = -1;              // (the game's value the amount is written into, where the hole names one)
        bool ballIn = false;  // (a ball was in it at the frame before)
    };
    struct Ball {
        double x = 0, y = 0, speed = 0, angle = 0;
        bool live = true, hit = false;
    };
    // One of game 13's zones, each kind's fields laid out as in game 13. Kept: the holes (kind 0x16), the pictures
    // that light them (kind 0x0D), the places that hide balls (kind 0x01) and the walls (kind 0x14, one just under
    // each of the game's four holes, so that a ball dropping into a hole comes to rest within it).
    // (Game 13: every zone's fields after its name are the least and most speed of a thing it takes in, a flag that
    // must hold the value given for it to take any in (none: -1), and a delay that a puzzle of several moving things
    // refuses, setting it to 0.)
    void readZone(In& in) {
        const int32_t kind = in.s32() & 0xFF;
        const Rect area = in.rect();
        in.name();
        ZoneTerms terms;
        terms.leastSpeed = readDouble(in);
        terms.mostSpeed = readDouble(in);
        terms.flag.label = in.s16();
        terms.flag.value = in.u8();
        in.u32();
        SpokenSoundBlock sound;
        sound.read(in);
        const auto effect = [&]() {
            in.u16();
            if (in.u8() != 0xFF) in.skip(2 + 2 + 16);
        };
        switch (kind) {
            case 0x01: hides_.push_back({area, terms}); break;
            case 0x14: {
                WallZone w;
                w.wall.area = asWritten(area);
                w.terms = terms;
                w.sound = sound;
                wallZones_.push_back(w);
                break;
            }
            case 0x00: case 0x11: case 0x12: case 0x13: effect(); break;
            case 0x02: in.skip(16 + 4 + 2 + 2); break;
            case 0x03: in.skip(8); break;
            case 0x04: in.skip(8 + 2); break;
            case 0x0B: in.skip(3); break;
            case 0x0C: effect(); in.skip(3); break;
            case 0x0D: {
                // (Game 13: a picture zone of its own, lit by a ball coming into its own rectangle. After the
                // rectangles: the count of loops, the time it stays lit (ms), a byte and a word matched against the
                // drawing layer.)
                Picture p;
                p.area = area;
                p.terms = terms;
                p.sound = sound;
                p.name = in.name();
                p.sources.resize(size_t(std::max<int16_t>(in.s16(), 0)));
                for (Rect& r : p.sources) r = in.rect();
                p.place = in.rect();
                p.loops = in.u32();
                p.durationMs = in.u32();
                in.skip(1 + 4);
                if (!p.sources.empty()) pictures_.push_back(std::move(p));
                break;
            }
            case 0x0E: in.skip(2); break;
            case 0x0F: in.skip(4); break;
            case 0x15: in.skip(8); break;
            case 0x16: {
                // (Game 13: a hole holds a number, a byte saying what the number names, and an amount. With the byte 0
                // the number is the climber it feeds (by the number in that climber's block); otherwise it is the
                // game's value the amount is written into (0xFF: none).)
                const uint8_t who = in.u8();
                const bool toValue = in.u8() != 0;
                const int16_t amount = in.s16();
                Hole h;
                h.area = area;
                h.terms = terms;
                h.sound = sound;
                h.amount = amount;
                h.feeds = toValue ? -1 : int(who);
                h.value = toValue && who != 0xFF ? int(who) : -1;
                holes_.push_back(h);
                break;
            }
            default: break;
        }
    }
    void launch(Engine& e, uint32_t heldMs) {
        if (heldMs < uint32_t(std::max(windowLeast_, 0))) return;
        double strength = double(krol::UniformInt<int>(0, 99)(e.random())) * 0.0005;
        if (heldMs > uint32_t(std::max(windowMost_, 0)) || windowMost_ <= windowLeast_) strength += 0.95;
        else strength += double(heldMs - uint32_t(windowLeast_)) / double(windowMost_ - windowLeast_) * 0.95;
        const double heading = double(headingLeast_) + double(krol::UniformInt<int>(0, 99)(e.random())) * double(headingMost_ - headingLeast_) * 0.01;
        Ball b;
        b.speed = double(speedLeast_) + double(speedMost_ - speedLeast_) * strength;
        if (std::fabs(b.speed) < 0.01) b.speed = 0;
        b.angle = heading * kPi / 180.0;
        b.x = entry_.left + (entry_.width() - 1) * 0.5;
        b.y = entry_.top + (entry_.height() - 1) * 0.5;
        balls_.push_back(b);
        launchSound_.play(e);
    }
    static double wrap(double a) {
        while (a < 0) a += 2 * kPi;
        while (a >= 2 * kPi) a -= 2 * kPi;
        return a;
    }
    // The ball's rectangle with its center at (x, y), its corner taken whole as the original takes it. (Measured
    // as the record gives its rectangles, right less left: one less than the rows and columns they take in.)
    Rect ballAt(double x, double y) const {
        const int32_t w = ballSource_.width() - 1, h = ballSource_.height() - 1;
        const int32_t left = int32_t(x - double(w / 2)), top = int32_t(y - double(h / 2));
        return {left, top, left + w, top + h};
    }
    // The normal (an angle, y up) of what a ball at r runs into, or -1 if it is clear: the pins first, in the
    // record's order, then the board's sides.
    double blocked(Engine& e, const Rect& r) const {
        const double cx = r.left + (r.right - r.left) * 0.5, cy = r.top + (r.bottom - r.top) * 0.5;
        for (const Rect& p : pins_) {
            const double dx = cx - (p.left + (p.width() - 1) * 0.5), dy = cy - (p.top + (p.height() - 1) * 0.5);
            if (std::sqrt(dx * dx + dy * dy) > double(r.width())) continue;
            const double jitter = double(krol::UniformInt<int>(0, 999)(e.random())) * 0.0001;
            return wrap(std::atan2(-dy, dx)) + jitter;
        }
        const int32_t right = board_.right - 1, bottom = board_.bottom - 1;
        if (!(r.left >= board_.left && r.top >= board_.top && r.right <= right && r.bottom <= bottom)) {
            if (r.left <= board_.left) return 0;
            if (r.right >= right) return kPi;
            if (r.top <= board_.top) return 1.5 * kPi;
            if (r.bottom >= bottom) return 0.5 * kPi;
        }
        static const MovingThing kNoThing;
        for (const WallZone& w : wallZones_) {
            if (!w.entered) continue;
            const double normal = w.wall.facingPixels(r, kNoThing);
            if (normal != Wall::kNoFacing) return normal;
        }
        return -1;
    }
    // One step of a ball by (dx, dy), or a bounce if the step is blocked.
    void stepBy(Engine& e, Ball& b, double dx, double dy) {
        const double normal = blocked(e, ballAt(b.x + dx, b.y + dy));
        if (normal < 0) {
            b.x += dx;
            b.y += dy;
            return;
        }
        const double nx = std::cos(normal), ny = std::sin(normal);
        b.x += 2 * nx;
        b.y -= 2 * ny;
        const double hx = std::cos(b.angle), hy = std::sin(b.angle), dot = hx * nx + hy * ny;
        b.angle = wrap(std::atan2(hy - 2 * dot * ny, hx - 2 * dot * nx));
        b.hit = true;
    }
    // A move over dt ticks, halved until no step goes more than a pixel either way.
    void move(Engine& e, Ball& b, double dt) {
        for (int guard = 0; guard < 64; ++guard) {
            const double dx = std::cos(b.angle) * b.speed * dt / kTicksPerSecond, dy = -std::sin(b.angle) * b.speed * dt / kTicksPerSecond;
            if (std::fabs(dx) <= 1 && std::fabs(dy) <= 1) {
                stepBy(e, b, dx, dy);
                return;
            }
            dt *= 0.5;
            move(e, b, dt);
        }
    }
    void update(Engine& e, Ball& b, double dt) {
        b.hit = false;
        if (gravity_ != 0) {
            const double vx = std::cos(b.angle) * b.speed, vy = -std::sin(b.angle) * b.speed + double(gravity_) * dt;
            b.speed = std::sqrt(vx * vx + vy * vy);
            b.angle = wrap(std::atan2(-vy, vx));
        }
        b.speed = std::max(b.speed - double(drag_) * dt, 0.0);
        if (b.speed < 0.01) b.speed = 0;
        move(e, b, dt);
        if (b.hit) {
            b.speed *= kBounceKept;
            if (b.speed < 0.01) b.speed = 0;
        }
    }
    // The length of a climber's path, from the middle of its bottom rectangle to the middle of its top one.
    static double pathLength(const Climber& c) {
        const double sx = c.bottom.left + (c.bottom.width() - 1) * 0.5, sy = c.bottom.top + (c.bottom.height() - 1) * 0.5;
        const double ex = c.top.left + (c.top.width() - 1) * 0.5, ey = c.top.top + (c.top.height() - 1) * 0.5;
        return std::hypot(ex - sx, ey - sy);
    }
    // A climber's place on its path: from the middle of its bottom rectangle toward the middle of its top one, as far
    // as its speed has taken it in its own time (at the start before its time begins, at the end once there).
    void climberAt(const Climber& c, double& x, double& y) const {
        const auto middle = [](const Rect& r, double& mx, double& my) {
            mx = r.left + (r.width() - 1) * 0.5;
            my = r.top + (r.height() - 1) * 0.5;
        };
        double sx, sy, ex, ey;
        middle(c.bottom, sx, sy);
        middle(c.top, ex, ey);
        const double length = std::hypot(ex - sx, ey - sy);
        const double gone = std::clamp(c.pathMs * 0.001 * double(c.speed), 0.0, length);
        x = length > 0 ? sx + (ex - sx) * gone / length : sx;
        y = length > 0 ? sy + (ey - sy) * gone / length : sy;
    }
    // The climber's figure: its frame's size about its place, the corner taken whole.
    Rect climberRect(const Climber& c) const {
        double x, y;
        climberAt(c, x, y);
        const Rect& s = c.frames.empty() ? Rect{} : c.frames[c.frame % c.frames.size()];
        const int32_t w = std::max(s.width() - 1, 0), h = std::max(s.height() - 1, 0);
        const int32_t left = int32_t(x - double(w / 2)), top = int32_t(y - double(h / 2));
        return {left, top, left + w, top + h};
    }
    // Whether the climber's figure covers the end of its path (its win).
    bool climberCovers(const Climber& c) const {
        const Rect r = climberRect(c);
        const double ex = c.top.left + (c.top.width() - 1) * 0.5, ey = c.top.top + (c.top.height() - 1) * 0.5;
        return ex >= r.left && ex <= r.right && ey >= r.top && ey <= r.bottom;
    }
    void draw(Engine& e, uint32_t now) {
        for (const Climber& c : climbers_) {
            if (c.frames.empty() || !c.picture) continue;
            const Rect& s = c.frames[c.frame % c.frames.size()];
            const Rect at = climberRect(c);
            e.draw({kPuzzleZ, c.picture, s, at.left, at.top});
        }
        for (const Ball& b : balls_) {
            e.draw({kPuzzleZ + 1, ballPicture_, ballSource_, int32_t(b.x) - ballSource_.width() / 2, int32_t(b.y) - ballSource_.height() / 2});
        }
        // (Game 13: the plunger, from the ball's picture, its source's top let down by the difference of the place's
        // and the source's heights at rest (the part shown as tall as the place); while the launcher is held, between
        // the record's least and most times, by that share less what has passed of the window, cut to a whole pixel,
        // so the plunger is drawn longer as it is pulled; past the window it stays. Drawn at the place's corner at
        // the source's own size, after the balls.)
        if (pulling_ && windowMost_ > windowLeast_) {
            const uint32_t held = now - pressMs_;
            if (held > uint32_t(windowLeast_) && held <= uint32_t(windowMost_)) {
                const double share = double(held - uint32_t(windowLeast_)) / double(windowMost_ - windowLeast_);
                plungerPull_ = int32_t(double(plungerRest()) * (1.0 - share));
            }
        }
        if (ballPicture_ && plungerSource_.right != plungerSource_.left) {
            Rect s = plungerSource_;
            s.top += plungerPull_;
            if (s.bottom > s.top) e.draw({kPuzzleZ + 1, ballPicture_, s, plungerPlace_.left, plungerPlace_.top});
        }
        for (const Picture& p : pictures_) {
            if (p.lit && p.image && p.frame < p.sources.size()) e.draw({kPuzzleZ + 1, p.image, p.sources[p.frame], p.place.left, p.place.top});
        }
        if ((stage_ == Stage::Result || stage_ == Stage::Settle) && filmShown_ && winner_ >= 0) {
            const Rect& place = climbers_[size_t(winner_)].filmPlace;
            e.draw({kPuzzleZ + 2, filmShown_, filmShown_->bounds(), place.left, place.top});
        }
    }

    struct Picture {
        Rect area, place;
        ZoneTerms terms;
        std::vector<Rect> sources;
        std::string name;
        SpokenSoundBlock sound;
        uint32_t loops = 0, durationMs = 0;
        std::shared_ptr<const Surface> image;
        bool ballIn = false, lit = false;
        size_t frame = 0;
        uint32_t loopsDone = 0, litAtMs = 0, stepAtMs = 0;
    };
    // The plunger's source let down at rest: the place's height (top less bottom) less the source's.
    int32_t plungerRest() const {
        return (plungerPlace_.top - plungerPlace_.bottom) - plungerSource_.top + plungerSource_.bottom;
    }
    std::string image_, ballImage_;
    Rect ballSource_, entry_, board_, launcher_, plungerSource_, plungerPlace_;
    int32_t plungerPull_ = 0;
    bool pulling_ = false;
    int32_t speedLeast_ = 0, speedMost_ = 0, headingLeast_ = 0, headingMost_ = 0, windowLeast_ = 0, windowMost_ = 0;
    int32_t gravity_ = 0, drag_ = 0;
    int16_t playingFlag_ = kNoFlag;
    SpokenSoundBlock launchSound_;
    std::array<Climber, 2> climbers_;
    std::vector<Rect> pins_;
    std::vector<Hole> holes_;
    struct Hide {
        Rect area;
        ZoneTerms terms;
    };
    std::vector<Hide> hides_;  // zones that take a ball away
    struct WallZone {
        RectWall wall;  // (its rectangle as written)
        ZoneTerms terms;
        SpokenSoundBlock sound;
        bool entered = false;  // (a ball has come in: its wall stands)
    };
    std::vector<WallZone> wallZones_;
    std::vector<Picture> pictures_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_, ballPicture_, filmShown_;
    std::unique_ptr<Video> film_;
    std::vector<Ball> balls_;
    Stage stage_ = Stage::Running;
    int winner_ = -1;
    bool leaving_ = false;
    uint32_t lastMs_ = 0, resultMs_ = 0, pressMs_ = 0;
    int32_t filmFrame_ = -1;
    bool filmBackward_ = false;  // (the settle stage's film playing back)
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    static bool same(const Rect& a, const Rect& b);
#endif
};

// The blocking game (sparring), in game 14: the opponent's clips are picked by weight, one after another; a clip that
// is an attack has a place it aims at. The player guards a place by holding the pointer over it, or by clicking it
// where the record says so; the guarded place shows the sheet's guard box, faded in and out over the record's two times
// as the guard comes and goes, and the pointer is the record's own while a place is guarded. At the strike frame the
// guard is judged: on the place aimed at, a full block; on a place whose neighbors include the one aimed at, a partial
// one; otherwise a hit. The outcome's picture of the sheet shows on the aimed place, fading in, for 800 ms, then fades
// out (and a guard by click may then be dropped, where the record says so); its sounds play; the place's amounts for it
// go to two values of the game's table (the opponent's and the player's) a point at a time, one point every so many
// ticks of 20 ms as the record says, and the scene's own records act on those values; the record itself never ends.
// Nothing jolts the view. A move's wind-up sound plays at its frame; at its pause frame the film stops for a time drawn
// between the record's two (the lower included, the upper not), then the attack sound plays and the film goes on to its
// strike. The clip list's keyed names (negative weights) are taken as the original takes them; see nextClip.
class BlockingPuzzle : public Puzzle {
public:
    // (In game 14: the clip list's reader ends the game when its weights mix -1 with others, or, without -1, do not
    // come to exactly 100. Game 14's one record of the kind has neither.)
    void readWith(In& in, Engine& e) override {
        read(in);
        std::vector<int16_t> weights;
        for (const Pick& k : picks_) {
            if (k.weight >= -1) weights.push_back(k.weight);
        }
        const bool anyEqual = std::find(weights.begin(), weights.end(), int16_t(-1)) != weights.end();
        int32_t total = 0;
        for (int16_t w : weights) total += w;
        if (anyEqual && std::any_of(weights.begin(), weights.end(), [](int16_t w) { return w != -1; })) {
            e.endProgram("the blocking game's clip list mixes -1 with other weights");
        } else if (!weights.empty() && !anyEqual && total != 100) {
            e.endProgram("the blocking game's clip weights total " + std::to_string(total) + ", not 100");
        }
    }
    void read(In& in) override {
        opponentValue_ = in.s16();
        playerValue_ = in.s16();
        drainTicks_ = in.s16();
        guardShape_ = in.s16();
        byClick_ = in.u8() == 0;
        dropAfter_ = in.u8() != 0;
        image_ = in.name();
        for (Rect& r : sheetArt_) r = in.rect();  // the guard box, then the full block, the partial block, the hit
        boxArt_ = sheetArt_[0];
        fadeInMs_ = in.u32();
        fadeOutMs_ = in.u32();
        in.skip(2);  // the film's layer
        in.rect();
        filmAt_ = in.rect();
        // (In game 15, the same class: the sound sets' caption mode; at 3 their words are not shown.)
        captionMode_ = in.u8();
        fullSounds_.read(in);
        partSounds_.read(in);
        hitSounds_.read(in);
        places_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Place& p : places_) {
            p.id = in.u8();
            p.area = in.rect();
            for (std::array<int16_t, 2>& v : p.amounts) v = {in.s16(), in.s16()};  // base, full, hit, partial
            p.next.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (int16_t& n : p.next) n = in.s16();
        }
        first_ = readClip(in);
        picks_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Pick& k : picks_) {
            k.name = in.name();
            k.weight = in.s16();
        }
        moves_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Move& m : moves_) {
            m.place = in.s16();
            m.windFrame = in.s16();
            m.windUp.read(in);
            m.pauseFrame = in.s16();
            m.pauseMin = in.s16();
            m.pauseMax = in.s16();
            m.attack.read(in);
            m.strikeFrame = in.s16();
            m.clip = readClip(in);
            // (In games 14 and 15: the move's clip is a sequence of the film's, with its own list of what follows it,
            // read as the first clip's.)
            m.follow.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Pick& k : m.follow) {
                k.name = in.name();
                k.weight = in.s16();
            }
        }
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (opponentValue_ != 0xFF) e.setValue(size_t(opponentValue_), 0);
            if (playerValue_ != 0xFF) e.setValue(size_t(playerValue_), 0);
            state = State::Run;
            nextClip(e);
        }
        int32_t x = 0, y = 0;
        const uint32_t now = e.totalTimeMs();
        if (!byClick_) {
            // (The place guarded is kept while the pointer stays in it; else the first that holds the pointer.)
            const Place* kept = placeOf(guarding_);
            const bool over = e.pointerInView(x, y);
            if (!(over && kept && kept->area.contains(x, y))) {
                uint8_t placeUnderPointer = 0;
                for (const Place& p : places_) {
                    if (over && placeUnderPointer == 0 && !p.area.empty() && p.area.contains(x, y)) placeUnderPointer = p.id;
                }
                guard(placeUnderPointer);
            }
        }
        tickFades(now);
        drain(e, now);
        if (!film_) {
            nextClip(e);
            if (!film_) return;
        }
        if (paused_ && now - pauseStartMs_ >= pauseMs_) {  // (the pause over: the attack, and the film goes on)
            paused_ = false;
            startMs_ += pauseMs_;
            moves_[size_t(move_)].attack.play(e);
        }
        const uint32_t frame = paused_ ? pausedFrame_ : (now - startMs_) / std::max<uint32_t>(film_->frameTimeMs(), 1);
        if (move_ >= 0) {
            const Move& m = moves_[size_t(move_)];
            if (!windDone_ && int32_t(frame) >= m.windFrame) {
                windDone_ = true;
                m.windUp.play(e);
            }
            if (!pauseDone_ && int32_t(frame) >= m.pauseFrame) {
                pauseDone_ = true;
                pauseMs_ = uint32_t(std::max<int16_t>(m.pauseMin, 0));
                if (m.pauseMax > m.pauseMin) pauseMs_ += uint32_t(krol::UniformInt<int32_t>(0, m.pauseMax - m.pauseMin - 1)(e.random()));
                paused_ = true;
                pauseStartMs_ = now;
                pausedFrame_ = frame;
            }
        }
        if (move_ >= 0 && !struck_ && !paused_ && int32_t(frame) >= moves_[size_t(move_)].strikeFrame) strike(e);
        if (frame >= film_->frameCount()) {
            nextClip(e);
            return;
        }
        draw(e, frame);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        (void)x, (void)y;
        if (state != State::Run || guarding_ == 0) return -1;
        return guardShape_;
    }
    bool partShapeUntranslated() const override { return true; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        (void)e;
        if (state != State::Run || !byClick_) return false;
        for (const Place& p : places_) {
            if (!p.area.empty() && p.area.contains(x, y)) {
                guard(p.id);
                return true;
            }
        }
        return false;
    }

private:
    struct Clip {
        std::string name;
    };
    struct Place {
        uint8_t id = 0;
        Rect area;
        std::array<std::array<int16_t, 2>, 4> amounts{};  // what the opponent and the player take:
                                                          // base, full, hit, partial
        std::vector<int16_t> next;
    };
    struct Pick {
        std::string name;
        int16_t weight = 0;
    };
    struct Move {
        int16_t place = 0, strikeFrame = 0, windFrame = 0, pauseFrame = 0, pauseMin = 0, pauseMax = 0;
        SpokenSoundBlock windUp, attack;
        Clip clip;
        std::vector<Pick> follow;  // what follows the move's clip (in game 14's record: the milling clip, 100)
    };
    static Clip readClip(In& in) {
        Clip c;
        c.name = in.name();
        // (In games 14 and 15: the film's sequence fields, its first and last frame, its rest's least and most time and
        // the rest's chance. Every clip of game 14's one record has the whole film (first 65535, last 65534) and no
        // rest (0, 0, 0), so they change nothing and are not kept.)
        in.skip(2 + 2 + 4 + 4 + 1);
        return c;
    }
    const Place* placeOf(int id) const {
        for (const Place& p : places_) {
            if (p.id == id) return &p;
        }
        return nullptr;
    }
    void nextClip(Engine& e) {
        struck_ = false;
        // (In games 14 and 15: what follows is picked from the list of the clip that ended, a move's own or the first
        // clip's.)
        const std::vector<Pick>& list = move_ >= 0 && size_t(move_) < moves_.size() ? moves_[size_t(move_)].follow : picks_;
        move_ = -1;
        windDone_ = pauseDone_ = paused_ = false;
        std::string pick = first_.name;
        // As in the original (game 14): a name listed under the key -5 is played while sound channel 12 plays, one
        // under -4 while channel 13 plays (the record lists its milling clip so: the opponent does not attack while
        // those sounds play); otherwise a roll of 0 to 99 against the weights' running totals, the first total above
        // the roll taken; with weights of -1, each an equal share of 100 (100 / count, the last up to 100). (The keys
        // -2 and -3, which the original takes first on a test of the pointer against the film's frame, are in none of
        // the game's records, so no play of game 14 reaches them and
        // they are left out here.)
        const auto keyed = [&](int16_t key) -> const Pick* {
            for (const Pick& k : list) {
                if (k.weight == key) return &k;
            }
            return nullptr;
        };
        const Pick* special = nullptr;
        if (const Pick* k = keyed(-5); k && e.soundPlaying(12)) special = k;
        else if (const Pick* k4 = keyed(-4); k4 && e.soundPlaying(13)) special = k4;
        if (special) {
            pick = special->name;
        } else {
            std::vector<const Pick*> weighted;
            for (const Pick& k : list) {
                if (k.weight >= -1) weighted.push_back(&k);
            }
            if (!weighted.empty()) {
                const int32_t roll = krol::UniformInt<int32_t>(0, 99)(e.random());
                int32_t sum = 0;
                for (size_t i = 0; i < weighted.size(); ++i) {
                    const int16_t w = weighted[i]->weight;
                    sum = w == -1 ? (i + 1 == weighted.size() ? 100 : sum + 100 / int32_t(weighted.size())) : sum + w;
                    if (sum > roll) {
                        pick = weighted[i]->name;
                        break;
                    }
                }
            }
        }
        film_.reset();
        try {
            film_ = e.resources().video(pick);
        } catch (const Error& ex) {
            e.log("blocking: film " + pick + " could not be opened: " + ex.what());
        }
        if (!film_ || film_->frameCount() == 0) {
            e.log("blocking: film " + pick + " has nothing to play");
            film_.reset();
            return;
        }
        e.log("blocking: " + pick);
        startMs_ = e.totalTimeMs();
        shown_ = -1;
        for (size_t i = 0; i < moves_.size(); ++i) {
            if (!moves_[i].clip.name.empty() && lowerAscii(moves_[i].clip.name) == lowerAscii(pick)) move_ = int(i);
        }
    }
    void strike(Engine& e) {
        struck_ = true;
        const Move& m = moves_[size_t(move_)];
        const Place* aimed = placeOf(m.place);
        int kind = 2;  // a hit (the amounts' order: base, full, hit, partial)
        int32_t toOpponent = 0, toPlayer = 0;
        if (aimed) {
            toOpponent += aimed->amounts[0][0];
            toPlayer += aimed->amounts[0][1];
            if (guarding_ == m.place) {
                kind = 1;
            } else if (const Place* guard = placeOf(guarding_)) {
                if (std::find(guard->next.begin(), guard->next.end(), m.place) != guard->next.end()) kind = 3;
            }
            toOpponent += aimed->amounts[size_t(kind)][0];
            toPlayer += aimed->amounts[size_t(kind)][1];
        }
        pendingOpponent_ += toOpponent;
        pendingPlayer_ += toPlayer;
        (kind == 1 ? fullSounds_ : kind == 3 ? partSounds_ : hitSounds_).play(e, captionMode_ != 3);
        // The outcome's picture of the sheet: 1 full, 2 partial, 3 hit.
        if (aimed) {
            result_ = kind == 1 ? 1 : kind == 3 ? 2 : 3;
            resultPlace_ = aimed->id;
            resultAtMs_ = e.totalTimeMs();
            resultLevel_ = 0;
        }
    }
    // The guard moves to another place (0: none): the old one's box fades out, the new one's in.
    void guard(uint8_t id) {
        if (id == guarding_) return;
        guarding_ = id;
    }
    void tickFades(uint32_t now) {
        const uint32_t dt = lastFadeMs_ == 0 ? 0 : now - lastFadeMs_;
        lastFadeMs_ = now;
        const auto step = [&](double& level, bool up) {
            if (up) level = fadeInMs_ == 0 ? 1.0 : std::min(1.0, level + double(dt) / double(fadeInMs_));
            else level = fadeOutMs_ == 0 ? 0.0 : std::max(0.0, level - double(dt) / double(fadeOutMs_));
        };
        if (levels_.size() != places_.size()) levels_.assign(places_.size(), 0.0);
        for (size_t i = 0; i < places_.size(); ++i) step(levels_[i], places_[i].id == guarding_ && guarding_ != 0);
        if (result_ != 0) {
            const bool shown = now - resultAtMs_ < kResultMs;
            const bool wasShown = resultLevel_ > 0 || shown;
            step(resultLevel_, shown);
            if (!shown && wasShown && resultLevel_ <= 0) {
                result_ = 0;
                if (byClick_ && dropAfter_) guard(0);
            }
        }
    }
    // A point of each amount owed moves into its value every so many ticks of 20 ms.
    void drain(Engine& e, uint32_t now) {
        const uint32_t ticks = lastDrainMs_ == 0 ? 0 : (now - lastDrainMs_ + drainCarry_) / 20;
        drainCarry_ = lastDrainMs_ == 0 ? 0 : (now - lastDrainMs_ + drainCarry_) % 20;
        lastDrainMs_ = now;
        if (pendingOpponent_ == 0 && pendingPlayer_ == 0) {
            drainTicksGone_ = 0;
            return;
        }
        drainTicksGone_ += ticks;
        const uint32_t every = uint32_t(std::max<int16_t>(drainTicks_, 1));
        const auto add = [&](int16_t which, int32_t by) {
            if (which == 0xFF || which < 0) return;
            const double was = e.value(size_t(which));
            e.setValue(size_t(which), (was == kNoValue ? 0 : was) + by);
        };
        while (drainTicksGone_ >= every && (pendingOpponent_ != 0 || pendingPlayer_ != 0)) {
            drainTicksGone_ -= every;
            const std::array<std::pair<int32_t*, int16_t>, 2> owed{{{&pendingOpponent_, opponentValue_}, {&pendingPlayer_, playerValue_}}};
            for (const auto& [pending, which] : owed) {
                if (*pending == 0) continue;
                const int32_t one = *pending > 0 ? 1 : -1;
                *pending -= one;
                add(which, one);
            }
        }
    }
    std::shared_ptr<const Surface> faded(Engine& e, size_t art, double level) {
        const int alpha = std::clamp(int(std::lround(level * 255.0)), 0, 255);
        auto& made = fadedArt_[art * 256 + size_t(alpha)];
        if (made) return made;
        if (!sheet_) sheet_ = e.resources().image(image_);
        made = fadedPiece(*sheet_, sheetArt_[art], uint32_t(alpha));
        return made;
    }
    void draw(Engine& e, uint32_t frame) {
        if (!e.drawing() || !film_) return;
        if (int64_t(frame) != shown_) {
            try {
                picture_ = std::make_shared<const Surface>(toSurface(film_->frame(frame), true));
                shown_ = frame;
            } catch (const Error&) {
                film_.reset();
                return;
            }
        }
        if (picture_) e.draw({kPuzzleZ, picture_, picture_->bounds(), filmAt_.left, filmAt_.top});
        if (!e.resources().has(image_)) return;
        for (size_t i = 0; i < places_.size() && i < levels_.size(); ++i) {
            if (levels_[i] <= 0 || places_[i].area.empty() || sheetArt_[0].empty()) continue;
            const auto box = faded(e, 0, levels_[i]);
            e.draw({kPuzzleZ + 1, box, box->bounds(), places_[i].area.left, places_[i].area.top});
        }
        if (result_ != 0 && resultLevel_ > 0 && !sheetArt_[size_t(result_)].empty()) {
            if (const Place* p = placeOf(resultPlace_)) {
                const auto shown = faded(e, size_t(result_), resultLevel_);
                e.draw({kPuzzleZ + 2, shown, shown->bounds(), p->area.left, p->area.top});
            }
        }
    }

    int16_t opponentValue_ = 0xFF, playerValue_ = 0xFF;
    std::string image_;
    Rect boxArt_, filmAt_;
    SpokenSoundBlock fullSounds_, partSounds_, hitSounds_;
    uint8_t captionMode_ = 0;  // (3: the sound sets' words are not shown)
    std::vector<Place> places_;
    Clip first_;
    std::vector<Pick> picks_;
    std::vector<Move> moves_;
    std::unique_ptr<Video> film_;
    std::shared_ptr<const Surface> picture_, sheet_;
    std::array<Rect, 4> sheetArt_{};
    std::map<size_t, std::shared_ptr<const Surface>> fadedArt_;  // by the sheet's picture and strength, as made
    int16_t drainTicks_ = 1, guardShape_ = 0;
    bool byClick_ = false, dropAfter_ = false;
    uint32_t fadeInMs_ = 0, fadeOutMs_ = 0, lastFadeMs_ = 0, lastDrainMs_ = 0, drainCarry_ = 0, drainTicksGone_ = 0;
    std::vector<double> levels_;  // each place's guard box, from 0 (not shown) to 1
    int result_ = 0;              // the outcome shown: 1 full, 2 partial, 3 hit; 0 none
    uint8_t resultPlace_ = 0;
    uint32_t resultAtMs_ = 0;
    double resultLevel_ = 0;
    int32_t pendingOpponent_ = 0, pendingPlayer_ = 0;
    static constexpr uint32_t kResultMs = 800;
    uint32_t startMs_ = 0;
    int64_t shown_ = -1;
    int move_ = -1;
    uint8_t guarding_ = 0;
    bool struck_ = false, windDone_ = false, pauseDone_ = false, paused_ = false;
    uint32_t pauseMs_ = 0, pauseStartMs_ = 0, pausedFrame_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Fishing (type 193), as in the original. Kinds of catch (fish, and junk), each with whether the line too
// can catch it, its least and most speed, its film (frames of a picture), the area of its frame that takes the hook,
// and its outcome; bands of water, each with its least and most wait between spawns and the share of each kind it
// spawns; the pointer; and the line: its picture and part (a strip with the hook at its foot), its pull, the hook's
// point and the line's two ends within the strip, the channel it hangs in, where it starts, an offset for aiming, its
// reel sound, the height above which it is out of the water, and the outcome of drawing it out.
// A band spawns when its wait (by chance between its least and most seconds) has gone: one kind by its shares,
// crossing the screen one way or the other (by chance) along a Hermite curve through its band, with zero to three
// points between the ends at even steps, each at a height by chance in the band and with a speed by chance between
// the kind's least and most (its tangent); a kind swimming leftward is drawn mirrored. Its film runs at 15 frames a
// second at its least speed, faster as it swims faster. A click aims the hook at the point clicked (kept within the
// channel's sides and bottom): it stops, the reel sounds, and it accelerates by the line's pull toward the aim, and
// stops there. Each tick, a kind whose hook area holds the hook's point, or (where the line can catch it) whose
// hook area the line crosses, is caught: its outcome (flag, sound, scene) at once. The first caught, in the order of
// the kinds' names, counts. A hook drawn above the record's height ends the puzzle with the line's outcome.
class FishingPuzzle : public Puzzle {
public:
    void read(In& in) override {
        kinds_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Kind& k : kinds_) {
            k.name = in.name();
            k.lineCatches = in.u8() == 1;
            k.slowest = in.f32();
            k.fastest = in.f32();
            k.image = in.name();
            k.frames.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : k.frames) r = in.rect();
            k.hook = in.rect();
            if (!k.frames.empty()) {
                k.hook.left -= k.frames[0].left, k.hook.right -= k.frames[0].left;
                k.hook.top -= k.frames[0].top, k.hook.bottom -= k.frames[0].top;
            }
            k.outcome = readEnding(in);
        }
        bands_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Band& b : bands_) {
            b.area = in.rect();
            b.shortest = in.f32();
            b.longest = in.f32();
            b.spawns.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (auto& s : b.spawns) {
                s.first = in.name();
                s.second = in.s32();
            }
        }
        shape_ = in.u16();
        line_.image = in.name();
        line_.pull = in.f32() / 50.0f;
        line_.part = in.rect();
        line_.hookX = in.s32() - line_.part.left;
        line_.hookY = in.s32() - line_.part.top;
        line_.topX = in.s32();
        line_.topY = in.s32();
        line_.footX = in.s32();
        line_.footY = in.s32();
        line_.channel = in.rect();
        line_.start = in.rect();
        line_.aimX = in.s32();
        line_.aimY = in.s32();
        line_.reel.read(in);
        line_.outY = in.s32();
        line_.out = readEnding(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t, int32_t) const override { return state == State::Run ? shape_ : -1; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        aimAt(hook_, x, y);
        line_.reel.play(e);
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!line_.image.empty() && e.resources().has(line_.image)) linePicture_ = e.resources().image(line_.image);
            for (Kind& k : kinds_) {
                if (!k.image.empty() && e.resources().has(k.image)) {
                    k.picture = e.resources().image(k.image);
                    k.mirrored = mirror(*k.picture);
                }
            }
            for (Band& b : bands_) restart(e, b);
            hook_ = Hook{};
            hook_.x = float(line_.start.left);
            hook_.y = float(line_.start.bottom - line_.part.height());
            hook_.aimX = int32_t(hook_.x);
            hook_.aimY = int32_t(hook_.y);
            fish_.clear();
            lastMs_ = e.totalTimeMs();
            state = State::Run;
        }
        if (state != State::Run) return;
        const uint32_t now = e.totalTimeMs();
        const int32_t ticks = int32_t((now - lastMs_) / kTickMs);
        lastMs_ += uint32_t(ticks) * kTickMs;
        if (ticks > 0 && step(e, ticks)) return;
        draw(e);
    }

private:
    static constexpr uint32_t kTickMs = 20;
    struct Kind {
        std::string name, image;
        bool lineCatches = false;
        float slowest = 0, fastest = 0;
        std::vector<Rect> frames;
        Rect hook;
        SoundedEnding outcome;
        std::shared_ptr<const Surface> picture, mirrored;
    };
    struct Band {
        Rect area;
        float shortest = 0, longest = 0;
        std::vector<std::pair<std::string, int32_t>> spawns;
        int32_t waited = 0;
        float wait = 0;
    };
    struct Point {
        float x = 0, y = 0, tx = 0, ty = 0;
        int32_t ticks = 0;  // (to come here from the point before)
    };
    struct Swimmer {
        int kind = 0;
        bool leftward = false, done = false;
        std::vector<Point> path;
        int32_t along = 0;
        float x = 0, y = 0;
        float filmTime = 0, filmLength = 1, fps = 15;
    };
    struct Hook {
        float x = 0, y = 0, vx = 0, vy = 0, ax = 0, ay = 0;
        int32_t aimX = 0, aimY = 0;
    };
    struct Line {
        std::string image;
        float pull = 0;
        Rect part;
        int32_t hookX = 0, hookY = 0, topX = 0, topY = 0, footX = 0, footY = 0;
        Rect channel, start;
        int32_t aimX = 0, aimY = 0;
        SpokenSoundBlock reel;
        int32_t outY = 0;
        SoundedEnding out;
    };

    static std::shared_ptr<const Surface> mirror(const Surface& s) {
        auto m = std::make_shared<Surface>(s.width, s.height);
        for (int32_t y = 0; y < s.height; ++y) {
            for (int32_t x = 0; x < s.width; ++x) m->pixels[size_t(y * s.width + (s.width - 1 - x))] = s.pixels[size_t(y * s.width + x)];
        }
        return m;
    }
    static float chance(Engine& e) { return float(krol::UniformInt<int>(0, 32767)(e.random())) / 32767.0f; }
    void restart(Engine& e, Band& b) {
        b.waited = 0;
        b.wait = b.shortest + chance(e) * (b.longest - b.shortest);
    }
    int kindNamed(const std::string& name) const {
        for (size_t i = 0; i < kinds_.size(); ++i) {
            if (kinds_[i].name == name) return int(i);
        }
        return -1;
    }
    const Rect& frameOf(const Swimmer& f) const {
        const Kind& k = kinds_[size_t(f.kind)];
        const size_t n = k.frames.size();
        const size_t i = n == 0 ? 0 : std::min(n - 1, size_t(float(n) * f.filmTime / std::max(f.filmLength, 1e-6f)));
        static const Rect none;
        return n == 0 ? none : k.frames[i];
    }
    // A point of the path: at a height by chance in the band (the fish's middle in it), with its speed as its tangent.
    Point pointIn(Engine& e, const Band& b, const Kind& k) const {
        Point p;
        const int32_t h = k.frames.empty() ? 0 : k.frames[0].height();
        const int32_t span = std::max(b.area.bottom - b.area.top, 1);
        p.y = float(b.area.top - h / 2 + krol::UniformInt<int32_t>(0, span - 1)(e.random()));
        p.tx = (k.slowest + chance(e) * (k.fastest - k.slowest)) * float(10.0 / 3.0);
        return p;
    }
    void spawn(Engine& e, Band& b) {
        const int roll = krol::UniformInt<int>(0, 99)(e.random());
        int sum = 0, kind = -1;
        for (const auto& s : b.spawns) {
            sum += s.second;
            if (roll < sum) {
                kind = kindNamed(s.first);
                break;
            }
        }
        if (kind < 0) return;
        const Kind& k = kinds_[size_t(kind)];
        Swimmer f;
        f.kind = kind;
        const int32_t w = k.frames.empty() ? 0 : k.frames[0].width();
        const int between = krol::UniformInt<int>(0, 3)(e.random());
        const float stepX = float(b.area.right - b.area.left) / (float(between) + 1e-5f);
        f.leftward = krol::UniformInt<int>(0, 1)(e.random()) != 0;
        if (!f.leftward) {
            Point p = pointIn(e, b, k);
            p.x = float(b.area.left - w - 1);
            f.path.push_back(p);
            for (int i = 0; i < between; ++i) {
                p = pointIn(e, b, k);
                p.x = stepX * 0.5f + float(i) * stepX;
                f.path.push_back(p);
            }
            p = pointIn(e, b, k);
            p.x = float(b.area.right + 1);
            f.path.push_back(p);
        } else {
            Point p = pointIn(e, b, k);
            p.tx = -p.tx;
            p.x = float(b.area.right + w + 1);
            f.path.push_back(p);
            for (int i = between; i > 0; --i) {
                p = pointIn(e, b, k);
                p.tx = -p.tx;
                p.x = float(i) * stepX - stepX * 0.5f;
                f.path.push_back(p);
            }
            p = pointIn(e, b, k);
            p.tx = -p.tx;
            p.x = float(b.area.left - 1);
            f.path.push_back(p);
        }
        for (size_t i = 1; i < f.path.size(); ++i) {
            Point& a = f.path[i - 1];
            Point& c = f.path[i];
            const double d = std::hypot(double(c.x - a.x), double(c.y - a.y));
            const double v = std::fabs(double(c.tx + a.tx) * 0.5);
            c.ticks = v > 0 ? int32_t(d / v * 50.0 * (10.0 / 3.0)) : 1;
        }
        f.filmLength = k.frames.empty() ? 1.0f : float(k.frames.size()) / 15.0f;
        f.done = swim(f, 1);
        fish_.push_back(f);
    }
    static void hermite(const Point& a, const Point& b, float s, float& x, float& y) {
        const float s2 = s * s, s3 = s2 * s;
        const float h1 = 2 * s3 - 3 * s2 + 1, h2 = s3 - 2 * s2 + s, h3 = -2 * s3 + 3 * s2, h4 = s3 - s2;
        x = h1 * a.x + h2 * a.tx + h3 * b.x + h4 * b.tx;
        y = h1 * a.y + h2 * a.ty + h3 * b.y + h4 * b.ty;
    }
    // The original's swimming: along the curve by the ticks gone; the film's rate kept to the speed; true once the
    // path has run out.
    bool swim(Swimmer& f, int32_t ticks) const {
        if (f.path.size() < 2) return true;
        float px = 0, py = 0;
        hermite(f.path[0], f.path[1], float(f.along) / float(std::max(f.path[1].ticks, 1)), px, py);
        f.along += ticks;
        while (f.along >= f.path[1].ticks) {
            f.along -= f.path[1].ticks;
            f.path.erase(f.path.begin());
            if (f.path.size() < 2) return true;
        }
        hermite(f.path[0], f.path[1], float(f.along) / float(std::max(f.path[1].ticks, 1)), f.x, f.y);
        const Kind& k = kinds_[size_t(f.kind)];
        const float moved = std::hypot(f.x - px, f.y - py);
        const float fps = k.slowest > 0 ? moved / k.slowest * (50.0f / float(ticks)) * 15.0f : 15.0f;
        // (The film keeps its place in its loop as its rate changes.)
        const float length = k.frames.empty() || fps <= 0 ? f.filmLength : float(k.frames.size()) / fps;
        if (f.filmLength > 0) f.filmTime = f.filmTime / f.filmLength * length;
        f.filmLength = length;
        f.filmTime += float(ticks) / 50.0f;
        if (f.filmLength > 0) f.filmTime = std::fmod(f.filmTime, f.filmLength);
        return false;
    }
    // A kind's hook area on the screen (mirrored about the fish's place when it swims leftward).
    Rect hookArea(const Swimmer& f) const {
        const Rect& r = kinds_[size_t(f.kind)].hook;
        const int32_t x = int32_t(std::lround(f.x)), y = int32_t(std::lround(f.y));
        if (!f.leftward) return {x + r.left, y + r.top, x + r.right, y + r.bottom};
        return {x - r.right, y + r.top, x - r.left, y + r.bottom};
    }
    void aimAt(Hook& h, int32_t x, int32_t y) const {
        h.vx = h.vy = 0;
        int32_t left = line_.aimX - line_.hookX + x, top = line_.aimY - line_.hookY + y;
        int32_t right = left + line_.part.width(), bottom = top + line_.part.height();
        const int32_t inLeft = std::max(0, line_.channel.left - left);
        left += inLeft, right += inLeft;
        left -= std::max(0, right - line_.channel.right);
        top -= std::max(0, bottom - line_.channel.bottom);
        h.aimX = left;
        h.aimY = top;
        float dx = float(left) - h.x, dy = float(top) - h.y;
        const float n = std::hypot(dx, dy);
        if (n > 0) dx /= n, dy /= n;
        h.ax = dx * line_.pull;
        h.ay = dy * line_.pull;
    }
    // The original's line: speeding up toward the aim; stopping there if the next step would pass it.
    void moveHook(Hook& h, int32_t ticks) const {
        if (std::hypot(h.vx, h.vy) < 0.001f && std::hypot(h.ax, h.ay) < 0.001f) return;
        h.vx += h.ax * float(ticks);
        h.vy += h.ay * float(ticks);
        const float nx = h.x + h.vx, ny = h.y + h.vy;
        const double before = std::hypot(double(float(h.aimX) - h.x), double(float(h.aimY) - h.y));
        const double after = std::hypot(double(float(h.aimX) - nx), double(float(h.aimY) - ny));
        if (before >= after) {
            h.x = nx, h.y = ny;
        } else {
            h.x = float(h.aimX), h.y = float(h.aimY);
            h.vx = h.vy = h.ax = h.ay = 0;
        }
    }
    static bool crosses(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
        const auto side = [](float px, float py, float qx, float qy, float rx, float ry) { return (qx - px) * (ry - py) - (qy - py) * (rx - px); };
        const float d1 = side(cx, cy, dx, dy, ax, ay), d2 = side(cx, cy, dx, dy, bx, by);
        const float d3 = side(ax, ay, bx, by, cx, cy), d4 = side(ax, ay, bx, by, dx, dy);
        return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
    }
    // The first fish caught, in the order of the kinds' names, or -1.
    int caughtBy(const Hook& h, const std::vector<Swimmer>& fish) const {
        const int32_t px = int32_t(std::lround(h.x + float(line_.hookX))), py = int32_t(std::lround(h.y + float(line_.hookY)));
        const float topX = h.x + float(line_.topX - line_.part.left), topY = h.y + float(line_.topY - line_.part.top);
        const float footX = h.x + float(line_.footX - line_.part.left), footY = h.y + float(line_.footY - line_.part.top);
        int best = -1;
        for (size_t i = 0; i < fish.size(); ++i) {
            const Swimmer& f = fish[i];
            if (f.done) continue;
            const Rect r = hookArea(f);
            bool caught = px >= r.left && px <= r.right && py >= r.top && py <= r.bottom;
            if (!caught && kinds_[size_t(f.kind)].lineCatches) {
                const float l = float(r.left), t = float(r.top), rr = float(r.right), b = float(r.bottom);
                caught = crosses(topX, topY, footX, footY, l, t, rr, t) || crosses(topX, topY, footX, footY, rr, t, rr, b) ||
                         crosses(topX, topY, footX, footY, rr, b, l, b) || crosses(topX, topY, footX, footY, l, b, l, t);
            }
            if (caught && (best < 0 || kinds_[size_t(f.kind)].name < kinds_[size_t(fish[size_t(best)].kind)].name)) best = int(i);
        }
        return best;
    }
    bool step(Engine& e, int32_t ticks) {
        moveHook(hook_, ticks);
        if (int32_t(hook_.y) + line_.hookY < line_.outY) {
            end(e, line_.out);
            return true;
        }
        for (Swimmer& f : fish_) {
            if (!f.done) f.done = swim(f, ticks);
        }
        const int caught = caughtBy(hook_, fish_);
        if (caught >= 0) {
            end(e, kinds_[size_t(fish_[size_t(caught)].kind)].outcome);
            return true;
        }
        fish_.erase(std::remove_if(fish_.begin(), fish_.end(), [](const Swimmer& f) { return f.done; }), fish_.end());
        for (Band& b : bands_) {
            b.waited += ticks;
            if (float(b.waited) / 50.0f >= b.wait) {
                restart(e, b);
                spawn(e, b);
            }
        }
        return false;
    }
    void end(Engine& e, const SoundedEnding& o) {
        e.setFlag(o.flag);
        o.sound.play(e);
        e.changeScene(o.change);
        finish();
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (linePicture_) e.draw({kPuzzleZ, linePicture_, line_.part, int32_t(hook_.x), int32_t(hook_.y)});
        // Smaller kinds first, larger over them (as the original orders them by the size of their first frame).
        std::vector<size_t> order(kinds_.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        const auto area = [&](size_t i) { return kinds_[i].frames.empty() ? 0 : kinds_[i].frames[0].width() * kinds_[i].frames[0].height(); };
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return area(a) < area(b); });
        for (size_t kind : order) {
            const Kind& k = kinds_[kind];
            for (const Swimmer& f : fish_) {
                if (size_t(f.kind) != kind || f.done || !k.picture) continue;
                const Rect& src = frameOf(f);
                const int32_t x = int32_t(std::lround(f.x)), y = int32_t(std::lround(f.y));
                if (!f.leftward) {
                    e.draw({kPuzzleZ + 1, k.picture, src, x, y});
                } else {
                    const Rect m{k.picture->width - src.right, src.top, k.picture->width - src.left, src.bottom};
                    e.draw({kPuzzleZ + 1, k.mirrored, m, x - src.width(), y});
                }
            }
        }
    }

    std::vector<Kind> kinds_;
    std::vector<Band> bands_;
    int32_t shape_ = 0;
    Line line_;
    ExitZones exits_;
    std::shared_ptr<const Surface> linePicture_;
    Hook hook_;
    std::vector<Swimmer> fish_;
    uint32_t lastMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// Cooking (type 194), as in the original (its own names: foods, processors, plates, orders). A version
// string, the picture, the foods (each with the state it starts in of UnderDone, WellDone and OverDone, its least and
// most cooking time, a pointer, the pointer's spot, the bin it is taken from (if any), for each state the parts of
// the picture for the pointer, for a processor and for a plate, and its sound), then the foods made (the same, with
// no bin); the processors (for each food it takes, the food it makes and the foods that may go on it; whether it
// cooks; a pointer; and its places, each with where a food is put, where a topping is put and drawn, and where it is
// taken up); the plates (the open plate's picture, the area it covers, where it closes, where it is served, a tab's
// picture, the places of the tabs, for each food made where it is drawn on the open plate, four pointers, where the
// order slip is drawn, a font and color for the counts, a time, the sounds of a good and a bad order, the outcome of
// serving the last, and the plates, each with its order slip, whether its foods must be well done (else a flag is
// set when they are not), that flag, and its order: foods with how many (least and most, one picked by chance when
// the puzzle starts), each with the toppings it needs (as many as picked) and may have (between least and most), and
// flags a topping sets); the cookbook (its pages, where to turn back and on, open and close it, where it is drawn,
// four pointers, three sounds); the trash (an area and a sound); a pointer; and the fire's outcome.
//
// Play, as the original runs it. With a bin's food in hand, it is a source: what is made of it is a new food, and it
// stays in hand; any other food in hand is the food itself. A click: with the book open, it turns or closes it; on an
// open plate's tab... (see `tap`). Each tick, every food on a processor that cooks goes on cooking: a sound at each
// of its steps (its time, picked by chance between its least and most when it was made), and a state further; an
// overdone food that cooks another step starts the fire. A plate is served when each ordered food is on it as many
// times as picked, each with its needed toppings as many times as picked and the others within their bounds (and well
// done, where the plate asks); good or bad, the foods on it go; a good one goes and the cook says so, or with the last
// plate the outcome follows; a bad one draws the cook's complaint.
class CookingPuzzle : public Puzzle {
public:
    void read(In& in) override {
        version_ = in.name();
        image_ = in.name();
        for (int list = 0; list < 2; ++list) {
            const int16_t n = in.s16();
            for (int16_t i = 0; i < n; ++i) {
                Food f;
                f.name = in.name();
                const std::string state = in.name();
                f.start = state == "WellDone" ? 1 : state == "OverDone" ? 2 : 0;
                f.shortest = in.f32();
                f.longest = in.f32();
                f.shape = in.u16();
                f.spotX = in.s32();
                f.spotY = in.s32();
                f.bin = in.rect();
                for (auto& s : f.art) {
                    for (Rect& r : s) r = in.rect();
                }
                f.sound.readAlways(in);
                foods_.push_back(std::move(f));
            }
        }
        processors_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Processor& p : processors_) {
            p.makes.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Making& m : p.makes) {
                m.from = in.name();
                m.to = in.name();
                m.toppings.resize(size_t(std::max<int16_t>(in.s16(), 0)));
                for (std::string& t : m.toppings) t = in.name();
            }
            p.cooks = in.u8() == 1;
            p.shape = in.u16();
            p.places.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Place& pl : p.places) {
                pl.drop = in.rect();
                pl.top = in.rect();
                pl.take = in.rect();
            }
        }
        // The plates.
        boardImage_ = in.name();
        openArt_ = in.rect();
        openArea_ = in.rect();
        closeArea_ = in.rect();
        serveArea_ = in.rect();
        tabArt_ = in.rect();
        std::vector<Rect> tabs(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : tabs) r = in.rect();
        const int16_t foodsOnPlate = in.s16();
        for (int16_t i = 0; i < foodsOnPlate; ++i) {
            const std::string name = in.name();
            std::vector<Rect>& rs = plateSpots_[name];
            rs.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : rs) r = in.rect();
        }
        for (int32_t& s : boardShapes_) s = in.u16();
        slipPlace_ = in.rect();
        font_ = in.name();
        // (Four bytes, as in the original: alpha, red, green, blue.)
        const uint8_t a = in.u8(), rr = in.u8(), g = in.u8(), b = in.u8();
        color_ = (uint32_t(a) << 24) | (uint32_t(rr) << 16) | (uint32_t(g) << 8) | b;
        messageSeconds_ = in.f32();
        goodSound_.readAlways(in);
        badSound_.readAlways(in);
        served_ = readEnding(in);
        platesRead_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        if (platesRead_.size() > tabs.size()) throw Error("cooking: more plates than tabs");
        tabPlaces_ = tabs;
        for (Plate& p : platesRead_) {
            p.slip = in.rect();
            p.strict = in.u8() == 1;
            p.flag.label = in.s16();
            p.flag.value = in.u8();
            p.order.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Line& l : p.order) l = readLine(in);
        }
        // The cookbook.
        pages_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::string& s : pages_) s = in.name();
        backArea_ = in.rect();
        onArea_ = in.rect();
        openBookArea_ = in.rect();
        closeBookArea_ = in.rect();
        bookPlace_ = in.rect();
        bookArt_ = in.rect();
        for (int32_t& s : bookShapes_) s = in.u16();
        turnSound_.readAlways(in);
        openSound_.readAlways(in);
        closeSound_.readAlways(in);
        trash_ = in.rect();
        trashSound_.readAlways(in);
        heldShape_ = in.u16();
        fire_ = readEnding(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    // The pointer, in the order the original tries: a food in hand; the book open, over its closing, back and on areas
    // (nothing else then); a plate open, over its closing area or off it, over its bell, over a food on it (nothing
    // else then); a plate's tab; the book closed, over its opening area; then the bins and the processors.
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (held_) return heldShape_;
        if (bookOpen_) {
            if (closeBookArea_.contains(x, y)) return bookShapes_[3];
            if (!pages_.empty() && backArea_.contains(x, y)) return bookShapes_[0];
            if (!pages_.empty() && onArea_.contains(x, y)) return bookShapes_[1];
            return -1;
        }
        if (open_ >= 0 && size_t(open_) < plates_.size()) {
            if (closeArea_.contains(x, y) || !openArea_.contains(x, y)) return boardShapes_[1];
            if (serveArea_.contains(x, y)) return boardShapes_[2];
            const Plate& p = plates_[size_t(open_)];
            for (const auto& spots : plateSpots_) {
                for (const Rect& r : spots.second) {
                    if (!r.contains(x, y)) continue;
                    for (const auto& on : p.on) {
                        if (foods_[size_t(on->food)].name == spots.first) return boardShapes_[0];
                    }
                }
            }
            return -1;
        }
        for (const Plate& p : plates_) {
            if (p.tab.contains(x, y)) return boardShapes_[3];
        }
        if (openBookArea_.contains(x, y)) return bookShapes_[2];
        for (const Food& f : foods_) {
            if (!f.bin.empty() && f.bin.contains(x, y)) return f.shape;
        }
        for (size_t i = 0; i < processors_.size(); ++i) {
            for (size_t k = 0; k < processors_[i].places.size(); ++k) {
                if (slots_[i][k] && processors_[i].places[k].take.contains(x, y)) return processors_[i].shape;
            }
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override;
    bool rightTap(Engine& e, int32_t, int32_t) override {
        if (state != State::Run || !held_) return false;
        held_.reset();
        return true;
    }
    void execute(Engine& e) override;

private:
    static constexpr uint32_t kTickMs = 20;
    struct Food {
        std::string name;
        int start = 0;
        float shortest = 0, longest = 0;
        int32_t shape = 0, spotX = 0, spotY = 0;
        Rect bin;
        std::array<std::array<Rect, 3>, 3> art{};  // (by state: the pointer's part, a processor's, a plate's)
        SpokenSoundBlock sound;
    };
    struct Item {
        int food = 0;
        bool bin = false;  // (a bin's food in hand: a source)
        int state = 0;
        int32_t cooked = 0, step = 0;
        std::vector<std::shared_ptr<Item>> toppings;
    };
    using ItemRef = std::shared_ptr<Item>;
    struct Making {
        std::string from, to;
        std::vector<std::string> toppings;
    };
    struct Place {
        Rect drop, top, take;
    };
    struct Processor {
        std::vector<Making> makes;
        bool cooks = false;
        int32_t shape = 0;
        std::vector<Place> places;
    };
    struct Line {
        std::string food;
        int32_t least = 0, most = 0, picked = 0;
        Rect box;
        struct Extra {
            std::string food;
            Flag flag;
        };
        std::vector<Extra> extras;
        std::vector<Line> needs, mays;
    };
    struct Plate {
        Rect tab, slip;
        bool strict = false;
        Flag flag;
        std::vector<Line> order;
        std::vector<ItemRef> on;
    };

    static SoundedEnding readEnding(In& in) {
        SoundedEnding o;
        readSceneFrameFlag(in, o);
        o.sound.readAlways(in);
        return o;
    }
    static Line readLine(In& in) {
        Line l;
        l.food = in.name();
        l.least = in.s32();
        l.most = in.s32();
        l.box = in.rect();
        l.extras.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Line::Extra& x : l.extras) {
            x.food = in.name();
            x.flag.label = in.s16();
            x.flag.value = in.u8();
        }
        l.needs.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Line& c : l.needs) c = readLine(in);
        l.mays.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Line& c : l.mays) c = readLine(in);
        return l;
    }
    int foodNamed(const std::string& n) const {
        for (size_t i = 0; i < foods_.size(); ++i) {
            if (foods_[i].name == n) return int(i);
        }
        return -1;
    }
    void pickCounts(Engine& e, Line& l) {
        l.picked = l.most > l.least ? l.least + krol::UniformInt<int32_t>(0, l.most - l.least)(e.random()) : l.least;
        for (Line& c : l.needs) pickCounts(e, c);
        for (Line& c : l.mays) pickCounts(e, c);
    }
    // A new food of a kind, made of another (or of a bin's food): it takes that food's state, its toppings, and as
    // much of its cooking as it had done (as in the original).
    ItemRef make(Engine& e, int food, const Item* from) const {
        auto it = std::make_shared<Item>();
        it->food = food;
        const Food& f = foods_[size_t(food)];
        it->state = from ? from->state : f.start;
        it->step = int32_t((double(f.shortest) + double(chance(e)) * double(f.longest - f.shortest)) * 50.0);
        if (from && !from->bin) {
            if (from->step > 0) {
                const double done = double(from->cooked / from->step) + double(from->cooked % from->step) / double(from->step);
                it->cooked = int32_t(done * double(it->step));
            }
            for (const ItemRef& t : from->toppings) it->toppings.push_back(make(e, t->food, t.get()));
        }
        return it;
    }
    static float chance(Engine& e) { return float(krol::UniformInt<int>(0, 32767)(e.random())) / 32767.0f; }
    // The original's cooking of one food for some ticks: true if an overdone food went on cooking (the fire).
    bool cook(Engine& e, Item& it, int32_t ticks) const {
        const int32_t was = it.cooked, now = was + ticks;
        if (it.step > 0 && (now / it.step != was / it.step || was == 0)) {
            foods_[size_t(it.food)].sound.play(e);
            if (was > 0) {
                if (it.state == 2) return true;
                ++it.state;
            }
        }
        it.cooked = now;
        return false;
    }
    void dropHeld() { held_.reset(); }
    int countOf(const std::vector<ItemRef>& items, const std::string& food) const {
        int n = 0;
        for (const ItemRef& i : items) n += foods_[size_t(i->food)].name == food ? 1 : 0;
        return n;
    }
    // How a food matches an ordered line (as in the original): its doneness (where the plate is strict), each topping
    // needed or allowed, the needed ones as many times as picked and the allowed ones within bounds; the toppings'
    // flags are gathered.
    bool matches(const Item& it, const Line& l, bool strict, bool& allWell, std::vector<Flag>& flags) const {
        allWell = allWell && it.state == 1;
        if (it.state != 1 && strict) return false;
        std::map<std::string, int> needed, allowed;
        for (const ItemRef& t : it.toppings) {
            const std::string& name = foods_[size_t(t->food)].name;
            for (const Line::Extra& x : l.extras) {
                if (x.food == name) flags.push_back(x.flag);
            }
            const Line* need = nullptr;
            for (const Line& c : l.needs) need = c.food == name ? &c : need;
            const Line* may = nullptr;
            for (const Line& c : l.mays) may = c.food == name ? &c : may;
            if (need) {
                if (!matches(*t, *need, strict, allWell, flags)) return false;
                ++needed[name];
            } else if (may) {
                if (!matches(*t, *may, strict, allWell, flags)) return false;
                ++allowed[name];
            } else {
                return false;
            }
        }
        for (const Line& c : l.needs) {
            if (needed[c.food] != c.picked) return false;
        }
        for (const Line& c : l.mays) {
            if (allowed[c.food] < c.least || allowed[c.food] > c.most) return false;
        }
        return true;
    }
    bool serve(Engine& e, Plate& p) {
        bool good = true, allWell = true;
        std::vector<Flag> flags;
        for (const Line& l : p.order) {
            int n = 0;
            for (const ItemRef& i : p.on) {
                if (foods_[size_t(i->food)].name != l.food) continue;
                ++n;
                if (!matches(*i, l, !p.strict, allWell, flags)) good = false;
            }
            if (n != l.picked) good = false;
        }
        p.on.clear();
        if (!good) return false;
        if (!allWell && p.strict) e.setFlag(p.flag);
        for (const Flag& f : flags) e.setFlag(f);
        return true;
    }
    void end(Engine& e, const SoundedEnding& o) {
        e.setFlag(o.flag);
        o.sound.play(e);
        e.changeScene(o.change);
        finish();
    }
    void drawItem(Engine& e, const Item& it, const Rect& at, bool jitter, int32_t z) {
        const Rect& src = foods_[size_t(it.food)].art[size_t(it.state)][1];
        int32_t dx = 0, dy = 0;
        if (jitter) {
            dx = int32_t(chance(e) * 8.0f - 4.0f);
            dy = int32_t(chance(e) * 8.0f - 4.0f);
        }
        if (picture_ && !src.empty()) e.draw({z, picture_, src, at.left + dx, at.top + dy});
        std::set<std::string> seen;
        for (const ItemRef& t : it.toppings) {
            const std::string& name = foods_[size_t(t->food)].name;
            drawItem(e, *t, at, seen.count(name) > 0, z + 1);
            seen.insert(name);
        }
    }
    void drawCounts(Engine& e, const Line& l) {
        if (l.picked > 0) {
            auto text = std::make_shared<const Surface>(e.typesetNamed(std::to_string(l.picked), font_, l.box.width(), l.box.height(), 0, color_));
            e.draw({kPuzzleZ + 4, text, text->bounds(), l.box.left, l.box.top});
        }
        for (const Line& c : l.needs) drawCounts(e, c);
    }
    void draw(Engine& e);

    std::string version_, image_, boardImage_, font_;
    std::vector<Food> foods_;
    std::vector<Processor> processors_;
    Rect openArt_, openArea_, closeArea_, serveArea_, tabArt_, slipPlace_;
    std::vector<Rect> tabPlaces_;
    std::map<std::string, std::vector<Rect>> plateSpots_;
    std::array<int32_t, 4> boardShapes_{}, bookShapes_{};
    uint32_t color_ = 0xFFFFFFFFu;
    float messageSeconds_ = 0;
    SpokenSoundBlock goodSound_, badSound_, turnSound_, openSound_, closeSound_, trashSound_;
    // (In game 16: the good- or bad-order line's words stay up after its sound ends for the record's message seconds,
    // counted in the board's 20 ms steps, and are then taken down if they still show.)
    const SpokenSoundBlock* lineSaid_ = nullptr;  // the order line whose sound is playing, or whose pause runs
    std::string lineWords_;
    int32_t linePauseTicks_ = -1;  // -1 while its sound plays
    void sayLine(Engine& e, const SpokenSoundBlock& line) {
        if (line.names.empty()) return;
        const std::string& name = line.names.size() == 1 ? line.names[0] : line.names[size_t(krol::UniformInt<size_t>(0, line.names.size() - 1)(e.random()))];
        if (silentName(name)) return;
        e.playSound(name, line.channel, line.loops, line.volume);
        const std::string words = e.text(name);
        if (words.empty()) return;
        e.showText(Engine::TextKind::Spoken, words, true);
        lineSaid_ = &line;
        lineWords_ = words;
        linePauseTicks_ = -1;
    }
    void tickLine(Engine& e, int32_t ticks) {
        if (!lineSaid_) return;
        if (linePauseTicks_ < 0) {
            if (lineSaid_->playing(e)) return;
            linePauseTicks_ = int32_t(messageSeconds_ * 50.0f);
        }
        linePauseTicks_ -= ticks;
        if (linePauseTicks_ > 0) return;
        e.takeDownText(lineWords_);
        lineSaid_ = nullptr;
        lineWords_.clear();
    }
    SoundedEnding served_, fire_;
    std::vector<Plate> platesRead_, plates_;
    std::vector<std::string> pages_;
    Rect backArea_, onArea_, openBookArea_, closeBookArea_, bookPlace_, bookArt_, trash_;
    int32_t heldShape_ = 0;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_, boardPicture_;
    std::vector<std::shared_ptr<const Surface>> pagePictures_;
    // While cooking.
    std::vector<std::vector<ItemRef>> slots_;
    std::vector<std::vector<std::string>> slotFrom_;  // (the food each place's food was made of)
    std::vector<ItemRef> binItems_;
    ItemRef held_;
    int open_ = -1;
    bool bookOpen_ = false;
    size_t page_ = 0;
    uint32_t lastMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool nextClick(Rect& r) const;
#endif
};

bool CookingPuzzle::tap(Engine& e, int32_t x, int32_t y) {
    if (state != State::Run) return false;
    if (leaveBy(e, exits_, x, y)) return true;
    // The cookbook, open: turned back or on, or closed (as in the original).
    if (bookOpen_) {
        if (backArea_.contains(x, y) && page_ > 0) {
            --page_;
            turnSound_.play(e);
        } else if (onArea_.contains(x, y) && page_ + 1 < pages_.size()) {
            ++page_;
            turnSound_.play(e);
        } else if (closeBookArea_.contains(x, y)) {
            bookOpen_ = false;
            closeSound_.play(e);
        }
        return true;
    }
    // The plates: an open one is closed by its bar or a click off it, served at its bell, or gives back a food from it;
    // a tab opens its plate with nothing in hand, or takes the food in hand (one it does not order goes).
    if (open_ >= 0) {
        Plate& p = plates_[size_t(open_)];
        if (closeArea_.contains(x, y) || !openArea_.contains(x, y)) {
            open_ = -1;
            return true;
        }
        if (serveArea_.contains(x, y)) {
            const bool good = serve(e, p);
            open_ = -1;
            if (good) {
                plates_.erase(plates_.begin() + std::ptrdiff_t(&p - plates_.data()));
                if (plates_.empty()) {
                    end(e, served_);
                    return true;
                }
                sayLine(e, goodSound_);
            } else {
                sayLine(e, badSound_);
            }
            return true;
        }
        for (const auto& spots : plateSpots_) {
            for (const Rect& r : spots.second) {
                if (!r.contains(x, y)) continue;
                for (size_t i = 0; i < p.on.size(); ++i) {
                    if (foods_[size_t(p.on[i]->food)].name != spots.first) continue;
                    held_ = p.on[i];
                    p.on.erase(p.on.begin() + std::ptrdiff_t(i));
                    open_ = -1;
                    return true;
                }
            }
        }
        return true;
    }
    for (size_t i = 0; i < plates_.size(); ++i) {
        Plate& p = plates_[i];
        if (!p.tab.contains(x, y)) continue;
        if (!held_) {
            open_ = int(i);
            return true;
        }
        const std::string& name = foods_[size_t(held_->food)].name;
        const Line* line = nullptr;
        for (const Line& l : p.order) line = l.food == name && l.picked != 0 ? &l : line;
        if (line && countOf(p.on, name) != line->most) {
            ItemRef it = held_->bin ? make(e, held_->food, held_.get()) : held_;
            p.on.push_back(it);
        }
        dropHeld();
        return true;
    }
    if (pages_.size() > 0 && openBookArea_.contains(x, y)) {
        bookOpen_ = true;
        openSound_.play(e);
        return true;
    }
    // The processors' places.
    for (size_t i = 0; i < processors_.size(); ++i) {
        const Processor& pr = processors_[i];
        for (size_t k = 0; k < pr.places.size(); ++k) {
            const Place& pl = pr.places[k];
            ItemRef& slot = slots_[i][k];
            if (pl.take.contains(x, y) && !held_ && slot) {
                held_ = slot;
                slot.reset();
                slotFrom_[i][k].clear();
                return true;
            }
            if (pl.drop.contains(x, y) && held_ && !slot) {
                const std::string& name = foods_[size_t(held_->food)].name;
                for (const Making& m : pr.makes) {
                    if (m.from != name) continue;
                    const int made = foodNamed(m.to);
                    if (made < 0) break;
                    slot = make(e, made, held_.get());
                    slotFrom_[i][k] = name;
                    if (!held_->bin) dropHeld();
                    return true;
                }
            }
            if (pl.top.contains(x, y) && held_ && slot) {
                const std::string& name = foods_[size_t(held_->food)].name;
                for (const Making& m : pr.makes) {
                    if (m.from != slotFrom_[i][k]) continue;
                    if (std::find(m.toppings.begin(), m.toppings.end(), name) == m.toppings.end()) continue;
                    if (held_->bin) {
                        slot->toppings.push_back(make(e, held_->food, held_.get()));
                    } else {
                        slot->toppings.push_back(held_);
                        dropHeld();
                    }
                    return true;
                }
            }
        }
    }
    // The bins: a click puts back what is in hand (a food made goes) and, unless it was this bin's, takes this bin's.
    for (size_t f = 0; f < foods_.size(); ++f) {
        if (foods_[f].bin.empty() || !foods_[f].bin.contains(x, y)) continue;
        const bool same = held_ && held_->bin && held_->food == int(f);
        dropHeld();
        if (!same) {
            held_ = std::make_shared<Item>();
            held_->food = int(f);
            held_->bin = true;
            held_->state = foods_[f].start;
        }
        return true;
    }
    if (trash_.contains(x, y) && held_) {
        trashSound_.play(e);
        dropHeld();
        return true;
    }
    return false;
}

void CookingPuzzle::execute(Engine& e) {
    if (state == State::Begin) {
        if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
        if (!boardImage_.empty() && e.resources().has(boardImage_)) boardPicture_ = e.resources().image(boardImage_);
        pagePictures_.clear();
        for (const std::string& p : pages_) pagePictures_.push_back(!p.empty() && e.resources().has(p) ? e.resources().image(p) : nullptr);
        slots_.assign(processors_.size(), {});
        slotFrom_.assign(processors_.size(), {});
        for (size_t i = 0; i < processors_.size(); ++i) {
            slots_[i].assign(processors_[i].places.size(), nullptr);
            slotFrom_[i].assign(processors_[i].places.size(), "");
        }
        // Each plate takes a tab's place by chance, and each count of its order is picked (as in the original).
        plates_ = platesRead_;
        std::vector<Rect> free = tabPlaces_;
        for (Plate& p : plates_) {
            const size_t i = krol::UniformInt<size_t>(0, free.size() - 1)(e.random());
            p.tab = free[i];
            free.erase(free.begin() + std::ptrdiff_t(i));
            for (Line& l : p.order) pickCounts(e, l);
        }
        held_.reset();
        open_ = -1;
        bookOpen_ = false;
        page_ = 0;
        lastMs_ = e.totalTimeMs();
        state = State::Run;
    }
    if (state != State::Run) return;
    const uint32_t now = e.totalTimeMs();
    const int32_t ticks = int32_t((now - lastMs_) / kTickMs);
    lastMs_ += uint32_t(ticks) * kTickMs;
    if (ticks > 0) {
        tickLine(e, ticks);
        for (size_t i = 0; i < processors_.size(); ++i) {
            if (!processors_[i].cooks) continue;
            for (ItemRef& s : slots_[i]) {
                if (s && cook(e, *s, ticks)) return end(e, fire_);
            }
        }
    }
    draw(e);
}

void CookingPuzzle::draw(Engine& e) {
    if (!e.drawing()) return;
    for (size_t i = 0; i < processors_.size(); ++i) {
        for (size_t k = 0; k < processors_[i].places.size(); ++k) {
            if (slots_[i][k]) drawItem(e, *slots_[i][k], processors_[i].places[k].top, false, kPuzzleZ);
        }
    }
    if (boardPicture_) {
        if (open_ >= 0) {
            const Plate& p = plates_[size_t(open_)];
            e.draw({kPuzzleZ + 2, boardPicture_, openArt_, openArea_.left, openArea_.top});
            for (const auto& spots : plateSpots_) {
                size_t k = 0;
                for (const ItemRef& it : p.on) {
                    if (foods_[size_t(it->food)].name != spots.first || k >= spots.second.size()) continue;
                    const Rect& src = foods_[size_t(it->food)].art[size_t(it->state)][2];
                    if (picture_ && !src.empty()) e.draw({kPuzzleZ + 3, picture_, src, spots.second[k].left, spots.second[k].top});
                    ++k;
                }
            }
            for (const Line& l : p.order) drawCounts(e, l);
            e.draw({kPuzzleZ + 3, boardPicture_, p.slip, slipPlace_.left, slipPlace_.top});
        } else {
            for (const Plate& p : plates_) e.draw({kPuzzleZ + 2, boardPicture_, tabArt_, p.tab.left, p.tab.top});
        }
    }
    if (bookOpen_ && page_ < pagePictures_.size() && pagePictures_[page_]) {
        e.draw({kPuzzleZ + 5, pagePictures_[page_], bookArt_, bookPlace_.left, bookPlace_.top});
    }
    int32_t x = 0, y = 0;
    if (held_ && picture_ && e.pointerInView(x, y)) {
        const Food& f = foods_[size_t(held_->food)];
        const Rect& src = f.art[size_t(held_->state)][0];
        if (!src.empty()) e.draw({kPuzzleZ + 6, picture_, src, x - f.spotX, y - f.spotY});
    }
}

// The whack-it puzzle (type 203), game 17's: bees (as many as drawn between the record's two numbers, the second not
// included) fly about the play area, each turning angry after a time and stinging after another unless sprayed. A click
// sprays a puff at the pointer (the pointer is the record's sprayer picture); for its few frames the puff downs every
// flying bee it touches: stunned, it falls to the foot of the area, then revives and flies again. Each time drawn lies
// between the record's two for it. A flag is written every tick: set while no bee flies; with the record's switch on,
// the bees then stay down and the puzzle takes no more clicks. The scene answers that flag. A sting more than the
// record allows takes the losing way out. Three sounds loop, louder as more bees revive, fly or rage.
class WhackItPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        sprayer_ = rectAsWritten(in);
        shape_ = in.u16();
        offsetX_ = in.s32();
        offsetY_ = in.s32();
        spawnX_ = in.s32();
        spawnY_ = in.s32();
        area_ = rectAsWritten(in);
        fewest_ = in.u32();
        most_ = in.u32();
        for (uint32_t& t : timesMs_) t = in.u32() * 1000;
        flag_ = in.u16();
        stopWhenDown_ = in.u8() != 0;
        hitFrame_ = in.u32();
        for (Film& f : films_) {
            f.fps = std::max<uint32_t>(in.u32(), 1);
            f.frames.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : f.frames) r = rectAsWritten(in);
        }
        spraySound_.read(in);
        reviveLoop_.read(in);
        calmLoop_.read(in);
        angryLoop_.read(in);
        stingSound_.read(in);
        stingsAllowed_ = in.u32();
        lost_.read(in);
        exits_.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        pointerX_ = x, pointerY_ = y;
        return active_ ? shape_ : -1;
    }
    Rect exitArea() const override { return state == State::Run && !active_ ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (active_) {
            spraySound_.play(e);
            puffs_.push_back({x, y, 0, 0, false});
            return true;
        }
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            begin(e, now);
            lastMs_ = now;
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (lost_.sound.playing(e)) return;
            for (const SpokenSoundBlock* s : {&reviveLoop_, &calmLoop_, &angryLoop_}) {
                if (!s->names.empty()) e.mixer().stop(s->channel);
            }
            makeEnding(e, lost_.change);
            finish();
            return;
        }
        // (The puzzles' time goes in fiftieths of a second, as in the original.)
        const uint32_t ticks = (now - lastMs_) / 20;
        lastMs_ += ticks * 20;
        if (ticks > 0) {
            if (update(e, now, ticks)) return;
        }
        draw(e, now);
    }

private:
    static constexpr int kStunned = 0, kReviving = 1, kCalm = 2, kAngry = 3;
    struct Film {
        uint32_t fps = 1;
        std::vector<Rect> frames;
    };
    struct Bee {
        int state = kCalm, film = 1;
        uint32_t timer = 0, frame = 0, frameMs = 0;
        double x = 0, y = 0, speed = 0, angle = 0, pushX = 0, pushY = 0;
    };
    struct Puff {
        int32_t x = 0, y = 0;
        uint32_t frame = 0, frameMs = 0;
        bool over = false;
    };
    uint32_t drawn(Engine& e, int which) const {
        const uint32_t lo = timesMs_[size_t(which * 2)], hi = timesMs_[size_t(which * 2 + 1)];
        const uint32_t span = std::max<uint32_t>(hi > lo ? hi - lo : 0, 1);
        return lo + uint32_t(krol::UniformInt<uint32_t>(0, 32767)(e.random())) % span;
    }
    uint32_t chance(Engine& e) const { return krol::UniformInt<uint32_t>(0, 32767)(e.random()); }
    Rect sizeOf(int film) const {
        const Film& f = films_[size_t(film)];
        return f.frames.empty() ? Rect{0, 0, 1, 1} : f.frames[0];
    }
    Rect beeRect(const Bee& b, double x, double y) const {
        const Rect s = sizeOf(b.film);
        const int32_t w = s.width(), h = s.height(), left = int32_t(x) - w / 2, top = int32_t(y) - h / 2;
        return {left, top, left + w, top + h};
    }
    bool inside(const Rect& r) const {
        return r.left >= area_.left && r.top >= area_.top && r.right <= area_.right + 1 && r.bottom <= area_.bottom + 1;
    }
    // A bee's move over n ticks, as the original's moving body: a push changes its speed and heading, speed at most
    // 200; it goes in halves of a pixel or less, and stops dead (speed zero) where it would leave the area.
    void move(Bee& b, uint32_t n) const {
        double vx = b.speed * std::cos(b.angle), vy = -b.speed * std::sin(b.angle);
        if (std::hypot(b.pushX, b.pushY) > 1e-5 || b.speed > 30) {
            vx += b.pushX * n, vy += b.pushY * n;
            b.speed = std::hypot(vx, vy);
            b.angle = std::atan2(-vy, vx);
            if (b.angle < 0) b.angle += 2 * 3.141592653589793;
        }
        if (b.speed < 0.01) b.speed = 0;
        b.speed = std::min(b.speed, 200.0);
        vx = b.speed * std::cos(b.angle), vy = -b.speed * std::sin(b.angle);
        double dx = vx * n / 50, dy = vy * n / 50;
        int parts = 1;
        while (std::fabs(dx) > 1 || std::fabs(dy) > 1) dx /= 2, dy /= 2, parts *= 2;
        for (int i = 0; i < parts; ++i) {
            if (!inside(beeRect(b, b.x + dx, b.y + dy))) {
                b.speed = 0;
                return;
            }
            b.x += dx, b.y += dy;
        }
    }
    void calm(Engine& e, Bee& b, uint32_t now) {
        b.film = 1;
        b.frame = 0;
        b.speed = 200;
        b.angle = 3 * 3.141592653589793 / 2;
        b.pushX = b.pushY = 0;
        b.state = kCalm;
        b.timer = now + drawn(e, 2);
    }
    void begin(Engine& e, uint32_t now) {
        bees_.clear();
        puffs_.clear();
        const uint32_t count = most_ > fewest_ ? chance(e) % (most_ - fewest_) + fewest_ : fewest_;
        for (uint32_t i = 0; i < count; ++i) {
            Bee b;
            const double x = spawnX_ >= 0 ? spawnX_ : chance(e) % uint32_t(std::max(area_.width(), 1)) + area_.left;
            const double y = spawnY_ >= 0 ? spawnY_ : chance(e) % uint32_t(std::max(area_.height(), 1)) + area_.top;
            // (As in the original, a bee whose place would not lie wholly inside the area stays at the corner.)
            if (inside(beeRect(b, x, y))) b.x = x, b.y = y;
            b.speed = chance(e) % 100 + 50;
            b.angle = (chance(e) % 360) * 3.141592653589793 / 180;
            b.timer = now + drawn(e, 2);
            bees_.push_back(b);
        }
        stings_ = 0;
        stingAtMs_ = 0;
        stung_ = false;
        active_ = true;
        ending_ = false;
    }
    void advance(uint32_t& frame, uint32_t& acc, const Film& f, uint32_t n) const {
        acc += n * 20;
        const uint32_t step = std::max<uint32_t>(1000 / f.fps, 1);
        frame += acc / step;
        acc %= step;
    }
    // One update of n ticks: whether the puzzle ended.
    bool update(Engine& e, uint32_t now, uint32_t n) {
        for (Bee& b : bees_) {
            move(b, n);
            if (b.state == kStunned) {
                if (active_ && now > b.timer) b.state = kReviving, b.timer = now + drawn(e, 1);
            } else if (b.state == kReviving) {
                if (active_ && now > b.timer) calm(e, b, now);
                advance(b.frame, b.frameMs, films_[size_t(b.film)], n);
            } else {
                if (now > b.timer) {
                    if (b.state == kCalm) {
                        b.state = kAngry;
                        b.timer = now + drawn(e, 3);
                    } else {
                        ++stings_;
                        stingSound_.play(e);
                        stingAtMs_ = now;
                        stung_ = true;
                        calm(e, b, now);
                        if (stings_ > stingsAllowed_) {
                            if (lost_.flag.label != kNoFlag) e.setFlag(lost_.flag);
                            lost_.sound.play(e);
                            ending_ = true;
                            handOverEnding(e, lost_.change, lost_.sound);
                            return true;
                        }
                    }
                }
                if (chance(e) % 50 == 0) {
                    b.pushX = int32_t(chance(e) % 40) - 20;
                    b.pushY = int32_t(chance(e) % 40) - 20;
                }
                advance(b.frame, b.frameMs, films_[size_t(b.film)], n);
            }
        }
        size_t reviving = 0, calmCount = 0, angry = 0;
        for (const Bee& b : bees_) {
            reviving += b.state == kReviving ? 1 : 0;
            calmCount += b.state == kCalm ? 1 : 0;
            angry += b.state == kAngry ? 1 : 0;
        }
        const double all = double(std::max<size_t>(bees_.size(), 1));
        const auto loop = [&](const SpokenSoundBlock& s, double share) {
            if (s.names.empty()) return;
            if (!s.playing(e)) s.play(e);
            e.mixer().setVolume(s.channel, uint32_t(std::clamp(int(s.volume * share), 0, 100)));
        };
        loop(reviveLoop_, reviving ? 0.5 + 0.5 * double(reviving) / all : 0);
        loop(calmLoop_, calmCount ? 0.5 + 0.5 * double(calmCount) / all : 0);
        loop(angryLoop_, angry ? 1 : 0);
        const bool allDown = calmCount + angry == 0;
        if (flag_ != 0xFFFF) e.setFlag({int16_t(flag_), uint8_t(allDown ? 1 : 0)});
        if (allDown && stopWhenDown_) active_ = false;
        const Film& puffFilm = films_[0];
        const Rect hit = hitFrame_ < puffFilm.frames.size() ? puffFilm.frames[hitFrame_] : Rect{0, 0, 1, 1};
        for (auto p = puffs_.begin(); p != puffs_.end();) {
            advance(p->frame, p->frameMs, puffFilm, n);
            if (p->frame >= puffFilm.frames.size()) {
                p = puffs_.erase(p);
                continue;
            }
            const Rect box{p->x - hit.width() / 2, p->y - hit.height() / 2, p->x - hit.width() / 2 + hit.width(), p->y - hit.height() / 2 + hit.height()};
            for (Bee& b : bees_) {
                if (b.state < kCalm) continue;
                const Rect r = beeRect(b, b.x, b.y);
                if (r.left > box.right || r.right < box.left || r.top > box.bottom || r.bottom < box.top) continue;
                // Hit: stunned, it is put inside the area and falls.
                b.film = 2;
                b.frame = 0;
                if (r.left <= area_.left) b.x += area_.left - r.left + 1;
                if (r.top <= area_.top) b.y += area_.top - r.top + 1;
                if (r.right >= area_.right) b.x -= r.right - area_.right + 1;
                if (r.bottom >= area_.bottom) b.y -= r.bottom - area_.bottom + 1;
                b.speed = 0;
                b.angle = 3.141592653589793 / 2;
                b.pushX = 0, b.pushY = 5;
                b.state = kStunned;
                b.timer = now + drawn(e, 0);
            }
            ++p;
        }
        return false;
    }
    std::shared_ptr<const Surface> tinted(const Rect& frame, uint32_t t) {
        const uint64_t key = (uint64_t(uint32_t(frame.left)) << 40) ^ (uint64_t(uint32_t(frame.top)) << 16) ^ (t >> 4);
        auto found = tints_.find(key);
        if (found != tints_.end()) return found->second;
        auto out = std::make_shared<Surface>(frame.width(), frame.height(), 0u);
        for (int32_t y = 0; y < frame.height(); ++y) {
            for (int32_t x = 0; x < frame.width(); ++x) {
                const int32_t fx = frame.left + x, fy = frame.top + y;
                if (fx < 0 || fy < 0 || fx >= picture_->width || fy >= picture_->height) continue;
                const uint32_t p = picture_->pixels[size_t(fy) * size_t(picture_->width) + size_t(fx)];
                const uint32_t level = (t >> 4) * 16;
                const uint32_t g = ((p >> 8) & 0xFFu) * level / 255, b = ((p >> 16) & 0xFFu) * level / 255;
                out->pixels[size_t(y) * size_t(frame.width()) + size_t(x)] = (p & 0xFF0000FFu) | (b << 16) | (g << 8);
            }
        }
        if (tints_.size() > 512) tints_.clear();
        tints_[key] = out;
        return out;
    }
    void draw(Engine& e, uint32_t now) {
        if (!picture_) return;
        const auto frameOf = [&](int film, uint32_t frame) -> const Rect* {
            const Film& f = films_[size_t(film)];
            if (f.frames.empty()) return nullptr;
            return &f.frames[frame % f.frames.size()];
        };
        for (const Bee& b : bees_) {
            const Rect* r = frameOf(b.film, b.frame);
            if (!r) continue;
            const int32_t left = int32_t(b.x) - r->width() / 2, top = int32_t(b.y) - r->height() / 2;
            if (b.state == kAngry) e.draw({puzzleZ(e), tinted(*r, (now - b.timer) & 0xFF), {0, 0, r->width(), r->height()}, left, top});
            else e.draw({puzzleZ(e), picture_, *r, left, top});
        }
        for (const Puff& p : puffs_) {
            const Rect* r = frameOf(0, p.frame);
            if (r) e.draw({puzzleZ(e) + 1, picture_, *r, p.x - r->width() / 2, p.y - r->height() / 2});
        }
        if (stung_ && now - stingAtMs_ < 500) {
            const uint32_t alpha = uint32_t((1 - (now - stingAtMs_) / 500.0) * 255);
            if (!red_ || redAlpha_ != alpha) {
                red_ = std::make_shared<Surface>(640, 385, (alpha << 24) | 0x0000FFu);
                redAlpha_ = alpha;
            }
            e.draw({puzzleZ(e) + 3, red_, {0, 0, 640, 385}, 0, 0});
        }
        if (active_ && pointerX_ >= 0) e.draw({puzzleZ(e) + 2, picture_, sprayer_, pointerX_ + offsetX_, pointerY_ + offsetY_});
    }
    std::string image_;
    Rect sprayer_, area_;
    uint16_t shape_ = 23, flag_ = 0xFFFF;
    int32_t offsetX_ = 0, offsetY_ = 0, spawnX_ = -1, spawnY_ = -1;
    uint32_t fewest_ = 1, most_ = 1, hitFrame_ = 0, stingsAllowed_ = 0, stings_ = 0, stingAtMs_ = 0, lastMs_ = 0, redAlpha_ = 0;
    std::array<uint32_t, 8> timesMs_{};
    bool stopWhenDown_ = false, active_ = true, ending_ = false, stung_ = false;
    std::array<Film, 3> films_{};  // (the puff, a bee flying, a bee stunned)
    SpokenSoundBlock spraySound_, reviveLoop_, calmLoop_, angryLoop_, stingSound_;
    SoundedOutcome lost_;
    ExitZones exits_;
    std::vector<Bee> bees_;
    std::vector<Puff> puffs_;
    std::shared_ptr<const Surface> picture_;
    std::shared_ptr<Surface> red_;
    std::map<uint64_t, std::shared_ptr<const Surface>> tints_;
    mutable int32_t pointerX_ = -1, pointerY_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// The skee ball (type 206), game 17's: a click on the return button (once its film has played through) gives a ball;
// pressed on the ball and pulled, it is aimed as a slingshot (away from the pull, within the record's angles) and given
// a speed by the length of the pull (between the record's least and most); let go, it rolls up the lane, slowing,
// bouncing off the lane's edges. Past the ramp line it hops (half its speed up, half on), and where it comes down the
// nearest flipper is hit: it spins the record's extra turns and comes to rest on the next of the named states (in their
// alphabetical order, round). Once a flipper stops, every outcome not given this visit whose state all the flippers
// show is given (its flag, its sound, its scene); one with a scene ends the puzzle. A ball that stops on the lane is
// lost. Nothing is kept between visits.
class SkeeBallPuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        extraTurns_ = in.u32();
        spinSeconds_ = readDouble(in);
        statePictures_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : statePictures_) r = rectAsWritten(in);
        const int16_t states = in.s16();
        for (int16_t i = 0; i < states; ++i) {
            const std::string name = in.name();
            states_[name] = in.u32();
        }
        firstState_ = in.name();
        places_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : places_) r = rectAsWritten(in);
        buttonShape_ = in.u16();
        button_ = rectAsWritten(in);
        filmPlace_ = rectAsWritten(in);
        film_ = in.name();
        aimShape_ = in.u16();
        arrow_ = rectAsWritten(in);
        grab_ = rectAsWritten(in);
        const double kDegree = 3.141592653589793 / 180;
        leastAngle_ = readDouble(in) * kDegree;
        mostAngle_ = readDouble(in) * kDegree;
        leastSpeed_ = readDouble(in);
        mostSpeed_ = readDouble(in);
        lane_ = rectAsWritten(in);
        laneWall_.lane = lane_;
        ramp_ = rectAsWritten(in);
        friction_ = readDouble(in);
        ballStart_ = rectAsWritten(in);
        gravity_ = readDouble(in);
        heightScale_ = readDouble(in);
        ballFrames_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : ballFrames_) r = rectAsWritten(in);
        pickSound_.read(in);
        rollSound_.read(in);
        spinSound_.read(in);
        const int16_t outcomes = in.s16();
        for (int16_t i = 0; i < outcomes; ++i) {
            const std::string name = in.name();
            outcomes_[name].read(in);
        }
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run && !aiming_ ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (aiming_) return aimShape_;
        if (!holding_ && button_.contains(x, y)) return buttonShape_;
        if (holding_ && grab_.contains(x, y)) return aimShape_;
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool pressed(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_) return false;
        bool used = false;
        if (button_.contains(x, y) && filmDone() && !holding_ && !aiming_) {
            holding_ = true;
            held_ = newBall();
            startFilm(e);
            pickSound_.play(e);
            used = true;
        }
        if (holding_ && !aiming_ && grab_.contains(x, y)) {
            aiming_ = true;
            holding_ = false;
            aim_ = (leastAngle_ + mostAngle_) / 2;
            speed_ = leastSpeed_;
            used = true;
        }
        return used;
    }
    void moved(Engine& e, int32_t x, int32_t y) override {
        (void)e;
        if (!aiming_) return;
        aimAt(x, y, aim_, speed_);
    }
    void released(Engine& e, int32_t x, int32_t y) override {
        (void)e, (void)x, (void)y;
        if (!aiming_) return;
        held_.clock = clock_;
        held_.thing.setHeading(aim_);
        held_.thing.speed = speed_;
        rolling_.push_back(held_);
        aiming_ = false;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            flippers_.clear();
            const auto first = states_.find(firstState_);
            for (const Rect& r : places_) {
                Flipper f;
                f.place = r;
                f.state = firstState_;
                f.shown = f.target = first != states_.end() ? int(first->second) : 0;
                flippers_.push_back(f);
            }
            holding_ = aiming_ = false;
            rolling_.clear();
            given_.clear();
            clock_ = 0;
            lastMs_ = now;
            ending_ = nullptr;
            startFilm(e);
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (ending_->sound.playing(e)) return;
            makeEnding(e, ending_->change);
            finish();
            return;
        }
        stepFilm(e);
        // (The puzzles' time goes in fiftieths of a second, as in the original.)
        const uint32_t ticks = (now - lastMs_) / 20;
        lastMs_ += ticks * 20;
        if (ticks > 0 && update(e, ticks)) return;
        draw(e);
    }

private:
    struct LaneWall : Wall {
        Rect lane;
        bool blocks(double left, double top, double right, double bottom) const override {
            return int32_t(left) < lane.left || int32_t(top) < lane.top || int32_t(right) > lane.right || int32_t(bottom) > lane.bottom;
        }
        double facing(const MovingThing& thing) const override {
            const double kPi = 3.141592653589793;
            if (thing.x - thing.width / 2 <= lane.left) return 0;
            if (thing.x + thing.width / 2 >= lane.right) return kPi;
            if (thing.y - thing.height / 2 <= lane.top) return 3 * kPi / 2;
            return kPi / 2;
        }
        int hit() const override { return kBounce; }
    };
    struct Ball {
        MovingThing thing;
        double clock = 0, height = 0, rise = 0, frame = 0;
    };
    struct Flipper {
        Rect place;
        std::string state;
        int shown = 0, target = 0, from = 0;
        double since = 0;
        bool spinning = false;
    };
    Ball newBall() const {
        Ball b;
        b.thing.x = (ballStart_.left + ballStart_.right) / 2.0;
        b.thing.y = (ballStart_.top + ballStart_.bottom) / 2.0;
        b.thing.width = ballStart_.width();
        b.thing.height = ballStart_.height();
        b.thing.slowing = friction_;
        b.thing.mode = Wall::kBounce;
        b.thing.setHeading(aim_);
        b.thing.walls = {&laneWall_};
        return b;
    }
    void aimAt(int32_t px, int32_t py, double& angle, double& speed) const {
        const int32_t cx = grab_.left + grab_.width() / 2, cy = grab_.top + grab_.height() / 2;
        double a = std::atan2(double(py - cy), double(cx - px));
        if (a < 0) a += 2 * 3.141592653589793;
        angle = std::clamp(a, leastAngle_, mostAngle_);
        const double w = std::max(arrow_.width(), 1);
        const double t = std::clamp((std::hypot(px - cx, py - cy) - w / 2) / w, 0.0, 1.0);
        speed = leastSpeed_ + t * (mostSpeed_ - leastSpeed_);
    }
    bool filmDone() const { return !filmPlaying_; }
    void startFilm(Engine& e) {
        filmPlaying_ = false;
        video_.reset();
        // (Films are in the video folder, not the archives: hasVideo, not has.)
        if (film_.empty() || !e.resources().hasVideo(film_)) return;
        try {
            video_ = e.resources().video(film_);
        } catch (const Error&) {
            video_.reset();
        }
        if (video_ && video_->frameCount() > 0) {
            filmPlaying_ = true;
            filmStartMs_ = e.totalTimeMs();
            filmShown_ = -1;
            // (In game 17: the film, opened through the film manager as the record is read, is played from its start
            // then and at each press of the button, its own track with it at Bink's opening word: the puzzle never sets
            // the film's volume. See Engine::playPuzzleFilmTrack.)
            e.playPuzzleFilmTrack(film_);
        }
    }
    void stepFilm(Engine& e) {
        if (!video_) return;
        uint32_t at = (e.totalTimeMs() - filmStartMs_) / std::max<uint32_t>(video_->frameTimeMs(), 1);
        if (at >= video_->frameCount()) {
            at = video_->frameCount() - 1;
            filmPlaying_ = false;
        }
        if (int64_t(at) != filmShown_ && e.drawing()) {
            try {
                filmPicture_ = std::make_shared<const Surface>(toSurface(video_->frame(at), true));
            } catch (const Error&) {
                video_.reset();
                filmPlaying_ = false;
                return;
            }
            filmShown_ = at;
        }
    }
    // One step of a rolling ball over the clock; the flipper it came down on (-1: none yet), or -2 once it stops.
    int roll(Ball& b, double clock) const {
        if (b.thing.speed == 0) return -2;
        const double t = (clock - b.clock) * 50;
        b.thing.tick(t);
        if (b.height != 0 || b.rise != 0) {
            const double dt = clock - b.clock;
            b.rise -= dt * gravity_;
            b.height += dt * b.rise;
        }
        b.clock = clock;
        const double kPi = 3.141592653589793;
        const double rx = (ramp_.left + ramp_.right) / 2.0, ry = (ramp_.top + ramp_.bottom) / 2.0;
        const double sx = (ballStart_.left + ballStart_.right) / 2.0, sy = (ballStart_.top + ballStart_.bottom) / 2.0;
        const double a = std::atan2(-(ry - sy), rx - sx), c = std::atan2(-(ry - b.thing.y), rx - b.thing.x);
        if (std::fabs(std::remainder(a - c, 2 * kPi)) > kPi / 2 && b.rise == 0 && b.height == 0) {
            b.thing.slowing = 0;
            b.rise = b.thing.speed / 2;
            b.thing.speed /= 2;
        }
        if (b.height < 0) {
            int best = -1;
            double bestD = 1e18;
            for (size_t i = 0; i < flippers_.size(); ++i) {
                const Rect& r = flippers_[i].place;
                const double dx = (r.left + r.right) / 2.0 - b.thing.x, dy = (r.top + r.bottom) / 2.0 - b.thing.y;
                if (dx * dx + dy * dy < bestD) bestD = dx * dx + dy * dy, best = int(i);
            }
            return best;
        }
        return -1;
    }
    std::string nextState(const std::string& s) const {
        auto it = states_.upper_bound(s);
        return it == states_.end() ? states_.begin()->first : it->first;
    }
    bool update(Engine& e, uint32_t ticks) {
        clock_ += ticks / 50.0;
        if (!rollSound_.names.empty()) {
            if (!rolling_.empty() && !rollSound_.playing(e)) rollSound_.play(e);
            if (rolling_.empty() && rollSound_.playing(e)) e.mixer().stop(rollSound_.channel);
        }
        for (auto b = rolling_.begin(); b != rolling_.end();) {
            const int hit = roll(*b, clock_);
            const double mean = (leastSpeed_ + mostSpeed_) / 2;
            if (!ballFrames_.empty() && mean > 0) b->frame = std::fmod(b->frame + 15 * b->thing.speed / mean, double(ballFrames_.size()));
            if (hit == -2) {
                b = rolling_.erase(b);
                continue;
            }
            if (hit >= 0) {
                Flipper& f = flippers_[size_t(hit)];
                f.since = clock_;
                f.from = f.shown;
                f.spinning = true;
                f.state = nextState(f.state);
                const int count = std::max(int(statePictures_.size()), 1);
                int delta = int(states_.at(f.state)) - f.shown;
                if (delta < 0) delta += count;
                f.target = count * int(extraTurns_) + f.shown + delta;
                spinSound_.play(e);
                b = rolling_.erase(b);
                continue;
            }
            ++b;
        }
        bool stopped = false;
        for (Flipper& f : flippers_) {
            if (!f.spinning) continue;
            if (f.since + spinSeconds_ <= clock_) {
                f.spinning = false;
                f.shown = int(states_.at(f.state));
                stopped = true;
            } else {
                f.shown = int((clock_ - f.since) / spinSeconds_ * (f.target - f.from) + f.from);
            }
        }
        if (!stopped) return false;
        for (const auto& [name, o] : outcomes_) {
            if (given_.count(name) != 0) continue;
            const auto st = states_.find(name);
            if (st == states_.end()) continue;
            const bool all = std::all_of(flippers_.begin(), flippers_.end(), [&](const Flipper& f) { return !f.spinning && f.shown == int(st->second); });
            if (!all) continue;
            given_.insert(name);
            if (o.flag.label != kNoFlag) e.setFlag(o.flag);
            o.sound.play(e);
            if (o.change.scene != kNoScene) {
                // (In game 17, the outcome asks the scene for its change at once, in the tick that gives it, the sound
                // only started: a change a record of the scene asks for after it is dropped, and the scene changes once
                // the sound's channel has gone silent.)
                ending_ = &o;
                handOverEnding(e, o.change, o.sound);
                return true;
            }
        }
        return false;
    }
    void draw(Engine& e) {
        if (filmPicture_) e.draw({puzzleZ(e), filmPicture_, {0, 0, filmPicture_->width, filmPicture_->height}, filmPlace_.left, filmPlace_.top});
        if (!picture_) return;
        for (const Flipper& f : flippers_) {
            if (statePictures_.empty()) break;
            e.draw({puzzleZ(e), picture_, statePictures_[size_t(f.shown) % statePictures_.size()], f.place.left, f.place.top});
        }
        const auto drawBall = [&](const Ball& b) {
            if (ballFrames_.empty()) return;
            const Rect& frame = ballFrames_[std::min(size_t(std::max(b.frame, 0.0)), ballFrames_.size() - 1)];
            const int32_t left = int32_t(b.thing.x) - ballStart_.width() / 2, top = int32_t(b.thing.y) - ballStart_.height() / 2;
            const double s = 1 + b.height / std::max(heightScale_, 1.0);
            if (std::fabs(s - 1) < 0.01) {
                e.draw({puzzleZ(e) + 1, picture_, frame, left, top});
            } else {
                auto big = scaledPiece(*picture_, frame, s, s);
                e.draw({puzzleZ(e) + 1, big, {0, 0, big->width, big->height}, left, top});
            }
        };
        if (holding_ || aiming_) drawBall(held_);
        for (const Ball& b : rolling_) drawBall(b);
        if (aiming_ && !arrow_.empty()) {
            const double sx = (speed_ - leastSpeed_) / std::max(mostSpeed_ - leastSpeed_, 1.0) + 0.5;
            int32_t ox = 0, oy = 0;
            // (Stretched and turned in one, as the original's one transform draws it.)
            auto turnedArrow = turned(*picture_, arrow_, -aim_, 0, arrow_.height() / 2.0, ox, oy, sx, 1);
            e.draw({puzzleZ(e) + 2, turnedArrow, {0, 0, turnedArrow->width, turnedArrow->height}, int32_t(held_.thing.x) + ox, int32_t(held_.thing.y) + oy});
        }
    }
    std::string image_, firstState_, film_;
    uint32_t extraTurns_ = 3, lastMs_ = 0, filmStartMs_ = 0;
    double spinSeconds_ = 1, leastAngle_ = 0, mostAngle_ = 0, leastSpeed_ = 0, mostSpeed_ = 0, friction_ = 0, gravity_ = 0, heightScale_ = 100;
    double clock_ = 0, aim_ = 0, speed_ = 0;
    std::vector<Rect> statePictures_, places_, ballFrames_;
    std::map<std::string, uint32_t> states_;
    uint16_t buttonShape_ = 27, aimShape_ = 29;
    Rect button_, filmPlace_, arrow_, grab_, lane_, ramp_, ballStart_;
    SpokenSoundBlock pickSound_, rollSound_, spinSound_;
    std::map<std::string, SoundedOutcome> outcomes_;
    ExitZones exits_;
    std::vector<Flipper> flippers_;
    std::vector<Ball> rolling_;
    Ball held_;
    std::set<std::string> given_;
    bool holding_ = false, aiming_ = false, filmPlaying_ = false;
    int64_t filmShown_ = -1;
    const SoundedOutcome* ending_ = nullptr;
    std::shared_ptr<const Surface> picture_, filmPicture_;
    std::unique_ptr<Video> video_;
    LaneWall laneWall_;

public:
    SkeeBallPuzzle() = default;
    SkeeBallPuzzle(const SkeeBallPuzzle&) = delete;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool pullPoint(int32_t& x, int32_t& y) const;
#endif
};

// ── the dance (type 214) ──
// As in the original: a row of move buttons (drawn from the button sheet, the hovered look while the pointer is over
// one) and the music, started with the puzzle; a list of steps, each a move to be danced within a window of
// milliseconds after the music began, with a flag set while its step is on (the scene lights the stage by it). A click
// on a button sets the dancer (the scene's random film of the record's name) to that move's film and judges the step
// that is on: the right move scores by how soon (the step's pairs of score and time), a wrong one the step's last score
// once; a step that ends unjudged gets that score too, and a step on whose move was already being danced as it began
// scores its first. Each score is added to the record's game value and the audience's reaction for it plays. When a
// step ends the dancer goes back to the idle film. The record never ends by itself: the scene's records judge the value
// as the music ends. Nothing is kept between visits. (The original keeps the button sheet and the reactions for the
// whole game, the last record read setting them; here each record keeps its own.)
class DancePuzzle : public Puzzle {
public:
    void read(In& in) override {
        target_ = in.name();
        shape_ = in.u16();
        value_ = in.u16();
        root_ = in.name();
        image_ = in.name();
        moves_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Move& m : moves_) {
            m.hovered = rectAsWritten(in);
            m.normal = rectAsWritten(in);
            m.place = rectAsWritten(in);
            m.film = in.name();
        }
        music_.read(in);
        steps_.resize(in.u16());
        for (Step& s : steps_) {
            s.film = in.name();
            s.flag = in.u16();
            s.start = in.u32();
            s.end = in.u32();
            std::vector<std::pair<int16_t, uint32_t>> pairs(size_t(std::max<int16_t>(in.s16(), 0)));
            for (auto& [score, ms] : pairs) {
                score = in.s16();
                ms = in.u32();
            }
            // (As the original builds it: each time keyed to the score before it, the first two to the first, and the
            // window's end to the last; a key given twice keeps its first.)
            for (size_t k = 0; k < pairs.size(); ++k) s.scores.emplace(pairs[k].second, pairs[k == 0 ? 0 : k - 1].first);
            if (!pairs.empty()) s.scores.emplace(s.end, pairs.back().first);
        }
        const uint16_t reactions = in.u16();
        for (uint16_t i = 0; i < reactions; ++i) {
            const int16_t least = in.s16(), most = in.s16();
            SpokenSoundBlock sound;
            sound.read(in);
            reactions_.emplace(int(least) - 1, SpokenSoundBlock{});
            reactions_.emplace(int(most), sound);
        }
    }
    int32_t partShape(int32_t x, int32_t y) const override { return state == State::Run && moveAt(x, y) >= 0 ? shape_ : -1; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        const int m = moveAt(x, y);
        if (m < 0) return false;
        command(e, moves_[size_t(m)].film, 6);
        if (current_ >= 0) add(e, judge(e, steps_[size_t(current_)], int64_t(e.totalTimeMs()) - int64_t(startMs_)));
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            music_.play(e);
            filmNow_ = root_;
            startMs_ = e.totalTimeMs();
            current_ = -1;
            scanFrom_ = -1;
            for (Step& s : steps_) s.judged = s.missed = false;
            state = State::Run;
        }
        if (state != State::Run) return;
        const int64_t t = int64_t(e.totalTimeMs()) - int64_t(startMs_);
        if (current_ >= 0 && window(steps_[size_t(current_)], t) == 1) {
            Step& s = steps_[size_t(current_)];
            add(e, judge(e, s, t));
            if (s.flag != 0xFFFF) e.setFlag(int16_t(s.flag), 0);
            current_ = -1;
            if (!root_.empty()) command(e, root_, 5);
        }
        for (int i = scanFrom_ + 1; i < int(steps_.size()); ++i) {
            Step& s = steps_[size_t(i)];
            const int w = window(s, t);
            if (w == -1) break;
            if (w == 1) {
                scanFrom_ = i + 1;  // (as the original has it: the next step counts as looked at before it is)
                continue;
            }
            if (current_ == i) {
                scanFrom_ = i;
                continue;
            }
            if (current_ >= 0) {
                Step& old = steps_[size_t(current_)];
                add(e, judge(e, old, t));
                if (old.flag != 0xFFFF) e.setFlag(int16_t(old.flag), 0);
            }
            current_ = i;
            add(e, filmNow_ == s.film ? judge(e, s, int64_t(s.start)) : 0);
            if (s.flag != 0xFFFF) e.setFlag(int16_t(s.flag), 1);
            scanFrom_ = i;
        }
        if (!picture_) return;
        int32_t px = -1, py = -1;
        const bool over = e.pointerInView(px, py);
        for (const Move& m : moves_) {
            const bool hovered = over && inside(m.place, px, py) && !e.pointerPressed();
            e.draw({kDanceZ, picture_, hovered ? m.hovered : m.normal, m.place.left, m.place.top});
        }
    }

private:
    struct Move {
        Rect hovered, normal, place;
        std::string film;
    };
    struct Step {
        std::string film;
        uint16_t flag = 0xFFFF;
        uint32_t start = 0, end = 0;
        std::map<uint32_t, int> scores;
        bool judged = false, missed = false;
    };
    static bool inside(const Rect& r, int32_t x, int32_t y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    int moveAt(int32_t x, int32_t y) const {
        for (size_t i = 0; i < moves_.size(); ++i) {
            if (inside(moves_[i].place, x, y)) return int(i);
        }
        return -1;
    }
    static int window(const Step& s, int64_t t) { return t < int64_t(s.start) ? -1 : t < int64_t(s.end) ? 0 : 1; }
    // (As the original posts them: the film with a command, 6 for a move and 5 for the root.)
    void command(Engine& e, const std::string& film, int which) {
        e.leaveList(target_, {film});
        e.controlMovieByName(target_, which);
        filmNow_ = film;
    }
    int judge(Engine& e, Step& s, int64_t t) {
        if (s.judged) return 0;
        const bool match = s.film == filmNow_;
        if (s.missed && !match) return 0;
        int score = 0;
        if (!match) {
            score = s.scores.empty() ? 0 : s.scores.rbegin()->second;
            s.missed = true;
        } else {
            const auto found = s.scores.lower_bound(uint32_t(std::max<int64_t>(t, 0)));
            if (found == s.scores.end()) return 0;
            s.judged = true;
            score = found->second;
            if (s.missed && score < 0) return 0;
        }
        const auto reaction = reactions_.lower_bound(score);
        if (reaction != reactions_.end()) reaction->second.play(e);
        return score;
    }
    void add(Engine& e, int score) {
        if (value_ == 0xFFFC || value_ == 0xFFFF) return;
        e.setValue(value_, e.value(value_) + score);
    }
    std::string target_, root_, image_;
    uint16_t shape_ = 0, value_ = 0xFFFF;
    std::vector<Move> moves_;
    SpokenSoundBlock music_;
    std::vector<Step> steps_;
    std::map<int, SpokenSoundBlock> reactions_;
    std::string filmNow_;
    uint32_t startMs_ = 0;
    int current_ = -1, scanFrom_ = -1;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// ── the stake-out (type 212) ──
// As in the original: shadows of people peek out at the record's spots (each spot its strips of pictures to show and
// hide, fifteen a second) and hide again. People arrive one by one in an order drawn by chance, each at a free spot
// drawn by chance, saying the line named by their name and the spot's (its words written into the record's panel); then
// a round: a window of so many seconds in which each person shows by chance, peeks a while and hides. A click on a
// shadow showing plays the spot's line and adds one to one of two game values: the marked person's, or everyone else's;
// then the person reacts. Anyone else then hides; the marked person, caught, hides soon, everyone hides, and another
// peeks a moment where the caught one was. When the round is over it begins again with new arrivals. The record never
// ends by itself: the scene's records judge the two values. Nothing is kept between visits but the settings the
// original keeps for the whole game (below).
class StakeOutPuzzle : public Puzzle {
public:
    void read(In& in) override {
        markedValue_ = in.u16();
        othersValue_ = in.u16();
        panel_ = in.name();
        lineTemplate_ = in.name();
        shape_ = in.u16();
        for (double& f : f_) f = readDouble(in);
        spots_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Spot& s : spots_) {
            s.name = in.name();
            s.place = rectAsWritten(in);
            s.image = in.name();
            s.show = rectListAsWritten(in);
            s.hide = rectListAsWritten(in);
            s.line.read(in);
        }
        people_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Person& p : people_) {
            p.name = in.name();
            p.marked = in.u8() != 0;
            p.channel = in.u16();
            p.reaction.read(in);
            p.peekLine.read(in);
            p.standInLine.read(in);
        }
        strip_ = spots_.empty() ? 1.0 : double(spots_[0].show.size()) / 15.0;
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (!clicksAllowed_) return 23;
        return hit(x, y) >= 0 ? shape_ : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || !clicksAllowed_) return false;
        const int i = hit(x, y);
        if (i < 0) return false;
        Person& p = people_[size_t(i)];
        pending_ = i;
        clicksAllowed_ = false;
        spots_[size_t(p.spot)].line.play(e);
        const uint16_t v = p.marked ? markedValue_ : othersValue_;
        if (v != 0xFFFF && v != 0xFFFC) e.setValue(v, e.value(v) + 1);
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            for (Spot& s : spots_) {
                if (!s.image.empty() && e.resources().has(s.image)) s.picture = e.resources().image(s.image);
            }
            e.panels().act({ndui::kOnUse, ndui::kShow, panel_, false, 0, ""}, "");
            newQueue(e);
            state = State::Run;
        }
        if (state != State::Run) return;
        const uint32_t ticks = clock_.take(e.totalTimeMs());
        if (ticks > 0) update(e, ticks / 50.0);
        draw(e);
    }

private:
    struct Spot {
        std::string name, image;
        Rect place;
        std::vector<Rect> show, hide;
        SpokenSoundBlock line;
        bool occupied = false;
        std::shared_ptr<const Surface> picture;
    };
    struct Person {
        std::string name;
        bool marked = false;
        uint16_t channel = 0;
        SpokenSoundBlock reaction, peekLine, standInLine;
        // As it stands.
        bool standIn = false, shownAsStandIn = false, clickable = true, begun = false;
        int spot = -1;
        double t = 0, a = 0, b = 0, c = 0, d = 0;
    };
    double chance(Engine& e) const { return krol::UniformInt<int>(0, 32767)(e.random()) / 32767.0; }
    double between(Engine& e, double a, double b) const { return a + chance(e) * (b - a); }
    // A person's phase (0 waiting, 1 showing, 2 peeking, 3 hiding, 4 gone) and how far into it.
    static int phase(const Person& p, double& f) {
        f = 0;
        if (p.a == 0 && p.b == 0 && p.c == 0 && p.d == 0) return 4;
        if (p.t < p.a) return f = p.a > 0 ? p.t / p.a : 0, 0;
        if (p.t < p.b) return f = (p.t - p.a) / std::max(p.b - p.a, 1e-9), 1;
        if (p.t < p.c) return f = (p.t - p.b) / std::max(p.c - p.b, 1e-9), 2;
        if (p.t < p.d) return f = (p.t - p.c) / std::max(p.d - p.c, 1e-9), 3;
        return 4;
    }
    static void setPhase(Person& p, int ph, double f) {
        if (ph == 0) p.t = p.a * f;
        else if (ph == 1) p.t = p.a + (p.b - p.a) * f;
        else if (ph == 2) p.t = p.b + (p.c - p.b) * f;
        else if (ph == 3) p.t = p.c + (p.d - p.c) * f;
        else p.t = p.d;
    }
    bool hittable(const Person& p) const {
        double f = 0;
        const int ph = phase(p, f);
        return ph >= 1 && ph <= 3 && p.spot >= 0 && p.clickable;
    }
    int hit(int32_t x, int32_t y) const {
        for (size_t i = 0; i < people_.size(); ++i) {
            const Person& p = people_[i];
            if (!hittable(p)) continue;
            const Rect& r = spots_[size_t(p.spot)].place;
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return int(i);
        }
        return -1;
    }
    int freeSpot(Engine& e) const {
        if (spots_.empty()) return -1;
        for (int guard = 0; guard < 10000; ++guard) {
            const int s = krol::UniformInt<int>(0, int(spots_.size()) - 1)(e.random());
            if (!spots_[size_t(s)].occupied) return s;
        }
        return -1;
    }
    void newQueue(Engine& e) {
        queue_.clear();
        for (size_t i = 0; i < people_.size(); ++i) queue_.push_back(int(i));
        for (size_t k = queue_.size(); k >= 2; --k) {
            const size_t i = krol::UniformInt<size_t>(0, k - 1)(e.random());
            const int who = queue_[i];
            queue_.erase(queue_.begin() + std::ptrdiff_t(i));
            queue_.push_back(who);
        }
    }
    void addLine(Engine& e, const std::string& sound) {
        const std::string text = e.text(sound);
        if (text.empty()) return;
        const std::string name = "StakeOut" + std::to_string(++lines_);
        if (!e.panels().create(name, lineTemplate_, panel_)) {
            --lines_;
            return;
        }
        e.panels().setText(name, text);
    }
    void clearLines(Engine& e) {
        for (int i = 1; i <= lines_; ++i) e.panels().destroy("StakeOut" + std::to_string(i));
        lines_ = 0;
    }
    // A person's arrival: a free spot, and (but for the marked one) the line of their name and the spot's; done once
    // its channel is quiet.
    bool arrive(Engine& e, Person& p) {
        if (!p.begun) {
            p.begun = true;
            p.spot = freeSpot(e);
            if (p.spot >= 0) spots_[size_t(p.spot)].occupied = true;
            if (p.marked || p.spot < 0) return true;
            const std::string line = p.name + spots_[size_t(p.spot)].name;
            e.playSound(line, p.channel, 1, 100);
            addLine(e, line);
            return false;
        }
        return p.marked || !e.soundPlaying(p.channel);
    }
    void update(Engine& e, double dt) {
        if (pending_ >= 0 && !spots_[size_t(people_[size_t(pending_)].spot)].line.playing(e)) {
            react(e, people_[size_t(pending_)]);
            pending_ = -1;
        }
        if (stage_ == 0) {
            if (clockT_ > 0) {
                clockT_ += dt;
                if (clockT_ >= endE_) clockT_ = 0;
                return;
            }
            if (queue_.empty()) return;
            if (!arrive(e, people_[size_t(queue_.front())])) return;
            queue_.erase(queue_.begin());
            if (!queue_.empty()) {
                clockT_ += dt;
                endE_ = clockT_ + between(e, f_[5], f_[6]);
                return;
            }
            stage_ = 1;
            clockT_ = 0;
            startL_ = between(e, f_[7], f_[8]);
            endW_ = startL_ + between(e, f_[3], f_[4]);
            endE_ = endW_ + between(e, f_[9], f_[10]);
            for (Person& p : people_) {
                p.t = 0;
                if (chance(e) < f_[0]) {
                    p.a = between(e, startL_, endW_ - 2 * strip_);
                    p.b = p.a + strip_;
                    p.c = between(e, p.b, endW_ - strip_);
                    p.d = p.c + strip_;
                } else {
                    p.a = p.b = p.c = p.d = 0;
                }
            }
            return;
        }
        if (!(clicksAllowed_ || pending_ < 0)) return;
        clockT_ += dt;
        bool allDone = true;
        for (Person& p : people_) allDone = updatePerson(e, p, dt) && allDone;
        if (clockT_ >= endE_ && stage_ == 1 && allDone) {
            stage_ = 0;
            clockT_ = endE_ = endW_ = startL_ = 0;
            clicksAllowed_ = true;
            clearLines(e);
            for (Person& p : people_) {
                if (p.spot >= 0) spots_[size_t(p.spot)].occupied = false;
                p.spot = -1;
                p.clickable = true;
                p.begun = p.shownAsStandIn = false;
            }
            newQueue(e);
        }
    }
    bool updatePerson(Engine& e, Person& p, double dt) {
        double f = 0;
        if (!p.clickable) {
            if (p.reaction.playing(e)) return false;
            const int ph = phase(p, f);
            if (ph == 1) setPhase(p, 3, 1 - f);
            else if (ph == 2) setPhase(p, 3, 0);
            else p.t += dt;
            return phase(p, f) == 4;
        }
        p.t += dt;
        const int ph = phase(p, f);
        if (p.standIn) {
            if (ph == 2 && f > 0.5 && p.shownAsStandIn && !peekLatch_) {
                p.peekLine.play(e);
                peekLatch_ = true;
            }
            if (ph != 2) peekLatch_ = false;
            if (ph == 4) {
                if (p.shownAsStandIn && stage_ == 2) {
                    p.standIn = false;
                    clockT_ = endW_;
                    stage_ = 1;
                } else if (!p.shownAsStandIn) {
                    for (Person& m : people_) {
                        if (!m.marked) continue;
                        if (m.d > m.t) break;
                        m.t = m.d;
                        const int oldSpot = m.spot;
                        m.spot = freeSpot(e);
                        if (m.spot >= 0) spots_[size_t(m.spot)].occupied = true;
                        if (p.spot >= 0) spots_[size_t(p.spot)].occupied = false;
                        p.spot = oldSpot;
                        p.a = 0, p.b = strip_, p.c = strip_ + f_[1], p.d = p.c + strip_, p.t = 0;
                        p.shownAsStandIn = true;
                        break;
                    }
                }
            }
        }
        return phase(p, f) == 4;
    }
    void react(Engine& e, Person& p) {
        p.reaction.play(e);
        if (!p.marked) {
            clicksAllowed_ = true;
            p.clickable = false;
            return;
        }
        int other = -1;
        for (int guard = 0; guard < 10000 && people_.size() > 1; ++guard) {
            const int i = krol::UniformInt<int>(0, int(people_.size()) - 1)(e.random());
            if (!people_[size_t(i)].marked) {
                other = i;
                break;
            }
        }
        if (other >= 0) {
            Person& s = people_[size_t(other)];
            s.standIn = true;
            s.clickable = true;
            s.standInLine.play(e);
        }
        stage_ = 2;
        for (Person& q : people_) {
            double f = 0;
            int ph = phase(q, f);
            if (q.marked) {
                q.d = q.c + (q.d - q.c) * f_[2];
                setPhase(q, ph, f);
                ph = phase(q, f);
            }
            if (ph == 0) q.t = q.d;
            else if (ph == 1) setPhase(q, 3, 1 - f);
            else if (ph == 2) setPhase(q, 3, 0);
        }
    }
    void draw(Engine& e) {
        if (stage_ == 0) return;
        for (const Person& p : people_) {
            if (p.spot < 0) continue;
            const Spot& s = spots_[size_t(p.spot)];
            if (!s.picture) continue;
            double f = 0;
            const int ph = phase(p, f);
            const Rect* r = nullptr;
            f = std::clamp(f, 0.0, 1.0);
            if (ph == 1 && !s.show.empty()) r = &s.show[std::min(size_t(s.show.size() * f), s.show.size() - 1)];
            else if (ph == 2 && !s.show.empty()) r = &s.show.back();
            else if (ph == 3 && !s.hide.empty()) r = &s.hide[std::min(size_t(s.hide.size() * f), s.hide.size() - 1)];
            if (r) e.draw({kPuzzleLayer10Z, s.picture, *r, s.place.left, s.place.top});
        }
    }
    uint16_t markedValue_ = 0xFFFF, othersValue_ = 0xFFFF;
    std::string panel_, lineTemplate_;
    // (The pointer shape, the eleven timing numbers and the stand-in's line latch are shared by the whole game, as the
    // original keeps them: the last record read sets them, and the latch outlasts a visit.)
    static inline uint16_t shape_ = 0;
    static inline std::array<double, 11> f_{};
    static inline bool peekLatch_ = false;
    std::vector<Spot> spots_;
    std::vector<Person> people_;
    double strip_ = 1;
    // As it stands.
    int stage_ = 0, pending_ = -1, lines_ = 0;
    bool clicksAllowed_ = true;
    double clockT_ = 0, startL_ = 0, endW_ = 0, endE_ = 0;
    std::vector<int> queue_;
    PuzzleTicks clock_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 8's arcade game (`arcade`, 1256 bytes), a paddle, a ball and rows of bricks; no class plays a game in real time
// with a ball, so it is a class of its own. The paddle moves while the left or right key is down (its speed in pixels
// over its milliseconds), held in the play window; the ball rests on it until the serve key (the record's three keys:
// Left, Right, Space in every record), then flies at its speed: off the paddle's top it is turned by where it hit (see
// bounceOffPaddle), off walls, brick sides, the paddle's sides and the window's corners it bounces; the bottom loses it
// (or bounces, where the record says). A brick hit shows dying for 125 ms and scores its points times a bonus that
// falls from the record's factor over its bonus seconds (then 1); the three brick sounds in turn, the bounce sound for
// the rest, the milestone sound each time the score passes a step. A sublevel cleared: its sound, the wait, the next
// (all cleared: the last sound, the wait, the solved outcome). The ball lost: the sublevel's score gone, the lost
// sound, the wait, and the sublevel again with new bricks; there are no lives and no way out of its own. Bricks: each
// cell by chance empty or one of four kinds, drawn again while fewer than half are filled. The collision codes, the
// score and time displays and the three messages follow the original (see collide and draw).
class ArcadePuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        sublevels_ = std::clamp<int32_t>(in.s32(), 1, 6);
        for (auto& g : grid_) {
            g.first = in.s32();
            g.second = in.s32();
        }
        for (auto& o : origin_) {
            o.first = in.s32();
            o.second = in.s32();
        }
        ballSource_ = in.rect();
        paddleSource_ = in.rect();
        for (Rect& r : brickSource_) r = in.rect();
        for (Rect& r : dyingSource_) r = in.rect();
        for (Rect& r : scoreDigits_) r = in.rect();
        for (Rect& r : timeDigits_) r = in.rect();
        colonSource_ = in.rect();
        for (Rect& r : messageSource_) r = in.rect();
        waitMs_ = uint32_t(std::max(in.s32(), 0));
        window_ = in.rect();
        offsetX_ = in.s32();
        offsetY_ = in.s32();
        scoreX_ = in.s32();
        scoreY_ = in.s32();
        timeX_ = in.s32();
        timeY_ = in.s32();
        scoreSpacing_ = in.s32();
        timeSpacing_ = in.s32();
        paddleLine_ = in.s32();
        leftKey_ = in.s32();
        rightKey_ = in.s32();
        serveKey_ = in.s32();
        paddleMs_ = std::max(in.s32(), 1);
        ballMs_ = std::max(in.s32(), 1);
        paddlePixels_ = in.f32();
        ballPixels_ = in.f32();
        leastAngle_ = in.s32();
        mostAngle_ = in.s32();
        randomServe_ = in.u8() != 0;
        bottomBounces_ = in.u8() != 0;
        runningScore_ = in.u8() != 0;
        pointerToCorner_ = in.u8() != 0;  // (the start puts the pointer at the corner, as the memory game's)
        milestone_ = in.s32();
        bonusFactor_ = in.s32();
        bonusSeconds_ = in.s32();
        perBrick_ = in.s32();
        serveSound_.readNormal(in);
        bounceSound_.readNormal(in);
        for (SoundRef& s : brickSound_) s.readNormal(in);
        milestoneSound_.readNormal(in);
        clearedSound_.readNormal(in);
        solved_.change = readSceneChange(in);
        in.skip(2);
        solved_.flag.label = in.s16();
        solved_.flag.value = uint8_t(in.u16());
        allClearedSound_.readNormal(in);
        lostSound_.readNormal(in);
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            if (pointerToCorner_) e.askPointerJumpToCorner();  // (as the memory game's start)
            picture_ = e.resources().image(image_);
            cleared_.fill(false);
            scores_.fill(0);
            lastMs_ = now;
            buildPaddleTable();
            build(e, now);
            state = State::Run;
        }
        if (state == State::Trigger) {
            solved_.apply(e);
            finish();
            return;
        }
        e.requestArrows();
        e.requestPlainKeys();
        e.requestSpace();
        bool serve = false;
        for (int key = e.takeKey(); key >= 0; key = e.takeKey()) {
            if (key == ' ' && serveKey_ == kVkSpace) serve = true;
        }
        const uint32_t elapsed = std::min<uint32_t>(now - lastMs_, 100);
        lastMs_ = now;
        // Bricks hit are taken away 125 ms later.
        for (Brick& b : bricks_) {
            if (b.dyingUntilMs != 0 && now >= b.dyingUntilMs) {
                b.dyingUntilMs = 0;
                b.kind = -1;
            }
        }
        switch (stage_) {
            case Stage::Play:
                play(e, now, elapsed, serve);
                break;
            case Stage::Wait:
                if (now < untilMs_) break;
                if (allDone_) {
                    state = State::Trigger;
                } else {
                    build(e, now);
                }
                break;
        }
        draw(e);
    }

private:
    enum class Stage { Play, Wait };
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr int32_t kVkLeft = 0x25, kVkUp = 0x26, kVkRight = 0x27, kVkDown = 0x28, kVkSpace = 0x20;
    struct Brick {
        int kind = -1;  // -1 none
        uint32_t dyingUntilMs = 0;
    };
    bool held(Engine& e, int32_t vk) const {
        if (vk == kVkLeft) return e.arrowHeld(Engine::Key::Left);
        if (vk == kVkRight) return e.arrowHeld(Engine::Key::Right);
        if (vk == kVkUp) return e.arrowHeld(Engine::Key::Up);
        if (vk == kVkDown) return e.arrowHeld(Engine::Key::Down);
        return false;
    }
    int32_t ballW() const { return std::max(ballSource_.width(), 1); }
    int32_t ballH() const { return std::max(ballSource_.height(), 1); }
    int32_t paddleW() const { return std::max(paddleSource_.width(), 1); }
    int32_t paddleH() const { return std::max(paddleSource_.height(), 1); }
    int32_t paddleTop() const { return window_.bottom - paddleLine_ - paddleH(); }
    int32_t brickW() const { return std::max(brickSource_[0].width(), 1); }
    int32_t brickH() const { return std::max(brickSource_[0].height(), 1); }
    int32_t score() const {
        int32_t total = scores_[size_t(level_)];
        if (runningScore_) {
            for (int32_t i = 0; i < sublevels_; ++i) total += i == level_ ? 0 : scores_[size_t(i)];
        }
        return std::min(total, 12000000);
    }
    void build(Engine& e, uint32_t now) {
        level_ = 0;
        while (level_ < sublevels_ && cleared_[size_t(level_)]) ++level_;
        if (level_ >= sublevels_) level_ = sublevels_ - 1;
        cols_ = std::clamp<int32_t>(grid_[size_t(level_)].first, 0, 64);
        rows_ = std::clamp<int32_t>(grid_[size_t(level_)].second, 0, 64);
        bricks_.assign(size_t(cols_ * rows_), Brick{});
        int32_t filled = 0;
        do {
            for (Brick& b : bricks_) {
                const int k = krol::UniformInt<int>(0, 4)(e.random());
                b.kind = k == 4 ? -1 : k;
                filled += k == 4 ? 0 : 1;
            }
        } while (!bricks_.empty() && filled * 2 < int32_t(bricks_.size()));
        paddleX_ = float(window_.left + (window_.width() - paddleW()) / 2);
        onPaddle_ = true;
        ballOffset_ = randomServe_ && paddleW() > ballW() ? float(krol::UniformInt<int32_t>(0, paddleW() - ballW() - 1)(e.random()))
                                                          : float((paddleW() - ballW()) / 2);
        placeOnPaddle();
        startMs_ = now;
        scores_[size_t(level_)] = 0;
        lastStep_ = 0;
        brickSoundAt_ = 0;
        stage_ = Stage::Play;
        shownMessage_.fill(false);  // (the three messages are taken down as the next sublevel is built)
    }
    void placeOnPaddle() {
        ballX_ = paddleX_ + ballOffset_;
        ballY_ = float(paddleTop() - ballH());
        lastX_ = int32_t(ballX_);
        lastY_ = int32_t(ballY_);
    }
    // (In game 8: the paddle's table, built as the puzzle starts. Walking in from both ends at once, column i and its
    // mirror take the unit vector (1, 0) turned by the record's least angle plus i steps of (most - least) / (half the
    // paddle's width) degrees, and as their second entry that vector reflected about (0, 1); y counts up here. The walk
    // stops when the two ends meet.)
    void buildPaddleTable() {
        const int32_t w = paddleW(), half = w / 2;
        paddleTable_.assign(size_t(w), {});
        const double step = half > 0 ? double(mostAngle_ - leastAngle_) / double(half) : 0.0;
        double angle = double(leastAngle_);
        for (int32_t i = 0, j = w - 1; i <= half && i < w; ++i, --j) {
            const double r = angle * 3.14159265358979 / 180.0;
            const std::array<double, 2> first{std::cos(r), std::sin(r)};
            const std::array<double, 2> second{-first[0], first[1]};
            paddleTable_[size_t(i)] = {first, second};
            if (j >= 0) paddleTable_[size_t(j)] = {first, second};
            angle += step;
            if (i + 1 == j || i >= j) break;
        }
    }
    // The paddle column under the ball's middle, held to the paddle.
    int32_t paddleColumn() const {
        return std::clamp(int32_t(ballX_ - paddleX_) + ballW() / 2, 0, paddleW() - 1);
    }
    // (In game 8: off the paddle's top the ball's direction is reflected about (0, 1), then the table's entry of the
    // column hit is added, the first when the ball came in going right and down, the second going left and down
    // (nothing otherwise), and the sum made a unit vector. No least steepness is kept.)
    void bounceOffPaddle() {
        if (paddleTable_.empty()) return;
        const double inX = dx_, inY = -dy_;  // y up
        double x = inX, y = -inY;
        const auto& entry = paddleTable_[size_t(paddleColumn())];
        if (inX < 0 && inY < 0) {
            x += entry[1][0];
            y += entry[1][1];
        } else if (inX > 0 && inY < 0) {
            x += entry[0][0];
            y += entry[0][1];
        }
        const double len = std::sqrt(x * x + y * y);
        if (len > 0) {
            dx_ = x / len;
            dy_ = -y / len;
        }
    }
    // (In game 8: the collision test of a frame, the first that holds, strict compares on the ball's whole-pixel rect
    // against the play window and the paddle (inclusive rects): 0 the paddle's top (the ball's bottom put on it); 13 /
    // 14 the bottom corners (put in the corner; lost, -1, unless the bottom bounces); 11 / 12 the top corners; 6 the
    // bottom (or lost); 1 / 2 the paddle's sides; the walls 3 (left), 5 (right), 4 (top), each putting the ball against
    // what it met. Else, with the ball's middle point in the brick area (the window's corner plus the sublevel's
    // origin, the grid's columns and rows of the first brick's size), the brick test: the cell under the point; a live
    // brick there is hit, and the segment from the last accepted point to this
    // one is tested against its edges whose neighbor is none, in the order top 8, bottom 10, left 7, right 9 (the ball
    // put against that edge), none 15. Last, a ball not wholly inside the window gives 16 (back to the last accepted
    // place) unless lost. kNoCode: nothing met. The ball's corrected place in x, y; the brick hit in brick.)
    static constexpr int kNoCode = 99;
    int collide(uint32_t now, int32_t& x, int32_t& y, int& brick) {
        const int32_t w = ballW(), h = ballH();
        const int32_t pl = int32_t(paddleX_), pr = pl + paddleW() - 1, pt = paddleTop();
        const int32_t wl = window_.left, wr = window_.right - 1, wt = window_.top, wb = window_.bottom - 1;
        const int32_t l = x, r = x + w - 1, t = y, b = y + h - 1;
        int code = kNoCode;
        if (l > pl && r < pr && b > pt) {
            y = pt - h + 1;
            code = 0;
        } else if (l < wl && b > wb) {
            x = wl;
            y = wb - h + 1;
            code = bottomBounces_ ? 13 : -1;
        } else if (r > wr && b > wb) {
            x = wr - w + 1;
            y = wb - h + 1;
            code = bottomBounces_ ? 14 : -1;
        } else if (l < wl && t < wt) {
            x = wl;
            y = wt;
            code = 11;
        } else if (r > wr && t < wt) {
            x = wr - w + 1;
            y = wt;
            code = 12;
        } else if (b > wb) {
            y = wb - h + 1;
            code = bottomBounces_ ? 6 : -1;
        } else if (l < pl && pl < r && t > pt) {
            x = pl - w + 1;
            code = 1;
        } else if (l < pr && pr < r && t > pt) {
            x = pr;
            code = 2;
        } else if (l < wl) {
            x = wl;
            code = 3;
        } else if (r > wr) {
            x = wr - w + 1;
            code = 5;
        } else if (t < wt) {
            y = wt;
            code = 4;
        } else {
            code = brickTest(now, x, y, brick);
        }
        if (code == -1) return code;
        if (!(x >= wl && x + w - 1 <= wr && y >= wt && y + h - 1 <= wb)) code = 16;
        return code;
    }
    int brickTest(uint32_t now, int32_t& x, int32_t& y, int& brick) {
        const auto& o = origin_[size_t(level_)];
        const int32_t bw = brickW(), bh = brickH();
        const int32_t areaL = offsetX_ + o.first, areaT = offsetY_ + o.second;
        const int32_t areaR = areaL + cols_ * bw - 1, areaB = areaT + rows_ * bh - 1;
        const int32_t sx = x + offsetX_ + ballW() / 2, sy = y + offsetY_ + ballH() / 2;  // the ball's middle
        if (sx < areaL || sx > areaR || sy < areaT || sy > areaB) return kNoCode;
        const int32_t col = (sx - areaL) / bw, row = (sy - areaT) / bh;
        const int32_t index = row * cols_ + col;
        if (index < 0 || index >= int32_t(bricks_.size())) return kNoCode;
        Brick& hit = bricks_[size_t(index)];
        if (hit.kind < 0 || hit.dyingUntilMs != 0) return kNoCode;
        const auto none = [&](int32_t c, int32_t r) {
            return c < 0 || r < 0 || c >= cols_ || r >= rows_ || bricks_[size_t(r * cols_ + c)].kind < 0 ||
                   bricks_[size_t(r * cols_ + c)].dyingUntilMs != 0;
        };
        hit.dyingUntilMs = now + 125;
        brick = index;
        const int32_t bl = areaL + col * bw, bt = areaT + row * bh, br = bl + bw - 1, bb = bt + bh - 1;
        const int32_t fx = lastX_ + offsetX_ + ballW() / 2, fy = lastY_ + offsetY_ + ballH() / 2;
        if (none(col, row - 1) && crosses(fx, fy, sx, sy, bl, bt, br, bt)) {
            y = bt - offsetY_ - ballH() + 1;
            return 8;
        }
        if (none(col, row + 1) && crosses(fx, fy, sx, sy, bl, bb, br, bb)) {
            y = bb - offsetY_;
            return 10;
        }
        if (none(col - 1, row) && crosses(fx, fy, sx, sy, bl, bt, bl, bb)) {
            x = bl - offsetX_ - ballW() + 1;
            return 7;
        }
        if (none(col + 1, row) && crosses(fx, fy, sx, sy, br, bt, br, bb)) {
            x = br - offsetX_;
            return 9;
        }
        return 15;
    }
    // Whether the segments a-b and c-d cross, in game 8: the four turns (each end of one segment against the other);
    // any turn of 0 (an end on the other's line, wherever along it) counts as crossing, else the ends of each lie
    // strictly on both sides of the other.
    static bool crosses(int64_t ax, int64_t ay, int64_t bx, int64_t by, int64_t cx, int64_t cy, int64_t dx, int64_t dy) {
        const auto side = [](int64_t px, int64_t py, int64_t qx, int64_t qy, int64_t rx, int64_t ry) {
            const int64_t v = (qx - px) * (ry - py) - (qy - py) * (rx - px);
            return v > 0 ? 1 : v < 0 ? -1 : 0;
        };
        const int d1 = side(ax, ay, bx, by, cx, cy), d2 = side(ax, ay, bx, by, dx, dy);
        const int d3 = side(cx, cy, dx, dy, ax, ay), d4 = side(cx, cy, dx, dy, bx, by);
        if (d1 == 0 || d2 == 0 || d3 == 0 || d4 == 0) return true;
        return d1 != d2 && d3 != d4;
    }
    // The score of a brick met (codes 7 to 10 and 15) and the brick sound in turn.
    void scoreBrick(Engine& e, uint32_t now) {
        const double seconds = double(now - startMs_) / 1000.0;
        const double times = bonusSeconds_ > 0 && seconds <= double(bonusSeconds_) ? double(bonusFactor_) * (double(bonusSeconds_) - seconds) / double(bonusSeconds_) : 1.0;
        scores_[size_t(level_)] += int32_t(double(perBrick_) * times);
        brickSound_[brickSoundAt_].play(e);
        brickSoundAt_ = (brickSoundAt_ + 1) % brickSound_.size();
        if (milestone_ > 0) {
            const int32_t step = score() / milestone_;
            if (step > lastStep_) {
                lastStep_ = step;
                milestoneSound_.play(e);
            }
        }
    }
    void play(Engine& e, uint32_t now, uint32_t elapsed, bool serve) {
        // (Games 8 to 15: in the makers' developer mode, W held wins the round and L held loses it, each frame; taken
        // as the round's bricks all cleared and as the ball lost.)
        if (e.developerKeyHeld('W')) {
            for (Brick& b : bricks_) b.kind = -1;
        } else if (e.developerKeyHeld('L')) {
            lost(e, now);
            return;
        }
        const float paddleMove = paddlePixels_ * float(elapsed) / float(paddleMs_);
        if (held(e, leftKey_)) paddleX_ -= paddleMove;
        if (held(e, rightKey_)) paddleX_ += paddleMove;
        paddleX_ = std::clamp(paddleX_, float(window_.left), float(std::max(window_.right - paddleW(), window_.left)));
        if (onPaddle_) {
            placeOnPaddle();
            if (serve) {
                // (In game 8: the serve takes the table's entry of the column under the ball, the first or the second
                // by chance.)
                onPaddle_ = false;
                if (paddleTable_.empty()) buildPaddleTable();
                const auto& entry = paddleTable_[size_t(paddleColumn())][size_t(krol::UniformInt<int>(0, 1)(e.random()))];
                dx_ = entry[0];
                dy_ = -entry[1];
                serveSound_.play(e);
            }
            return;
        }
        // (In game 8: each frame the ball moves by its direction, speed and the frame's time, then one collision test
        // (collide) gives a code; codes 0, 4, 6, 8 and 10 take the corrected y, 1, 2, 3, 5, 7 and 9 the corrected x, 11
        // to 14 both, 16 puts the ball back at its last accepted place, 15 changes nothing; the place is kept as the
        // last accepted unless the code is 15, 16 or lost. The turn by the code: 0 off the paddle (bounceOffPaddle); 1,
        // 2, 15 and 16 sent straight back; 3 to 10 reflected about the code's axis; 11 to 14 set to the corner's fixed
        // slant away. Sounds: 7 to 10 and 15 the brick sound in turn with the brick's score; 0 to 6, 11 to 14 and 16
        // the bounce sound.)
        const double distance = double(ballPixels_) * double(elapsed) / double(ballMs_);
        ballX_ = float(ballX_ + dx_ * distance);
        ballY_ = float(ballY_ + dy_ * distance);
        int32_t x = int32_t(ballX_), y = int32_t(ballY_);
        int brick = -1;
        const int code = collide(now, x, y, brick);
        if (code == -1) {
            lost(e, now);
            return;
        }
        if (code == 0 || code == 4 || code == 6 || code == 8 || code == 10) {
            ballY_ = float(y);
        } else if (code == 1 || code == 2 || code == 3 || code == 5 || code == 7 || code == 9) {
            ballX_ = float(x);
        } else if (code >= 11 && code <= 14) {
            ballX_ = float(x);
            ballY_ = float(y);
        } else if (code == 16) {
            ballX_ = float(lastX_);
            ballY_ = float(lastY_);
        }
        if (code != 15 && code != 16) {
            lastX_ = int32_t(ballX_);
            lastY_ = int32_t(ballY_);
        }
        constexpr double kSlant = 0.70710677;
        if (code == 0) {
            bounceOffPaddle();
        } else if (code == 1 || code == 2 || code == 15 || code == 16) {
            dx_ = -dx_;
            dy_ = -dy_;
        } else if (code == 3 || code == 5 || code == 7 || code == 9) {
            dx_ = -dx_;
        } else if (code == 4 || code == 6 || code == 8 || code == 10) {
            dy_ = -dy_;
        } else if (code >= 11 && code <= 14) {
            dx_ = code == 11 || code == 13 ? kSlant : -kSlant;
            dy_ = code == 11 || code == 12 ? kSlant : -kSlant;
        }
        if ((code >= 7 && code <= 10) || code == 15) scoreBrick(e, now);
        else if (code != kNoCode) bounceSound_.play(e);
        const bool left = std::any_of(bricks_.begin(), bricks_.end(), [](const Brick& b) { return b.kind >= 0; });
        if (!left) {
            cleared_[size_t(level_)] = true;
            allDone_ = std::all_of(cleared_.begin(), cleared_.begin() + sublevels_, [](bool c) { return c; });
            (allDone_ ? allClearedSound_ : clearedSound_).play(e);
            // (The sublevel's message, or after the last sublevel only the solved one.)
            shownMessage_[allDone_ ? 1 : 0] = true;
            untilMs_ = now + waitMs_;
            stage_ = Stage::Wait;
        }
    }
    void lost(Engine& e, uint32_t now) {
        scores_[size_t(level_)] = 0;
        lostSound_.play(e);
        shownMessage_[2] = true;
        allDone_ = false;
        untilMs_ = now + waitMs_;
        stage_ = Stage::Wait;
    }
    void draw(Engine& e) {
        if (!picture_) return;
        const auto& o = origin_[size_t(level_)];
        for (int32_t r = 0; r < rows_; ++r) {
            for (int32_t c = 0; c < cols_; ++c) {
                const Brick& b = bricks_[size_t(r * cols_ + c)];
                if (b.kind < 0) continue;
                const Rect& src = b.dyingUntilMs != 0 ? dyingSource_[size_t(b.kind)] : brickSource_[size_t(b.kind)];
                e.draw({kPuzzleZ, picture_, src, offsetX_ + o.first + c * brickW(), offsetY_ + o.second + r * brickH()});
            }
        }
        e.draw({kPuzzleZ + 1, picture_, paddleSource_, offsetX_ + int32_t(paddleX_), offsetY_ + paddleTop()});
        if (stage_ == Stage::Play) e.draw({kPuzzleZ + 2, picture_, ballSource_, offsetX_ + int32_t(ballX_), offsetY_ + int32_t(ballY_)});
        // (In game 8: the score display, the score in decimal with no padding, each digit drawn keyed from its source
        // left to right from the display's place, top-aligned, advancing by the digit's width and the spacing; the time
        // display, the minutes and the seconds since the sublevel began (each held at 59) in two digits each with the
        // colon between, its top at the place's y + (digit 0's height - the colon's height) / 2. Both from the puzzle's
        // picture, at their places in the view.)
        const auto digits = [&](const std::string& s, const std::array<Rect, 10>& source, int32_t& x, int32_t y, int32_t spacing) {
            for (char c : s) {
                if (c < '0' || c > '9') continue;
                const Rect& src = source[size_t(c - '0')];
                e.draw({kPuzzleZ + 3, picture_, src, x, y});
                x += src.width() + spacing;
            }
        };
        int32_t x = scoreX_;
        digits(std::to_string(score()), scoreDigits_, x, scoreY_, scoreSpacing_);
        const uint32_t seconds = (e.totalTimeMs() - startMs_) / 1000;
        const uint32_t minutes = std::min<uint32_t>(seconds / 60, 59), secs = seconds / 60 > 59 ? 59 : seconds % 60;
        const auto two = [](uint32_t v) { return std::string(1, char('0' + v / 10)) + char('0' + v % 10); };
        x = timeX_;
        digits(two(minutes), timeDigits_, x, timeY_, timeSpacing_);
        e.draw({kPuzzleZ + 3, picture_, colonSource_, x, timeY_ + (timeDigits_[0].height() - colonSource_.height()) / 2});
        x += colonSource_.width() + timeSpacing_;
        digits(two(secs), timeDigits_, x, timeY_, timeSpacing_);
        // (The three messages (the sublevel solved, all solved, the failure), each drawn keyed centered in the view
        // over everything else, from the moment it is shown until the next sublevel is built.)
        const Rect& view = e.boot().viewport;
        for (size_t i = 0; i < 3; ++i) {
            if (!shownMessage_[i] || messageSource_[i].empty()) continue;
            const Rect& src = messageSource_[i];
            e.draw({kPuzzleZ + 4, picture_, src, (view.width() - src.width()) / 2, (view.height() - src.height()) / 2});
        }
    }

    std::array<Rect, 10> scoreDigits_{}, timeDigits_{};
    Rect colonSource_;
    std::array<Rect, 3> messageSource_{};
    int32_t scoreX_ = 0, scoreY_ = 0, timeX_ = 0, timeY_ = 0, scoreSpacing_ = 0, timeSpacing_ = 0;
    std::array<bool, 3> shownMessage_{};
    int32_t lastX_ = 0, lastY_ = 0;  // the last accepted place (see collide)
    std::string image_;
    int32_t sublevels_ = 1;
    std::array<std::pair<int32_t, int32_t>, 6> grid_{}, origin_{};
    Rect ballSource_, paddleSource_, window_;
    std::array<Rect, 4> brickSource_{}, dyingSource_{};
    uint32_t waitMs_ = 0;
    int32_t offsetX_ = 0, offsetY_ = 0, paddleLine_ = 0, leftKey_ = 0, rightKey_ = 0, serveKey_ = 0, paddleMs_ = 1, ballMs_ = 1;
    float paddlePixels_ = 0, ballPixels_ = 0;
    int32_t leastAngle_ = 0, mostAngle_ = 0, milestone_ = 0, bonusFactor_ = 0, bonusSeconds_ = 0, perBrick_ = 0;
    bool randomServe_ = false, bottomBounces_ = false, runningScore_ = false, pointerToCorner_ = false;
    SoundRef serveSound_, bounceSound_, milestoneSound_, clearedSound_, allClearedSound_, lostSound_;
    std::array<SoundRef, 3> brickSound_{};
    Outcome solved_;

    std::shared_ptr<const Surface> picture_;
    Stage stage_ = Stage::Play;
    std::array<bool, 6> cleared_{};
    std::array<int32_t, 6> scores_{};
    int32_t level_ = 0, cols_ = 0, rows_ = 0, lastStep_ = 0;
    std::vector<Brick> bricks_;
    float paddleX_ = 0, ballX_ = 0, ballY_ = 0, ballOffset_ = 0;
    double dx_ = 0, dy_ = -1;
    std::vector<std::array<std::array<double, 2>, 2>> paddleTable_;  // per paddle column: two unit vectors, y up
    bool onPaddle_ = true, allDone_ = false;
    size_t brickSoundAt_ = 0;
    uint32_t startMs_ = 0, lastMs_ = 0, untilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    std::string testText(const std::string& name) const override;
#endif
};

// Game 9's whale game (`whale-survivor`, 2786 bytes); no class swims a character among moving fish in real time, so it
// is a class of its own. A start screen with two buttons (0 play, 1 quit; each pressed for the record's time with the
// interface click replayed, then acting); play: Dally the whale moves left or right inside the play rect, dives with
// down to the bottom line and rises with up (one key a frame, in the order left, right, down, up), floats up with no
// key to the surface line, where on coming up she may blow (one chance in the record's N, the spout's eight frames, no
// key taken meanwhile); under water the oxygen gauge steps each step time (its sound) and at step 9 she is hurt; the
// score's multiplier is 1 + the time since the dive began x the bonus / (step time x 8). Fish and hazards (six kinds
// each, a hazard's y a whale's height lower in the band) swim left at their own speed, topped up to their counts,
// entering at the play rect's right edge cut to one pixel and growing, trimmed as they leave at the left and dropped
// once past it; a fish met (its kind's hit boxes) is eaten (its sound, its points x the multiplier, the milestone sound
// each milestone), the target score wins (the win screen and sound, the wait, the solved outcome); a hazard hurts (its
// sound): she is put down to 10 below the surface line, floats back, and loses a life there; with none left the
// try-again screen (its sound; button 0 starts again). Quit: its sound and the way out's outcome. The score display
// (the record's ten digits, place and spacing). The details are at each part below.
class WhalePuzzle : public Puzzle {
public:
    void read(In& in) override {
        const size_t base = in.pos();
        const auto at = [&](size_t offset) { in.seek(base + offset); };
        image_ = in.name();
        for (std::string& s : screenImage_) s = in.name();
        at(0x84);
        whaleSource_ = in.rect();
        deadSource_ = in.rect();
        lifeSource_ = in.rect();
        for (int hazard = 0; hazard < 2; ++hazard) {
            at(hazard ? 0x2f4 : 0xb4);
            for (Kind& k : kinds_[size_t(hazard)]) k.source = in.rect();
            at(hazard ? 0x354 : 0x114);
            for (Kind& k : kinds_[size_t(hazard)]) {
                for (HitBox& b : k.boxes) {
                    b.used = in.s32() != 0;
                    b.area = in.rect();
                }
            }
        }
        at(0x534);
        for (auto& b : buttonSource_) {
            b[0] = in.rect();
            b[1] = in.rect();
        }
        for (Rect& r : scoreDigits_) r = in.rect();  // (+0x574: the score's ten digits)
        at(0x614);
        for (Rect& r : seaweedSource_) r = in.rect();
        for (Rect& r : gaugeSource_) r = in.rect();
        for (Rect& r : spoutSource_) r = in.rect();
        surfaceLine_ = in.s32();
        bottomLine_ = in.s32();
        bandTop_ = in.s32();
        bandBottom_ = in.s32();
        spoutOffset_ = in.s32();
        in.skip(4);  // (+0x798: stored, used nowhere in the puzzle)
        scoreX_ = in.s32();  // (+0x79c, +0x7a0: the score's place)
        scoreY_ = in.s32();
        in.skip(8);
        gaugePlace_ = in.rect();
        for (Rect& r : lifePlace_) r = in.rect();
        for (Rect& r : buttonPlace_) r = in.rect();
        play_ = in.rect();
        screenPlace_ = in.rect();
        for (Rect& r : seaweedPlace_) r = in.rect();
        for (int32_t& k : keys_) k = in.s32();
        blowFrameMs_ = std::max(in.s32(), 1);
        wonWaitMs_ = std::max(in.s32(), 0);
        sideMs_ = std::max(in.s32(), 1);
        diveMs_ = std::max(in.s32(), 1);
        floatMs_ = std::max(in.s32(), 1);
        sidePixels_ = in.f32();
        divePixels_ = in.f32();
        floatPixels_ = in.f32();
        for (int hazard = 0; hazard < 2; ++hazard) {
            speedMs_[size_t(hazard)] = std::max(in.s32(), 1);
            least_[size_t(hazard)] = in.f32();
            most_[size_t(hazard)] = in.f32();
        }
        in.skip(4);  // (+0x8e4)
        oxygenStepMs_ = std::max(in.s32(), 1);
        pressMs_ = std::max(in.s32(), 0);
        counts_[0] = std::clamp(in.s32(), 0, 64);
        counts_[1] = std::clamp(in.s32(), 0, 64);
        scoreSpacing_ = in.s32();  // (+0x8f8)
        randomStart_ = in.u8() != 0;
        pointerToCorner_ = in.u8() != 0;  // (the start puts the pointer at the corner, as the memory game's)
        milestone_ = in.s32();
        for (int32_t& p : points_) p = in.s32();
        bonus_ = in.f32();
        target_ = in.s32();
        blowChance_ = std::max(in.s32(), 1);
        eatSound_.readNormal(in);
        hurtSound_.readNormal(in);
        blowSound_.readNormal(in);
        oxygenSound_.readNormal(in);
        milestoneSound_.readNormal(in);
        at(0xa1b);
        solved_.change = readSceneChange(in);
        at(0xa31);
        solved_.flag.label = in.s16();
        solved_.flag.value = uint8_t(in.u16());
        winSound_.readNormal(in);
        at(0xa66);
        exit_.change = readSceneChange(in);
        at(0xa7c);
        exit_.flag.label = in.s16();
        exit_.flag.value = uint8_t(in.u16());
        quitSound_.readNormal(in);
        tryAgainSound_.readNormal(in);
    }
    // (Each button has a mark, 0 up (drawn up, takes a press), 1 pressed (drawn down), 2 gone (neither drawn nor
    // pressed): both up on the start and try-again screens; in play the quit button only; neither once won or quitting.
    // A press puts its button down, the interface click replayed; once the record's time is over the button acts, when
    // the screen it is on looks for it.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        for (size_t b = 0; b < 2; ++b) {
            if (mark_[b] == 0 && buttonPlace_[b].contains(x, y)) return 1;
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        for (size_t b = 0; b < 2; ++b) {
            if (mark_[b] != 0 || !buttonPlace_[b].contains(x, y)) continue;
            mark_[b] = 1;
            pressedUntilMs_[b] = e.totalTimeMs() + uint32_t(pressMs_);
            e.replayChannel(23);
            return true;
        }
        return false;
    }
    // A pressed button whose time is over acts (its mark stays until the screen changes).
    void released(uint32_t now) {
        for (size_t b = 0; b < 2; ++b) {
            if (mark_[b] == 1 && now > pressedUntilMs_[b]) (b == 0 ? go_ : quit_) = true;
        }
    }
    void quit(Engine& e) {
        mark_ = {2, 2};
        quitSound_.play(e);
        quitting_ = true;
        state = State::Trigger;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            if (pointerToCorner_) e.askPointerJumpToCorner();  // (as the memory game's start)
            picture_ = e.resources().has(image_) ? e.resources().image(image_) : nullptr;
            for (size_t i = 0; i < 3; ++i) {
                screen_[i] = e.resources().has(screenImage_[i]) ? e.resources().image(screenImage_[i]) : nullptr;
            }
            setUp(e);
            stage_ = Stage::Start;
            mark_ = {0, 0};
            lastMs_ = now;
            state = State::Run;
        }
        if (state == State::Trigger) {
            (quitting_ ? exit_ : solved_).apply(e);
            finish();
            return;
        }
        e.requestArrows();
        const uint32_t elapsed = std::min<uint32_t>(now - lastMs_, 100);
        lastMs_ = now;
        if (stage_ == Stage::Start || stage_ == Stage::TryAgain) {
            released(now);
            if (go_) {
                go_ = false;
                if (stage_ == Stage::TryAgain) setUp(e);
                stage_ = Stage::Play;
                mark_ = {2, 0};
            }
            if (quit_) quit(e);
        } else if (stage_ == Stage::Play) {
            play(e, now, elapsed);
        }
        if (stage_ == Stage::Won && now >= wonUntilMs_) {
            quitting_ = false;
            state = State::Trigger;
        }
        draw(e);
    }

private:
    enum class Stage { Start, Play, Won, TryAgain };
    enum class Whale { Swim, Blow, Eat, Hurt };
    static constexpr int32_t kPuzzleZ = 100;
    struct HitBox {
        bool used = false;
        Rect area;  // in the source's own terms
    };
    struct Kind {
        Rect source;
        std::array<HitBox, 4> boxes{};
    };
    struct Thing {
        bool hazard = false;
        int kind = 0;
        float x = 0, perMs = 0;
        int32_t y = 0;
    };
    int32_t whaleW() const { return std::max(whaleSource_.width(), 1); }
    int32_t whaleH() const { return std::max(whaleSource_.height(), 1); }
    static int32_t roll(Engine& e, int32_t n) { return n > 0 ? krol::UniformInt<int32_t>(0, n - 1)(e.random()) : 0; }
    // (Kind rand() % 6; y in the fish band (a hazard a whale's height lower); speed = least + rand() % (int) (most -
    // least) + (rand() % 10) / 10 pixels over the kind's time.)
    Thing make(Engine& e, bool hazard) const {
        Thing t;
        t.hazard = hazard;
        t.kind = roll(e, 6);
        const Rect& src = kinds_[hazard ? 1 : 0][size_t(t.kind)].source;
        const int32_t band = bandBottom_ - bandTop_ + 1;
        t.y = hazard ? bandTop_ + whaleH() + roll(e, band - src.height() - whaleH()) : bandTop_ + roll(e, band - src.height());
        const size_t h = hazard ? 1 : 0;
        const float speed = least_[h] + float(roll(e, int32_t(most_[h] - least_[h]))) + float(roll(e, 10)) / 10.0f;
        t.perMs = speed / float(speedMs_[h]);
        return t;
    }
    void setUp(Engine& e) {
        things_.clear();
        for (int hazard = 0; hazard < 2; ++hazard) {
            for (int32_t i = 0; i < counts_[size_t(hazard)]; ++i) {
                Thing t = make(e, hazard != 0);
                const int32_t w = kinds_[size_t(hazard)][size_t(t.kind)].source.width();
                t.x = float(play_.left + roll(e, play_.width() - w));
                things_.push_back(t);
            }
        }
        // (A random start is play left + rand() % (play width - whale width - 1).)
        whaleX_ = randomStart_ ? float(play_.left + roll(e, play_.width() - whaleW() - 1)) : float(play_.left + (play_.width() - whaleW()) / 2);
        whaleTop_ = float(surfaceLine_);
        whale_ = Whale::Swim;
        lives_ = 3;
        score_ = 0;
        lastStep_ = 0;
        level_ = 0;
        under_ = wasBelow_ = justHurt_ = false;
        multiplier_ = 1.0f;
        lost_ = won_ = go_ = quit_ = false;
    }
    // The part of a thing inside the play rect: its source cut on either side, and where it goes.
    bool shown(const Thing& t, Rect& source, int32_t& x) const {
        const Rect& full = kinds_[t.hazard ? 1 : 0][size_t(t.kind)].source;
        const int32_t left = int32_t(t.x), right = left + full.width();
        const int32_t from = std::max(left, play_.left), to = std::min(right, play_.right);
        if (to <= from) return false;
        source = {full.left + (from - left), full.top, full.left + (to - left), full.bottom};
        x = from;
        return true;
    }
    // (In game 9: a frame of play is the whale's step (step), the fish and hazards topped up and moved, the hits (only
    // while she swims), the oxygen (only while she swims under water), the buttons; then a lost game goes to the
    // try-again screen, a won one to the win screen, the quit button quits.)
    void play(Engine& e, uint32_t now, uint32_t elapsed) {
        step(e, now, float(elapsed));
        // The fish and hazards: topped up (each new one entering at the right edge, a pixel shown), moved left, dropped
        // once past the left edge.
        for (int hazard = 0; hazard < 2; ++hazard) {
            int32_t have = 0;
            for (const Thing& t : things_) have += t.hazard == (hazard != 0) ? 1 : 0;
            for (; have < counts_[size_t(hazard)]; ++have) {
                Thing t = make(e, hazard != 0);
                t.x = float(play_.right - 1);
                things_.push_back(t);
            }
        }
        for (Thing& t : things_) t.x -= t.perMs * float(elapsed);
        things_.erase(std::remove_if(things_.begin(), things_.end(),
                                     [&](const Thing& t) {
                                         return int32_t(t.x) + kinds_[t.hazard ? 1 : 0][size_t(t.kind)].source.width() <= play_.left;
                                     }),
                      things_.end());
        if (whale_ == Whale::Swim) hits(e);
        // (The oxygen, while she swims under water: each step time the gauge steps on (its sound); at the ninth step it
        // stays at 8 and she is hurt. The multiplier meanwhile is 1 + the time since the dive began x the bonus / (step
        // time x 8), never under 1; elsewhere it keeps its last value.)
        if (under_ && whale_ == Whale::Swim) {
            if (now > nextStepMs_) {
                if (++level_ >= 9) {
                    level_ = 8;
                    hurt(e);
                }
                nextStepMs_ = now + uint32_t(oxygenStepMs_);
                oxygenSound_.play(e);
            }
            multiplier_ = std::max(1.0f, 1.0f + float(now - diveStartMs_) * (bonus_ / (float(oxygenStepMs_) * 8.0f)));
        }
        // (The score: held at 12,000,000; the milestone sound each time it passes another multiple of the milestone.)
        score_ = std::min<int64_t>(score_, 12000000);
        if (milestone_ > 0 && score_ / milestone_ > lastStep_) {
            lastStep_ = score_ / milestone_;
            milestoneSound_.play(e);
        }
        released(now);
        if (lost_) {
            lost_ = false;
            mark_ = {0, 0};
            go_ = false;
            tryAgainSound_.play(e);
            stage_ = Stage::TryAgain;
        } else if (won_) {
            mark_ = {2, 2};
            winSound_.play(e);
            wonUntilMs_ = now + uint32_t(wonWaitMs_);
            stage_ = Stage::Won;
        } else if (quit_) {
            quit(e);
        }
    }
    // (The whale's rect and each used hit box of a thing (placed with it, cut with its source) meet when a corner of
    // either lies within the other, edges included; the first thing met counts. A fish is eaten: the eat state for a
    // frame, its sound, the score + its kind's points x the multiplier (cut to a whole number), the target reached
    // wins. A hazard hurts her.)
    void hits(Engine& e) {
        const int32_t l = int32_t(whaleX_), t = int32_t(whaleTop_), r = l + whaleW() - 1, b = t + whaleH() - 1;
        const auto in = [](int32_t x, int32_t y, int32_t left, int32_t top, int32_t right, int32_t bottom) {
            return x >= left && x <= right && y >= top && y <= bottom;
        };
        for (size_t i = 0; i < things_.size(); ++i) {
            const Thing& thing = things_[i];
            Rect source;
            int32_t x = 0;
            if (!shown(thing, source, x)) continue;
            const Kind& kind = kinds_[thing.hazard ? 1 : 0][size_t(thing.kind)];
            bool met = false;
            for (const HitBox& box : kind.boxes) {
                if (!box.used || met) continue;
                const Rect cut = box.area.clipped(source);
                if (cut.empty()) continue;
                const Rect p = cut.moved(x - source.left, thing.y - source.top);
                const int32_t bl = p.left, bt = p.top, br = p.right - 1, bb = p.bottom - 1;
                met = in(l, t, bl, bt, br, bb) || in(r, t, bl, bt, br, bb) || in(l, b, bl, bt, br, bb) || in(r, b, bl, bt, br, bb) ||
                      in(bl, bt, l, t, r, b) || in(br, bt, l, t, r, b) || in(bl, bb, l, t, r, b) || in(br, bb, l, t, r, b);
            }
            if (!met) continue;
            const bool hazard = thing.hazard;
            const int32_t points = points_[size_t(thing.kind)];
            things_.erase(things_.begin() + std::ptrdiff_t(i));
            if (hazard) {
                hurt(e);
                return;
            }
            whale_ = Whale::Eat;
            eatSound_.play(e);
            score_ = int64_t(float(score_) + float(points) * multiplier_);
            if (score_ >= target_) won_ = true;
            return;
        }
    }
    void hurt(Engine& e) {
        hurtSound_.play(e);
        whale_ = Whale::Hurt;
        justHurt_ = true;
    }
    int32_t top() const { return int32_t(whaleTop_); }
    // (The whale's step by its state. Blowing: the spout's next frame at each frame time, back to swimming after the
    // eighth. Eating: back to swimming. Hurt: at once put down to 10 below the surface line if above it, then floating
    // up at the float speed; at the surface the gauge is emptied, she swims again and a life is lost, the last one
    // losing the game.)
    void step(Engine& e, uint32_t now, float dt) {
        switch (whale_) {
            case Whale::Swim:
                swim(e, now, dt);
                break;
            case Whale::Blow:
                if (now > nextFrameMs_) {
                    if (++blowFrame_ >= 8) {
                        whale_ = Whale::Swim;
                        wasBelow_ = false;
                    }
                    nextFrameMs_ = now + uint32_t(blowFrameMs_);
                }
                break;
            case Whale::Eat:
                whale_ = Whale::Swim;
                break;
            case Whale::Hurt:
                if (justHurt_) {
                    if (top() < surfaceLine_ + 10) whaleTop_ = float(surfaceLine_ + 10);
                    justHurt_ = false;
                }
                whaleTop_ -= dt * floatPixels_ / float(floatMs_);
                if (top() < surfaceLine_) {
                    whaleTop_ = float(surfaceLine_);
                    level_ = 0;
                    whale_ = Whale::Swim;
                    if (--lives_ <= 0) {
                        lives_ = 0;
                        lost_ = true;
                    }
                }
                break;
        }
    }
    static bool held(Engine& e, int32_t vk) {
        if (vk == 0x25) return e.arrowHeld(Engine::Key::Left);
        if (vk == 0x27) return e.arrowHeld(Engine::Key::Right);
        if (vk == 0x26) return e.arrowHeld(Engine::Key::Up);
        if (vk == 0x28) return e.arrowHeld(Engine::Key::Down);
        return false;
    }
    // (One key a frame, in the order left, right, down, up. Left and right move her within the play rect; down dives
    // her to the bottom line, and the first dive below the surface line starts her time under water (the gauge empty,
    // the next step a step time on, the dive's start for the multiplier, which is put back to 1); up rises to the
    // surface line, where her time under water ends and the multiplier is put back to 1. With no key: if she came up
    // from below and is just at the surface line, one chance in the record's N that she blows (the spout, its sound;
    // her time under water ends); she is marked as below while under the line, else her time under water ends; then she
    // floats up to the surface line, the gauge emptied there.)
    void swim(Engine& e, uint32_t now, float dt) {
        if (held(e, keys_[0])) {
            whaleX_ -= dt * sidePixels_ / float(sideMs_);
            if (int32_t(whaleX_) < play_.left) whaleX_ = float(play_.left);
        } else if (held(e, keys_[1])) {
            whaleX_ += dt * sidePixels_ / float(sideMs_);
            if (int32_t(whaleX_) + whaleW() - 1 > play_.right - 1) whaleX_ = float(play_.right - whaleW());
        } else if (held(e, keys_[3])) {
            whaleTop_ += dt * divePixels_ / float(diveMs_);
            if (top() + whaleH() - 1 > bottomLine_) whaleTop_ = float(bottomLine_ - whaleH() + 1);
            if (!under_ && top() > surfaceLine_) {
                under_ = true;
                level_ = 0;
                nextStepMs_ = now + uint32_t(oxygenStepMs_);
                diveStartMs_ = now;
                multiplier_ = 1.0f;
            }
        } else if (held(e, keys_[2])) {
            whaleTop_ -= dt * divePixels_ / float(diveMs_);
            if (top() < surfaceLine_) {
                whaleTop_ = float(surfaceLine_);
                level_ = 0;
                under_ = false;
                multiplier_ = 1.0f;
            }
        } else {
            if (wasBelow_ && whaleTop_ == float(surfaceLine_) && roll(e, blowChance_) == blowChance_ - 1) {
                whale_ = Whale::Blow;
                blowFrame_ = 0;
                nextFrameMs_ = now + uint32_t(blowFrameMs_);
                level_ = 0;
                under_ = false;
                blowSound_.play(e);
                return;
            }
            if (whaleTop_ > float(surfaceLine_)) {
                wasBelow_ = true;
            } else {
                wasBelow_ = false;
                under_ = false;
                level_ = 0;
            }
            whaleTop_ -= dt * floatPixels_ / float(floatMs_);
            if (top() < surfaceLine_) {
                whaleTop_ = float(surfaceLine_);
                level_ = 0;
            }
        }
    }
    void draw(Engine& e) {
        const auto put = [&](int32_t z, const Rect& src, int32_t x, int32_t y) {
            if (picture_ && !src.empty()) e.draw({z, picture_, src, x, y});
        };
        const int screen = stage_ == Stage::Start ? 0 : stage_ == Stage::TryAgain ? 1 : stage_ == Stage::Won ? 2 : -1;
        if (screen >= 0) {
            if (screen_[size_t(screen)]) e.draw({kPuzzleZ, screen_[size_t(screen)], screen_[size_t(screen)]->bounds(), screenPlace_.left, screenPlace_.top});
        } else {
            for (size_t i = 0; i < seaweedSource_.size(); ++i) put(kPuzzleZ, seaweedSource_[i], seaweedPlace_[i].left, seaweedPlace_[i].top);
            for (const Thing& t : things_) {
                Rect source;
                int32_t x = 0;
                if (shown(t, source, x)) put(kPuzzleZ + 1, source, x, t.y);
            }
            if (level_ >= 1 && level_ <= 8) put(kPuzzleZ + 2, gaugeSource_[size_t(level_ - 1)], gaugePlace_.left, gaugePlace_.top);
            for (int32_t i = 0; i < 3; ++i) {
                if (i < lives_) put(kPuzzleZ + 2, lifeSource_, lifePlace_[size_t(i)].left, lifePlace_[size_t(i)].top);
            }
            // (Hurt, Dally dead; blowing, the spout's frame and Dally; swimming or eating, Dally.)
            const int32_t wx = int32_t(whaleX_), wy = int32_t(whaleTop_);
            if (whale_ == Whale::Hurt) {
                put(kPuzzleZ + 3, deadSource_, wx, wy);
            } else if (whale_ == Whale::Blow) {
                const Rect& spout = spoutSource_[std::min<size_t>(size_t(blowFrame_), 7)];
                put(kPuzzleZ + 3, spout, wx + spoutOffset_, wy - spout.height());
                put(kPuzzleZ + 3, whaleSource_, wx, wy);
            } else {
                put(kPuzzleZ + 3, whaleSource_, wx, wy);
            }
        }
        // (The buttons by their marks: up, down, or not drawn.)
        for (size_t b = 0; b < 2; ++b) {
            if (mark_[b] <= 1) put(kPuzzleZ + 4, buttonSource_[b][size_t(mark_[b])], buttonPlace_[b].left, buttonPlace_[b].top);
        }
        // (The score display, a layer under the puzzle's pictures and up from the start: the score in decimal, each
        // digit from its source left to right from the record's place, top-aligned, advancing by the digit's width and
        // the record's spacing.)
        int32_t x = scoreX_;
        for (char c : std::to_string(score_)) {
            if (c < '0' || c > '9') continue;
            const Rect& src = scoreDigits_[size_t(c - '0')];
            put(kPuzzleZ - 1, src, x, scoreY_);
            x += src.width() + scoreSpacing_;
        }
    }

    std::string image_;
    std::array<std::string, 3> screenImage_;
    Rect whaleSource_, deadSource_, lifeSource_, gaugePlace_, play_, screenPlace_;
    std::array<std::array<Kind, 6>, 2> kinds_{};  // fish, hazards
    std::array<std::array<Rect, 2>, 2> buttonSource_{};  // up, down
    std::array<Rect, 7> seaweedSource_{}, seaweedPlace_{};
    std::array<Rect, 8> gaugeSource_{}, spoutSource_{};
    std::array<Rect, 3> lifePlace_{};
    std::array<Rect, 2> buttonPlace_{};
    int32_t surfaceLine_ = 0, bottomLine_ = 0, bandTop_ = 0, bandBottom_ = 0, spoutOffset_ = 0;
    std::array<int32_t, 4> keys_{};  // left, right, up, down
    int32_t blowFrameMs_ = 1, wonWaitMs_ = 0, sideMs_ = 1, diveMs_ = 1, floatMs_ = 1, oxygenStepMs_ = 1, pressMs_ = 0;
    float sidePixels_ = 0, divePixels_ = 0, floatPixels_ = 0, bonus_ = 0;
    std::array<int32_t, 2> speedMs_{1, 1}, counts_{};
    std::array<float, 2> least_{}, most_{};
    bool randomStart_ = false, pointerToCorner_ = false;
    int32_t milestone_ = 0, target_ = 0, blowChance_ = 1;
    std::array<int32_t, 6> points_{};
    SoundRef eatSound_, hurtSound_, blowSound_, oxygenSound_, milestoneSound_, winSound_, quitSound_, tryAgainSound_;
    Outcome solved_, exit_;

    std::shared_ptr<const Surface> picture_;
    std::array<std::shared_ptr<const Surface>, 3> screen_{};
    Stage stage_ = Stage::Start;
    Whale whale_ = Whale::Swim;
    std::vector<Thing> things_;
    float whaleX_ = 0, whaleTop_ = 0, multiplier_ = 1.0f;
    bool quitting_ = false;
    bool under_ = false, wasBelow_ = false, justHurt_ = false;  // (her time under water; came up from below; just hurt)
    bool lost_ = false, won_ = false, go_ = false, quit_ = false;
    int32_t lives_ = 3, level_ = 0, blowFrame_ = 0;
    int64_t score_ = 0, lastStep_ = 0;
    std::array<int, 2> mark_{};  // the buttons' marks (see partShape)
    std::array<uint32_t, 2> pressedUntilMs_{};
    std::array<Rect, 10> scoreDigits_{};
    int32_t scoreX_ = 0, scoreY_ = 0, scoreSpacing_ = 0;
    uint32_t lastMs_ = 0, wonUntilMs_ = 0, diveStartMs_ = 0, nextStepMs_ = 0, nextFrameMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// A throw judged by its power and angle: game 6's basketball (`bball`, 635 bytes) and game 8's angle toss
// (`angle-toss`, 617 bytes); no class judges a throw, and the two are one family, so one class with the two forms.
// Neither has a solved outcome: the throw sets flags that say how it went and takes the record's throw scene change (no
// flag of its own), and that scene carries on. Basketball: four positions kept for the whole game (on to the next after
// a good shot, back to the first after a bad one), each with its right power and angle; minus and plus step the power
// and the shoot button throws, each pressed 250 ms with its sound (on a quiet channel); an angle is chosen at once,
// silently. Angle toss: a power chosen, the angle stepped down or up, or the throw, each with its sound (on a quiet
// channel) and 250 ms with nothing taken. The hand (1) over the parts, the way out 9.
class TossPuzzle : public Puzzle {
public:
    explicit TossPuzzle(bool bball) : bball_(bball) {}
    void read(In& in) override {
        image_ = in.name();
        if (bball_) {
            positions_ = in.u16();
            powers_ = in.u16();
            angles_ = std::min<uint16_t>(in.u16(), 3);
            for (auto& c : correct_) {
                c.first = in.u16();
                c.second = in.u16();
            }
            for (Rect& r : buttonDest_) r = in.rect();  // shoot, minus, plus
            playerDest_ = in.rect();
            powerDest_ = in.rect();
            angleDest_ = in.rect();
            for (Rect& r : angleSpot_) r = in.rect();
            for (Rect& r : buttonSource_) r = in.rect();
            for (Rect& r : playerSource_) r = in.rect();
            for (size_t i = 0; i < 5; ++i) powerSource_[i] = in.rect();
            for (size_t i = 0; i < 2; ++i) angleSource_[i] = in.rect();
            for (SoundRef& s : buttonSound_) s.readNormal(in);
            throw_ = readSceneChange(in);
            in.skip(2);
            for (size_t i = 0; i < 3; ++i) flags_[i] = in.s16();     // the bad shots
            flags_[4] = in.s16();                                      // the good shot
            for (int16_t& f : positionFlags_) f = in.s16();
            winFlag_ = in.s16();
        } else {
            startPower_ = in.u16();
            startAngle_ = in.u16();
            powers_ = std::min<uint16_t>(in.u16(), 5);
            angles_ = std::min<uint16_t>(in.u16(), 5);
            correct_[0].first = in.u16();
            correct_[0].second = in.u16();
            buttonSpot_[kShoot] = in.rect();
            buttonDest_[kShoot] = in.rect();
            buttonSource_[kShoot] = in.rect();
            buttonSpot_[kMinus] = in.rect();  // the angle down
            buttonSpot_[kPlus] = in.rect();   // the angle up
            angleDest_ = in.rect();
            for (size_t i = 0; i < 5; ++i) angleSource_[i] = in.rect();
            powerDest_ = in.rect();
            for (Rect& r : powerSpot_) r = in.rect();
            for (size_t i = 0; i < 5; ++i) powerSource_[i] = in.rect();
            powerSound_.readNormal(in);
            buttonSound_[kMinus].readNormal(in);  // the angle's sound, for both ways
            buttonSound_[kShoot].readNormal(in);
            buttonSound_[kPlus] = buttonSound_[kMinus];
            throw_ = readSceneChange(in);
            in.skip(2);
            for (int16_t& f : flags_) f = in.s16();  // power too high, too low, angle too low, too high, right
        }
        exit_.read(in);
        exitSpot_ = in.rect();
        if (bball_) {
            // (In game 6: shoot widened 5 px up and down; minus narrowed 10 px each side and moved 5 px down; plus as
            // it is.)
            const Rect& s = buttonDest_[kShoot];
            buttonSpot_[kShoot] = {s.left, s.top - 5, s.right, s.bottom + 5};
            const Rect& m = buttonDest_[kMinus];
            buttonSpot_[kMinus] = {m.left + 10, m.top + 5, m.right - 10, m.bottom + 5};
            buttonSpot_[kPlus] = buttonDest_[kPlus];
        }
    }
    Rect exitArea() const override { return state == State::Run && pressed_ < 0 ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override { return state == State::Run && pressed_ < 0 && hit(x, y) >= 0 ? 1 : -1; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || pressed_ >= 0) return false;
        if (exitSpot_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        const int h = hit(x, y);
        if (h < 0) return false;
        const uint32_t now = e.totalTimeMs();
        if (h >= kAngle0) {
            angle_ = h - kAngle0;  // (basketball: at once, silently)
            return true;
        }
        if (h >= kPower0) {
            power_ = h - kPower0;
            playQuiet(e, powerSound_);
            pressed_ = kWait;
        } else {
            pressed_ = h;
            playQuiet(e, buttonSound_[size_t(h)]);
            if (!bball_ && h == kMinus) --angle_;
            if (!bball_ && h == kPlus) ++angle_;
        }
        untilMs_ = now + 250;
        return true;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            leaving_ = false;
            pressed_ = -1;
            if (bball_) {
                // (The position is kept for the whole game: on after a good shot, from 4 back to 0; else back to 0.
                // The new position's flag set (only 0 to 3 have one), the others' cleared; then
                // the shot flags cleared.)
                int32_t& position = e.remembered(kPosition);
                position = flags_[4] != kNoFlag && e.flag(flags_[4], 1) ? (position + 1 > 4 ? 0 : position + 1) : 0;
                position_ = position;
                for (size_t i = 0; i < positionFlags_.size(); ++i) {
                    if (positionFlags_[i] != kNoFlag) e.setFlag(positionFlags_[i], int32_t(i) == position_ ? 1 : 0);
                }
                power_ = angle_ = 0;
            } else {
                power_ = startPower_;
                angle_ = startAngle_;
            }
            for (int16_t f : flags_) {
                if (f != kNoFlag) e.setFlag(f, 0);
            }
            state = State::Run;
        }
        if (state == State::Run && pressed_ >= 0 && now >= untilMs_) {
            const int was = pressed_;
            pressed_ = -1;
            if (was == kShoot) {
                judge(e);
                state = State::Trigger;
            } else if (bball_ && was == kMinus && power_ > 0) {
                --power_;
            } else if (bball_ && was == kPlus && power_ + 1 < powers_) {
                ++power_;
            }
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else e.changeScene(throw_);
            finish();
            return;
        }
        if (!picture_) return;
        if (size_t(power_) < powerSource_.size()) e.draw({kPuzzleZ, picture_, powerSource_[size_t(power_)], powerDest_.left, powerDest_.top});
        // (Basketball's two angle pictures and its player pictures are drawn by the angle and the position where the
        // record has one.)
        if (size_t(angle_) < angleSource_.size() && !angleSource_[size_t(angle_)].empty()) {
            e.draw({kPuzzleZ, picture_, angleSource_[size_t(angle_)], angleDest_.left, angleDest_.top});
        }
        if (bball_ && size_t(position_) < playerSource_.size()) {
            e.draw({kPuzzleZ, picture_, playerSource_[size_t(position_)], playerDest_.left, playerDest_.top});
        }
        if (pressed_ >= 0 && pressed_ < kButtons && !buttonSource_[size_t(pressed_)].empty()) {
            const Rect& to = buttonDest_[size_t(pressed_)];
            if (bball_ || pressed_ == kShoot) e.draw({kPuzzleZ + 1, picture_, buttonSource_[size_t(pressed_)], to.left, to.top});
        }
    }

private:
    enum { kShoot, kMinus, kPlus, kButtons, kWait = 9, kPower0 = 10, kAngle0 = 20 };
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr const char* kPosition = "bball position";
    static void playQuiet(Engine& e, const SoundRef& s) {
        if (!e.soundPlaying(s.channel)) s.play(e);
    }
    int hit(int32_t x, int32_t y) const {
        if (bball_) {
            for (int b = 0; b < kButtons; ++b) {
                if (buttonSpot_[size_t(b)].contains(x, y)) return b;
            }
            for (int a = 0; a < angles_; ++a) {
                if (a != angle_ && angleSpot_[size_t(a)].contains(x, y)) return kAngle0 + a;
            }
            return -1;
        }
        for (int p = 0; p < powers_; ++p) {
            if (powerSpot_[size_t(p)].contains(x, y)) return kPower0 + p;
        }
        if (angle_ > 0 && buttonSpot_[kMinus].contains(x, y)) return kMinus;
        if (angle_ + 1 < angles_ && buttonSpot_[kPlus].contains(x, y)) return kPlus;
        if (buttonSpot_[kShoot].contains(x, y)) return kShoot;
        return -1;
    }
    static void raise(Engine& e, int16_t flag) {
        if (flag != kNoFlag) e.setFlag(flag, 1);
    }
    void judge(Engine& e) {
        const auto& want = correct_[bball_ ? size_t(std::clamp(position_, 0, 3)) : 0];
        const int32_t power = power_, angle = angle_, wantPower = want.first, wantAngle = want.second;
        if (power == wantPower && angle == wantAngle) {
            raise(e, flags_[4]);
            if (bball_ && position_ == 3) {
                raise(e, winFlag_);
                e.remembered(kWon) = 1;
            }
        } else if (bball_) {
            if (power == 0) raise(e, flags_[2]);
            else if (power >= wantPower && angle <= wantAngle) raise(e, flags_[0]);
            else raise(e, flags_[1]);
        } else {
            if (power > wantPower) raise(e, flags_[0]);
            else if (power < wantPower) raise(e, flags_[1]);
            else if (angle < wantAngle) raise(e, flags_[2]);
            else raise(e, flags_[3]);
        }
    }
    static constexpr const char* kWon = "bball won";

    bool bball_ = false;
    std::string image_;
    uint16_t positions_ = 0, powers_ = 0, angles_ = 0, startPower_ = 0, startAngle_ = 0;
    std::array<std::pair<uint16_t, uint16_t>, 4> correct_{};
    std::array<Rect, kButtons> buttonDest_{}, buttonSpot_{}, buttonSource_{};
    Rect playerDest_, powerDest_, angleDest_, exitSpot_;
    std::array<Rect, 3> angleSpot_{}, playerSource_{};
    std::array<Rect, 5> powerSpot_{}, powerSource_{}, angleSource_{};
    std::array<SoundRef, kButtons> buttonSound_{};
    SoundRef powerSound_;
    SceneChange throw_;
    std::array<int16_t, 5> flags_{kNoFlag, kNoFlag, kNoFlag, kNoFlag, kNoFlag};
    std::array<int16_t, 4> positionFlags_{kNoFlag, kNoFlag, kNoFlag, kNoFlag};
    int16_t winFlag_ = kNoFlag;
    Outcome exit_;

    std::shared_ptr<const Surface> picture_;
    int32_t power_ = 0, angle_ = 0, position_ = 0;
    int pressed_ = -1;
    bool leaving_ = false;
    uint32_t untilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/skill_games.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

}  // namespace

void detail::addSkillGamePuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"pachinko", made<PachinkoPuzzle>},
        {"blocking", made<BlockingPuzzle>},
        {"fishing", made<FishingPuzzle>},
        {"cooking", made<CookingPuzzle>},
        {"whack-it", made<WhackItPuzzle>},
        {"skee-ball", made<SkeeBallPuzzle>},
        {"dance", made<DancePuzzle>},
        {"stake-out", made<StakeOutPuzzle>},
        {"arcade", made<ArcadePuzzle>},
        {"whale-survivor", made<WhalePuzzle>},
        {"bball", made<TossPuzzle, true>},
        {"angle-toss", made<TossPuzzle, false>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/skill_games.inc"
#endif
