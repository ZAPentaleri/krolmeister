// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── game 1's map ────────────────────────────────────────────────────────
//
// Game 1, from the boot's MAP chunk (494 bytes): the day film's and the
// night film's names (10 letters each, at 0 and 10), the draw mode (a word at 22: 1 "double", 2 plain), the day and
// night sounds (at 24 and 56), the film's place on the map (a rectangle at 104), the lit map button's source on the
// frame picture (122) and its place (138), the four places' labels' sources (154 on, 16 bytes each) and the "closed"
// label's (218), the four places' hotspots on the map (354 on), their access words (418 on), and the eight scene
// changes, by place and by day (0) or night (1) (446 on, 6 bytes each: scene, frame, top). Rectangles are four whole
// numbers, inclusive.
// Opening: night is event flags 40 and 95 both set; the access words are reset (day all open; night 1, 0, 1, 0), so
// record 63's writes last only to the next opening; the day or night film loops over the view; the lit map button is
// drawn at its place; GLOB's click plays (channel 20) and the day or night sound begins once it is over. Each frame
// the pointer in the view is tested against the four hotspots in order: on one, its label shows in the text box (with
// the "closed" label over it when closed), and an open one is hot and a click there goes to its scene for the time of
// day (BUOK's click); off the view, on the frame's map button, it is hot and a click leaves (GLOB's click). Leaving
// lets the film and the sound go and play goes on. The pointer: on opening its shape's corner is put at the chunk's
// start point (442, 444); each frame the shape is kept within the chunk's bounds (426: its right and bottom edges) and
// moves at most the settings file's travel a frame (Engine::takePointerMove); its shapes are the map's own set (the
// pointer table's fifth pair, Krolmeister's pointerArrow), lit over an open place and over the map button. The labels
// are placed by the summary's text box with its edges as stored (inclusive). Draw mode 1 (a "double" copy) is in no
// chunk: game 1's says 2.
namespace {
int32_t mapWord(const Bytes& m, size_t at) { return at + 2 <= m.size() ? int16_t(m[at] | (m[at + 1] << 8)) : 0; }
int32_t mapLong(const Bytes& m, size_t at) {
    return at + 4 <= m.size() ? int32_t(uint32_t(m[at]) | (uint32_t(m[at + 1]) << 8) | (uint32_t(m[at + 2]) << 16) | (uint32_t(m[at + 3]) << 24)) : 0;
}
std::string mapName(const Bytes& m, size_t at, size_t most) {
    std::string out;
    for (size_t i = at; i < m.size() && i < at + most && m[i] != 0; ++i) out += char(m[i]);
    return out;
}
}  // namespace

// A boot chunk's sound description in game 1's units, played: a name of 10, the channel, then (GLOB's and BUOK's 34
// bytes) the loops at 20 and the volume at 26, or (the MAP chunk's 32) the loops at 18 and the volume at 24, as their
// bytes lie (0 loops: for ever). (Game 2's are the same.) A channel given plays it there instead of on its own.
void playChunkSound(Engine& e, const Bytes& d, size_t loopsAt, size_t volumeAt, int channel) {
    if (d.size() < volumeAt + 2) return;
    e.playSound(mapName(d, 0, 10), channel >= 0 ? channel : uint16_t(mapWord(d, 10)), uint32_t(mapLong(d, loopsAt)),
                uint16_t(mapWord(d, volumeAt)));
}

// A rectangle of the MAP chunk: left, top, right, bottom inclusive (kept so here; see the users).
Rect Engine::mapRect(size_t at) const {
    const Bytes& m = boot_.mapChunk;
    return Rect{mapLong(m, at), mapLong(m, at + 4), mapLong(m, at + 8), mapLong(m, at + 12)};
}

// The frame's map button is live while no conversation runs and either developer mode is on or the scene is one of the
// eight the map leads to.
// (Game V01, in its hover: the same, the scenes its own list: 0, 15 to 27, 125, 219 and 220.)
bool Engine::mapButtonLive() const {
    if (has(Feature::mapFixedScenes)) {
        if (boot_.mapChunk.size() < kMapWithLooksSize || talking_ != nullptr || mapOpen_) return false;
        const uint16_t s = current_.scene;
        return cheatMode_ || s == 0 || (s >= 15 && s <= 27) || s == 125 || s == 219 || s == 220;
    }
    if (!has(Feature::mapScenesFromChunk) || boot_.mapChunk.size() < 494 || talking_ != nullptr || mapOpen_) return false;
    if (cheatMode_) return true;
    for (size_t k = 0; k < 8; ++k) {
        if (uint16_t(mapWord(boot_.mapChunk, 446 + 6 * k)) == current_.scene) return true;
    }
    return false;
}

