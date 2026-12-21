// Part of the Krolmeister Project (2019-2026).

// The sorting puzzles: things carried into the places, bins or shelves their kind or weight calls for, and a balance.
// Each is a general mechanic driven entirely by its record (DD-012); what each rests on is said with it.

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
#include <functional>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <unordered_set>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

// Pieces of candy come one at a time out of a hose onto a belt, which carries them from one end to the other; a
// click takes one off the belt into the hand, and a click on a bin drops it there. A bin that does not take that kind
// counts a mistake, and a piece left to reach the belt's end falls into the bin there (a mistake unless that bin takes
// it). When all the record's pieces have come and none is left on the belt or in the hand, the puzzle is won; as
// many mistakes as the record has marks for lose it. A sound ends either, then its outcome follows.
//
// The layout is game 13's (field by field); all five of the game's records (five rounds, each faster) read to the
// byte.
// As in the original: time runs in ticks of 20 ms; the hose is still until the record's interval has passed since it
// last began (with an interval of -1, until the belt and the hand are empty), then plays its film once, and a piece of
// a kind at random comes out when the film reaches the record's frame; a piece goes from the middle of the belt's
// first rectangle to the middle of its second at the record's speed (pixels a second) and falls into the bin under the
// belt's end when it gets there; a bin that does not take a piece counts a mistake if the record marks it so; lost at
// as many mistakes as there are marks; won when every piece has come and none is on the belt or in the hand. As in
// game 13: the count of pieces still to come drawn in
// the record's font at its place, and a half second after the end's sound before the outcome.
class DropSortPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && !ended_ ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        image_ = in.name();
        hoseFilm_ = in.name();
        hosePlace_ = in.rect();
        dropFrame_ = int32_t(in.u32());  // the hose film's frame at which a piece comes out
        beltFilm_ = in.name();
        beltPlace_ = in.rect();
        total_ = std::max<int32_t>(int32_t(in.u32()), 0);
        beltLeft_ = in.rect();
        beltRight_ = in.rect();
        speed_ = int32_t(in.u32());
        interval_ = int32_t(in.u32());
        overShape_ = in.u16();
        heldShape_ = in.u16();
        pieces_.resize(in.u16());
        for (Rect& r : pieces_) r = in.rect();
        grab_ = int32_t(in.u32());  // how far beyond a piece on the belt a click still takes it, on every side
        bins_.resize(in.u16());
        for (Bin& b : bins_) {
            b.area = in.rect();
            b.counts = in.u8() != 0;
            const uint16_t kinds = in.u16();
            for (uint16_t i = 0; i < kinds; ++i) b.takes.push_back(in.s16());
        }
        showCount_ = in.u8() != 0;
        countX_ = int32_t(in.u32());
        countY_ = int32_t(in.u32());
        countFont_ = in.u16();
        markSources_.resize(in.u16());
        for (Rect& r : markSources_) r = in.rect();
        markPlaces_.resize(in.u16());
        for (Rect& r : markPlaces_) r = in.rect();
        takeSound_.read(in);
        dropSound_.read(in);
        wrongSound_.read(in);
        won_.change.scene = in.u16();
        const uint16_t wonFrame = in.u16();
        won_.change.frame = wonFrame == 0xffff ? 0 : wonFrame;
        won_.change.continueSound = true;
        won_.flag.label = in.s16();
        won_.flag.value = in.u8();
        wonSound_.read(in);
        lost_.change.scene = in.u16();
        const uint16_t lostFrame = in.u16();
        lost_.change.frame = lostFrame == 0xffff ? 0 : lostFrame;
        lost_.change.continueSound = true;
        lost_.flag.label = in.s16();
        lost_.flag.value = in.u8();
        lostSound_.read(in);
        exits_.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || ended_) return -1;
        if (held_ >= 0) return heldShape_;
        return pieceAt(x, y, lastNow_) >= 0 ? overShape_ : -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t, int32_t) const override { return true; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ended_) return false;
        const uint32_t now = e.totalTimeMs();
        if (held_ >= 0) {
            for (size_t i = 0; i < bins_.size(); ++i) {
                if (!bins_[i].area.contains(x, y)) continue;
                drop(e, i, held_);
                held_ = -1;
                return true;
            }
            return true;  // (a piece in hand goes only into a bin)
        }
        const int at = pieceAt(x, y, now);
        if (at >= 0) {
            held_ = onBelt_[size_t(at)].kind;
            onBelt_.erase(onBelt_.begin() + at);
            takeSound_.play(e);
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
        lastNow_ = now;
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            hose_ = e.resources().hasVideo(hoseFilm_) ? e.resources().video(hoseFilm_) : nullptr;
            belt_ = e.resources().hasVideo(beltFilm_) ? e.resources().video(beltFilm_) : nullptr;
            const int32_t fallX = beltRight_.left, fallY = (beltLeft_.top + beltLeft_.bottom) / 2;
            fallBin_ = -1;
            for (size_t i = 0; i < bins_.size(); ++i) {
                if (bins_[i].area.contains(fallX, fallY)) fallBin_ = int(i);
            }
            onBelt_.clear();
            held_ = -1;
            given_ = mistakes_ = 0;
            startMs_ = lastTickMs_ = now;
            sinceHoseMs_ = 0;
            hoseRunning_ = givenThisRun_ = false;
            // (Game 13: both films are played as the record begins, the hose's once (so its first run, and its
            // first piece, come at once) and the belt's round and round.)
            if (e.has(Feature::beltHose) && hose_) startHose(e, now);
            ended_ = wonGame_ = leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                exits_.apply(e);
            } else if (wonGame_) {
                won_.apply(e);
            } else {
                lost_.apply(e);
            }
            finish();
            return;
        }
        // (The original's clock: whole ticks of 20 ms, the rest kept for the next frame.)
        const uint32_t ticks = std::min<uint32_t>((now - lastTickMs_) / kTickMs, 5);
        lastTickMs_ = ticks == 5 ? now : lastTickMs_ + ticks * kTickMs;
        if (!ended_) {
            for (OnBelt& p : onBelt_) p.ms += ticks * kTickMs;
            sinceHoseMs_ += ticks * kTickMs;
            // The hose: begun when its interval has passed (or the belt and the hand are empty, for -1) and given its
            // piece at its frame; a piece a time.
            if (!hoseRunning_ && given_ < total_ && !pieces_.empty() &&
                (interval_ == -1 ? onBelt_.empty() && held_ < 0 : sinceHoseMs_ >= uint32_t(std::max(interval_, 0)))) {
                startHose(e, now);
            }
            if (hoseRunning_) {
                const uint32_t frame = hose_ ? (now - hoseStartMs_) / std::max<uint32_t>(hose_->frameTimeMs(), 1) : uint32_t(dropFrame_);
                if (!givenThisRun_ && frame >= uint32_t(std::max(dropFrame_, 0))) {
                    onBelt_.push_back({int16_t(krol::UniformInt<int>(0, int(pieces_.size()) - 1)(e.random())), 0});
                    ++given_;
                    givenThisRun_ = true;
                }
                if (!hose_ || frame + 1 >= hose_->frameCount()) hoseRunning_ = false;
            }
            for (size_t i = 0; i < onBelt_.size();) {
                if (atEnd(onBelt_[i])) {
                    if (fallBin_ >= 0) drop(e, size_t(fallBin_), onBelt_[i].kind, true);
                    onBelt_.erase(onBelt_.begin() + long(i));
                } else {
                    ++i;
                }
            }
            if (!markPlaces_.empty() && mistakes_ >= int32_t(markPlaces_.size())) {
                ended_ = true;
                wonGame_ = false;
                lostSound_.play(e);
                endedMs_ = now;
            } else if (given_ >= total_ && onBelt_.empty() && held_ < 0) {
                ended_ = true;
                wonGame_ = true;
                wonSound_.play(e);
                endedMs_ = now;
            }
        } else {
            const SpokenSoundBlock& sound = wonGame_ ? wonSound_ : lostSound_;
            // (Game 13: the outcome follows as soon as the sound has stopped.)
            if (!sound.playing(e) && (e.has(Feature::outcomeAtSoundEnd) || now - endedMs_ > 500)) state = State::Trigger;
        }
        draw(e, now);
    }

