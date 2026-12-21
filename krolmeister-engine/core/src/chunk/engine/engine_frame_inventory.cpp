// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <cctype>

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── games 1 to 11's frame and inventory box ────────────────────────────

// ---- The early inventory box (games 1 to 9) ----
// Games 1 to 9 (one scheme in every engine of them): the frame has a box of four slots, two by
// two, each as large as the first item's icon, in the box's corners; a slider beside it picks the page of four shown.
// The items run newest first. Over a slot's item (its rect less 15 at each side and 10 above and below) with the hand
// empty the pointer lights and the item is lit; a click takes it into the hand (the BUOK sound). With an item in hand,
// a click anywhere in the box puts it back in front (the item's coming-in sound, then the BULS sound in games 1 and 2,
// the GLOB sound in games 3 to 9). While the box holds anything, a left click on the slider turns a page on, a right
// click a page back, and a press on it drags it. Curtains cover the box while it is empty: the first item in opens
// them, the last out closes them, a frame every step time, with the CURT sound. Nothing in the box answers while a
// conversation runs.

bool Engine::frameInventoryShown() const {
    return boot_.frameInventory.read && has(Feature::inventoryBox) && !modern() && !panels_.loaded();
}

std::array<Rect, 4> Engine::frameInventorySlots() const {
    const Rect& b = boot_.frameInventory.box;
    const Rect icon = boot_.items.empty() ? Rect{} : boot_.items.front().icon;
    const int32_t w = icon.right - icon.left, h = icon.bottom - icon.top;
    return {Rect{b.left, b.top, b.left + w, b.top + h}, Rect{b.right - w, b.top, b.right, b.top + h},
            Rect{b.left, b.bottom - h, b.left + w, b.bottom}, Rect{b.right - w, b.bottom - h, b.right, b.bottom}};
}

Rect Engine::frameInventorySlider() const {
    const BootData::FrameInventory& b = boot_.frameInventory;
    const int32_t w = b.sliderSource.right - b.sliderSource.left, h = b.sliderSource.bottom - b.sliderSource.top;
    // (As the games have it: the left is the middle less half the stored right - left, less 1.)
    const int32_t left = b.sliderMiddle - storedSpan(b.sliderSource.left, b.sliderSource.right) / 2 - 1;
    return {left, frameInventoryRun_.sliderTop, left + w, frameInventoryRun_.sliderTop + h};
}

void Engine::resetFrameInventory() {
    frameInventoryRun_ = FrameInventoryRun{};
    frameInventoryRun_.sliderTop = boot_.frameInventory.sliderLeast;
}

void Engine::frameInventoryCurtains(bool open) {
    frameInventoryRun_.shutter = open ? 0 : 1;
    frameInventoryRun_.frame = open ? 0 : curtainShutFrame();
    frameInventoryRun_.nextStepMs = uint64_t(totalTimeMs_) + uint64_t(std::max<int16_t>(boot_.frameInventory.stepMs, 0));
    const BootData::FrameInventory::Sound& s = boot_.frameInventory.curtain;
    if (!s.name.empty() && s.channel >= 0) playSound(s.name, s.channel, 1, s.volume);
}

// The box's look after any change: the page the slider stands at, and the curtains (opened for a box that holds
// something and is shut or closing, closed for an empty one that is opening or has just come to rest at frame 6).
// Without the curtains: the page alone, as each frame takes it again (the row may change by other ways than an item
// coming or going).
void Engine::refreshFrameInventory(bool curtains) {
    FrameInventoryRun& r = frameInventoryRun_;
    r.slots.fill(-1);
    const size_t count = itemOrder_.size();
    if (count == 0) {
        if (curtains && ((r.frame == curtainShutFrame() && r.shutter == 2) || r.shutter == 0)) frameInventoryCurtains(false);
        return;
    }
    if (curtains && ((r.frame == 0 && r.shutter == 2) || r.shutter == 1)) frameInventoryCurtains(true);
    const int pages = count == 1 ? 1 : int((count - 1) / 4 + 1);
    r.pageStep = float(1.0 / pages);
    const size_t page = size_t(std::max(0, int(r.position / r.pageStep)));
    for (size_t k = 0; k < 4 && page * 4 + k < count; ++k) r.slots[k] = itemOrder_[page * 4 + k];
}