// (Game 1, in its hover: the button is the summary's rectangle at 340 and the scenes a list of its
// own, the same eight as the MAP chunk's, which are read here.)
Rect Engine::mapButtonRect() const { return has(Feature::mapFixedScenes) || !boot_.mapButton.empty() ? boot_.mapButton : mapRect(138); }

void Engine::openMap() {
    const Bytes& m = boot_.mapChunk;
    if (has(Feature::mapFixedScenes)) {
        openMapWithLooks();
        return;
    }
    mapNight_ = flag(kMapNightFlags[0], 2) && flag(kMapNightFlags[1], 2);  // (game 1's event flags hold 2 when set)
    const std::array<uint16_t, 4> access = mapAccessAtOpening(mapNight_);
    std::copy(access.begin(), access.end(), mapAccess_.begin());
    const int16_t mode = int16_t(mapWord(m, 22));
    if (mode != 1 && mode != 2) {
        endProgram("the map's draw mode is neither 1 nor 2");
        return;
    }
    mapFilm_.reset();
    mapFrame_ = Surface();
    const std::string film = mapName(m, mapNight_ ? 10 : 0, 10);
    try {
        if (resources_.hasVideo(film)) mapFilm_ = resources_.video(film);
    } catch (const Error& ex) {
        log(std::string("the map's film could not be opened: ") + ex.what());
    }
    playChunkSound(*this, boot_.globSound);
    mapOpen_ = true;
    mapSoundBegun_ = false;
    mapMs_ = 0;
    mapHover_ = -1;
    // (The original puts the system's pointer, the corner of its shape, at the chunk's start point: here the shape's
    // hot spot goes where that puts it.)
    pointerItem_ = -1;
    pointerKind_ = pointerArrow();
    pointerOver_ = false;
    pointerPlayLook_ = -1;
    const size_t slot = size_t(pointerArrow()) * 2;
    const int32_t hotX = slot < boot_.pointerShapes.size() ? boot_.pointerShapes[slot].hotX : 0;
    const int32_t hotY = slot < boot_.pointerShapes.size() ? boot_.pointerShapes[slot].hotY : 0;
    askPointerJump(mapWord(m, 442) + hotX, mapWord(m, 444) + hotY);
    log(std::string("the map: open (") + (mapNight_ ? "night" : "day") + ")");
}

void Engine::leaveMap(int place) {
    const Bytes& m = boot_.mapChunk;
    if (has(Feature::mapFixedScenes)) {
        if (place != -2) startMapClosing(place);  // (game V01: the button's pictures run back first; see tickMapWithLooks)
        return;
    }
    const size_t at = 24 + (mapNight_ ? 32 : 0);
    const std::string sound = mapName(m, at, 10);
    const uint16_t channel = uint16_t(mapWord(m, at + 10));
    if (!sound.empty() && mixer_.playing(channel) && channelSound_[channel] == sound) mixer_.stop(channel);
    mapFilm_.reset();
    mapFrame_ = Surface();
    mapOpen_ = false;
    if (place >= 0 && place < 4) {
        const size_t to = 446 + 6 * size_t(place + 4 * (mapNight_ ? 1 : 0));
        SceneChange change;
        change.scene = uint16_t(mapWord(m, to));
        change.frame = uint16_t(mapWord(m, to + 2));
        change.verticalOffset = uint16_t(mapWord(m, to + 4));
        changeScene(change);
    }
    log("the map: left");
}