private:
    // A run of the hose: its film played from its start, with its track (Engine::playPuzzleFilmTrack).
    void startHose(Engine& e, uint32_t now) {
        hoseRunning_ = true;
        givenThisRun_ = false;
        hoseStartMs_ = now;
        sinceHoseMs_ = 0;
        if (hose_) e.playPuzzleFilmTrack(hoseFilm_);
    }
    struct Bin {
        Rect area;
        bool counts = true;
        std::vector<int16_t> takes;
    };
    struct OnBelt {
        int16_t kind = 0;
        uint32_t ms = 0;  // its time on the belt, in whole ticks
    };
    static constexpr uint32_t kTickMs = 20;
    // The belt's path: the middles of its two rectangles, and its length.
    void path(double& sx, double& sy, double& ex, double& ey, double& length) const {
        sx = beltLeft_.left + (beltLeft_.width() - 1) * 0.5;
        sy = beltLeft_.top + (beltLeft_.height() - 1) * 0.5;
        ex = beltRight_.left + (beltRight_.width() - 1) * 0.5;
        ey = beltRight_.top + (beltRight_.height() - 1) * 0.5;
        length = std::hypot(ex - sx, ey - sy);
    }
    double gone(const OnBelt& p, uint32_t extraMs = 0) const { return double(p.ms + extraMs) * 0.001 * std::max(speed_, 0); }
    bool atEnd(const OnBelt& p) const {
        double sx, sy, ex, ey, length;
        path(sx, sy, ex, ey, length);
        return gone(p) >= length;
    }
    // Where a piece is drawn (its place about its point on the path), the time given as so much past its own.
    Rect placeOf(const OnBelt& p, uint32_t now) const {
        double sx, sy, ex, ey, length;
        path(sx, sy, ex, ey, length);
        const double along = std::min(gone(p, now > lastTickMs_ ? now - lastTickMs_ : 0), length);
        const int32_t cx = int32_t(length > 0 ? sx + (ex - sx) * along / length : sx);
        const int32_t cy = int32_t(length > 0 ? sy + (ey - sy) * along / length : sy);
        const Rect& s = pieces_[size_t(p.kind)];
        const int32_t w = s.width(), h = s.height();
        return {cx - w / 2, cy - h / 2, cx - w / 2 + w, cy - h / 2 + h};
    }
    // (As game 13: the first piece from the belt's start whose place, grown by the record's margin on every side,
    // holds the pointer.)
    int pieceAt(int32_t x, int32_t y, uint32_t now) const {
        for (size_t i = 0; i < onBelt_.size(); ++i) {
            const Rect r = placeOf(onBelt_[i], now);
            if (Rect{r.left - grab_, r.top - grab_, r.right + grab_, r.bottom + grab_}.contains(x, y)) return int(i);
        }
        return -1;
    }
    void drop(Engine& e, size_t bin, int16_t kind, bool fell = false) {
        const Bin& b = bins_[bin];
        if (std::find(b.takes.begin(), b.takes.end(), kind) != b.takes.end()) {
            if (!fell) dropSound_.play(e);
        } else if (b.counts) {
            ++mistakes_;
            wrongSound_.play(e);
        }
    }
    void draw(Engine& e, uint32_t now) {
        const auto film = [&](std::unique_ptr<Video>& v, std::shared_ptr<const Surface>& shown, int32_t& shownFrame, const Rect& place, int32_t z) {
            if (!v || v->frameCount() == 0) return;
            const uint32_t frame = ((now - startMs_) / std::max<uint32_t>(v->frameTimeMs(), 1)) % v->frameCount();
            if (int32_t(frame) != shownFrame && e.drawing()) {
                shown = std::make_shared<const Surface>(toSurface(v->frame(frame), true));
                shownFrame = int32_t(frame);
            }
            if (shown) e.draw({z, shown, shown->bounds(), place.left, place.top});
        };
        film(belt_, beltShown_, beltFrame_, beltPlace_, kPuzzleZ);
        // (The hose shows its first picture while still, and plays through once for each piece.)
        if (hose_ && hose_->frameCount() > 0) {
            const uint32_t frame = hoseRunning_ ? std::min<uint32_t>((now - hoseStartMs_) / std::max<uint32_t>(hose_->frameTimeMs(), 1), hose_->frameCount() - 1) : 0;
            if (int32_t(frame) != hoseFrame_ && e.drawing()) {
                hoseShown_ = std::make_shared<const Surface>(toSurface(hose_->frame(frame), true));
                hoseFrame_ = int32_t(frame);
            }
        }
        for (const OnBelt& p : onBelt_) {
            const Rect r = placeOf(p, now);
            e.draw({kPuzzleZ + 1, picture_, pieces_[size_t(p.kind)], r.left, r.top});
        }
        if (hoseShown_) e.draw({kPuzzleZ + 2, hoseShown_, hoseShown_->bounds(), hosePlace_.left, hosePlace_.top});
        for (int32_t i = 0; i < mistakes_ && size_t(i) < markPlaces_.size() && size_t(i) < markSources_.size(); ++i) {
            e.draw({kPuzzleZ + 3, picture_, markSources_[size_t(i)], markPlaces_[size_t(i)].left, markPlaces_[size_t(i)].top});
        }
        if (held_ >= 0) {
            int32_t px = 0, py = 0;
            if (e.pointerInView(px, py)) {
                const Rect& s = pieces_[size_t(held_)];
                e.draw({kPuzzleZ + 4, picture_, s, px - s.width() / 2, py - s.height() / 2});
            }
        }
        if (showCount_ && countFont_ < e.fonts().count()) {
            const std::string text = std::to_string(std::max<int32_t>(total_ - given_, 0));
            if (!countSurface_ || countText_ != text) {
                const int32_t h = std::max(e.fonts().letterHeight(countFont_) + 3, 1);
                Surface s(std::max<int32_t>(e.fonts().width(countFont_, text) + 4, 1), h, 0);
                e.fonts().draw(s, countFont_, 0, 0, text, s.bounds());
                countSurface_ = std::make_shared<const Surface>(std::move(s));
                countText_ = text;
            }
            e.draw({kPuzzleZ + 3, countSurface_, countSurface_->bounds(), countX_, countY_});
        }
    }

    std::string image_, hoseFilm_, beltFilm_;
    Rect hosePlace_, beltPlace_, beltLeft_, beltRight_;
    int32_t total_ = 0, speed_ = 60, interval_ = 2000, dropFrame_ = 0, grab_ = 0;
    int32_t overShape_ = 0, heldShape_ = 0;
    std::vector<Rect> pieces_, markSources_, markPlaces_;
    std::vector<Bin> bins_;
    bool showCount_ = false;
    int32_t countX_ = 0, countY_ = 0;
    uint16_t countFont_ = 0;
    SpokenSoundBlock takeSound_, dropSound_, wrongSound_, wonSound_, lostSound_;
    Outcome won_, lost_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_, beltShown_, hoseShown_, countSurface_;
    std::unique_ptr<Video> hose_, belt_;
    int32_t beltFrame_ = -1, hoseFrame_ = -1;
    std::string countText_;
    std::vector<OnBelt> onBelt_;
    int16_t held_ = -1;
    int fallBin_ = -1;
    int32_t given_ = 0, mistakes_ = 0;
    uint32_t startMs_ = 0, endedMs_ = 0, lastNow_ = 0, lastTickMs_ = 0, sinceHoseMs_ = 0, hoseStartMs_ = 0;
    bool ended_ = false, wonGame_ = false, leaving_ = false, hoseRunning_ = false, givenThisRun_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/sorting.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// A balance with two pans, and a tray of coins: the coins of the record the player has (an item each), laid in the