void Engine::frameInventoryItemIn() {
    const BootData::FrameInventory::Sound& s = boot_.frameInventory.take;
    if (!s.name.empty() && s.channel >= 0) playSound(s.name, s.channel, 1, s.volume);
    refreshFrameInventory();
    if (itemOrder_.size() == 1) frameInventoryCurtains(true);
}

void Engine::frameInventoryItemOut() {
    refreshFrameInventory();
    if (itemOrder_.empty()) frameInventoryCurtains(false);
}

// (As the originals do on loading: the box's state is set afresh, then each item held is put in, lowest number first, so
// the row runs from the highest number down; the first one opens the curtains.)
void Engine::frameInventoryLoaded() {
    if (!boot_.frameInventory.read || !has(Feature::inventoryBox)) return;
    // (Game V01: the saved game holds the row itself and the load puts it back as it was; the
    // box keeps its curtains and slider as they stood (see restore), and the loaded scene's set-up looks the box over,
    // opening or shutting the curtains as the row asks, with no item's sound.)
    if (has(Feature::inventoryBoxKeyedPicture)) {
        refreshFrameInventory();
        return;
    }
    resetFrameInventory();
    itemOrder_.clear();
    for (size_t i = items_.size(); i-- > 0;) {
        if (items_[i]) itemOrder_.push_back(int16_t(i));
    }
    if (itemOrder_.empty()) return;
    const BootData::FrameInventory::Sound& s = boot_.frameInventory.take;  // (each item's coming in, on the one channel)
    if (!s.name.empty() && s.channel >= 0) playSound(s.name, s.channel, 1, s.volume);
    refreshFrameInventory();
    frameInventoryCurtains(true);
}

// A page on (2) or back (1): the slider's place moves by a page, held to 0 and 0.95, and the slider is put there.
void Engine::scrollFrameInventory(int direction) {
    const BootData::FrameInventory& b = boot_.frameInventory;
    FrameInventoryRun& r = frameInventoryRun_;
    refreshFrameInventory();
    if (direction == 1) r.position -= r.pageStep;
    if (direction == 2) r.position += r.pageStep;
    if (r.position < 0.0f) r.position = 0.0f;
    if (r.position > 0.95) r.position = 0.95f;
    const int32_t travel = int32_t(int16_t(b.sliderMost - b.sliderLeast + 3));
    r.sliderTop = std::clamp<int32_t>(b.sliderLeast + int32_t(float(travel) * r.position), b.sliderLeast, b.sliderMost);
    refreshFrameInventory();
}

void Engine::tickFrameInventory() {
    if (!boot_.frameInventory.read || !has(Feature::inventoryBox)) return;
    FrameInventoryRun& r = frameInventoryRun_;
    // (As the originals do each frame: a pointer moved from the place last taken has its new place
    // taken and the marks set, unless they were set the frame before; then they are cleared and the move waits a
    // frame. So while the pointer keeps moving, places are taken every other frame. A scene load clears the marks.)
    const bool moved = pointerX_ != r.takenX || pointerY_ != r.takenY;
    if (moved && !r.pointerTaken) {
        r.pointerTaken = true;
        r.takenX = pointerX_;
        r.takenY = pointerY_;
    } else {
        r.pointerTaken = false;
    }
    // (The play time is put back by a load after the box was set going: a step is never further off than one step.)
    r.nextStepMs = std::min<uint64_t>(r.nextStepMs, uint64_t(totalTimeMs_) + uint64_t(std::max<int16_t>(boot_.frameInventory.stepMs, 0)));
    if (r.shutter != 2 && uint64_t(totalTimeMs_) >= r.nextStepMs) {
        r.frame = int16_t(r.frame + (r.shutter == 0 ? 1 : -1));
        if ((r.shutter == 0 && r.frame > curtainShutFrame() - (has(Feature::inventoryBoxKeyedPicture) ? 1 : 0)) || (r.shutter == 1 && r.frame == 0)) {
            r.shutter = 2;
        } else {
            r.nextStepMs = uint64_t(totalTimeMs_) + uint64_t(std::max<int16_t>(boot_.frameInventory.stepMs, 0));
        }
    }
    refreshFrameInventory(false);
}