void Engine::tickMap(uint32_t deltaMs) {
    const Bytes& m = boot_.mapChunk;
    const bool released = pointerWasDown_ && !pointerDown_;
    pointerWasDown_ = pointerDown_;
    rightWasDown_ = rightDown_;
    mapMs_ += deltaMs;
    if (has(Feature::mapFixedScenes)) {
        tickClock(deltaMs);  // (game V01: its clock runs on over the map)
        tickMapWithLooks(released);
        return;
    }
    if (!mapSoundBegun_ && !mixer_.playing(20)) {
        playChunkSound(*this, Bytes(m.begin() + 24 + (mapNight_ ? 32 : 0), m.begin() + 56 + (mapNight_ ? 32 : 0)), 18, 24);
        mapSoundBegun_ = true;
        mapSoundOn_ = true;
    }
    if (mapFilm_ && mapFilm_->frameCount() > 0 && drawing_) {
        const uint32_t each = std::max<uint32_t>(mapFilm_->frameTimeMs(), 1);
        try {
            mapFrame_ = toSurface(mapFilm_->frame(mapMs_ / each % mapFilm_->frameCount()), false);
        } catch (const Error& ex) {
            log(std::string("the map's film frame could not be decoded: ") + ex.what());
            mapFilm_.reset();
        }
    }
    mapHover_ = -1;
    mapOverButton_ = false;
    int32_t vx = 0, vy = 0;
    if (pointerInViewport(vx, vy)) {
        for (int k = 0; k < 4; ++k) {
            const Rect h = mapRect(354 + 16 * size_t(k));
            if (vx >= h.left && vx <= h.right && vy >= h.top && vy <= h.bottom) {
                mapHover_ = k;
                break;
            }
        }
    } else {
        const Rect b = mapRect(138);
        mapOverButton_ = pointerX_ >= b.left && pointerX_ <= b.right && pointerY_ >= b.top && pointerY_ <= b.bottom;
    }
    const bool open = mapHover_ >= 0 && mapAccess_[size_t(mapHover_)] != 0;
    pointerItem_ = -1;
    // (The map's own pointer set: plain, lit over an open place and over the map button.)
    pointerKind_ = pointerArrow();
    pointerOver_ = open || mapOverButton_;
    if (released && open) {
        playChunkSound(*this, boot_.okSound);
        leaveMap(mapHover_);
        return;
    }
    if (released && mapOverButton_) {
        playChunkSound(*this, boot_.globSound);
        leaveMap(-1);
        return;
    }
    render();
}

void Engine::renderMap() {
    if (has(Feature::mapFixedScenes)) {
        renderMapWithLooks();
        return;
    }
    if (!mapOpen_ || !has(Feature::mapScenesFromChunk)) return;
    Surface& out = screen_;
    const Rect& view = boot_.viewport;
    const Rect place = mapRect(104);
    if (mapFrame_.width > 0) {
        const Rect source = mapRect(88);
        blit(out, view.left + place.left, view.top + place.top, mapFrame_,
             Rect{source.left, source.top, source.right + 1, source.bottom + 1}, view);
    }
    if (!frame_) return;
    const auto copy = [&](const Rect& source, int32_t x, int32_t y) {
        blit(out, x, y, *frame_, Rect{source.left, source.top, source.right + 1, source.bottom + 1}, out.bounds());
    };
    const Rect lit = mapRect(122), button = mapRect(138);
    copy(lit, button.left, button.top);
    if (mapHover_ < 0) return;
    // (A label centered across the text box, and set down in it by the original's own sums, halves cut toward zero, on
    // the box's edges as stored: its right and bottom are the last pixel inside, one short of Krolmeister's.)
    const Rect box{boot_.textbox.left, boot_.textbox.top, boot_.textbox.right - 1, boot_.textbox.bottom - 1};
    const auto label = [&](const Rect& s, bool closed) {
        const int32_t w = s.right - s.left, h = s.bottom - s.top;
        const int32_t left = box.left + ((box.right - box.left) - w) / 2;
        const int32_t floor = box.bottom - 10;
        const int32_t bottom = closed ? floor : floor - ((floor - box.top) - h) / 2 - 10;
        copy(s, left, bottom - h);
    };
    label(mapRect(154 + 16 * size_t(mapHover_)), false);
    if (mapAccess_[size_t(mapHover_)] == 0) label(mapRect(218), true);
}

// ── game V01's map ────────────────────────────────────────────────────
//
// Game V01, from the boot's MAP chunk (1018 bytes, kept whole from the boot on, as the original
// copies it once as it starts): four films (10 letters each, at 0) and four palettes (at 40), one for each look (day,
// night, between, storm); four 32-byte sound descriptions (at 84, game 1's form: loops at 18, volume at 24); the film's
// rectangle (212); the step of the map button's pictures (a word at 244, in ms); those eight pictures in the objects'
// picture (246, 16 bytes each) and their place (374); seven labels (390) and the "closed" one (502); a strip shown
// while the button is open (518, placed at 534); seven place names (550, 30 letters each, which nothing shows); seven
// places in the view (760); their access words (872, which record 63 writes; never reset, not even by a new game);
// the pointer's bounds (894 and 898: its right and bottom); its start point (902, 904); each place's day and night
// scene changes (906 and 962, 8 bytes each: scene, frame, vertical offset, palette index). Rectangles are left, top,
// right, bottom; the places and the button are tested with both edges inside.
// Opening (the frame's map button, records 60 to 62, F8 or M in developer mode): the look is the storm's while event
// flag 82 is set, else the time of day's (see timeOfDay); the look's sound is made ready on its channel unless the
// map's sound is on already; GLOB's click (channel 20); the button's eight pictures run forward, a step each, over the
// frame's button. At the last the pointer's corner goes to the start point, the look's palette is put in for entries
// 32 to 255 and the film is shown, looping over the view. While it is shown, each frame: the look's sound begins once
// GLOB's click is over (the map's sound then on); over the button the pointer is hot and a click leaves; over a place
// in the view (the first that holds it) its label shows in the text box, with the closed label over it while its
// access word is 0, and one whose word is 1 is hot: a click goes there (BUOK's click, channel 24). Leaving: GLOB's
// click and the pictures run back; then the film goes and play goes on, to the place's scene for the time of day (the
// day's while it is day, the night's otherwise) with its palette index put in force, or else back to the scene, its
// palette and the common one put in again. The map's sound plays on into the scenes 0 and 15 to 27 and is stopped
// (the map's sound off) on going back to, or entering, any other. The storm's look also runs the map's lightning (see
// "the storm (game V01)"). The film steps by its own frame time (its head's), from its first frame to its last and
// round again, each step once the time is reached, the next timed from then.
namespace {
bool outdoors(uint16_t scene) { return scene == 0 || (scene >= 15 && scene <= 27); }
}  // namespace