// tray's places at random. A click takes a coin into the hand and a click on an empty place puts it there. The
// pointer shows the right pan's coins' worth less the left's. The record's figures are matched in order: when as many
// coins as a figure asks are on the pans, the figure lights if the difference is its number (its sound the first
// time), and else it and every later one go out; one not lit stops the walk, and empty pans put every light out.
// When every figure is lit: the solved sound, the flag, the scene (if any); the puzzle goes on, to be left by its way
// out.
//
// The layout is game 13's (in order); all four of the game's records read to the byte. The matching of the
// figures
// (by the difference between the pans, in their order) is as in the original (game 13), and so are the coins laid
// in random free places, a figure's light, the pile marker at the place for the count of coins on the pans, and the
// needle's frame: half the frame count (cut toward zero) plus the difference; a number past a list gives its first
// entry, as the original's lists do.
class ScalePuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        image_ = in.name();
        overShape_ = in.u16();
        heldShape_ = in.u16();
        solved_.change.scene = in.u16();
        solved_.change.continueSound = true;
        solved_.flag.label = in.s16();
        solved_.flag.value = in.u8();
        solveSound_.read(in);
        targets_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Target& t : targets_) {
            t.count = in.u8();
            t.number = int32_t(in.u32());
            t.latchSource = in.rect();
            t.latchPlace = in.rect();
            t.sound.read(in);
        }
        coins_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Coin& c : coins_) {
            c.item = in.s16();
            c.value = int32_t(in.u32());
            c.source = in.rect();
        }
        const auto rects = [&](std::vector<Rect>& out) {
            out.resize(in.u16());
            for (Rect& r : out) r = in.rect();
        };
        rects(left_.places);
        rects(right_.places);
        rects(tray_.places);
        pileSource_ = in.rect();
        rects(pilePlaces_);
        lightSource_ = in.rect();
        rects(lightPlaces_);
        rects(needle_);
        needlePlace_ = in.rect();
        takeSound_.read(in);
        trayDropSound_.read(in);
        panDropSound_.read(in);
        exits_.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        if (held_ >= 0) return heldShape_;
        Group g;
        size_t i = 0;
        return placeAt(x, y, false, g, i) ? overShape_ : -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t x, int32_t y) const override {
        if (held_ < 0) return true;
        Group g;
        size_t i = 0;
        return placeAt(x, y, true, g, i);  // (the coin in hand lights over a place that takes it)
    }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        Group g;
        size_t i = 0;
        if (held_ >= 0) {
            if (!placeAt(x, y, true, g, i)) return true;
            slots(g)[i] = held_;
            held_ = -1;
            (g == Group::Tray ? trayDropSound_ : panDropSound_).play(e);
            weigh(e);
            return true;
        }
        if (placeAt(x, y, false, g, i)) {
            held_ = slots(g)[i];
            slots(g)[i] = -1;
            takeSound_.play(e);
            weigh(e);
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
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            for (Slots* s : {&left_, &right_, &tray_}) s->coins.assign(s->places.size(), -1);
            std::vector<size_t> free;
            for (size_t i = 0; i < tray_.places.size(); ++i) free.push_back(i);
            for (size_t c = 0; c < coins_.size() && !free.empty(); ++c) {
                if (!e.hasItem(coins_[c].item)) continue;
                const size_t k = krol::UniformInt<size_t>(0, free.size() - 1)(e.random());
                tray_.coins[free[k]] = int(c);
                free.erase(free.begin() + long(k));
            }
            for (Target& t : targets_) t.lit = false;
            held_ = -1;
            leaving_ = solvedSeen_ = false;
            weigh(e);
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) exits_.apply(e);
            finish();
            return;
        }
        draw(e);
    }

private:
    enum class Group { Left, Right, Tray };
    struct Slots {
        std::vector<Rect> places;
        std::vector<int> coins;  // (a coin's number, or -1 for an empty place)
    };
    struct Target {
        uint8_t count = 0;
        int32_t number = 0;
        Rect latchSource, latchPlace;
        SpokenSoundBlock sound;
        bool lit = false;
    };
    struct Coin {
        int16_t item = -1;
        int32_t value = 0;
        Rect source;
    };
    std::vector<int>& slots(Group g) { return g == Group::Left ? left_.coins : g == Group::Right ? right_.coins : tray_.coins; }
    const Slots& group(Group g) const { return g == Group::Left ? left_ : g == Group::Right ? right_ : tray_; }
    // The place under the pointer: an empty one (`empty`) or one with a coin; the tray first, then the pans.
    bool placeAt(int32_t x, int32_t y, bool empty, Group& g, size_t& i) const {
        for (Group each : {Group::Tray, Group::Left, Group::Right}) {
            const Slots& s = group(each);
            for (size_t k = 0; k < s.places.size(); ++k) {
                if ((s.coins[k] < 0) == empty && s.places[k].contains(x, y)) {
                    g = each;
                    i = k;
                    return true;
                }
            }
        }
        return false;
    }
    void weigh(Engine& e) {
        tilt_ = 0;
        placed_ = 0;
        for (int c : left_.coins) {
            if (c >= 0) tilt_ -= coins_[size_t(c)].value, ++placed_;
        }
        for (int c : right_.coins) {
            if (c >= 0) tilt_ += coins_[size_t(c)].value, ++placed_;
        }
        for (size_t i = 0; i < targets_.size(); ++i) {
            Target& t = targets_[i];
            if (placed_ == int(t.count)) {
                if (std::abs(tilt_) == t.number) {
                    if (!t.lit) {
                        t.lit = true;
                        t.sound.play(e);
                    }
                } else {
                    for (size_t j = i; j < targets_.size(); ++j) targets_[j].lit = false;
                }
                break;
            }
            if (!t.lit) break;
        }
        if (placed_ == 0) {
            for (Target& t : targets_) t.lit = false;
        }
        const bool all = !targets_.empty() && std::all_of(targets_.begin(), targets_.end(), [](const Target& t) { return t.lit; });
        if (all && !solvedSeen_) {
            solvedSeen_ = true;
            solveSound_.play(e);
            solved_.apply(e);
        }
    }
    void draw(Engine& e) {
        const auto centered = [&](const Rect& source, const Rect& place, int32_t z) {
            e.draw({z, picture_, source, place.left + (place.width() - source.width()) / 2, place.top + (place.height() - source.height()) / 2});
        };
        for (const Slots* s : {&tray_, &left_, &right_}) {
            for (size_t k = 0; k < s->places.size(); ++k) {
                if (s->coins[k] >= 0) centered(coins_[size_t(s->coins[k])].source, s->places[k], kPuzzleZ);
            }
        }
        // (As game 13's lists answer: a number outside the list gives its first entry.)
        const auto entry = [](const std::vector<Rect>& list, int32_t i) -> const Rect& {
            return list[i >= 0 && size_t(i) < list.size() ? size_t(i) : 0];
        };
        if (!needle_.empty()) {
            e.draw({kPuzzleZ, picture_, entry(needle_, int32_t(needle_.size()) / 2 + tilt_), needlePlace_.left, needlePlace_.top});
        }
        if (placed_ > 0 && !pilePlaces_.empty() && !pileSource_.empty()) {
            const Rect& at = entry(pilePlaces_, placed_ - 1);
            e.draw({kPuzzleZ + 1, picture_, pileSource_, at.left, at.top});
        }
        for (const Target& t : targets_) {
            // (Game 13: a figure is drawn lit too where its count matches the coins on the pans and the difference,
            // either way round, is its number.)
            const bool matches = e.has(Feature::pegsTiltingBoard) && placed_ == int32_t(t.count) && std::abs(tilt_) == int32_t(t.number);
            if (!t.lit && !matches) continue;
            if (!lightPlaces_.empty() && !lightSource_.empty()) {
                const Rect& at = entry(lightPlaces_, int32_t(t.count) - 1);
                e.draw({kPuzzleZ + 1, picture_, lightSource_, at.left, at.top});
            }
            e.draw({kPuzzleZ + 1, picture_, t.latchSource, t.latchPlace.left, t.latchPlace.top});
        }
        if (held_ >= 0) {
            int32_t px = 0, py = 0;
            if (e.pointerInView(px, py)) {
                const Rect& s = coins_[size_t(held_)].source;
                e.draw({kPuzzleZ + 2, picture_, s, px - s.width() / 2, py - s.height() / 2});
            }
        }
    }

    std::string image_;
    int32_t overShape_ = 0, heldShape_ = 0;
    Outcome solved_;
    SpokenSoundBlock solveSound_, takeSound_, trayDropSound_, panDropSound_;
    std::vector<Target> targets_;
    std::vector<Coin> coins_;
    Slots left_, right_, tray_;
    Rect pileSource_, lightSource_, needlePlace_;
    std::vector<Rect> pilePlaces_, lightPlaces_, needle_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_;
    int held_ = -1, placed_ = 0;
    int32_t tilt_ = 0;
    bool leaving_ = false, solvedSeen_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/sorting.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool nextClick(Rect& r) const;
    bool plan(size_t target, std::vector<int>& side, std::vector<size_t>& order) const;
    mutable std::vector<bool> available_;
#endif
};