// The pointer over the box, each frame: over the slider (the box holding something) it lights, and a press there
// drags it; over a slot's item with the hand empty it lights and the item is marked; with an item in hand the whole
// box lights. Returns true if the pointer is over the box or the slider.
bool Engine::hoverFrameInventory(bool& over) {
    FrameInventoryRun& r = frameInventoryRun_;
    r.hovered = -1;
    if (!frameInventoryShown()) return false;
    const BootData::FrameInventory& b = boot_.frameInventory;
    const int32_t x = pointerX_, y = pointerY_;
    const bool active = !itemOrder_.empty();
    const Rect s = frameInventorySlider();
    if (active && y >= s.top && y <= s.bottom && x >= s.left - b.sliderReach && x <= s.right + b.sliderReach && talking_ == nullptr) {
        over = true;
        // (The drag: a press marks the place; a move while held starts the drag; then each move carries the slider by
        // as much, held to its range, its place following; the release ends it. None of it is done in a frame whose
        // pointer place was taken (see tickFrameInventory), so a moving drag goes every other frame.)
        if (r.pointerTaken) {
            // (the drag waits)
        } else if (r.drag == 0) {
            if (pointerDown_) {
                r.pressY = r.dragY = y;
                r.drag = 1;
            }
        } else if (r.drag == 1) {
            if (!pointerDown_) r.drag = 0;
            else if (y != r.pressY) r.drag = 2;
        } else if (!pointerDown_) {
            r.drag = 0;
        } else if (y != r.dragY) {
            const int32_t travel = int32_t(int16_t(b.sliderMost - b.sliderLeast + 3));
            r.sliderTop = std::clamp<int32_t>(r.sliderTop + int16_t(y - r.dragY), b.sliderLeast, b.sliderMost);
            r.position = float(r.sliderTop - b.sliderLeast) / float(travel);
            refreshFrameInventory();
            r.dragY = y;
        }
        return true;
    }
    const Rect& box = b.box;
    if (!(y >= box.top && y <= box.bottom && x >= box.left && x <= box.right) || talking_ != nullptr) return false;
    if (heldItem_ != -1) {
        over = true;
        return true;
    }
    if (!active) return false;
    const std::array<Rect, 4> slots = frameInventorySlots();
    for (size_t k = 0; k < 4; ++k) {
        const Rect& at = slots[k];
        if (r.slots[k] == -1 || x < at.left + 15 || x > at.right - 15 || y < at.top + 10 || y > at.bottom - 10) continue;
        r.hovered = r.slots[k];
        over = true;
        break;
    }
    return true;
}

// A click on the box (judged, as in the originals, by the pointer's state as last chosen, before this frame's drag).
bool Engine::handleFrameInventory(bool released, bool rightClicked) {
    if (!frameInventoryShown() || talking_ != nullptr || (!released && !rightClicked)) return false;
    const BootData::FrameInventory& b = boot_.frameInventory;
    const int32_t x = pointerX_, y = pointerY_;
    const Rect s = frameInventorySlider();
    const bool onSlider = !itemOrder_.empty() && y >= s.top && y <= s.bottom && x >= s.left - b.sliderReach && x <= s.right + b.sliderReach;
    if (onSlider) {
        if (frameInventoryRun_.drag != 2) scrollFrameInventory(released ? 2 : 1);
        return true;
    }
    if (!released) return false;
    const Rect& box = b.box;
    if (!(y >= box.top && y <= box.bottom && x >= box.left && x <= box.right)) return false;
    if (heldItem_ != -1) {
        setHeldItem(-1, true);  // back in front, heard as an item coming in
        const BootData::FrameInventory::Sound& back = b.putBack;
        if (!back.name.empty() && back.channel >= 0) playSound(back.name, back.channel, 1, back.volume);
        log("inventory: put item back");
        return true;
    }
    if (itemOrder_.empty()) return false;  // (an empty box takes no click)
    const int16_t item = frameInventoryRun_.hovered;
    if (item == -1 || !hasItem(item)) return true;
    setHeldItem(item);
    const BootData::FrameInventory::Sound& take = b.take;
    if (!take.name.empty() && take.channel >= 0) playSound(take.name, take.channel, 1, take.volume);
    log("inventory: took item " + std::to_string(item));
    return true;
}