void Engine::drawObjects(const Rect& source, int32_t x, int32_t y) {
    if (objectsPicture_.width <= 0) return;
    blit(screen_, x, y, objectsPicture_, source, screen_.bounds());
}

void Engine::openMapWithLooks() {
    const Bytes& m = boot_.mapChunk;
    putStormBack();  // (play left for the map: the storm's kept entries put back)
    // (The map's lightning: worked out anew; with the storm's look its own numbers, on, else off.)
    storm_.started = false;
    stormOn_ = flag(82, 2);
    if (stormOn_) storm_.set(4, 22, 80, 32, 224);
    mapLook_ = flag(82, 2) ? 3 : timeOfDay();
    mapChosenPlace_ = -1;
    mapFilm_.reset();
    mapFrame_ = Surface();
    const std::string film = mapName(m, 10 * size_t(mapLook_), 10);
    try {
        if (resources_.hasVideo(film)) mapFilm_ = resources_.video(film);
    } catch (const Error& ex) {
        log(std::string("the map's film could not be opened: ") + ex.what());
    }
    playChunkSound(*this, boot_.globSound);
    mapOpen_ = true;
    mapMs_ = 0;
    mapHover_ = -1;
    mapOverButton_ = false;
    mapButtonFrame_ = 0;
    mapOpening_ = true;
    mapShown_ = false;
    mapButtonStepAt_ = uint32_t(std::max<int32_t>(mapWord(m, 244), 0));
    pointerItem_ = -1;
    pointerKind_ = pointerArrow();
    pointerOver_ = false;
    log("the map: open (look " + std::to_string(mapLook_) + ")");
}

void Engine::startMapClosing(int place) {
    mapChosenPlace_ = place;
    mapOpening_ = false;
    mapButtonStepAt_ = mapMs_ + uint32_t(std::max<int32_t>(mapWord(boot_.mapChunk, 244), 0));
    playChunkSound(*this, boot_.globSound);
}

void Engine::leaveMapWithLooks() {
    const Bytes& m = boot_.mapChunk;
    putStormBack();
    mapFilm_.reset();
    mapFrame_ = Surface();
    mapOpen_ = false;
    mapShown_ = false;
    mapHover_ = -1;
    if (mapChosenPlace_ < 0 || mapChosenPlace_ >= 7) {
        returnToPlay();
        if (mapSoundOn_ && !outdoors(current_.scene)) {
            const size_t at = 84 + 32 * size_t(mapLook_);
            const int channel = mapWord(m, at + 10);
            if (channel >= 0) mixer_.stop(channel);
            mapSoundOn_ = false;
        }
        log("the map: left");
        return;
    }
    const size_t to = (timeOfDay() == 0 ? 906 : 962) + 8 * size_t(mapChosenPlace_);
    SceneChange change;
    change.scene = uint16_t(mapWord(m, to));
    change.frame = uint16_t(mapWord(m, to + 2));
    change.verticalOffset = uint16_t(mapWord(m, to + 4));
    change.paletteIndex = uint16_t(mapWord(m, to + 6));
    change.appliesPalette = true;
    log("the map: left for place " + std::to_string(mapChosenPlace_));
    changeScene(change);
}