// Pieces on a grid, to be sorted. A click on a piece takes it in hand; a click on a cell with a piece in
// hand puts it there and takes up what was there. Each piece is known by the row and the group of columns
// it belongs to and by its value; the record says which of the three must agree with what a cell wants.
// The board starts as the wanted board's pieces dealt out by chance.
//
// The solved test and the deal follow the original's behavior (two neighbors of a group of
// two may be either way round where the record allows). As in game 12:
// which picture a piece has, where the cells lie, that a cell answers only in
// its middle half, that the board is tested only when a piece is put down into an empty cell, and that the board is
// kept between visits.
//
// (Game 10's form ("sort/inventory-controls"): a record of its own (the pictures of the rings by row and
// group, and of the ring in hand by its size from a second picture); the board wanted is drawn by chance, each group's
// sizes then put in ascending order; the take and put sounds play only while their channel is free.)
class SortPuzzle : public Puzzle {
public:
    explicit SortPuzzle(bool rings = false) : rings_(rings) {}
    // (Its back arrow only with nothing in hand: with a ring held the original shows that pointer even there.)
    Rect exitArea() const override { return state == State::Run && !hasHeld_ ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return exitShape_; }
    void read(In& in) override {
        if (rings_) {
            readRings(in);
            return;
        }
        image_ = in.name();
        in.skip(33);  // a picture for the pointer: none in the game seen
        keeps_ = in.u8() != 0;
        rows_ = std::min<uint16_t>(in.u16(), kSide);
        columns_ = std::min<uint16_t>(in.u16(), kSide);
        byRow_ = in.u8() != 0;
        byGroup_ = in.u8() != 0;
        byValue_ = in.u8() != 0;
        pairsEitherWay_ = in.u8() != 0;
        given_ = in.u8() != 0;
        for (int16_t& v : table_) v = in.s16();
        in.skip(2);
        divisor_ = std::max<uint16_t>(in.u16(), 1);
        range_ = std::max<uint16_t>(in.u16(), 1);
        for (Rect& r : source_) r = in.rect();
        left_ = in.u16();
        top_ = in.u16();
        gapDown_ = in.u16();
        gapAcross_ = in.u16();
        takeSound_.readNormal(in);
        putSound_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        exitShape_ = in.s16();
        cellW_ = std::max(source_[0].width(), 1);
        cellH_ = std::max(source_[0].height(), 1);
    }