// (Games 1 to 9: the inventory box on the frame. The slider is drawn from the OB0 picture
// at its place; each slot shows its item's icon, lit while the pointer marks it (games 2 to 9), or the empty slot's
// picture; then, while the curtains are not fully open, their frame: the left curtain at its place, the right one
// ending at its right and bottom. Games 2 to 9 leave the slots undrawn while the curtains rest shut. Every rectangle is
// copied as loadBoot keeps it, nothing added: games 1 to 9's copying takes in the right column and bottom row, which
// In::rect has already added; game V01's leaves them out, and its rectangles are kept as they stand.)
void Engine::renderFrameInventory() {
    if (!frameInventoryShown()) return;
    const BootData::FrameInventory& b = boot_.frameInventory;
    const FrameInventoryRun& r = frameInventoryRun_;
    // (Game V01: the objects' picture is copied keyed by the summary's see-through index; the
    // slots first, then the six pieces over them, the curtains at every frame (open ones too), the slider last.)
    const Surface* objects = has(Feature::inventoryBoxKeyedPicture) && objectsPicture_.width > 0 ? &objectsPicture_ : pointerPicture_.get();
    const auto drawSlider = [&] {
        if (!objects || b.sliderSource.empty()) return;
        const Rect at = frameInventorySlider();
        blit(screen_, at.left, at.top, *objects, b.sliderSource, screen_.bounds());
    };
    if (!has(Feature::inventoryBoxKeyedPicture)) drawSlider();
    if (itemIcons_ && !(has(Feature::inventoryBoxLitIcons) && r.shutter == 2 && r.frame == 0)) {
        const std::array<Rect, 4> slots = frameInventorySlots();
        for (size_t k = 0; k < 4; ++k) {
            const int16_t item = r.slots[k];
            Rect source = b.emptySource;
            if (item >= 0 && size_t(item) < boot_.items.size()) {
                const ItemInfo& info = boot_.items[size_t(item)];
                source = item == r.hovered && has(Feature::inventoryBoxLitIcons) && !info.litIcon.empty() ? info.litIcon : info.icon;
            }
            blit(screen_, slots[k].left, slots[k].top, *itemIcons_, source, screen_.bounds());
        }
    }
    for (size_t k = 0; objects && k < b.overlayCount; ++k) {
        const auto& [source, place] = b.overlays[k];
        blit(screen_, place.left, place.top, *objects, source, screen_.bounds());
    }
    if (objects && r.frame >= 0 && size_t(r.frame) < b.curtainFrames) {
        const auto& [left, right] = b.curtains[size_t(r.frame)];
        blit(screen_, b.leftX, b.leftY, *objects, left, screen_.bounds());
        // (Games 1 to 9: the right curtain's place is its right and bottom less the stored
        // rectangle's right - left and bottom - top, so its last column and row land on them.)
        blit(screen_, b.rightRight - storedSpan(right.left, right.right), b.rightBottom - storedSpan(right.top, right.bottom),
             *objects, right, screen_.bounds());
    }
    if (has(Feature::inventoryBoxKeyedPicture)) drawSlider();
}

// (Games 1 and 2: while a frame button's press lasts its pressed look is drawn over the frame
// at the button's place; in game 2, while the pointer is over a button not pressed, its lit look, and over the clock
// button while the clock is shut, the button's lit look. All from the objects' picture, the rectangles taking in their
// right column and bottom row.)
// (Games 3 to 9: game 2's pressed and lit looks of the menu and help buttons, from the objects'
// picture.)
void Engine::renderFrameButtonLooks() {
    if (has(Feature::frameButtonsExactRects) || !hasFrameButtons() || !pointerPicture_ || screen_now_ != Screen::Game) return;
    const auto draw = [&](const Rect& source, const Rect& place) {
        if (!source.empty() && !place.empty()) blit(screen_, place.left, place.top, *pointerPicture_, source, screen_.bounds());
    };
    if (framePressed_ == 0) draw(boot_.frameMenuDown, boot_.frameMenu);
    if (framePressed_ == 1) draw(boot_.frameHelpDown, boot_.frameHelp);
    if (has(Feature::frameButtonsUnlit)) return;
    const int over = frameButtonAt();
    if (over == 0 && framePressed_ != 0) draw(boot_.frameMenuLit, boot_.frameMenu);
    if (over == 1 && framePressed_ != 1) draw(boot_.frameHelpLit, boot_.frameHelp);
    // (Games 3 to 9: the clock's lit look the same, from game 5 on only while it is not switched off.)
    if ((has(Feature::frameClock774) || (frameClockSwitchable() && !clockOff_)) && !frameClock_.shown && overClockButton()) {
        draw(boot_.clockButtonLit, Rect{boot_.clockButton.left, boot_.clockButton.top, boot_.clockButton.right + 1, boot_.clockButton.bottom + 1});
    }
}