void Engine::tickMapWithLooks(bool released) {
    const Bytes& m = boot_.mapChunk;
    const uint32_t step = uint32_t(std::max<int32_t>(mapWord(m, 244), 0));
    if (mapShown_ && mapFilm_ && mapFilm_->frameCount() > 0) {
        // (The film's own step: at its time the next frame, past the last the first, the next time from now.)
        if (mapMs_ >= mapFilmStepAt_) {
            if (++mapFilmFrame_ > int(mapFilm_->frameCount()) - 1) mapFilmFrame_ = 0;
            mapFilmStepAt_ = mapMs_ + mapFilm_->frameTimeMs();
        }
    }
    if (mapShown_ && mapFilm_ && mapFilm_->frameCount() > 0 && drawing_) {
        try {
            mapFrame_ = toSurface(mapFilm_->frame(uint32_t(mapFilmFrame_) % mapFilm_->frameCount()), false);
        } catch (const Error& ex) {
            log(std::string("the map's film frame could not be decoded: ") + ex.what());
            mapFilm_.reset();
        }
    }
    if (!mapShown_ || !mapOpening_) {
        // (The button's pictures running, forward as the map opens, back as it is left.)
        if (mapMs_ > mapButtonStepAt_) {
            if (mapOpening_ && ++mapButtonFrame_ >= 8) {
                mapButtonFrame_ = 7;
                const size_t slot = size_t(pointerArrow()) * 2;
                const int32_t hotX = slot < boot_.pointerShapes.size() ? boot_.pointerShapes[slot].hotX : 0;
                const int32_t hotY = slot < boot_.pointerShapes.size() ? boot_.pointerShapes[slot].hotY : 0;
                askPointerJump(mapWord(m, 902) + hotX, mapWord(m, 904) + hotY);
                resources_.applyPalette(mapName(m, 40 + 10 * size_t(mapLook_), 10), 32, 224);
                mapShown_ = true;
                mapFilmFrame_ = 0;
                mapFilmStepAt_ = mapMs_ + (mapFilm_ ? mapFilm_->frameTimeMs() : 0);
            } else if (!mapOpening_ && --mapButtonFrame_ < 0) {
                mapButtonFrame_ = 0;
                leaveMapWithLooks();
                return;
            }
            mapButtonStepAt_ = mapMs_ + step;
        }
        render();
        return;
    }
    if (!mapSoundOn_ && !mixer_.playing(20)) {
        const size_t at = 84 + 32 * size_t(mapLook_);
        playChunkSound(*this, Bytes(m.begin() + at, m.begin() + at + 32), 18, 24);
        mapSoundOn_ = true;
    }
    mapHover_ = -1;
    int target = -1;
    const Rect& b = boot_.mapButton;
    mapOverButton_ = pointerX_ >= b.left && pointerX_ <= b.right && pointerY_ >= b.top && pointerY_ <= b.bottom;
    if (!mapOverButton_) {
        const int32_t vx = pointerX_ - boot_.viewport.left, vy = pointerY_ - boot_.viewport.top;
        for (int k = 0; k < 7; ++k) {
            const Rect h = mapRect(760 + 16 * size_t(k));
            if (vx >= h.left && vx <= h.right && vy >= h.top && vy <= h.bottom) {
                mapHover_ = k;
                if (mapAccess_[size_t(k)] == 1) target = k;
                break;
            }
        }
    }
    pointerItem_ = -1;
    pointerKind_ = pointerArrow();
    pointerOver_ = target >= 0 || mapOverButton_;
    if (released && mapOverButton_) {
        startMapClosing(-1);
    } else if (released && target >= 0) {
        playChunkSound(*this, boot_.okSound);
        startMapClosing(target);
    }
    if (stormOn_) runStorm();  // (the storm look's lightning, each frame the map is shown)
    render();
}

void Engine::renderMapWithLooks() {
    if (!mapOpen_) return;
    const Rect& view = boot_.viewport;
    if (mapShown_ && mapFrame_.width > 0) {
        const Rect source = mapRect(212);
        blit(screen_, view.left, view.top, mapFrame_, source, view);
    }
    const Rect place = mapRect(374);
    drawObjects(mapRect(246 + 16 * size_t(mapButtonFrame_)), place.left, place.top);
    if (mapButtonFrame_ == 7) {
        const Rect strip = mapRect(534);
        drawObjects(mapRect(518), strip.left, strip.top);
    }
    if (mapHover_ < 0 || !mapShown_ || !mapOpening_) return;
    // (A label centered across the text box and set down in it by the original's own sums, halves cut toward zero, on
    // the box's edges as stored: game 1's.)
    const Rect box{boot_.textbox.left, boot_.textbox.top, boot_.textbox.right - 1, boot_.textbox.bottom - 1};
    const auto label = [&](const Rect& s, bool closed) {
        const int32_t w = s.right - s.left, h = s.bottom - s.top;
        const int32_t left = box.left + ((box.right - box.left) - w) / 2;
        const int32_t floor = box.bottom - 10;
        const int32_t bottom = closed ? floor : floor - ((floor - box.top) - h) / 2 - 10;
        drawObjects(s, left, bottom - h);
    };
    label(mapRect(390 + 16 * size_t(mapHover_)), false);
    if (mapAccess_[size_t(mapHover_)] == 0) label(mapRect(502), true);
}

