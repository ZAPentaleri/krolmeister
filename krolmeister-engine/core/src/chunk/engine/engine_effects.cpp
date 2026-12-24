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
#include "engine_panelhost.h"

namespace krol::game {

// ── scene effects, and game 16's fade ──────────────────────────────────

namespace {

Surface copyArea(const Surface& from, const Rect& area) {
    Surface out(area.width(), area.height());
    blit(out, 0, 0, from, area, out.bounds());
    return out;
}

// An effect's area of the screen, each pixel made by `mix` from the old picture's pixel there and the new one's (the
// pictures cover the area from its corner); the parts of the area off the screen are left out.
template <class Mix>
void drawEffectPixels(Surface& screen, const Surface& from, const Surface& to, const Rect& area, Mix mix) {
    for (int32_t y = 0; y < from.height; ++y) {
        const int32_t sy = area.top + y;
        if (sy < 0 || sy >= screen.height) continue;
        for (int32_t x = 0; x < from.width; ++x) {
            const int32_t sx = area.left + x;
            if (sx < 0 || sx >= screen.width) continue;
            const uint32_t a = from.pixels[size_t(y) * size_t(from.width) + size_t(x)];
            const uint32_t b = to.pixels[size_t(y) * size_t(to.width) + size_t(x)];
            screen.pixels[size_t(sy) * size_t(screen.width) + size_t(sx)] = mix(a, b);
        }
    }
}

// How much of the old picture shows, from the start of a fade (0) to its end (1). The curve is
// the original's; it starts at the old picture and ends a shade short of the new.
double oldPictureWeight(double t) {
    if (t <= 0.0) return 1.0;
    const double x = (std::min(t, 1.0) - 1.3) / 1.5;
    return 1.0 - std::exp(-8.0 * x * x * x * x);
}

}  // namespace

// As the original does it: a fade record hands its numbers to the one fade the game can have going.
// A fade to black (kind 1) plays at once. The other two
// wait: they play when the next scene has been made ready, from the picture taken to that scene (kind 2), or
// from it to black, a rest there, and on to that scene (kind 3). So such a record says how its scene is left.
void Engine::startEffect(uint8_t kind, uint32_t fadeMs, uint32_t holdMs, const Rect& area, uint8_t steps) {
    if (kind < 1 || kind > 3) KROL_FALLBACK("chunk.effect.kind", std::to_string(kind));
    if (effect_.phase != Effect::kNone || askedEffect_.kind != 0 || kind < 1 || kind > 3) return;
    askedEffect_.kind = kind;
    askedEffect_.steps = steps;
    askedEffect_.fadeMs = fadeMs;
    askedEffect_.holdMs = holdMs;
    askedEffect_.area = area;
    askedEffect_.taken = false;
    log("effect: kind " + std::to_string(kind) + " asked for");
}

// (Game 15: the records' tick gate hands a record's step no ticks, and leaves its mark and
// its first-step mark-setting alone, while the special effect is asked or under way or the scene now is one with no
// art of its own; the ticks are not lost, the first step after is handed every whole tick since the mark.)
bool Engine::recordTicksHeld() const {
    if (!has(Feature::recordTicksHeld)) return false;
    return askedEffect_.kind != 0 || effect_.phase != Effect::kNone || sceneNoArt_;
}

// The fade kept for this change of scene begins: from the last picture of the scene being left.
void Engine::beginEffect() {
    if (askedEffect_.kind == 0) return;
    const AskedEffect asked = askedEffect_;
    askedEffect_ = AskedEffect{};
    if (effect_.phase != Effect::kNone) return;
    const uint8_t kind = asked.kind;
    const Rect& area = asked.area;
    const Rect& view = boot_.viewport;
    effect_ = Effect{};
    effect_.kind = kind;
    effect_.steps = asked.steps;
    effect_.fadeMs = std::max<uint32_t>(asked.fadeMs, 1);
    effect_.holdMs = asked.holdMs;
    effect_.area = area.empty() ? view : Rect{view.left + area.left, view.top + area.top, view.left + area.right, view.top + area.bottom};
    // The fade starts from the picture taken when it was asked for; failing that (the scene was left before
    // a frame of it was drawn), from the picture last shown.
    if (shown_.width != screen_.width || shown_.height != screen_.height) shown_ = screen_;
    effect_.from = asked.taken ? asked.from : copyArea(shown_, effect_.area);
    if (kind == 2) {
        effect_.phase = Effect::kWaiting;
    } else {
        effect_.to = Surface(effect_.area.width(), effect_.area.height());  // black
        effect_.phase = Effect::kFading;
    }
    // (Games 7 to 15: from its start to its end the effect sets the mark that leaves the pointer's step out, so the
    // pointer is neither drawn nor over anything and a click does nothing; see filmPointerOff.)
    if (has(Feature::effectPointerMark)) filmPointerOff_ = true;
    log("effect: kind " + std::to_string(kind) + " begun");
}

// Called once the frame is drawn, before the pointer (games 2 to 9: after it). A fade that was waiting for the next
// picture takes this one for its end; a fade just begun goes on showing the old picture until
// it starts to move.
void Engine::applyEffect() {
    // A fade to black does not wait for a change of scene: it takes this frame and begins.
    // (The original takes the picture for the other two kinds at this moment as well, but of the scene drawn
    // without the clip that is about to play over it: for a scene whose clip ends on the scene's own picture,
    // which is how these scenes are made, that is the picture the scene ends on. So for those kinds the
    // engine takes the last picture shown when the scene is left, which comes to the same there.)
    // (Game 11: a fade to black too is acted on only as its scene is left: the picture is
    // taken then, as for the other two, faded to black and rested on, and the next scene follows. Games 12 to 15 the
    // same, and so are games 2 to 9: see SpecialEffectShort for games 2 to 6's kinds.)
    const bool leftFirst = has(Feature::fadeTakesLeavingFirst);
    if (askedEffect_.kind == 1 && !leftFirst && !askedEffect_.taken && !loading_ && effect_.phase == Effect::kNone) {
        const Rect& view = boot_.viewport;
        const Rect& a = askedEffect_.area;
        const Rect area = a.empty() ? view : Rect{view.left + a.left, view.top + a.top, view.left + a.right, view.top + a.bottom};
        askedEffect_.from = copyArea(screen_, area);
        askedEffect_.taken = true;
        beginEffect();
    }
    if (effect_.phase == Effect::kWaiting && !loading_) {
        effect_.to = copyArea(screen_, effect_.area);
        effect_.phase = Effect::kFading;
        effect_.atMs = 0;
    }
    // (Games 7 to 9: the effect's start draws a frame with the pointer's step left out and takes the picture from
    // it, so the pointer is in none of the effect's pictures; see beginEffect.)
    const bool pointerLeftOut = has(Feature::effectPointerMark) && has(Feature::pointerFrozenInEffect) && pointerShown_ &&
                                withoutPointer_.width == screen_.width && withoutPointer_.height == screen_.height;
    if (fadePicturesLeftOut_) return;  // (see setFadePicturesLeftOut)
    if (effect_.phase == Effect::kNone) shown_ = pointerLeftOut ? withoutPointer_ : screen_;
    else if (effect_.phase == Effect::kFading) drawEffect(1.0);
}

void Engine::drawEffect(double oldWeight) {
    if (fadePicturesLeftOut_) return;
    const Effect& fx = effect_;
    const int32_t weight = int32_t(oldWeight * 256.0 + 0.5);
    drawEffectPixels(screen_, fx.from, fx.to, fx.area, [weight](uint32_t a, uint32_t b) {
        uint32_t out = 0xFF000000u;
        for (int shift = 0; shift < 24; shift += 8) {
            const int32_t ca = int32_t((a >> shift) & 0xFF), cb = int32_t((b >> shift) & 0xFF);
            out |= uint32_t(cb + (((ca - cb) * weight) >> 8)) << shift;
        }
        return out;
    });
}

// (Games 2 to 9, game 2 with its SPEC chunk's numbers: the
// fade goes in whole steps. Each 16-bit pixel is split into its 5-bit red and blue and 6-bit green; the step per field
// is (old - new) / steps cut toward zero (new 0 for a fade to black); step k of the steps shows old - k x that step,
// held for a whole step time. Step 0 is the old picture; the new picture, or black, comes at steps x the step time.)
void Engine::drawEffectStep(uint32_t step) {
    if (fadePicturesLeftOut_) return;
    const Effect& fx = effect_;
    const int32_t steps = std::max<int32_t>(fx.steps, 1), k = int32_t(step);
    drawEffectPixels(screen_, fx.from, fx.to, fx.area, [steps, k](uint32_t a, uint32_t b) {
        uint32_t out = 0xFF000000u;
        for (int shift = 0; shift < 24; shift += 8) {
            const int bits = shift == 8 ? 6 : 5;  // green 6 bits, red and blue 5
            const int32_t ca = int32_t((a >> shift) & 0xFF) >> (8 - bits), cb = int32_t((b >> shift) & 0xFF) >> (8 - bits);
            const int32_t v = std::clamp(ca - k * ((ca - cb) / steps), 0, (1 << bits) - 1);
            out |= uint32_t(((v << (8 - bits)) | (v >> (2 * bits - 8))) & 0xFF) << shift;
        }
        return out;
    });
}

// One frame of a fade that is moving or resting on black. Emulating the original: a fade to
// black rests there for its second time; kind 3 then waits for the next picture and fades to it.
void Engine::tickEffect(uint32_t deltaMs) {
    Effect& fx = effect_;
    fx.atMs += deltaMs;
    if (fx.phase == Effect::kFading && fx.steps > 0 && fx.atMs < fx.fadeMs) {
        const uint32_t stepMs = std::max<uint32_t>(fx.fadeMs / fx.steps, 1);
        // (The first step shows the old picture as it was, untouched by the 5/6-bit split.)
        if (fx.atMs < stepMs) drawEffect(1.0);
        else drawEffectStep(fx.atMs / stepMs);
        return;
    }
    if (fx.phase == Effect::kFading) {
        if (fx.atMs < fx.fadeMs) {
            drawEffect(oldPictureWeight(double(fx.atMs) / double(fx.fadeMs)));
            return;
        }
        drawEffect(0.0);
        if (fx.kind == 2) {
            fx = Effect{};
            if (has(Feature::effectPointerMark)) filmPointerOff_ = false;  // (games 7 to 15: see beginEffect)
            log("effect: done");
            return;
        }
        fx.phase = Effect::kHolding;
        fx.atMs = 0;
        return;
    }
    if (fx.atMs < fx.holdMs) return;
    if (fx.kind == 3) {
        fx.from = std::move(fx.to);  // black, from which the next picture comes up
        fx.kind = 2;
        fx.phase = Effect::kWaiting;
    } else {
        fx = Effect{};
        if (has(Feature::effectPointerMark)) filmPointerOff_ = false;  // (games 7 to 15: see beginEffect)
        log("effect: done");
    }
}

// (Game 16: an effect record arms the fade only while it is idle.)
bool Engine::armColorFade(uint8_t red, uint8_t green, uint8_t blue, uint32_t holdMs) {
    if (colorFade_.state != ColorFade::kIdle) return false;
    colorFade_.color[0] = red;
    colorFade_.color[1] = green;
    colorFade_.color[2] = blue;
    colorFade_.holdMs = holdMs;
    colorFade_.state = ColorFade::kArmed;
    log("effect: armed");
    return true;
}

// (Game 16: each frame the veil goes toward its state's color by 1 - 0.9^(30 x the frame's
// seconds) of the gap: clear coming back, the record's color made opaque going to it. Reaching the color it rests for
// the record's time in ms; then it comes back to clear, the change of scene made at once; the pointer and the mouse
// come back on the first frame of the way back with no change of scene waiting; reaching clear it is idle again.)
void Engine::tickColorFade(uint32_t deltaMs) {
    ColorFade& f = colorFade_;
    if (f.state == ColorFade::kResting && totalTimeMs_ - f.restFromMs > f.holdMs) f.state = ColorFade::kBack;
    if (f.state != ColorFade::kToColor && f.state != ColorFade::kBack) return;
    const double target[4] = {f.state == ColorFade::kToColor ? f.color[0] / 255.0 : 0.0,
                              f.state == ColorFade::kToColor ? f.color[1] / 255.0 : 0.0,
                              f.state == ColorFade::kToColor ? f.color[2] / 255.0 : 0.0, f.state == ColorFade::kToColor ? 1.0 : 0.0};
    const double step = 1.0 - std::pow(0.9, 30.0 * double(deltaMs) / 1000.0);
    bool reached = true;
    for (int i = 0; i < 4; ++i) {
        f.now[i] += (target[i] - f.now[i]) * step;
        if (std::lround(f.now[i] * 255.0) != std::lround(target[i] * 255.0)) reached = false;
    }
    if (f.state == ColorFade::kBack && f.blind && (!loading_ || reached)) f.blind = false;
    if (!reached) return;
    if (f.state == ColorFade::kToColor) {
        f.state = ColorFade::kResting;
        f.restFromMs = totalTimeMs_;
    } else {
        f.state = ColorFade::kIdle;
        for (double& c : f.now) c = 0;
    }
}

// (Game 16) The veil drawn over the scene's view, blended by its alpha; the panels are drawn over it. (In
// game 16 the scene's render lays the scene on the screen at the view's rectangle, then, when the color's
// alpha is not 0, one blended quad over that same rectangle; the interface after it.)
void Engine::drawColorFade() {
    const ColorFade& f = colorFade_;
    if (f.state == ColorFade::kIdle || f.state == ColorFade::kArmed) return;
    const int32_t alpha = int32_t(std::lround(std::clamp(f.now[3], 0.0, 1.0) * 255.0));
    if (alpha <= 0) return;
    int32_t c[3];
    for (int i = 0; i < 3; ++i) c[i] = int32_t(std::lround(std::clamp(f.now[i], 0.0, 1.0) * 255.0));
    const Rect view = boot_.viewport;
    for (int32_t y = std::max(view.top, 0); y < std::min(view.bottom, screen_.height); ++y) {
        for (int32_t x = std::max(view.left, 0); x < std::min(view.right, screen_.width); ++x) {
            uint32_t& p = screen_.pixels[size_t(y) * size_t(screen_.width) + size_t(x)];
            uint32_t out = 0xFF000000u;
            for (int i = 0; i < 3; ++i) {
                const int32_t under = int32_t((p >> (8 * i)) & 0xFF);
                out |= uint32_t((c[i] * alpha + under * (255 - alpha) + 127) / 255) << (8 * i);
            }
            p = out;
        }
    }
}

}  // namespace krol::game