// (Games 10 to 15: the inventory pop-up's lit words, each frame. The slots are walked in
// order; the first holding an item with the pointer in it, from 11 in from its left to its right and 10 in from its top
// and bottom, the rectangle as written, is lit and the walk stops there; every slot passed before it is put out (every
// slot when none is hit), and the slots after it keep their words. All are out while the pop-up is down.)
void Engine::lightInventorySlots() {
    if (!inventoryOpen_ || !has(Feature::inventorySlotsLit)) {
        inventoryLit_.fill(false);
        return;
    }
    const size_t shown = inventoryShown().size();
    for (size_t n = 0; n < inventoryLit_.size(); ++n) {
        if (n < shown && n < boot_.inventorySlots.size()) {
            const Rect& s = boot_.inventorySlots[n];
            // (The slots' rectangles are kept with one added to their right and bottom; see In::rect.)
            const int32_t right = s.right - 1, bottom = s.bottom - 1;
            if (pointerX_ >= s.left + 11 && pointerX_ <= right && pointerY_ >= s.top + 10 && pointerY_ <= bottom - 10) {
                inventoryLit_[n] = true;
                return;
            }
        }
        inventoryLit_[n] = false;
    }
}

// ---- The inventory pop-up's own controls (games 10 and 11) ----
// (Games 10 and 11.) The pop-up has a close button, tabs and a slider of its own (see
// BootData::InventoryControls). Each opening chooses the first tab and puts the slider at its top. A click on
// the close button shows its pressed look and plays its click sound; once its press time is over and that sound has
// ended the pop-up closes, an item in hand staying there. A click on a tab plays its sound; once its press time is over
// and the sound has ended the tab is chosen and, if it was not already, the slider goes back to its top. Tabs have no
// pressed look: the chosen one shows its first look, the others their third, a hovered one its second when its
// hovered-look word is set. The chosen tab's label is drawn at the label's place. A tab of value 101 shows the items
// looked at (kind 3), 102 those of kinds 0 to 2, 103 to 105 none, any other all of them, in the inventory's order. The
// slider is the text pop-ups' (its thumb taken only within its hover area, game 11 letting go as the pointer leaves
// it); it pages the list sixteen items at a time: of n pages, the page is the slider's hundredths over 100 divided
// by 1/n, cut to a whole number (single-precision figures, as the original keeps them), so at the very bottom a list
// of 1, 2, 4 ... pages shows an empty page, as the original does; and at most 70 items are counted.

std::vector<int16_t> Engine::inventoryShown() const {
    std::vector<int16_t> out;
    const size_t slots = boot_.inventorySlots.size();
    if (!has(Feature::inventoryPopup) || !boot_.inventoryControls.read) {
        for (size_t n = 0; n < itemOrder_.size() && n < slots; ++n) out.push_back(itemOrder_[n]);
        return out;
    }
    std::vector<int16_t> list;
    if (inventoryTab_ < 103 || inventoryTab_ > 105) {
        for (int16_t item : itemOrder_) {
            const uint16_t kind = size_t(item) < boot_.items.size() ? boot_.items[size_t(item)].keep : 0;
            if (inventoryTab_ == 101 && kind != 3) continue;
            if (inventoryTab_ == 102 && kind > 2) continue;
            list.push_back(item);
        }
    }
    const size_t count = list.size();
    if (count == 0) return out;
    const int32_t pages = count == 1 ? 1 : int32_t((count - 1) / 16 + 1);
    int32_t value = 0;
    const BootData::TextBox& s = boot_.inventoryControls.slider;
    const int32_t travel = std::max(s.track.height() - s.thumbSource.height(), 0);
    if (s.slider && travel > 0) value = int32_t(std::lround(100.0 * std::clamp(inventoryThumbAt_, 0, travel) / travel));
    const float share = float(1.0 / pages);
    const float position = float(value) / 100.0f;
    const size_t page = size_t(std::max(int64_t(double(position) / double(share)), int64_t(0)));
    for (size_t n = 0; n < slots && n < 16; ++n) {
        const size_t at = page * 16 + n;
        if (at >= 70 || at >= count) break;
        out.push_back(list[at]);
    }
    return out;
}