// ── the clock (game V01) ──────────────────────────────────────────────
//
// Game V01, from the boot's CLOK chunk (694 bytes): eight pictures of the clock opening in the
// objects' picture (at 0, 16 bytes each), twelve hour hands (128) and four minute hands (320), the clock's place (384),
// the hour hands' places (400) and the minute hands' (592), a strip shown while the clock is open (656, placed at 672),
// the time it stays open (a long at 688, in ms) and its pictures' step (a word at 692, in ms). A click on the frame's
// clock button (the summary's rectangle at 326), no conversation running, opens it: GLOB's click (channel 20) and the
// pictures run forward a step each, the hands shown from the sixth; at the last it waits its time, then (no
// conversation running) GLOB's click again and the pictures run back, the hands gone from the fifth, and it is shut.
// A click on the button while it waits ends the wait. The hour hand is the hour's of twelve, the minute hand the
// quarter's (0 to 15, 16 to 30, 31 to 45, 46 to 59). It runs on over the map. Its pictures are drawn over the frame,
// their see-through index left out. The button is hot while the whole pointer picture shown lies inside it.
// (Game 2: its own CLOK form (774 bytes): seven pictures of the clock's door (at 0) each with
// its own place (112), the face (224, placed at 240), twelve hour hands (256) and their places (448), four minute hands
// (640) and their places (704), the time it stays open (a long at 768, in ms) and the pictures' step (a word at 772).
// Its frame's clock button is the summary's rectangle at 350, hot over the pointer's hot point from 5 above its top to
// 5 below its bottom, edges in, while no conversation runs; lit (the objects' picture at the summary's 494) while the
// clock is shut. A click opens it: GLOB's click, then the door runs open a step each, from the first picture to the
// seventh; at the last it waits its time (a click on the button ends the wait), then GLOB's click again, whether or
// not a conversation runs, and the door runs shut, and at the step after its first picture the clock is gone. While
// shown, the face, then the hands, then the door's picture are drawn each frame. The hands are game V01's.)
// (Games 3 to 9: game 2's clock and button, CLOK in game 2's form. The button is
// hot as game 2's, while no conversation runs and no clock puzzle (170) is under way; lit while the clock is shut, from
// game 5 on only while it is not switched off. A click while it is shut opens it, one while it waits ends the wait,
// from game 5 on neither while it is switched off (the records' modes 3 and 4 from game 7 on; games 5 and 6 never
// switch it). The click (GLOB's sound, which every one of these games' boots puts on channel 20) is not played, nor the
// clock drawn, where CLOK's byte at 775 says so (game 5). A clock puzzle's end ends the wait (see endClockWait). Its
// steps run each frame of play, whatever the main-rendering word.)
bool Engine::overClockButton() const {
    if (!clockButtonLive()) return false;
    if (has(Feature::frameClock774) || frameClockSwitchable()) {
        const Rect& b = boot_.clockButton;
        return pointerX_ >= b.left && pointerX_ <= b.right && pointerY_ >= b.top - 5 && pointerY_ <= b.bottom + 5;
    }
    return pointerPictureWithin(boot_.clockButton);
}

// (The clock button's gate, the pointer aside: game 2's while no conversation runs, game V01's while none runs and
// the map is not up; each only where the summary holds the clock's part.)
bool Engine::clockButtonLive() const {
    if (has(Feature::frameClock774)) return boot_.clockChunk.size() >= 774 && talking_ == nullptr;
    if (frameClockSwitchable()) return talking_ == nullptr && !clockPuzzleRunning();
    return has(Feature::frameClock694) && boot_.clockChunk.size() >= 694 && talking_ == nullptr && !mapOpen_;
}

// (In its hover: the pointer picture's rectangle (its corner, and the corner plus its width and
// height less one) within the button's as stored, both edges in. Its map's own hover takes the hot point.)
bool Engine::pointerPictureWithin(const Rect& b) const {
    int32_t w = 0, h = 0, hotX = 0, hotY = 0;
    shownPointerShape(w, h, hotX, hotY);
    const int32_t left = pointerX_ - hotX, top = pointerY_ - hotY;
    return left >= b.left && left + w - 1 <= b.right && top >= b.top && top + h - 1 <= b.bottom;
}