    // As the original does: with a ring in hand, the hand (18), lit, over a place, and pointer 36, unlit, elsewhere;
    // with none, the taking hand (19), lit, over a place holding a ring.
    Rect spotAt(int32_t r, int32_t c) const {
        Rect spot = cellAt(r, c);
        spot.left += (cellW_ - 1) / 4;
        spot.right -= (cellW_ - 1) / 4;
        spot.top += (cellH_ - 1) / 4;
        spot.bottom -= (cellH_ - 1) / 4;
        return spot;
    }
    bool overSpot(int32_t x, int32_t y, bool withRing) const {
        for (int32_t r = 0; r < rows_; ++r) {
            for (int32_t c = 0; c < columns_; ++c) {
                if (spotAt(r, c).contains(x, y) && (!withRing || !now_[r][c].empty)) return true;
            }
        }
        return false;
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || isSolved_) return -1;
        // (Game 10: 32 with a ring in hand over a place.)
        if (hasHeld_) return overSpot(x, y, false) ? (rings_ ? 32 : 18) : 36;
        return overSpot(x, y, true) ? 19 : -1;
    }
    bool partLit(int32_t x, int32_t y) const override { return !hasHeld_ || overSpot(x, y, false); }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || isSolved_) return false;
        for (int32_t r = 0; r < rows_; ++r) {
            for (int32_t c = 0; c < columns_; ++c) {
                Rect spot = cellAt(r, c);
                spot.left += (cellW_ - 1) / 4;
                spot.right -= (cellW_ - 1) / 4;
                spot.top += (cellH_ - 1) / 4;
                spot.bottom -= (cellH_ - 1) / 4;
                if (!spot.contains(x, y)) continue;
                Piece& cell = now_[r][c];
                if (!hasHeld_) {
                    if (cell.empty) return false;
                    held_ = cell;
                    hasHeld_ = true;
                    heldRow_ = r;
                    heldColumn_ = c;
                    cell.empty = true;
                    sound(e, takeSound_);
                } else {
                    std::swap(cell, held_);
                    heldRow_ = r;
                    heldColumn_ = c;
                    sound(e, putSound_);
                    hasHeld_ = !held_.empty;
                    if (!hasHeld_ && sorted()) {
                        isSolved_ = true;
                        solveSound_.play(e);
                    }
                }
                keep(e);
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
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            if (rings_) sizePicture_ = e.resources().image(sizeImage_);
            deal(e);
            hasHeld_ = isSolved_ = leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        if (isSolved_ && !e.soundPlaying(solveSound_.channel)) {
            // (Game 12, and game 10's form: solving does not clear the kept board.)
            if (!rings_ && !e.has(Feature::keptBoardStays)) e.remembered(keptKey(e)) = 0;
            state = State::Trigger;
        }
        for (int32_t r = 0; r < rows_; ++r) {
            for (int32_t c = 0; c < columns_; ++c) {
                const Rect src = look(now_[r][c]);
                const Rect cell = cellAt(r, c);
                if (!src.empty()) e.draw({kPuzzleZ, picture_, src, cell.left, cell.top});
            }
        }
        int32_t x = 0, y = 0;
        if (rings_ && hasHeld_ && e.pointerInView(x, y)) {
            // (Game 10: the ring in hand is its size's picture, from the second picture, centered on the pointer.)
            const Rect src = held_.value >= 0 && held_.value < kRingSizeLooks ? ringSizeArt_[size_t(held_.value)] : Rect{};
            if (!src.empty() && sizePicture_) e.draw({kPuzzleZ + 1, sizePicture_, src, x - src.width() / 2, y - src.height() / 2});
        } else if (hasHeld_ && e.pointerInView(x, y)) {
            // A piece in hand has a picture of its own for its value, where the record gives one.
            Rect src = held_.value >= 0 && held_.value < kValues ? source_[size_t(kBoardLooks + held_.value)] : Rect{};
            if (src.empty()) src = look(held_);
            if (!src.empty()) e.draw({kPuzzleZ + 1, picture_, src, x - src.width() / 2, y - src.height() / 2});
        }
    }

private:
    static constexpr uint16_t kSide = 10;
    static constexpr int32_t kGroups = 3, kValues = 6, kBoardLooks = 108;
    static constexpr int32_t kRingLooks = 40, kRingSizeLooks = 10, kRingSheetRow = 5;
    struct Piece {
        bool empty = true;
        int16_t row = 0, group = 0, value = 0;
    };

    // Game 10's record: the picture, the ring in hand's picture, keeps the board, rows, columns, a word the game never
    // uses, groups in a row, sizes, 40 ring pictures (5 to a row of the sheet), 10 pictures of the ring in hand by
    // size, the grid's left, top and its gaps across and down, the take and put sounds, the solved outcome, the solve
    // sound, the exit outcome, the exit area and its pointer.
    void readRings(In& in) {
        image_ = in.name();
        sizeImage_ = in.name();
        keeps_ = in.u8() != 0;
        rows_ = std::min<uint16_t>(in.u16(), kSide);
        columns_ = std::min<uint16_t>(in.u16(), kSide);
        in.skip(2);
        divisor_ = std::max<uint16_t>(in.u16(), 1);
        range_ = std::max<uint16_t>(in.u16(), 1);
        byRow_ = byGroup_ = byValue_ = true;
        pairsEitherWay_ = given_ = false;
        for (Rect& r : ringLooks_) r = in.rect();
        for (Rect& r : ringSizeArt_) r = in.rect();
        left_ = in.u16();
        top_ = in.u16();
        gapAcross_ = in.u16();
        gapDown_ = in.u16();
        takeSound_.readNormal(in);
        putSound_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        exitShape_ = in.s16();
        cellW_ = std::max(ringLooks_[0].width(), 1);
        cellH_ = std::max(ringLooks_[0].height(), 1);
    }
    // (Game 10: the take and put sounds play only while the game-wide sound mark is set and their channel is free;
    // every puzzle sets that mark as it starts and no record of game 10 clears it, so here it is set.)
    void sound(Engine& e, const SoundRef& s) const {
        if (!rings_ || !e.soundPlaying(s.channel)) s.play(e);
    }

    Rect cellAt(int32_t r, int32_t c) const {
        const int32_t x = left_ + c * (gapAcross_ + cellW_ - 1), y = top_ + r * (gapDown_ + cellH_ - 1);
        return {x, y, x + cellW_, y + cellH_};
    }
    Rect look(const Piece& p) const {
        if (p.empty) return {};
        if (rings_) {
            // (Game 10: a ring on the board is pictured by its row and group, five to a row of the sheet.)
            const int32_t index = p.row * kRingSheetRow + p.group;
            return index >= 0 && index < kRingLooks ? ringLooks_[size_t(index)] : Rect{};
        }
        const int32_t index = (p.row * kGroups + p.group) * kValues + p.value;
        return index >= 0 && index < kBoardLooks ? source_[size_t(index)] : Rect{};
    }
    bool same(const Piece& a, const Piece& b) const {
        if (a.empty || b.empty) return a.empty && b.empty;
        return (!byRow_ || a.row == b.row) && (!byGroup_ || a.group == b.group) && (!byValue_ || a.value == b.value);
    }
    bool sorted() const {
        const bool pairs = pairsEitherWay_ && columns_ / divisor_ == 2;
        for (int32_t r = 0; r < rows_; ++r) {
            for (int32_t c = 0; c < columns_; ++c) {
                if (same(now_[r][c], want_[r][c])) continue;
                if (!pairs || c + 1 >= columns_ || !same(now_[r][c], want_[r][c + 1]) || !same(now_[r][c + 1], want_[r][c])) return false;
                ++c;
            }
        }
        return true;
    }
    static std::string keptKey(Engine& e) { return "sorting " + std::to_string(e.currentScene().scene) + " "; }
    // (In game 12: the kept board is written after every click; a piece in hand is written back to the cell it
    // came from, or, if that is filled, to the first empty cell.)
    void keep(Engine& e) {
        if (!keeps_) return;
        std::array<std::array<Piece, kSide>, kSide> board = now_;
        if (hasHeld_) {
            Piece* to = nullptr;
            if (heldRow_ >= 0 && heldColumn_ >= 0 && board[size_t(heldRow_)][size_t(heldColumn_)].empty) to = &board[size_t(heldRow_)][size_t(heldColumn_)];
            for (int32_t i = 0; !to && i < rows_ * columns_; ++i) {
                if (board[size_t(i / columns_)][size_t(i % columns_)].empty) to = &board[size_t(i / columns_)][size_t(i % columns_)];
            }
            if (to) *to = held_;
        }
        const std::string key = keptKey(e);
        e.remembered(key) = 1;
        for (int32_t i = 0; i < rows_ * columns_; ++i) {
            const Piece& p = board[size_t(i / columns_)][size_t(i % columns_)];
            e.remembered(key + std::to_string(i)) = p.empty ? -1 : (p.row * 16 + p.group) * 16 + p.value;
        }
    }
    void deal(Engine& e) {
        const int32_t groupSize = std::max<int32_t>(columns_ / divisor_, 1);
        for (int32_t r = 0; r < rows_; ++r) {
            for (int32_t c = 0; c < columns_; ++c) {
                Piece& w = want_[r][c];
                // (Without a board of its own the record has the values drawn by chance; no game seen does.)
                const int16_t v = given_ ? table_[size_t(r) * kSide + c] : int16_t(krol::UniformInt<int>(0, range_ - 1)(e.random()));
                w.empty = v < 0;
                w.row = int16_t(r);
                w.group = int16_t(c / groupSize);
                w.value = v;
            }
            // (Game 10: within each group the sizes drawn are put in ascending order.)
            if (rings_) {
                for (int32_t g = 0; g * groupSize < columns_; ++g) {
                    const int32_t first = g * groupSize, end = std::min(first + groupSize, columns_);
                    std::stable_sort(want_[r].begin() + first, want_[r].begin() + end,
                                     [](const Piece& a, const Piece& b) { return a.value < b.value; });
                }
            }
        }
        const std::string key = keptKey(e);
        if (keeps_ && e.remembered(key) == 1) {
            for (int32_t i = 0; i < rows_ * columns_; ++i) {
                const int32_t v = e.remembered(key + std::to_string(i));
                Piece& p = now_[i / columns_][i % columns_];
                p.empty = v < 0;
                p.row = int16_t(v / 256);
                p.group = int16_t(v / 16 % 16);
                p.value = int16_t(v % 16);
            }
            return;
        }
        // Each cell in turn is given a wanted cell's piece not yet handed out, found by drawing a row and a
        // column by chance until one is.
        std::array<std::array<bool, kSide>, kSide> given{};
        for (int32_t r = 0; r < rows_; ++r) {
            for (int32_t c = 0; c < columns_; ++c) {
                int32_t fr, fc;
                do {
                    fr = krol::UniformInt<int32_t>(0, rows_ - 1)(e.random());
                    fc = krol::UniformInt<int32_t>(0, columns_ - 1)(e.random());
                } while (given[size_t(fr)][size_t(fc)]);
                given[size_t(fr)][size_t(fc)] = true;
                now_[r][c] = want_[fr][fc];
            }
        }
    }

    std::string image_;
    bool keeps_ = false, byRow_ = false, byGroup_ = false, byValue_ = false, pairsEitherWay_ = false, given_ = false;
    int32_t rows_ = 0, columns_ = 0, divisor_ = 1, range_ = 1;
    std::array<int16_t, kSide * kSide> table_{};
    std::array<Rect, 114> source_;
    int32_t left_ = 0, top_ = 0, gapDown_ = 0, gapAcross_ = 0, cellW_ = 1, cellH_ = 1;
    SoundRef takeSound_, putSound_, solveSound_;
    Outcome solved_, exit_;
    Rect exitSpot_;
    int32_t exitShape_ = 9;
    std::shared_ptr<const Surface> picture_;
    std::array<std::array<Piece, kSide>, kSide> now_, want_;
    Piece held_;
    int32_t heldRow_ = -1, heldColumn_ = -1;  // the cell the piece in hand came from
    bool hasHeld_ = false, isSolved_ = false, leaving_ = false;
    bool rings_ = false;  // (game 10's form: see readRings)
    std::string sizeImage_;
    std::array<Rect, kRingLooks> ringLooks_{};
    std::array<Rect, kRingSizeLooks> ringSizeArt_{};
    std::shared_ptr<const Surface> sizePicture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/sorting.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// The sort: loose things, each of a kind and a weight, lying scattered in containers, carried from one to another. A
// container takes only the kinds it lists, may let only some of what it holds be taken out (only what it started with,
// or only what it has beyond what it must keep), and may show a number: what it holds, counted or weighed. A drop
// scatters the container again unless it keeps things where they are put; a refused or missed drop goes back where it
// came from. A container may also be shaken, which scatters it. The board ends in one of two outcomes once the
// containers that count are each within an outcome's bounds (the first also wants each to hold what it must, and may
// want nothing carried); the second is tested first. A board where no container counts is only left by its way out.
// (Layout and behavior of game 15, its WeightSortPuzzle.
// The record lengths agree for the game's records. Where each thing lies is drawn by chance, by cells as
// in game 15 (see scatterAll), and it slides there (see slide).)
class WeightSortPuzzle : public Puzzle {
public:
    void read(In& in) override {
        firstNeedsAll_ = in.u8() != 0;
        secondNeedsAll_ = in.u8() != 0;
        firstNeedsEmptyHand_ = in.u8() != 0;
        returnOnMiss_ = in.u8() != 0;
        overShape_ = in.u16();
        carryShape_ = in.u16();
        refuseShape_ = in.u16();
        carryOffsetX_ = in.s32();  // (the carried thing's offset from the pointer, as in game 15; see draw)
        carryOffsetY_ = in.s32();
        kinds_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Kind& k : kinds_) {
            k.bits = in.s32();
            k.weight = in.s32();
            k.image = in.name();
            k.looks.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (Rect& r : k.looks) r = in.rect();
        }
        containers_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Container& c : containers_) {
            c.weighs = in.u8() != 0;
            c.counts = in.s16() != 0;
            c.takeOut = uint8_t(in.s16());
            c.keepsPlace = in.s16() != 0;
            for (Bounds& b : c.bounds) {
                b.below = in.s32();
                b.above = in.s32();
            }
            c.area = in.rect();
            c.shake = in.rect();
            c.digitImage = in.name();
            c.digits.resize(in.u16());
            for (Rect& r : c.digits) r = in.rect();
            c.digitPlaces.resize(in.u16());
            for (Rect& r : c.digitPlaces) r = in.rect();
            const int16_t kindLists = in.s16();
            for (int16_t i = 0; i < kindLists; ++i) c.takes |= in.s32();
            c.pickUpSound.read(in);
            c.putDownSound.read(in);
            c.start.resize(in.u16());
            for (int32_t& v : c.start) v = in.s32();
            c.keep.resize(in.u16());
            for (int32_t& v : c.keep) v = in.s32();
        }
        refuseSound_.read(in);
        for (SoundedEnding& o : outcomes_) {
            readSceneFrameFlag(in, o);
            o.sound.read(in);
        }
        readFirstWayOut(in, way_);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    // (Its pointers are numbers of its record's: see Record::partShapeFromData.)
    bool partShapeFromData() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || outcome_ >= 0) return -1;
        if (carried_ >= 0) {
            const int32_t c = containerAt(x, y);
            return c >= 0 && !takes(size_t(c), things_[size_t(carried_)]) ? int32_t(refuseShape_) : int32_t(carryShape_);
        }
        const int32_t t = thingAt(x, y);
        if (t >= 0 && canTake(things_[size_t(t)])) return overShape_;
        return shakeAt(x, y) >= 0 ? int32_t(overShape_) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || outcome_ >= 0 || leaving_) return false;
        if (carried_ >= 0) {
            Thing& t = things_[size_t(carried_)];
            const int32_t target = containerAt(x, y);
            if (target >= 0 && takes(size_t(target), t)) {
                const Container& c = containers_[size_t(target)];
                t.in = target;
                t.byHand = true;
                // (In game 15: a thing's place is written only by a scatter's slide and by a drop into a container that
                // keeps things where they are put; so a drop that scatters slides it from where it lay before it was
                // taken up.)
                if (c.keepsPlace) {
                    const int32_t w = t.look.width(), h = t.look.height();
                    const int32_t left = std::clamp(x - w / 2, c.area.left, std::max(c.area.left, c.area.right - w));
                    const int32_t top = std::clamp(y - h / 2, c.area.top, std::max(c.area.top, c.area.bottom - h));
                    t.at = {left, top, left + w, top + h};
                    t.slideTotal = 0;
                }
                c.putDownSound.play(e);
                containers_[size_t(target)].order.push_back(carried_);
                if (!c.keepsPlace) scatterAll(e, target, kScatterPeriod);
            } else {
                // (In game 15: nothing took it, so it is added back at the end of the container it came from, which is
                // not scattered again, by the same append as a drop, which plays that container's drop sound; it is
                // drawn where it lay before it was taken up.)
                if (target >= 0) refuseSound_.play(e);
                t.in = from_;
                containers_[size_t(from_)].order.push_back(carried_);
                containers_[size_t(from_)].putDownSound.play(e);
            }
            carried_ = -1;
            outcome_ = reached();
            if (outcome_ >= 0) {
                outcomes_[size_t(outcome_)].sound.play(e);
                state = State::Trigger;
            }
            return true;
        }
        const int32_t t = thingAt(x, y);
        if (t >= 0 && canTake(things_[size_t(t)])) {
            from_ = things_[size_t(t)].in;
            containers_[size_t(from_)].pickUpSound.play(e);
            std::vector<int32_t>& order = containers_[size_t(from_)].order;
            order.erase(std::remove(order.begin(), order.end(), t), order.end());
            things_[size_t(t)].in = -1;
            carried_ = t;
            return true;
        }
        const int32_t shaken = shakeAt(x, y);
        if (shaken >= 0) {
            scatterAll(e, shaken, kScatterPeriod);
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
        if (state == State::Begin) {
            things_.clear();
            for (size_t c = 0; c < containers_.size(); ++c) {
                containers_[c].order.clear();
                for (int32_t kind : containers_[c].start) {
                    if (kind < 0 || size_t(kind) >= kinds_.size() || kinds_[size_t(kind)].looks.empty()) continue;
                    Thing t;
                    t.kind = kind;
                    t.in = int32_t(c);
                    const std::vector<Rect>& looks = kinds_[size_t(kind)].looks;
                    t.look = looks[krol::UniformInt<size_t>(0, looks.size() - 1)(e.random())];
                    containers_[c].order.push_back(int32_t(things_.size()));
                    things_.push_back(t);
                }
            }
            // (In game 15: at the start each container is scattered once with the period 0, its things put down at
            // once.)
            for (size_t c = 0; c < containers_.size(); ++c) scatterAll(e, int32_t(c), 0);
            slid_.restart();
            carried_ = from_ = outcome_ = -1;
            leaving_ = false;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                flagThenScene(e, way_);
                finish();
                return;
            }
            if (!outcomes_[size_t(outcome_)].sound.playing(e)) {
                flagThenScene(e, outcomes_[size_t(outcome_)]);
                finish();
                return;
            }
        }
        // (In game 15: each step the things in the containers slide on by the time gone by, counted in whole 20 ms
        // ticks since the record's mark, the mark moved on by the whole ticks only and the remainder carried (see
        // StepTicks); so the period 75 is 1.5 s.)
        const int32_t elapsed = slid_.take(e);
        for (Thing& t : things_) {
            if (t.in >= 0) slide(t, elapsed);
        }
        draw(e);
    }