// A click on the close button or a tab: true if it was taken (see above).
void Engine::pressPopupButton(const BootData::PopupButton& b, int32_t& ms) {
    if (ms >= 0) return;
    ms = int32_t(b.delayMs);
    if (!b.sound.empty()) playSound(b.sound, b.channel, 1, b.volume);
}

bool Engine::popupPressOver(const BootData::PopupButton& b, int32_t& ms, uint32_t deltaMs) {
    if (ms < 0) return false;
    ms = ms > int32_t(deltaMs) ? ms - int32_t(deltaMs) : 0;
    if (ms > 0 || (!b.sound.empty() && mixer_.playing(b.channel))) return false;
    ms = -1;
    return true;
}

bool Engine::clickInventoryControls() {
    const BootData::InventoryControls& c = boot_.inventoryControls;
    const auto press = [&](const BootData::PopupButton& b, int32_t& ms) { pressPopupButton(b, ms); };
    if (c.closeRead && c.close.area.contains(pointerX_, pointerY_)) {
        press(c.close, inventoryClosePressMs_);
        return true;
    }
    for (size_t i = 0; i < c.tabs.size() && i < inventoryTabPressMs_.size(); ++i) {
        if (!c.tabs[i].area.contains(pointerX_, pointerY_)) continue;
        press(c.tabs[i], inventoryTabPressMs_[i]);
        return true;
    }
    return false;
}

// A click in the open pop-up past its controls, over the item `over` (-1 none), as handleInterface describes it; the
// modern view's taps in its inventory come here too while the game's pop-up is up (takeItem).
void Engine::clickPopupItem(int16_t over) {
    if (over != -1) {
        const ItemInfo* info = size_t(over) < boot_.items.size() ? &boot_.items[size_t(over)] : nullptr;
        const bool disabled = itemDisabled(over);
        if (!disabled && info && info->keep == 3 && info->scene != 0 && info->scene != kNoScene) {
            takeItemNow(over);
            return;
        }
        if (disabled) {
            takeItemNow(over);  // (its remark)
            inventoryOpen_ = true;
        } else if (heldItem_ == -1) {
            takeItemNow(over);
            if (heldItem_ == over && !boot_.inventoryControls.takeCloses) inventoryOpen_ = true;
            return;
        }
    }
    if (heldItem_ != -1) {
        inventoryOpen_ = true;
        setHeldItem(-1, true);
        if (!putBackSound_.name.empty()) playSound(putBackSound_.name, putBackSound_.channel, 1, putBackSound_.volume);
    }
}

// The open inventory pop-up closed from the platform (the modern view's own way out of it), as the pop-up's own close
// control closes it: games 10 and 11's close button pressed (its press time and sound, then closed, the hand kept: see
// stepInventoryControls); the other engines' pop-ups, which have none, at once.
void Engine::closeInventoryPopup() {
    if (!inventoryOpen_) return;
    const BootData::InventoryControls& c = boot_.inventoryControls;
    if (has(Feature::inventoryPopup) && c.read && c.closeRead) {
        if (inventoryClosePressMs_ >= 0) return;
        inventoryClosePressMs_ = int32_t(c.close.delayMs);
        if (!c.close.sound.empty()) playSound(c.close.sound, c.close.channel, 1, c.close.volume);
        return;
    }
    inventoryOpen_ = false;
}