void Engine::clickClock() {
    const Bytes& c = boot_.clockChunk;
    if (frameClockSwitchable() && clockOff_) return;
    if (!frameClock_.shown) {
        frameClock_ = FrameClock{};
        frameClock_.shown = true;
        frameClock_.step = 1;
        frameClock_.nextMs = frameClockMs_ + uint32_t(std::max<int32_t>(mapWord(c, has(Feature::frameClock774) || frameClockSwitchable() ? 772 : 692), 0));
        clockSound();
        log("the clock: open");
    } else if (frameClock_.step == 2) {
        frameClock_.closeMs = frameClockMs_ >= 5 ? frameClockMs_ - 5 : 0;  // (the closing time 5 ms back:
                                                                  // the wait ends at the next step)
    }
}

void Engine::tickClock(uint32_t deltaMs) {
    frameClockMs_ += deltaMs;
    if ((has(Feature::frameClock774) || frameClockSwitchable()) && frameClock_.shown) {
        tickClockDoor();
        return;
    }
    if (!has(Feature::frameClock694) || !frameClock_.shown) return;
    const Bytes& c = boot_.clockChunk;
    const uint32_t step = uint32_t(std::max<int32_t>(mapWord(c, 692), 0));
    // (Step 3: the pictures run back past the first, which stays drawn until the next step takes the clock away.)
    if (frameClock_.step == 3) {
        frameClock_ = FrameClock{};
        log("the clock: shut");
        return;
    }
    if (frameClock_.step == 2) {
        if (frameClockMs_ > frameClock_.closeMs && talking_ == nullptr) {
            frameClock_.nextMs = frameClockMs_ + step;
            playChunkSound(*this, boot_.globSound);
            frameClock_.step = 1;
        }
        return;
    }
    if (frameClockMs_ <= frameClock_.nextMs) return;
    if (frameClock_.opening) {
        if (++frameClock_.frame >= 8) {
            frameClock_.frame = 7;
            frameClock_.opening = false;
            frameClock_.closeMs = frameClockMs_ + uint32_t(std::max<int32_t>(mapLong(c, 688), 0));
            frameClock_.step = 2;
            return;
        }
        if (frameClock_.frame == 5) frameClock_.hands = true;
    } else {
        if (--frameClock_.frame < 0) {
            frameClock_.frame = 0;
            frameClock_.step = 3;
            return;
        }
        if (frameClock_.frame == 4) frameClock_.hands = false;
    }
    frameClock_.nextMs = frameClockMs_ + step;
}

// (Game 2's run of its clock; see overClockButton. Step 1 the door running, 2 open and
// waiting, 3 shut and gone at the next step.)
void Engine::tickClockDoor() {
    const Bytes& c = boot_.clockChunk;
    const uint32_t step = uint32_t(std::max<int32_t>(mapWord(c, 772), 0));
    if (frameClock_.step == 3) {
        frameClock_ = FrameClock{};
        log("the clock: shut");
        return;
    }
    if (frameClock_.step == 2) {
        if (frameClockMs_ > frameClock_.closeMs) {
            frameClock_.nextMs = frameClockMs_ + step;
            clockSound();
            frameClock_.step = 1;
        }
        return;
    }
    if (frameClockMs_ <= frameClock_.nextMs) return;
    if (frameClock_.opening) {
        if (++frameClock_.frame >= 7) {
            frameClock_.frame = 6;
            frameClock_.closeMs = frameClockMs_ + uint32_t(std::max<int32_t>(mapLong(c, 768), 0));
            frameClock_.opening = false;
            frameClock_.step = 2;
        }
    } else if (--frameClock_.frame < 0) {
        frameClock_.frame = 0;
        frameClock_.step = 3;
    }
    frameClock_.nextMs = frameClockMs_ + step;
}

// (The clock's click: game 2's GLOB sound; games 3 to 9 the same sound on channel 20, none where CLOK says so.)
void Engine::clockSound() {
    if (!frameClockSwitchable()) {
        playChunkSound(*this, boot_.globSound);
        return;
    }
    if (boot_.clockAbsent || boot_.frameInventory.putBack.name.empty()) return;
    playSound(boot_.frameInventory.putBack.name, 20, 1, boot_.frameInventory.putBack.volume);
}

bool Engine::clockPuzzleRunning() const {
    return std::any_of(records_.begin(), records_.end(), [](const std::unique_ptr<Record>& r) {
        return r->type == 170 && r->active && !r->done && r->state != Record::State::Begin;
    });
}

