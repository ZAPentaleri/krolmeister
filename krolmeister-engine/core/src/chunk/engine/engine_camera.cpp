// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <ctime>

#include "../../game/picture_files.h"
#include "../records/records.h"

namespace krol::game {

// ── game 14's camera ─────────────────────────────────────────────────────

void Engine::openCamera(int16_t item) {
    if (!boot_.camera.built) {
        KROL_FALLBACK("chunk.camera.not_built", std::to_string(item));
        return;
    }
    cameraOpen_ = true;
    cameraItem_ = item;
    cameraX_ = boot_.viewport.width() / 2;  // (aimed at the middle of the view until the pointer moves)
    cameraY_ = boot_.viewport.height() / 2;
}

// The viewfinder's box in the view: its picture's size, centered on the pointer and kept within the view.
Rect Engine::cameraBox() const {
    const Rect& view = boot_.viewport;
    const int32_t w = std::min(boot_.camera.view.width(), view.width()), h = std::min(boot_.camera.view.height(), view.height());
    const int32_t cx = std::clamp(cameraX_, w / 2, view.width() - w / 2), cy = std::clamp(cameraY_, h / 2, view.height() - h / 2);
    return {cx - w / 2, cy - h / 2, cx - w / 2 + w, cy - h / 2 + h};
}

void Engine::takeCameraPicture() {
    const BootData::Camera& k = boot_.camera;
    const Rect box = cameraBox();
    // What is in the box, as the view was last drawn (without the viewfinder over it).
    auto picture = std::make_shared<Surface>(box.width(), box.height());
    const bool kept = viewKept_.width == boot_.viewport.width() && viewKept_.height == boot_.viewport.height();
    if (kept) blit(*picture, 0, 0, viewKept_, box, picture->bounds());
    else blit(*picture, 0, 0, screen_, Rect{box.left + boot_.viewport.left, box.top + boot_.viewport.top, box.right + boot_.viewport.left, box.bottom + boot_.viewport.top}, picture->bounds());
    Phone::Picture taken;
    taken.image = picture;
    for (const BootData::Camera::Subject& s : k.subjects) {
        if (s.scene != current_.scene) continue;
        if (!(s.area.left >= box.left && s.area.top >= box.top && s.area.right <= box.right && s.area.bottom <= box.bottom)) continue;
        taken.subjects.push_back(s.taken);
        setFlag(s.taken, 1);
        if (s.label != kNoFlag) setFlag(s.label, s.value);
    }
    std::vector<Phone::Picture> roll = phone_.pictures();
    roll.push_back(std::move(taken));
    phone_.setPictures(std::move(roll));
    if (k.countValue != 255) setValue(k.countValue, double(phone_.pictures().size()));
    if (!k.shutter.empty()) {
        const std::string& name = k.shutter[k.shutter.size() == 1 ? 0 : krol::UniformInt<size_t>(0, k.shutter.size() - 1)(random_)];
        if (!name.empty() && name != "NO SOUND") playSound(name, k.shutterChannel, k.shutterLoops, k.shutterVolume);
    }
    log("camera: a picture taken (" + std::to_string(phone_.pictures().size()) + " on the roll)");
    cameraOpen_ = false;
    // Back to the album, as when the camera is looked at from the inventory.
    if (cameraItem_ >= 0) viewItem(cameraItem_);
}

// A picture taken out of the roll; a subject stays photographed only while some picture still holds it.
void Engine::deleteCameraPicture(size_t index) {
    std::vector<Phone::Picture> roll = phone_.pictures();
    if (index >= roll.size()) return;
    const std::vector<int16_t> subjects = roll[index].subjects;
    roll.erase(roll.begin() + std::ptrdiff_t(index));
    for (int16_t s : subjects) {
        bool held = false;
        for (const Phone::Picture& p : roll) held = held || std::find(p.subjects.begin(), p.subjects.end(), s) != p.subjects.end();
        if (!held) setFlag(s, 0);
    }
    phone_.setPictures(std::move(roll));
    if (boot_.camera.countValue != 255) setValue(boot_.camera.countValue, double(phone_.pictures().size()));
}

}  // namespace krol::game