// Each frame: an opening's first choices, the presses' ends and the slider's thumb.
void Engine::stepInventoryControls(uint32_t deltaMs, bool pressedNow) {
    if (!has(Feature::inventoryPopup) || !boot_.inventoryControls.read) return;
    const BootData::InventoryControls& c = boot_.inventoryControls;
    if (inventoryOpen_ && !inventoryWasOpen_) {
        inventoryTab_ = c.tabs.empty() ? -1 : c.tabs.front().value;
        inventoryTabPressMs_.assign(c.tabs.size(), -1);
        inventoryClosePressMs_ = -1;
        inventoryThumbAt_ = 0;
        inventoryThumbPressY_ = -1;
    }
    inventoryWasOpen_ = inventoryOpen_;
    if (!inventoryOpen_) return;
    const auto over = [&](int32_t& ms, const BootData::PopupButton& b) { return popupPressOver(b, ms, deltaMs); };
    for (size_t i = 0; i < c.tabs.size() && i < inventoryTabPressMs_.size(); ++i) {
        if (!over(inventoryTabPressMs_[i], c.tabs[i]) || c.tabs[i].value == inventoryTab_) continue;
        inventoryTab_ = c.tabs[i].value;
        inventoryThumbAt_ = 0;
    }
    if (c.closeRead && over(inventoryClosePressMs_, c.close)) {
        inventoryOpen_ = false;
        inventoryWasOpen_ = false;
        log("inventory: closed by its button");
        return;
    }
    const BootData::TextBox& s = c.slider;
    if (!s.slider || s.barState == 4 || inventoryThumbHover_.empty()) return;
    if (pressedNow && inventoryThumbHover_.contains(pointerX_, pointerY_)) inventoryThumbPressY_ = pointerY_;
    if (!pointerDown_ || (!boot_.noLateNightSummary && !inventoryThumbHover_.contains(pointerX_, pointerY_))) inventoryThumbPressY_ = -1;
    if (inventoryThumbPressY_ >= 0) {
        const int32_t travel = std::max(s.track.height() - s.thumbSource.height(), 0);
        inventoryThumbAt_ = std::clamp(pointerY_ - s.track.top - s.thumbSource.height() / 2, 0, travel);
    }
}

// The close button's and the tabs' looks, the chosen tab's label and the slider's thumb, over the pop-up's picture.
void Engine::renderInventoryControls() {
    inventoryThumbHover_ = {};
    if (!inventoryPicture_) return;
    const BootData::InventoryControls& c = boot_.inventoryControls;
    const auto draw = [&](const BootData::PopupButton& b, size_t state) {
        const Rect& r = b.look[state];
        if (!r.empty()) blit(screen_, b.area.left, b.area.top, *inventoryPicture_, r, screen_.bounds());
    };
    if (c.closeRead) {
        const bool overClose = c.close.area.contains(pointerX_, pointerY_);
        draw(c.close, inventoryClosePressMs_ >= 0 ? 2 : c.close.hoverLook && overClose ? 1 : 0);
    }
    const BootData::TextBox& s = c.slider;
    if (s.slider && s.barState != 4) {
        const int32_t height = s.thumbSource.height();
        const int32_t travel = std::max(s.track.height() - height, 0);
        const int32_t at = s.track.top + std::clamp(inventoryThumbAt_, 0, travel);
        const Rect place{s.track.left, at, s.track.left + s.thumbSource.width(), at + height};
        inventoryThumbHover_ = {place.left + 5, place.top + 5, place.right + 6, place.bottom + 11};
        size_t state = 0;
        if (s.hoverWord && inventoryThumbHover_.contains(pointerX_, pointerY_)) state = 1;
        if (inventoryThumbPressY_ >= 0 && s.pressWord) state = 2;
        const Rect& thumb = s.thumbStates[state].empty() ? s.thumbSource : s.thumbStates[state];
        if (!thumb.empty()) blit(screen_, s.track.left, at, *inventoryPicture_, thumb, screen_.bounds());
    }
    for (size_t i = 0; i < c.tabs.size(); ++i) {
        const BootData::PopupButton& b = c.tabs[i];
        const bool chosen = b.value == inventoryTab_;
        draw(b, b.hoverLook && b.area.contains(pointerX_, pointerY_) ? 1 : chosen ? 0 : 2);
        if (chosen && i < c.labels.size() && !c.labels[i].empty()) {
            blit(screen_, c.labelPlace.left, c.labelPlace.top, *inventoryPicture_, c.labels[i], screen_.bounds());
        }
    }
}

}  // namespace krol::game