private:
    enum : uint8_t { kTakeAny = 0, kTakeStarting = 1, kTakeSpare = 2 };
    static constexpr int32_t kScatterPeriod = 75;  // (the shake's and a drop's rescatter, as in game 15)
    struct Kind {
        int32_t bits = 0, weight = 0;
        std::string image;
        std::vector<Rect> looks;
    };
    // The open bounds an outcome wants a container's number within.
    struct Bounds {
        int32_t below = 0, above = 0;
    };
    struct Container {
        bool weighs = false, counts = false, keepsPlace = false;
        uint8_t takeOut = kTakeAny;
        std::array<Bounds, 2> bounds;
        Rect area, shake;
        std::string digitImage;
        std::vector<Rect> digits, digitPlaces;
        int32_t takes = 0;  // the kinds' bits it takes
        SpokenSoundBlock pickUpSound, putDownSound;
        std::vector<int32_t> start, keep;  // kinds, a kind once for each thing
        std::vector<int32_t> order;        // the things it holds (by number), in the order they came into it
    };
    struct Thing {
        int32_t kind = 0, in = -1;  // in: its container, -1 while carried
        bool byHand = false;
        Rect look, at;
        // A slide under way: from one place to another, after a wait, over a time (0: none).
        Rect slideFrom, slideTo;
        int32_t slideWait = 0, slideLeft = 0, slideTotal = 0;
    };
    // (In game 15: while the wait lasts it is lowered by the time gone by, an overrun taken off the slide's time left;
    // then the time left is lowered, not below 0; at 0 the thing is at its new place, else at the old place moved by
    // the fraction (time - left) / time of the way, the fraction kept within 0 to 1.)
    static void slide(Thing& t, int32_t elapsed) {
        if (t.slideTotal <= 0) return;
        if (t.slideWait > 0) {
            t.slideWait -= elapsed;
            if (t.slideWait >= 0) return;
            t.slideLeft += t.slideWait;
            t.slideWait = 0;
        } else {
            t.slideLeft -= elapsed;
        }
        if (t.slideLeft <= 0) {
            t.at = t.slideTo;
            t.slideLeft = t.slideTotal = 0;
            return;
        }
        const double f = std::clamp(double(t.slideTotal - t.slideLeft) / double(t.slideTotal), 0.0, 1.0);
        const int32_t x = t.slideFrom.left + int32_t(double(t.slideTo.left - t.slideFrom.left) * f);
        const int32_t y = t.slideFrom.top + int32_t(double(t.slideTo.top - t.slideFrom.top) * f);
        t.at = {x, y, x + t.slideTo.width(), y + t.slideTo.height()};
    }

    bool takes(size_t container, const Thing& t) const { return (containers_[container].takes & kinds_[size_t(t.kind)].bits) != 0; }
    static int32_t listed(const std::vector<int32_t>& list, int32_t kind) { return int32_t(std::count(list.begin(), list.end(), kind)); }
    int32_t countIn(int32_t container, int32_t kind) const {
        int32_t n = 0;
        for (const Thing& t : things_) n += t.in == container && t.kind == kind ? 1 : 0;
        return n;
    }
    bool canTake(const Thing& t) const {
        const Container& c = containers_[size_t(t.in)];
        if (c.takeOut == kTakeStarting) return !t.byHand;
        if (c.takeOut == kTakeSpare) return countIn(t.in, t.kind) > listed(c.keep, t.kind);
        return true;
    }
    int32_t number(size_t container) const {
        int32_t n = 0;
        for (const Thing& t : things_) {
            if (t.in == int32_t(container)) n += containers_[container].weighs ? kinds_[size_t(t.kind)].weight : 1;
        }
        return n;
    }
    bool passes(size_t container, size_t outcome) const {
        const Container& c = containers_[container];
        const int32_t n = number(container);
        if (n >= c.bounds[outcome].below || n <= c.bounds[outcome].above) return false;
        if (outcome == 0) {
            for (int32_t kind : c.keep) {
                if (countIn(int32_t(container), kind) < listed(c.keep, kind)) return false;
            }
        }
        return true;
    }
    int32_t reached() const {
        size_t counted = 0;
        std::array<size_t, 2> passing{};
        for (size_t c = 0; c < containers_.size(); ++c) {
            if (!containers_[c].counts) continue;
            ++counted;
            for (size_t o = 0; o < 2; ++o) passing[o] += passes(c, o) ? 1 : 0;
        }
        if (counted == 0) return -1;
        if (secondNeedsAll_ ? passing[1] == counted : passing[1] > 0) return 1;
        const bool handOk = !firstNeedsEmptyHand_ || carried_ < 0;
        if (handOk && (firstNeedsAll_ ? passing[0] == counted : passing[0] > 0)) return 0;
        return -1;
    }
    // (In game 15, a container scattered: with n things in it, its area is cut into g by g cells, g the whole part of
    // the square root of n; each thing, from the last that came into it to the first, takes a cell drawn from those
    // left (all g by g again, column by column, once none is left; a cell taken out keeping the others' order; the list
    // empty as each scatter begins), then a place in it, y drawn before x, spread by as much as the thing is larger
    // than a cell, and is pushed back inside the area (left edge, else right; top, else bottom). The same scatter
    // follows a drop into a container that does not keep things where they are put, and a shake, with the period 75;
    // the start's with 0. After each thing's y and x, a wait s = draw(trunc(period x 0.1) + 1) and a time t =
    // draw(period - s - trunc(period x 0.85) + 1) + trunc(period x 0.85) are drawn; with both 0 the thing is put down
    // at once, else it slides there from where it was (see slide).)
    void scatterAll(Engine& e, int32_t container, int32_t period) {
        std::vector<Thing*> in;
        for (int32_t index : containers_[size_t(container)].order) {
            if (index >= 0 && size_t(index) < things_.size() && things_[size_t(index)].in == container) in.push_back(&things_[size_t(index)]);
        }
        if (in.empty()) return;
        const Rect& a = containers_[size_t(container)].area;
        const int32_t g = std::max(1, int32_t(std::sqrt(double(in.size()))));
        const int32_t cw = a.width() / g, ch = a.height() / g;
        auto draw = [&e](int32_t n) { return n > 0 ? krol::UniformInt<int32_t>(0, n - 1)(e.random()) : 0; };
        std::vector<std::pair<int32_t, int32_t>> free;
        for (size_t i = in.size(); i-- > 0;) {
            Thing& t = *in[i];
            if (free.empty()) {
                for (int32_t cx = 0; cx < g; ++cx) {
                    for (int32_t cy = 0; cy < g; ++cy) free.emplace_back(cx, cy);
                }
            }
            const size_t k = size_t(draw(int32_t(free.size())));
            const auto [cx, cy] = free[k];
            free.erase(free.begin() + std::ptrdiff_t(k));
            const int32_t w = t.look.width(), h = t.look.height();
            const int32_t ox = std::max(0, w - cw), oy = std::max(0, h - ch);
            int32_t y = draw(oy + std::max(ch, h)) + a.top + cy * ch - oy;
            int32_t x = draw(ox + std::max(cw, w)) + a.left + cx * cw - ox;
            if (x < a.left) x = a.left;
            else if (x + w > a.right) x = a.right - w;
            if (y < a.top) y = a.top;
            else if (y + h > a.bottom) y = a.bottom - h;
            const int32_t shortest = int32_t(double(period) * 0.85), longestWait = int32_t(double(period) * 0.1);
            const int32_t wait = draw(longestWait + 1);
            const int32_t time = draw(period - wait - shortest + 1) + shortest;
            const Rect to{x, y, x + w, y + h};
            if (wait == 0 && time == 0) {
                t.at = to;
                t.slideTotal = 0;
            } else {
                t.slideFrom = t.at;
                t.slideTo = to;
                t.slideWait = wait;
                t.slideLeft = t.slideTotal = time;
            }
        }
    }
    // The thing on top at a point (the later drawn over the earlier).
    int32_t thingAt(int32_t x, int32_t y) const {
        for (size_t i = things_.size(); i-- > 0;) {
            if (things_[i].in >= 0 && things_[i].at.contains(x, y)) return int32_t(i);
        }
        return -1;
    }
    int32_t containerAt(int32_t x, int32_t y) const {
        for (size_t c = 0; c < containers_.size(); ++c) {
            if (containers_[c].area.contains(x, y)) return int32_t(c);
        }
        return -1;
    }
    int32_t shakeAt(int32_t x, int32_t y) const {
        for (size_t c = 0; c < containers_.size(); ++c) {
            if (!containers_[c].shake.empty() && containers_[c].shake.contains(x, y)) return int32_t(c);
        }
        return -1;
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (kindPictures_.empty()) {
            for (const Kind& k : kinds_) kindPictures_.push_back(!k.image.empty() && e.resources().has(k.image) ? e.resources().image(k.image) : nullptr);
            for (const Container& c : containers_) {
                digitPictures_.push_back(!c.digitImage.empty() && e.resources().has(c.digitImage) ? e.resources().image(c.digitImage) : nullptr);
            }
        }
        for (const Thing& t : things_) {
            if (t.in < 0 || !kindPictures_[size_t(t.kind)]) continue;
            e.draw({kPuzzleZ, kindPictures_[size_t(t.kind)], t.look, t.at.left, t.at.top});
        }
        // Every place of the number shows a digit: a short number is led by zeros.
        for (size_t c = 0; c < containers_.size(); ++c) {
            const Container& box = containers_[c];
            if (box.digitPlaces.empty() || box.digits.size() < 10 || !digitPictures_[c]) continue;
            int32_t n = std::max(number(c), 0);
            for (size_t slot = box.digitPlaces.size(); slot-- > 0;) {
                e.draw({kPuzzleZ + 1, digitPictures_[c], box.digits[size_t(n % 10)], box.digitPlaces[slot].left, box.digitPlaces[slot].top});
                n /= 10;
            }
        }
        int32_t x = 0, y = 0;
        if (carried_ >= 0 && e.pointerInView(x, y)) {
            const Thing& t = things_[size_t(carried_)];
            // (In game 15: at the pointer, less half its size, plus the record's offset.)
            if (kindPictures_[size_t(t.kind)]) {
                e.draw({kPuzzleZ + 2, kindPictures_[size_t(t.kind)], t.look, x - t.look.width() / 2 + carryOffsetX_,
                        y - t.look.height() / 2 + carryOffsetY_});
            }
        }
    }

    bool firstNeedsAll_ = false, secondNeedsAll_ = false, firstNeedsEmptyHand_ = false, returnOnMiss_ = false;
    uint16_t overShape_ = 0, carryShape_ = 0, refuseShape_ = 0;
    int32_t carryOffsetX_ = 0, carryOffsetY_ = 0;
    std::vector<Kind> kinds_;
    std::vector<Container> containers_;
    SpokenSoundBlock refuseSound_;
    std::array<SoundedEnding, 2> outcomes_;
    WayOut way_;
    std::vector<Thing> things_;
    int32_t carried_ = -1, from_ = -1, outcome_ = -1;
    bool leaving_ = false;
    StepTicks slid_;  // the slides' tick mark
    std::vector<std::shared_ptr<const Surface>> kindPictures_, digitPictures_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/sorting.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    bool pointOn(int32_t index, int32_t& x, int32_t& y) const;
    bool worthMoving(const Thing& t) const;
    int32_t whereTo(const Thing& t) const;
