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

// ── the storm (game V01) ───────────────────────────────────────────
//
// Game V01: a lightning of fixed numbers runs while its word is on (the lightning record's run,
// see LightningRun). Each scene load clears the word; then, while event flag 82 is set (the storm), every scene but
// 152 to 177, 230, 233 to 235, 318 to 326, 334 to 341 and 1726 to 1731 sets it with the distance 2, frequency 22, most
// light 65 over entries 32 to 255, worked out anew (those scenes leave it as it is); with the flag clear it is off.
// The same is asked as play goes on after another screen or the map. It runs each frame of play. Opening the map works
// it out anew: with the storm's look on, the distance 4, frequency 22, most light 80 over entries 32 to 255, run each
// frame the map is shown; otherwise off. Leaving play for a screen or the map, and leaving the map, put the run's kept
// entries back while it is on. Going on in play after another screen or the map (without a place chosen) puts the
// scene's part of the palette in again, then the common palette's first 32 entries, then the palette part of the
// secondary film last put in force while its film still runs (see putFilmPaletteInForce).
void Engine::setStormForScene() {
    if (!flag(82, 2)) {
        stormOn_ = false;
        return;
    }
    const uint16_t s = current_.scene;
    const bool calm = (s >= 152 && s <= 177) || s == 230 || (s >= 233 && s <= 235) || (s >= 318 && s <= 326) ||
                      (s >= 334 && s <= 341) || (s >= 1726 && s <= 1731);
    if (calm) return;
    storm_.set(2, 22, 65, 32, 224);
    storm_.started = false;
    stormOn_ = true;
}

void Engine::runStorm() {
    if (!storm_.run(*this, frameClockMs_)) stormOn_ = false;
}

void Engine::putStormBack() {
    if (!has(Feature::lightningStorm) || !stormOn_) return;
    storm_.phase = 3;
    runStorm();
}

void Engine::returnToPlay() {
    applyScenePalette(paletteIndex_, scenePalette_.first, scenePalette_.count);
    if (!boot_.commonPalette.empty()) resources_.applyPalette(boot_.commonPalette, 0, 32);
    if (secondaryFilmPalette_.film != nullptr) {
        const bool running = std::any_of(records_.begin(), records_.end(), [&](const std::unique_ptr<Record>& r) {
            return r.get() == secondaryFilmPalette_.film && r->active && !r->done;
        });
        if (running) resources_.applyPalette(secondaryFilmPalette_.name, secondaryFilmPalette_.first, secondaryFilmPalette_.count);
        else secondaryFilmPalette_ = SecondaryFilmPalette{};
    }
    setStormForScene();
}

void Engine::putFilmPaletteInForce(const Record* film, const std::string& name, uint16_t first, uint16_t count) {
    resources_.applyPalette(name, first, count);
    secondaryFilmPalette_ = SecondaryFilmPalette{film, name, first, count};
}

// ── the palette (game V01) ─────────────────────────────────────────

void Engine::applyScenePalette(uint16_t index, uint16_t first, uint16_t count) {
    if (index >= scenePalette_.names.size() || scenePalette_.names[index].empty()) return;
    const unsigned from = std::min<unsigned>(first, 256);
    if (!resources_.applyPalette(scenePalette_.names[index], from, std::min<unsigned>(count, 256 - from))) {
        log("palette " + scenePalette_.names[index] + " is not in the package");
    }
    backgroundFrameShown_ = -1;  // (the scene's picture drawn again through the palette now in force)
}

void Engine::setPaletteInForce(const Palette& palette) {
    resources_.setPalette(palette);
    backgroundFrameShown_ = -1;
}

void Engine::blankScreen() {
    // (The summary's color word at 442 (the logo screen fills with the same word).)
    const uint8_t index = boot_.screenColorIndex;
    const Palette& p = resources_.palette();
    blankRgb_ = rgb(p.rgb[index][0], p.rgb[index][1], p.rgb[index][2]);
    blankScreen_ = true;
}

}  // namespace krol::game