void Engine::endClockWait() {
    if (!frameClockSwitchable() && !has(Feature::clockRecordEndsWait)) return;
    if (frameClock_.shown) frameClock_.closeMs = frameClockMs_ >= 5 ? frameClockMs_ - 5 : 0;
}

void Engine::setClockOff(bool off) {
    if (off) endClockWait();
    clockOff_ = off;
}

void Engine::renderClock() {
    if ((has(Feature::frameClock774) || (frameClockSwitchable() && !boot_.clockAbsent)) && frameClock_.shown && frameClock_.step != 3 && pointerPicture_) {
        const Bytes& c = boot_.clockChunk;
        // (The original's copies take in the rectangles' right column and bottom row.)
        const auto whole = [&](size_t at) { return Rect{mapLong(c, at), mapLong(c, at + 4), mapLong(c, at + 8) + 1, mapLong(c, at + 12) + 1}; };
        const auto draw = [&](size_t from, size_t to) {
            const Rect place = whole(to);
            blit(screen_, place.left, place.top, *pointerPicture_, whole(from), screen_.bounds());
        };
        draw(224, 240);
        const uint32_t now = playerMinutes() % (24 * 60);
        const size_t hour = (now / 60) % 12, minutes = now % 60;
        const size_t quarter = minutes <= 15 ? 0 : minutes <= 30 ? 1 : minutes <= 45 ? 2 : 3;
        draw(256 + 16 * hour, 448 + 16 * hour);
        draw(640 + 16 * quarter, 704 + 16 * quarter);
        draw(16 * size_t(frameClock_.frame), 112 + 16 * size_t(frameClock_.frame));
        return;
    }
    if (!has(Feature::frameClock694) || !frameClock_.shown) return;
    const Bytes& c = boot_.clockChunk;
    const auto rect = [&](size_t at) { return Rect{mapLong(c, at), mapLong(c, at + 4), mapLong(c, at + 8), mapLong(c, at + 12)}; };
    const Rect place = rect(384);
    drawObjects(rect(16 * size_t(frameClock_.frame)), place.left, place.top);
    if (frameClock_.frame == 7) {
        const Rect strip = rect(672);
        drawObjects(rect(656), strip.left, strip.top);
    }
    if (!frameClock_.hands) return;
    const uint32_t now = playerMinutes() % (24 * 60);
    const size_t hour = (now / 60) % 12, minutes = now % 60;
    const size_t quarter = minutes <= 15 ? 0 : minutes <= 30 ? 1 : minutes <= 45 ? 2 : 3;
    const Rect hourPlace = rect(400 + 16 * hour), minutePlace = rect(592 + 16 * quarter);
    drawObjects(rect(128 + 16 * hour), hourPlace.left, hourPlace.top);
    drawObjects(rect(320 + 16 * quarter), minutePlace.left, minutePlace.top);
}

// ── the film window (game V01 and game 1) ──────────────────────────
// In both: each scene load places the window the view shows of the scene's film. A film drawn doubled
// takes half the vertical offset (rounded down) as its window's top row, which is twice that in the scene's space; one
// drawn as it is takes the offset itself. A window reaching past the film's foot is an error the original stops on;
// here it is held at the foot, with a note. When the film is exactly the view's size it is not moved up or down.
// (Game 1: a restored game keeps the window and the entry top it was saved with; the entry
// top, the change's own, is what a pushed scene keeps, see pushScene. Game 1's 25 tall scenes are 376 rows high in the
// 292-row view, all drawn as they are with a step of 10.)
void Engine::placeFilmWindow(uint16_t verticalOffset) {
    FilmWindow& w = filmWindow_;
    const int32_t rows = boot_.viewport.height();  // (the boot's rectangle, its right and bottom read as past the last)
    const int32_t columns = boot_.viewport.width();
    w.startTop = verticalOffset;
    if (w.restoredStartTop >= 0) w.startTop = w.restoredStartTop;
    w.restoredStartTop = -1;
    const int32_t scale = w.doubled ? 2 : 1;
    w.height = background_ ? int32_t(background_->height()) * scale : rows;
    const int32_t width = background_ ? int32_t(background_->width()) * scale : columns;
    w.top = w.doubled ? (verticalOffset / 2) * 2 : verticalOffset;
    if (w.top + rows > w.height) {
        log("the scene's window lies past its film's foot");
        w.top = std::max(w.height - rows, 0);
    }
    if (w.height == rows && width == columns) w.upDownStrip = 0;
    current_.verticalOffset = uint16_t(w.top);
}

}  // namespace krol::game