#endif
};

// The book sort (type 201), game 17's: books to be packed onto a shelf of cells. A click takes up a loose book (by a
// cell it covers; the first in the list of loose books, which is also the order they are drawn in) or one on the shelf;
// carried, it follows the pointer by its hold point, and over the shelf it shows where it would land. A click on the
// shelf puts it there if every cell it would fill is free and on the shelf, else the refusal sound plays and it stays
// in hand; off the shelf it goes back to its first place, last in the list. With no loose book left the puzzle ends by
// its outcome: every book on the shelf is the whole test. As in the original, whether a drop is blocked is worked out
// once for each cell the pointer is at, and asked again there the same answer is given, whatever has changed since.
// Nothing is kept between visits.
class BookSortPuzzle : public Puzzle {
public:
    void read(In& in) override {
        cell0_ = rectAsWritten(in);
        cols_ = int32_t(in.u32());
        rows_ = int32_t(in.u32());
        showBlocked_ = in.u8() != 0;
        image_ = in.name();
        dropShape_ = in.u16();
        blockedShape_ = in.u16();
        takeShape_ = in.u16();
        offShape_ = in.u16();
        books_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Book& b : books_) {
            const int16_t x = in.s16(), y = in.s16();
            b.source = rectAsWritten(in);
            b.start = rectAsWritten(in);
            b.holdX = x - b.source.left;
            b.holdY = y - b.source.top;
            const int16_t covers = in.s16();
            std::set<std::pair<int32_t, int32_t>> cells;
            for (int16_t i = 0; i < covers; ++i) {
                const Rect r = rectAsWritten(in);
                for (int32_t cy = (r.top - b.source.top) / cellH(); cy < (r.bottom - b.source.top) / cellH(); ++cy) {
                    for (int32_t cx = (r.left - b.source.left) / cellW(); cx < (r.right - b.source.left) / cellW(); ++cx) cells.insert({cx, cy});
                }
            }
            b.cells.assign(cells.begin(), cells.end());
        }
        takeSound_.read(in);
        putBackSound_.read(in);
        shelveSound_.read(in);
        unshelveSound_.read(in);
        refusedSound_.read(in);
        won_.read(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run && carried_ < 0 ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        pointerX_ = x, pointerY_ = y;
        int32_t hx = 0, hy = 0;
        const bool onShelf = cellAt(x, y, hx, hy);
        if (carried_ >= 0) return !onShelf ? offShape_ : blocked(hx, hy) ? blockedShape_ : dropShape_;
        if (onShelf && grid_[size_t(hy * cols_ + hx)] != kFree) return takeShape_;
        if (looseAt(x, y) >= 0) return takeShape_;
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || ending_) return false;
        pointerX_ = x, pointerY_ = y;
        int32_t hx = 0, hy = 0;
        const bool onShelf = cellAt(x, y, hx, hy);
        if (carried_ >= 0) {
            if (!onShelf) {
                loose_.push_back(carried_);
                carried_ = -1;
                putBackSound_.play(e);
            } else if (blocked(hx, hy)) {
                refusedSound_.play(e);
            } else {
                const Book& b = books_[size_t(carried_)];
                const int key = placed_.empty() ? 0 : placed_.begin()->first - 1;
                const int32_t left = hx - b.holdX / cellW(), top = hy - b.holdY / cellH();
                placed_[key] = {carried_, left, top};
                for (const auto& [cx, cy] : b.cells) {
                    const int32_t gx = left + cx, gy = top + cy;
                    if (gx >= 0 && gy >= 0 && gx < cols_ && gy < rows_) grid_[size_t(gy * cols_ + gx)] = key;
                }
                carried_ = -1;
                shelveSound_.play(e);
                if (loose_.empty()) {
                    if (won_.flag.label != kNoFlag) e.setFlag(won_.flag);
                    won_.sound.play(e);
                    ending_ = true;
                    handOverEnding(e, won_.change, won_.sound);
                }
            }
            return true;
        }
        if (onShelf && grid_[size_t(hy * cols_ + hx)] != kFree) {
            const int key = grid_[size_t(hy * cols_ + hx)];
            const auto found = placed_.find(key);
            for (int& c : grid_) {
                if (c == key) c = kFree;
            }
            if (found != placed_.end()) {
                carried_ = found->second.book;
                placed_.erase(found);
            }
            unshelveSound_.play(e);
            return true;
        }
        const int at = looseAt(x, y);
        if (at >= 0) {
            carried_ = at;
            loose_.erase(std::find(loose_.begin(), loose_.end(), at));
            takeSound_.play(e);
            return true;
        }
        if (leaveBy(e, exits_, x, y)) return true;
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            grid_.assign(size_t(std::max(cols_ * rows_, 0)), kFree);
            loose_.clear();
            for (size_t i = 0; i < books_.size(); ++i) loose_.push_back(int(i));
            placed_.clear();
            carried_ = -1;
            cachedX_ = cachedY_ = -2;
            ending_ = false;
            state = State::Run;
        }
        if (state != State::Run) return;
        if (ending_) {
            if (won_.sound.playing(e)) return;
            makeEnding(e, won_.change);
            finish();
            return;
        }
        draw(e);
    }

private:
    static constexpr int kFree = 1;
    struct Book {
        Rect source, start;
        int32_t holdX = 0, holdY = 0;
        std::vector<std::pair<int32_t, int32_t>> cells;
    };
    struct Placed {
        int book = 0;
        int32_t left = 0, top = 0;
    };
    int32_t cellW() const { return std::max(cell0_.width(), 1); }
    int32_t cellH() const { return std::max(cell0_.height(), 1); }
    bool cellAt(int32_t x, int32_t y, int32_t& cx, int32_t& cy) const {
        if (x < cell0_.left || y < cell0_.top) return false;
        cx = (x - cell0_.left) / cellW(), cy = (y - cell0_.top) / cellH();
        return cx < cols_ && cy < rows_;
    }
    bool blockedNow(int32_t hx, int32_t hy) const {
        const Book& b = books_[size_t(carried_)];
        const int32_t left = hx - b.holdX / cellW(), top = hy - b.holdY / cellH();
        for (const auto& [cx, cy] : b.cells) {
            const int32_t gx = left + cx, gy = top + cy;
            if (gx < 0 || gy < 0 || gx >= cols_ || gy >= rows_ || grid_[size_t(gy * cols_ + gx)] != kFree) return true;
        }
        return false;
    }
    bool blocked(int32_t hx, int32_t hy) const {
        if (hx != cachedX_ || hy != cachedY_) {
            cachedX_ = hx, cachedY_ = hy;
            cachedBlocked_ = blockedNow(hx, hy);
        }
        return cachedBlocked_;
    }
    int looseAt(int32_t x, int32_t y) const {
        for (int i : loose_) {
            const Book& b = books_[size_t(i)];
            if (!b.start.contains(x, y)) continue;
            const std::pair<int32_t, int32_t> cell{(x - b.start.left) / cellW(), (y - b.start.top) / cellH()};
            if (std::binary_search(b.cells.begin(), b.cells.end(), cell)) return i;
        }
        return -1;
    }
    void draw(Engine& e) {
        if (!picture_) return;
        for (int i : loose_) e.draw({puzzleZ(e), picture_, books_[size_t(i)].source, books_[size_t(i)].start.left, books_[size_t(i)].start.top});
        for (const auto& [key, p] : placed_) {
            const Book& b = books_[size_t(p.book)];
            e.draw({puzzleZ(e), picture_, b.source, cell0_.left + p.left * cellW(), cell0_.top + p.top * cellH()});
        }
        if (carried_ < 0 || pointerX_ < 0) return;
        const Book& b = books_[size_t(carried_)];
        int32_t hx = 0, hy = 0;
        if (cellAt(pointerX_, pointerY_, hx, hy)) {
            const int32_t left = hx - b.holdX / cellW(), top = hy - b.holdY / cellH();
            e.draw({puzzleZ(e) + 1, picture_, b.source, cell0_.left + left * cellW(), cell0_.top + top * cellH()});
            if (showBlocked_) {
                if (!redCell_) redCell_ = std::make_shared<Surface>(cellW(), cellH(), 0x200000FFu);
                for (const auto& [cx, cy] : b.cells) {
                    const int32_t gx = left + cx, gy = top + cy;
                    if (gx >= 0 && gy >= 0 && gx < cols_ && gy < rows_ && grid_[size_t(gy * cols_ + gx)] == kFree) continue;
                    e.draw({puzzleZ(e) + 2, redCell_, {0, 0, cellW(), cellH()}, cell0_.left + gx * cellW(), cell0_.top + gy * cellH()});
                }
            }
        } else {
            e.draw({puzzleZ(e) + 1, picture_, b.source, pointerX_ - b.holdX, pointerY_ - b.holdY});
        }
    }
    Rect cell0_;
    int32_t cols_ = 0, rows_ = 0;
    bool showBlocked_ = false, ending_ = false;
    std::string image_;
    uint16_t dropShape_ = 0, blockedShape_ = 0, takeShape_ = 0, offShape_ = 0;
    std::vector<Book> books_;
    SpokenSoundBlock takeSound_, putBackSound_, shelveSound_, unshelveSound_, refusedSound_;
    SoundedOutcome won_;
    ExitZones exits_;
    std::vector<int> grid_, loose_;
    std::map<int, Placed> placed_;
    int carried_ = -1;
    std::shared_ptr<const Surface> picture_;
    std::shared_ptr<Surface> redCell_;
    mutable int32_t pointerX_ = -1, pointerY_ = -1, cachedX_ = -2, cachedY_ = -2;
    mutable bool cachedBlocked_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/sorting.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
    bool pack() const;
    mutable std::vector<std::pair<int32_t, int32_t>> packing_;
#endif
};

}  // namespace

void detail::addSortingPuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"drop-sort", made<DropSortPuzzle>},
        {"scale", made<ScalePuzzle>},
        {"sort", made<SortPuzzle>},
        {"sort/inventory-controls", made<SortPuzzle, true>},
        {"weight-sort", made<WeightSortPuzzle>},
        {"book-sort", made<BookSortPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/sorting.inc"
#endif
