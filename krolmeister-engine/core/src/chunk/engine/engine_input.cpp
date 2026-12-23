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

// ── input ───────────────────────────────────────────────────────────────

void Engine::pointer(int32_t x, int32_t y, uint32_t buttons) {
    // A pointer left where a tap or click ended is not hovering; one steered about is.
    if (buttons != 0) hovering_ = false;
    else if (x != pointerX_ || y != pointerY_) hovering_ = true;
    if (panels_.loaded()) {
        // (Given at the panels' size: the game's own picture is smaller by its ratio.)
        panelX_ = x;
        panelY_ = y;
        x = x < 0 ? x : x * screen_.width / kPanelWidth;
        y = y < 0 ? y : y * screen_.height / kPanelHeight;
    }
    pointerDeviceX_ = x;
    pointerDeviceY_ = y;
    if (pointerStepOffUnrendered()) {
        devicePointerKept_ = true;
    } else {
        pointerX_ = x;
        pointerY_ = y;
    }
    pointerDown_ = (buttons & kLeftButton) != 0;
    rightDown_ = (buttons & kRightButton) != 0;
}

bool Engine::pointerStepOffUnrendered() const {
    return rendersByRecordWordsKeepScreen() && !mainRendering_ && screen_now_ == Screen::Game && !modern();
}

// ── the device's pointer during a conversation (games 12 to 15) ───────
// (Each frame the game reads the
// device's pointer, holds it and sets it back. While the conversation pop-up is up (the game's UI state 2): when the
// pop-up's slider thumb is held, first inside the slider's track (its last column and row included); then inside the
// pop-up's place (the description's place, moved by the viewport's corner when it lies in the scene): in game 12 its
// right and bottom less the width and height of the pointer's shape now shown (lit or not, an item's too), in 13 to 15
// the place itself. With the pop-up down while the conversation still has the floor (its mark set at its start and
// cleared at its end), the pointer is kept below the viewport's bottom row (the pointer table's last bytes); game 12
// keeps it also within the screen less the shape's width and height there, as it does at any time.
// Moves: game 12, as a conversation begins, centers the pointer in the pop-up's place, less half the first shape's
// size; when that point lies above the viewport's bottom row it moves it on to the place the pointer table's last bytes
// give; and as the pop-up finishes opening it moves it to the centered point again. Games 13 to 15 do not center the
// conversation pop-up: as it finishes opening the pointer goes to the point it keeps for that, never set for this
// pop-up (the screen's corner), and the hold then brings it to the place's top-left. Nothing is moved as it closes.
// Game 12 also, with no pop-up up, keeps the pointer within the screen less the shown shape's width and height at all
// times in play, outside conversations too, and holds it within its other pop-ups (barPopupPlace, as games 13 to 15
// do). The platform does the holding and the moving: see pointerHold.)
// (In the modern presentation the pop-up is not drawn and the platform shows the replies itself: the hold is reported
// while a conversation has the floor, its area the pop-up's place, so that the scene, outside it, takes no press, and
// the modern bar's buttons, the menu among them, are off meanwhile (presentationFacts, pressBarButton,
// gameMenuOpenable; DD-042, DD-034).)
bool Engine::popupPointerHold(Rect& area) const {
    if (!has(Feature::popupPointerHold) || screen_now_ != Screen::Game || inventoryOpen_) return false;
    const BootData::TextBox& box = boot_.conversationBox;
    if (modern()) {
        const bool talk = has(Feature::talkByConversationRecord) ? conversationRecordRunning() : talking_ != nullptr || !choices_.empty();
        if (!talk || box.image.empty()) return false;
        area = Rect{box.place.left, box.place.top, box.place.left + box.source.width(), box.place.top + box.source.height()};
        return true;
    }
    if (!textBoxUp_ || tallCaptionUp_ || !textWheelPage_) return false;
    // (Edges in, as the originals keep them: the description's last column and row.)
    const Rect& p = box.place;
    int32_t w = 0, h = 0;
    if (has(Feature::pointerHeldByShownSize)) shownPointerSize(w, h);
    area = Rect{p.left, p.top, std::max(p.left, p.right - 1 - w), std::max(p.top, p.bottom - 1 - h)};
    // (The slider's thumb held: first within its track, then within the place as above.)
    if (tallThumbPressY_ >= 0 && pointerDown_ && !textBoxTrack_.empty()) {
        const Rect& t = textBoxTrack_;
        const Rect both{std::max(area.left, t.left), std::max(area.top, t.top), std::min(area.right, t.right - 1),
                        std::min(area.bottom, t.bottom - 1)};
        if (both.left <= both.right && both.top <= both.bottom) area = both;
    }
    return true;
}

// (Games 12 to 15: the bar's three other pop-ups, opened by its buttons or a scene's
// action, are the games' UI states 3 (inventory), 4 (notebook) and 5 (phone), each opened in its first place and
// held each frame by the same pop-up hold as the conversation's: while its slider's thumb is held first within the
// slider's track (only the notebook's slider is drawn here), then within that place, edges in, in game 12 less the
// shown shape's size, in 13 to 15 the place itself; each centers the pointer as it opens (see takePointerMove). The
// games' menus and screens off play are another mode, where the games' pointer update does not run: nothing is held
// there.)
bool Engine::barPopupPlace(Rect& place, Rect& track) const {
    if (!has(Feature::popupPointerHold) || modern()) return false;
    track = Rect{};
    if (screen_now_ == Screen::Game && inventoryOpen_) {
        place = boot_.inventoryArea;
    } else if (screen_now_ == Screen::Notebook) {
        place = boot_.notebook.place;
        if (sliderHeld_ == 0 && pointerDown_) track = boot_.notebook.slider.track;
    } else if (screen_now_ == Screen::Phone) {
        place = phone_.place();
    } else {
        return false;
    }
    return !place.empty();
}

// (Games 13 to 15: each time the pointer's shape is set, which the scene's pointer choice does
// every frame in play, the hold runs with its shape check on: after the hold above, the pointer is shifted so that its
// shape (the point less the shape's hot spot, the shape's width and height, edges in) lies between the viewport's left
// and right columns and from the viewport's top row to the screen's last row. The frame's own reading of the device
// leaves it off. Game 12 has no such check: its shape setters do not run the hold. The games' menus are another mode.)
bool Engine::pointerHold(Rect& area) const {
    bool held = pointerHoldArea(area);
    // (Games 1 to 12: each frame in play the system's pointer, the shape's corner, is kept within the screen less the
    // shown shape's size, so that the whole shape stays on the screen; game 12's holds above are of that corner too.
    // Each is given here as the points the hot spot may take.)
    if (pointerAtShapeCorner() && !modern() && !boot_.pointerShapes.empty()) {
        int32_t w = 0, h = 0, hotX = 0, hotY = 0;
        shownPointerShape(w, h, hotX, hotY);
        if (!held && screen_now_ == Screen::Game) {
            area = Rect{0, 0, std::max(0, screen_.width - w), std::max(0, screen_.height - h)};
            held = true;
            // (Games 3 to 11: while a conversation runs, the corner is kept below the pointer table's rows of the
            // view as well.)
            if (talking_ != nullptr && !pointerTableInSets() && boot_.talkPointerRead) {
                area.top = std::max(area.top, boot_.talkPointerBottom + 1);
                area.bottom = std::max(area.bottom, area.top);
            }
        }
        if (held) area = area.moved(hotX, hotY);
        return held;
    }
    if (!has(Feature::pointerHoldByShape) || modern()) return held;
    if (screen_now_ != Screen::Game && screen_now_ != Screen::Notebook && screen_now_ != Screen::Phone) return held;
    int32_t w = 0, h = 0, hotX = 0, hotY = 0;
    shownPointerShape(w, h, hotX, hotY);
    const Rect& v = boot_.viewport;
    const Rect keep{v.left + hotX, v.top + hotY, std::max(v.left + hotX, v.right - w + hotX), std::max(v.top + hotY, screen_.height - h + hotY)};
    if (!held) {
        area = keep;
        return true;
    }
    const Rect both{std::max(area.left, keep.left), std::max(area.top, keep.top), std::min(area.right, keep.right),
                    std::min(area.bottom, keep.bottom)};
    if (both.left <= both.right && both.top <= both.bottom) area = both;
    return true;
}

// (Game V01: each frame its pointer's step keeps the shape shown on the screen by its right
// and bottom (the shape's corner at most the screen's size less the shape's), and while a conversation runs keeps the
// corner below the pointer table's rows of the view; its menu screen's step keeps the same right and bottom.)
bool Engine::screenPointerHold(Rect& area) const {
    if (!has(Feature::pointerHeldOffViewRows) || modern() || boot_.pointerShapes.empty()) return false;
    int32_t w = 0, h = 0, hotX = 0, hotY = 0;
    shownPointerShape(w, h, hotX, hotY);
    const int32_t top = (talking_ != nullptr && screen_now_ == Screen::Game ? boot_.pointerViewRows.bottom + 1 : 0) + hotY;
    area = Rect{hotX, top, std::max(hotX, screen_.width - w + hotX), std::max(top, screen_.height - h + hotY)};
    return true;
}

// (Game V01: a conversation's start moves the pointer, when its shape's corner is above the
// pointer table's foot row of the view, to the table's place for it (the shape's corner there). The corner there is
// below the view's rows, so the shape shown there is the off-view kind's plain look, whose hot spot gives the point.)
void Engine::setTalking(const Record* record) {
    if (has(Feature::pointerHeldOffViewRows) && record != nullptr && talking_ == nullptr && boot_.talkPointerRead && !modern()) {
        int32_t w = 0, h = 0, hotX = 0, hotY = 0;
        shownPointerShape(w, h, hotX, hotY);
        if (pointerY_ - hotY < boot_.talkPointerBottom) {
            const size_t plain = size_t(pointerArrow()) * boot_.pointerLooks;
            if (plain < boot_.pointerShapes.size()) {
                hotX = boot_.pointerShapes[plain].hotX;
                hotY = boot_.pointerShapes[plain].hotY;
            }
            askPointerJump(boot_.talkPointerX + hotX, boot_.talkPointerY + hotY);
        }
    }
    talking_ = record;
}

// (Game V01: in play, with no conversation running, a click on the frame's menu button (the
// summary's rectangle at 406) or its help button (at 422) plays channel 24's sound and, once the summary's press time
// is over and that sound has ended, opens the menu or the help page; the game goes on meanwhile, and a second click on
// the same button waits for the first. The pointer is lit over either. The click takes the pointer's hover target, so
// it counts the buttons' edges in exactly as the lit pointer does: both test the rectangles as given, right and bottom
// edges in (see In::rect).)
// (Games 1 and 2: the same press, with the buttons at the summary's rectangles at 420 and
// 436 (game 2: 430 and 446), each hovered and clicked a little beyond its drawn edges (see frameButtonAt), and its
// pressed look drawn while the press lasts (see renderFrameButtonLooks).)
// (Games 3 to 9: game 2's buttons, hover and looks (see loadBoot), the press playing channel
// 23's sound again (as the developer key's does) and waiting for the summary's press time and that channel's end; then
// the menu (the main menu's state) or the help page. The original has no key for either in play
// outside developer mode.)
bool Engine::framePress(uint32_t deltaMs, bool released) {
    if (!hasFrameButtons() || screen_now_ != Screen::Game) return false;
    if (framePressed_ >= 0) {
        framePressMs_ = framePressMs_ > deltaMs ? framePressMs_ - deltaMs : 0;
        if (framePressMs_ > 0 || mixer_.playing(framePressChannel())) return false;
        const int which = framePressed_;
        framePressed_ = -1;
        gameUnderWay_ = true;
        openScreen(which == 0 ? Screen::Menu : Screen::Help);
        return true;
    }
    if (!released || talking_ != nullptr) return false;
    const int which = frameButtonAt();
    if (which < 0) return false;
    startFramePress(which);
    return true;
}

// The frame button's press begun (0 menu, 1 help): its time, its sound (game V01 and games 1 and 2 channel 24's,
// games 3 to 9 channel 23's begun again).
void Engine::startFramePress(int which) {
    framePressed_ = which;
    if (has(Feature::framePressOwnChannel)) {
        framePressMs_ = boot_.framePressMs;
        replayChannel(23);
    } else {
        framePressMs_ = boot_.pressMs;
        playSlotSound(24);
    }
}

int Engine::framePressChannel() const {
    return has(Feature::framePressOwnChannel) ? 23 : kPressChannel;
}

// (Game V01: the rectangles as given, edges in. Games 1 to 9's hover: the menu button from
// 10 left of its left edge to 10 right of its right, the help button from 5 left to 10 right, both from 7 above their
// top to 20 below their bottom, edges in; neither while a conversation runs nor while a secondary film (53) runs
// (see setSecondaryFilmUp), so then neither is lit, shows its lit look or takes a click.)
int Engine::frameButtonAt() const {
    if (talking_ != nullptr) return -1;
    if (has(Feature::frameButtonsExactRects)) {
        return boot_.frameMenu.contains(pointerX_, pointerY_) ? 0 : boot_.frameHelp.contains(pointerX_, pointerY_) ? 1 : -1;
    }
    if (!hasFrameButtons() || secondaryFilmUp_) return -1;
    const auto within = [&](const Rect& r, int32_t leftOut) {
        return !r.empty() && Rect{r.left - leftOut, r.top - 7, r.right + 10, r.bottom + 20}.contains(pointerX_, pointerY_);
    };
    return within(boot_.frameMenu, 10) ? 0 : within(boot_.frameHelp, 5) ? 1 : -1;
}

bool Engine::pointerHoldArea(Rect& area) const {
    if (screenPointerHold(area)) return true;
    if (popupPointerHold(area)) return true;
    Rect place, track;
    if (barPopupPlace(place, track)) {
        int32_t w = 0, h = 0;
        if (has(Feature::pointerHeldByShownSize)) shownPointerSize(w, h);
        area = Rect{place.left, place.top, std::max(place.left, place.right - 1 - w), std::max(place.top, place.bottom - 1 - h)};
        if (!track.empty()) {
            const Rect both{std::max(area.left, track.left), std::max(area.top, track.top), std::min(area.right, track.right - 1),
                            std::min(area.bottom, track.bottom - 1)};
            if (both.left <= both.right && both.top <= both.bottom) area = both;
        }
        return true;
    }
    if (!has(Feature::popupPointerHold) || modern() || screen_now_ != Screen::Game || inventoryOpen_) return false;
    if (textBoxUp_ && !tallCaptionUp_) return false;
    const bool talk = boot_.talkPointerRead &&
                      (has(Feature::talkByConversationRecord) ? conversationRecordRunning()
                                            : talking_ != nullptr || std::any_of(records_.begin(), records_.end(), [](const std::unique_ptr<Record>& r) {
                                                  return r->isConversation() && !r->done;
                                              }));
    int32_t w = 1, h = 1;
    if (has(Feature::pointerHeldByShownSize)) shownPointerSize(w, h);
    if (talk) {
        const int32_t top = boot_.talkPointerBottom + 1;
        area = Rect{0, top, std::max(0, screen_.width - w), std::max(top, screen_.height - h)};
        return true;
    }
    // (Game 12, with no pop-up up, holds the pointer within the screen less the shown shape's size at all times.)
    if (!has(Feature::pointerHeldByShownSize)) return false;
    area = Rect{0, 0, std::max(0, screen_.width - w), std::max(0, screen_.height - h)};
    return true;
}

// The width and height of the pointer's shape shown now (its kind's or its item's, lit or not), every pixel counted.
void Engine::shownPointerSize(int32_t& w, int32_t& h) const {
    int32_t hotX = 0, hotY = 0;
    shownPointerShape(w, h, hotX, hotY);
}

// The same, and the shape's hot spot.
void Engine::shownPointerShape(int32_t& w, int32_t& h, int32_t& hotX, int32_t& hotY) const {
    w = h = hotX = hotY = 0;
    if (boot_.pointerShapes.empty() || boot_.pointerKinds == 0) return;
    const size_t slot = pointerSlot();
    if (slot >= boot_.pointerShapes.size()) return;
    w = boot_.pointerShapes[slot].source.width();
    h = boot_.pointerShapes[slot].source.height();
    hotX = boot_.pointerShapes[slot].hotX;
    hotY = boot_.pointerShapes[slot].hotY;
}

bool Engine::takePointerMove(int32_t& x, int32_t& y) {
    Rect area;
    const bool held = popupPointerHold(area);
    const bool began = held && !pointerHeldWas_;
    pointerHeldWas_ = held;
    Rect barPlace, barTrack;
    const bool barHeld = barPopupPlace(barPlace, barTrack);
    const bool barBegan = barHeld && !barPopupWas_;
    barPopupWas_ = barHeld;
    if (pointerJumpX_ >= 0 && pointerJumpY_ >= 0) {
        x = pointerX_ = pointerJumpX_;
        y = pointerY_ = pointerJumpY_;
        pointerJumpX_ = pointerJumpY_ = -1;
        return true;
    }
    if (modern()) {  // (no pop-up is drawn there: nothing to move the pointer to)
        travelFromX_ = travelFromY_ = -1;
        return false;
    }
    bool moved = false;
    if (!held) {
        pointerPendingX_ = pointerPendingY_ = -1;
        if (barBegan) {
            // (A bar pop-up opening centers the pointer in its place less half a shape's size: game 12 the first
            // shape's, as its conversation's centering, games 13 to 15 the shape shown now; no
            // move on to another place.)
            int32_t w0 = 0, h0 = 0;
            if (!has(Feature::pointerHeldByShownSize)) {
                shownPointerSize(w0, h0);
            } else if (!boot_.pointerShapes.empty()) {
                w0 = boot_.pointerShapes[0].source.width();
                h0 = boot_.pointerShapes[0].source.height();
            }
            x = barPlace.left + (barPlace.right - barPlace.left) / 2 - w0 / 2;
            y = barPlace.top + (barPlace.bottom - barPlace.top) / 2 - h0 / 2;
            moved = true;
        }
    } else if (began && has(Feature::pointerTravelLimit)) {
        const Rect& p = boot_.conversationBox.place;
        const int32_t w0 = boot_.pointerShapes.empty() ? 0 : boot_.pointerShapes[0].source.width();
        const int32_t h0 = boot_.pointerShapes.empty() ? 0 : boot_.pointerShapes[0].source.height();
        x = p.left + (p.right - p.left) / 2 - w0 / 2;
        y = p.top + (p.bottom - p.top) / 2 - h0 / 2;
        if (boot_.talkPointerRead && y < boot_.talkPointerBottom) {
            pointerPendingX_ = x;
            pointerPendingY_ = y;
            x = boot_.talkPointerX;
            y = boot_.talkPointerY;
        }
        moved = true;
    } else if (began) {
        x = area.left;
        y = area.top;
        moved = true;
    } else if (has(Feature::pointerTravelLimit) && pointerPendingX_ >= 0) {
        x = pointerPendingX_;
        y = pointerPendingY_;
        pointerPendingX_ = pointerPendingY_ = -1;
        moved = true;
    }
    // (Games 1 to 12: the places above are the shape's corner; the hot spot lies the shown shape's hot spot within.)
    if (moved && pointerAtShapeCorner()) {
        int32_t w = 0, h = 0, hotX = 0, hotY = 0;
        shownPointerShape(w, h, hotX, hotY);
        x += hotX;
        y += hotY;
    }
    // (Game 12: each frame in play, pop-ups included, a pointer that went farther across or down
    // than the settings file's two numbers since the frame before is set that far from where it stood, in the direction
    // it went, held again, and the system's pointer is put there.)
    // (Game 1's map: the same, with the same settings file's two numbers, each frame the map is
    // up; and the pointer's shape is kept within the map chunk's bounds by their right and bottom edges, before the
    // system's pointer is put there.)
    // (Game 1 in play: game 12's rule each frame, with the same two numbers, unless a secondary film has left the
    // pointer's step out (see pointerTravelLimitOff); then the step does not run, and the place it last kept stays for
    // the frame it runs again. The same while an arrow key's word is set (see takeArrowKey).)
    // (Game 2: while an arrow key's word is set its pointer's step does not run, and the
    // system's pointer is put back each frame where that step last left it. Games 1 and 2: the
    // same while the edges have asked a way and a mouse button is held, so the view goes on turning; game 1 draws its
    // pointer where its step last left it, which here is the same hold.)
    // (Games 3 to 9: game 2's hold, the keys' word or the edges' way with a button held.)
    const bool keptAtStep = has(Feature::pointerKeptAtStep);
    const bool edgeHeld = keptAtStep && arrowKeys_.edgeWay != 0 && (pointerDown_ || rightDown_);
    const bool holdPointer = ((pointerHeldByArrowKeys() && arrowKeys_.on) || edgeHeld) && screen_now_ == Screen::Game;
    if (holdPointer && arrowKeys_.holdX >= 0) {
        if (pointerX_ != arrowKeys_.holdX || pointerY_ != arrowKeys_.holdY) {
            x = pointerX_ = arrowKeys_.holdX;
            y = pointerY_ = arrowKeys_.holdY;
            return true;
        }
        if (moved) {
            pointerX_ = x;
            pointerY_ = y;
        }
        return moved;
    }
    const bool onMap = has(Feature::overheadMap) && mapOpen_ && boot_.mapChunk.size() >= 494;
    // (Game V01: its pointer step in play keeps the device's place, with no travel limit and
    // no settings for one; game 1's rule is its own.)
    const bool keepsDevicePlace = has(Feature::pointerStepKeepsPlace) && !onMap && screen_now_ == Screen::Game;
    const bool stepLeftOut = keepsDevicePlace && (pointerTravelLimitOff_ || arrowKeys_.on);
    const bool travelLimited = onMap || (keepsDevicePlace && !stepLeftOut) ||
                        (has(Feature::pointerTravelLimit) && (screen_now_ == Screen::Game || screen_now_ == Screen::Notebook || screen_now_ == Screen::Phone));
    if (stepLeftOut) {
        if (moved) {
            pointerX_ = x;
            pointerY_ = y;
        }
        return moved;
    }
    if (travelLimited && !moved && (travelFromX_ >= 0 || onMap)) {
        int32_t nx = pointerX_, ny = pointerY_;
        // (Game V01's map: no travel limit, only the bounds, at 894 and 898 of its MAP chunk.)
        if (travelFromX_ >= 0 && !(has(Feature::bootSummaryWithPalette) && onMap)) {
            if (std::abs(nx - travelFromX_) > pointerTravelX_) nx = travelFromX_ + (nx > travelFromX_ ? pointerTravelX_ : -pointerTravelX_);
            if (std::abs(ny - travelFromY_) > pointerTravelY_) ny = travelFromY_ + (ny > travelFromY_ ? pointerTravelY_ : -pointerTravelY_);
        }
        if (onMap) {
            const size_t slot = size_t(pointerArrow()) * 2 + (pointerOver_ ? 1 : 0);
            if (slot < boot_.pointerShapes.size()) {
                const BootData::PointerShape& s = boot_.pointerShapes[slot];
                const Rect bounds = mapRect(has(Feature::bootSummaryWithPalette) ? 886 : 426);
                nx = std::min(nx, bounds.right - s.source.width() + 1 + s.hotX);
                ny = std::min(ny, bounds.bottom - s.source.height() + 1 + s.hotY);
            }
        }
        if (nx != pointerX_ || ny != pointerY_) {
            Rect hold;
            if (pointerHold(hold)) {
                nx = std::clamp(nx, hold.left, std::max(hold.left, hold.right));
                ny = std::clamp(ny, hold.top, std::max(hold.top, hold.bottom));
            }
            x = nx;
            y = ny;
            moved = true;
        }
    }
    if (moved) {
        pointerX_ = x;
        pointerY_ = y;
    }
    travelFromX_ = travelLimited ? pointerX_ : -1;
    travelFromY_ = travelLimited ? pointerY_ : -1;
    return moved;
}

bool Engine::gameUses(const std::string& control) const {
    const Json& value = package_->manifest()["controls"][control];
    return value.type == Json::Type::Bool && value.boolean;
}

void Engine::keyDown(Key key) {
    if (arrowsWanted_ && arrows_.size() < 64) arrows_.push_back(key);
}

bool Engine::takeArrow(Key& key) {
    if (arrows_.empty()) return false;
    key = arrows_.front();
    arrows_.pop_front();
    return true;
}

void Engine::key(uint8_t character) {
    // (Game 17: a typed character is offered to the scene's records first, and only one no
    // record's key handler takes goes on to the cheat keys. A record asking for codes names those its handler can take;
    // the others reach the cheat keys as in the original.)
    if (keyCodesWanted_.test(character)) {
        if (keys_.size() < 64) keys_.push_back(character);
        return;
    }
    if (cheatModeKey(character)) return;
    // (Games 17 and 18: with cheat mode on, C in either case opens the makers' cheat menu
    // while a scene is being played. A place that takes typed text has the keys first, as the epitaph sheet keeps
    // them in the original.)
    if (hasCheatMenu() && cheatMode_ && !cheatOpen_ && (character == 'C' || character == 'c') && !keyboardWanted_ &&
        !plainKeysWanted_ && screen_now_ == Screen::Game && panels_.loaded()) {
        openCheat();
        return;
    }
    if ((keyboardWanted_ || plainKeysWanted_) && keys_.size() < 64) keys_.push_back(character);
}

void Engine::wheel(int32_t lines) {
    if (has(Feature::panelListKeys) && panels_.loaded()) panels_.wheel(lines);
}

// (Games 12 to 15: each wheel message adds its notches, the turn over 120 toward zero and
// toward the player more, and the next frame hands them to the pop-up shown. While it is up and has a slider, its
// position moves by notches x step x 100 / the thumb's travel, held to 0..100, that is the thumb by notches x step
// of its travel; the page follows the thumb as for a drag. Game 11 has no wheel. A pop-up with
// a step of 0 does not move.)
void Engine::wheelTurned(int32_t units) {
    // (Games 16 to 18, in their interface libraries: each wheel message's turn over 120, cut toward zero, is
    // offered to the panels, a scrolling panel under the pointer taking it; see Panels::wheelTurned.)
    if (has(Feature::panelWheel)) {
        if (panels_.loaded()) panels_.wheelTurned(units / 120);
        return;
    }
    if (!has(Feature::textBoxWheel) || !textBoxUp_ || inventoryOpen_ || textWheelStep_ <= 0) return;
    const int32_t notches = -units / 120;
    const int32_t travel = textWheelTravel_;
    if (notches == 0 || travel <= 0) return;
    if (textWheelPage_) {
        tallThumbAt_ = std::clamp(tallThumbAt_ + notches * textWheelStep_, 0, travel);
        return;
    }
    if (textScrollMost_ <= 0) return;
    const int32_t at = int32_t(int64_t(textScroll_) * travel / textScrollMost_);
    const int32_t to = std::clamp(at + notches * textWheelStep_, 0, travel);
    textScroll_ = int32_t(int64_t(to) * textScrollMost_ / travel);
}

void Engine::windowsKey(int code, bool down) {
    // (A key going down again while held is the system's repeat; see takeArrowKey.)
    const bool repeat = down && code >= 0 && code < 256 && keysHeld_[size_t(code)];
    if (code >= 0 && code < 256) keysHeld_[size_t(code)] = down;
    if (code == 16) shiftHeld_ = down;
    if (code == 17) controlHeld_ = down;
    if (code >= 37 && code <= 40) arrowHeld_[size_t(code - 37)] = down;  // left, up, right, down
    // (Game V01: the launcher's dialog, while shown, has the system's dialog keys; see dialogKey.)
    if (launcherOpen_) {
        if (!launcherClip_) {
            const uint16_t command = dialogKey(launcherPage_, launcherFocus_, code, down, shiftHeld_);
            if (command != 0) launcherCommand_ = command;
        }
        return;
    }
    if (down && slotTypingKey(code)) return;  // (games 1 and 2: a slot's name being typed)
    // (Games 1 to 15 and 18, game V01: an arrow key in play; games 1 and 2, 18 and V01 take it no further.)
    if (takeArrowKey(code, down, repeat)) return;
    // (Game 18: a list of the interface with the keys takes its keys first.)
    if (down && has(Feature::panelListKeys) && panels_.loaded() && panels_.listKey(code)) return;
    // (A scene being played: the key offered to the running records, as games 3's and 6's key handler hands the
    // raycast maze its keys; see RaycastPuzzle::windowsKey.)
    if (screen_now_ == Screen::Game && !loading_) {
        for (const std::unique_ptr<Record>& r : records_) {
            if (r->active && !r->done) r->windowsKey(*this, code, down);
        }
    }
    // (Games 1 to 16: the makers' developer keys; see developerKey.)
    if (down && hasDeveloperMode()) developerKey(code);
    if (!down || !hasCheatMenu()) return;
    // (Games 17 and 18: Tab going down with Ctrl and Shift held turns cheat mode on, or off
    // again; Escape shuts the cheat menu while it is up.)
    if (code == 9 && shiftHeld_ && controlHeld_) {
        cheatMode_ = !cheatMode_;
        log(std::string("cheat mode ") + (cheatMode_ ? "on" : "off"));
    } else if (code == 116 && cheatMode_ && has(Feature::cheatModeKeys) && lookTaken_ != 0xFF) {
        // (Game 17: F5 in cheat mode switches to the one played again with no same-look test:
        // its look left and taken on again, its scenes begun, and its flags written as the next scene begins.)
        switchLookScenes(player_, player_);
        log("cheat mode: F5, the character played taken on again");
    } else if (code >= 117 && code <= 119 && cheatMode_ && has(Feature::cheatModeKeys)) {
        // (Game 17: F6, F7 and F8 in cheat mode take the window modes 1, 0 and 2 (the INI's
        // WindowMode: windowed; standard full screen, at the INI's ForceWidth and ForceHeight; wide full screen, at the
        // screen's own size), each unless it is the mode in force, as the game's window's value does. Krolmeister's
        // client keeps its window as it is, a platform choice: the mode is kept as asked (see windowMode).)
        const int32_t mode = code == 117 ? 1 : code == 118 ? 0 : 2;
        if (windowMode() != mode) chosenWindowMode_ = mode;
        log("cheat mode: window mode " + std::to_string(mode) + " asked");
    } else if (code == 121 && cheatMode_ && has(Feature::cheatModeKeys)) {
        // (Game 17: F10 in cheat mode ends the game at once, as game 16's developer F10.
        // F2 turns a mark nothing reads.)
        log("cheat mode: F10, the program ends");
        gameUnderWay_ = false;
        unsaved_ = false;
        quitAsked_ = true;
    } else if (code == 27 && cheatOpen_) {
        closeCheat();
    } else if (code == 27 && sheetOpen_) {
        closeFlagSheet();
    }
}

void Engine::requestKeyboard(const Rect& area, const std::string& takes) {
    keyboardRequested_ = true;
    typingRequestedChars_ = takes;
    typingArea_ = {area.left + boot_.viewport.left, area.top + boot_.viewport.top, area.right + boot_.viewport.left,
                   area.bottom + boot_.viewport.top};
}

int Engine::takeKey() {
    if (keys_.empty()) return -1;
    const int key = keys_.front();
    keys_.pop_front();
    return key;
}

// Where the scene picture lies on the screen as it is shown, and a point of the game's own picture in that measure:
// the same, but in game 16, whose game is shown stretched to the panels' size under its panels.
Rect Engine::shownViewport() const {
    const Rect& v = boot_.viewport;
    if (!panels_.loaded() || screen_.width <= 0 || screen_.height <= 0) return v;
    return Rect{v.left * kPanelWidth / screen_.width, v.top * kPanelHeight / screen_.height,
                std::min((v.right * kPanelWidth + screen_.width - 1) / screen_.width, kPanelWidth),
                std::min((v.bottom * kPanelHeight + screen_.height - 1) / screen_.height, kPanelHeight)};
}
int32_t Engine::shownX(int32_t x) const { return panels_.loaded() && screen_.width > 0 ? x * kPanelWidth / screen_.width : x; }
int32_t Engine::shownY(int32_t y) const { return panels_.loaded() && screen_.height > 0 ? y * kPanelHeight / screen_.height : y; }

bool Engine::pointerHeldByRecord() const {
    if (std::any_of(records_.begin(), records_.end(), [](const std::unique_ptr<Record>& r) {
            return r->keepsPointerHidden() || (r->active && !r->done && r->holdsPointer());
        })) {
        return true;
    }
    // (Game 18: the pointer's hide count is the game's one, raised by a film of any stream; see keepsPointerHidden.)
    for (const auto& s : parallelStreams_) {
        if (std::any_of(s->records.begin(), s->records.end(), [](const std::unique_ptr<Record>& r) { return r->keepsPointerHidden(); })) {
            return true;
        }
    }
    return false;
}

bool Engine::pointerDrawnByRecord() const {
    return std::any_of(records_.begin(), records_.end(),
                       [](const std::unique_ptr<Record>& r) { return r->active && !r->done && r->drawsPointer(); });
}

bool Engine::viewHeldByRecord() const {
    return std::any_of(records_.begin(), records_.end(),
                       [](const std::unique_ptr<Record>& r) { return r->active && !r->done && r->holdsView(); });
}

bool Engine::pointerInViewport(int32_t& x, int32_t& y) const {
    x = pointerX_ - boot_.viewport.left;
    y = pointerY_ - boot_.viewport.top + sceneScroll();  // (in the scene's space: see sceneScroll)
    return boot_.viewport.contains(pointerX_, pointerY_);
}

void Engine::handlePointer(uint32_t deltaMs) {
    const bool released = (pointerWasDown_ && !pointerDown_) || fadeClickKept_;
    fadeClickKept_ = false;
    const bool pressedNow = pointerDown_ && !pointerWasDown_;
    pointerWasDown_ = pointerDown_;
    releasedNow_ = released;
    const bool rightClicked = rightWasDown_ && !rightDown_;
    rightWasDown_ = rightDown_;
    if (pressedNow) pressConsumed_ = false;
    moveCooldownMs_ = moveCooldownMs_ > deltaMs ? moveCooldownMs_ - deltaMs : 0;
    stepArrowKeys();  // (games 1 to 15, game V01: the arrow keys' step in play)
    // (Games 16 to 18: the pointer's move is told to the scene's background only when the
    // pointer has moved since the last step; that and a press ask its way anew (the edges below), and nothing else
    // drops it but a scene's new background and (game 18) an arrow key let go. The background's own step then turns.)
    const bool pointerMoved = pointerX_ != backgroundLastX_ || pointerY_ != backgroundLastY_;
    backgroundLastX_ = pointerX_;
    backgroundLastY_ = pointerY_;
    if (backgroundTurns()) {
        if (pointerMoved || pressedNow) backgroundWay_ = 0;
        stepBackgroundTurn();
    }
    // (Game 1: the place in the scene the pointer's step finds, kept while the step is left out
    // (an arrow key's word set, a way asked with a button held, or a secondary film's hold); a click then goes by it.)
    // (Games 1 to 9: likewise where the pointer is held while the edges' way is asked with a button held, and games
    // 2 to 9 while the keys' word is set; see takePointerMove.)
    const bool pointerStepRuns = !arrowKeys_.on && !(arrowKeys_.edgeWay != 0 && (pointerDown_ || rightDown_));
    if (has(Feature::pointerStepKeepsPlace) && pointerStepRuns && !pointerTravelLimitOff_) {
        int32_t kx = 0, ky = 0;
        arrowKeys_.keptInside = pointerInViewport(kx, ky);
        arrowKeys_.keptX = kx;
        arrowKeys_.keptY = ky;
    }
    if ((has(Feature::pointerKeptAtStep)) && pointerStepRuns) {
        arrowKeys_.holdX = pointerX_;
        arrowKeys_.holdY = pointerY_;
    }
    arrowKeys_.edgeWay = 0;  // (asked anew below, as the edges' hover does each step)

    tapPending_ = false;
    // (Games 3 to 15: while a film or (7 to 15) a scene effect has left the pointer's
    // step out, the step does not run: nothing is under the pointer and a click does nothing; see filmPointerOff.)
    if (filmPointerOffNow()) return;
    stepInventoryControls(deltaMs, pressedNow);  // (games 10 and 11: the inventory pop-up's own controls)
    if (framePress(deltaMs, released)) return;  // (game V01: the frame's menu and help buttons)
    // (Games 11 to 15: from the taking of the fade's picture as the scene is left, through
    // the next scene's loading, to the fade's end, neither the scene nor the bar takes a click.)
    if (has(Feature::fadeDropsClicks) && effect_.phase != Effect::kNone) return;
    if (dragging_) {
        // A record has hold of the pointer until the press ends, wherever it goes.
        const int32_t x = pointerX_ - boot_.viewport.left, y = pointerY_ - boot_.viewport.top + sceneScroll();
        // (Game 18: the record is run with its own stream's scene swapped in.)
        ParallelStream* own = dragStream_ && std::any_of(parallelStreams_.begin(), parallelStreams_.end(), [&](const auto& s) { return s.get() == dragStream_; }) ? dragStream_ : nullptr;
        if (own) {
            swapInStream(*own);
            streamIn_ = own;
        }
        if (pointerDown_) {
            dragging_->moved(*this, x, y);
        } else {
            Record* record = dragging_;
            dragging_ = nullptr;
            record->released(*this, x, y);
        }
        if (own) {
            swapInStream(*own);
            streamIn_ = nullptr;
        }
        if (!dragging_) dragStream_ = nullptr;
        return;
    }
    if (pointerHeldByRecord()) return;  // (the mouse does nothing: see Record::holdsPointer)
    // (Game 16: from its fade's start to the first frame after the change of scene the
    // panels lose the mouse; the scene's clicks still go through, to the old scene running on under the veil.)
    // (Game 16: the panels take the pointer wherever one is shown.)
    if (!colorFade_.blind && panels_.loaded() && panels_.pointer(panelX_, panelY_, pressedNow, released)) return;
    // (Games 10 to 15: the conversation
    // pop-up's thumb is taken only by a press within its hover area, and then follows the pointer within the track
    // until the release; a press elsewhere on the track does nothing, and only the wheel (12 to 15, see wheelTurned)
    // scrolls the page otherwise. The view top follows the thumb: see renderConversationPage.)
    // (Game 11: the hold also ends as soon as the pointer is off the thumb's hover area, so a
    // drag carried past the track's end lets go. Games 10 and 12: the hold lasts to the release.)
    const bool conversationThumb = has(Feature::conversationPageThumb) && textWheelPage_ && !tallCaptionUp_ && !textThumbHover_.empty();
    if (textBoxUp_ && !inventoryOpen_ && conversationThumb) {
        if (pressedNow && textThumbHover_.contains(pointerX_, pointerY_)) tallThumbPressY_ = pointerY_;
        if (has(Feature::thumbHoldEndsOffThumb) && !boot_.noLateNightSummary && tallThumbPressY_ >= 0 &&
            !textThumbHover_.contains(pointerX_, pointerY_)) {
            tallThumbPressY_ = -1;
        }
        if (tallThumbPressY_ >= 0 && pointerDown_) {
            const int32_t travel = std::max(textBoxTrack_.height() - textThumbHeight_, 0);
            tallThumbAt_ = std::clamp(pointerY_ - textBoxTrack_.top - textThumbHeight_ / 2, 0, travel);
            return;
        }
    }
    if (textBoxUp_ && !inventoryOpen_ && textBoxPlace_.contains(pointerX_, pointerY_)) {
        // (Over the text pop-up, which lies over the bar: its slider is dragged or clicked, a reply picked.)
        if (!conversationThumb && pointerDown_ && textBoxTrack_.contains(pointerX_, pointerY_) && textScrollMost_ > 0) {
            const int32_t travel = std::max(textBoxTrack_.height() - textThumbHeight_, 1);
            const int32_t at = std::clamp(pointerY_ - textBoxTrack_.top - textThumbHeight_ / 2, 0, travel);
            if (tallCaptionUp_) {
                // (Game 13: the bar's position is a whole number of hundredths of the thumb's
                // travel, and the page's top that many hundredths of the words' overflow, cut to a whole row.)
                if (tallThumbPressY_ < 0) tallThumbPressY_ = pointerY_;
                tallThumbAt_ = at;
                const int32_t position = int32_t(100.0 * at / travel);
                textScroll_ = int32_t(double(position) * (double(textScrollMost_) * 0.01));
            } else {
                textScroll_ = int32_t(int64_t(at) * textScrollMost_ / travel);
            }
            return;
        }
        if (released) {
            textBoxClicked_ = true;
            for (size_t i = 0; i < choiceAreas_.size(); ++i) {
                if (choiceAreas_[i].contains(pointerX_, pointerY_)) {
                    pickedChoice_ = int(i);
                    markReply(int(i));  // (games 1 to 10: the reply marks)
                }
            }
        }
        return;
    }
    // (Game 1: the frame's map button, live while no conversation runs, in developer mode or in the eight scenes the
    // map leads to: a click there asks for the map.)
    // (Game V01: its map button the same, hot while the whole pointer picture lies inside it; its clock button, no
    // conversation running, opens the clock or ends its wait (see clickClock).)
    if (mapButtonLive()) {
        const Rect b = mapButtonRect();
        if (has(Feature::mapButtonByPicture) ? pointerPictureWithin(b) : pointerX_ >= b.left && pointerX_ <= b.right && pointerY_ >= b.top && pointerY_ <= b.bottom) {
            if (released) askMap();
            return;
        }
    }
    if (overClockButton()) {
        if (released) clickClock();
        return;
    }
    if (handleFrameText(released, rightClicked && !pointerDown_)) return;  // (game V01: the text box, engine.cpp)
    if (handleFrameInventory(released, rightClicked && !pointerDown_)) return;  // (games 1 to 9: the inventory box)
    if (!panels_.loaded() && handleInterface(released)) return;
    if (released && !choices_.empty()) {
        for (size_t i = 0; i < choiceAreas_.size(); ++i) {
            if (choiceAreas_[i].contains(pointerX_, pointerY_)) {
                pickedChoice_ = int(i);
                markReply(int(i));  // (games 1 to 10: the reply marks)
                return;
            }
        }
    }

    int32_t vx = 0, vy = 0;
    // (Game V01: its turning strips reach outside the view, so they are asked off it too; see
    // turnWay. Games 3 to 5 the same, while the pointer's shape lies over the view.)
    const bool byStrips = has(Feature::turningStripsByShape);
    const bool overTurningStrip = (has(Feature::turningStripsOffView) || byStrips) && !arrowKeys_.on && !movementOff_ && turnWay() != 0;
    if (!pointerInViewport(vx, vy) && !overTurningStrip) return;
    // (Game 1: while an arrow key's word is set a click takes the place the pointer's last step
    // found, not where the pointer is now.)
    if (has(Feature::pointerStepKeepsPlace) && arrowKeys_.on) {
        if (!arrowKeys_.keptInside) return;
        vx = arrowKeys_.keptX;
        vy = arrowKeys_.keptY;
    }
    if (cameraOpen_) {
        cameraX_ = vx;
        cameraY_ = vy;
        if (released) takeCameraPicture();
        return;
    }

    // Holding at the left or right edge turns the view, one background frame at a time. With the
    // game's "auto move" setting on, as the original has it, resting the pointer there is enough.
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    const bool atLeft = vx < boot_.horizontalEdge;
    const bool atRight = vx >= boot_.viewport.width() - boot_.horizontalEdge;
    // (Games 1 to 9, game V01: the edges turn nothing while an arrow key's word is set;
    // games 1 to 15 nor while the movement setting is off; the
    // pointer there is then over the scene as anywhere else.)
    // (Games 1 to 3: nor while the pointer's mark of an item in hand over a place that moves
    // on stands; games 4 to 9 turn as ever with it, see Engine::choosePointerKind.)
    const bool edgesOff = arrowKeyWordSet() || (arrowKeysInPlay() && movementOff_) || !edgeTurns(atLeft) ||
                               itemMarkTakesEdges();
    // (Games 1 to 15, game V01: the way the
    // edges ask is stepped with the left button held after the summary's slow time, or with the right button alone held
    // after its fast time (see stepArrowKeys). Games 3 to 11: not while the raycast maze
    // runs (Record::holdsView).)
    const uint32_t buttonStepMs = pointerDown_ || !rightDown_ ? boot_.slowMoveMs : uint32_t(std::max<int16_t>(boot_.fastMoveWord, 1));
    // (Game V01 and game 1: their own turning strips, see Engine::turnWay; a step as the
    // edges' turn.)
    if (filmWindow()) {
        const int way = arrowKeys_.on || movementOff_ || itemMarkTakesEdges() ? 0 : turnWay();
        arrowKeys_.edgeWay = way;
        if (way != 0) {
            if (pointerDown_ || rightDown_ || (settings_.autoMove && hovering_)) {
                if (pointerDown_) pressConsumed_ = true;
                if (moveCooldownMs_ == 0) {
                    stepFilmWindow(way);
                    moveCooldownMs_ = buttonStepMs;
                }
            }
            return;
        }
    }
    // (Games 3 to 5: the side strips in the edges' stead, see Engine::turnWay.)
    const int stripWay = byStrips && !edgesOff ? turnWay() : 0;
    const bool sideLeft = byStrips ? stripWay == 1 : atLeft, sideRight = byStrips ? stripWay == 2 : atRight;
    if (!filmWindow() && frames > 1 && (sideLeft || sideRight) && !edgesOff) {
        if (pointerHeldByArrowKeys()) arrowKeys_.edgeWay = sideLeft ? 1 : 2;
        // (Games 16, 17 and 18: the background's left and right strips, the edges' width
        // in from each side. A press in one asks its way at once (the time of the last turn put back); the pointer
        // moved into one asks it with AutoMove on or either button held, else asks none. The turn is the background's
        // step (stepBackgroundTurn). 18 shows no edge pointer, see Engine::choosePointer.)
        if (backgroundTurns()) {
            if (pressedNow) {
                backgroundWay_ = sideLeft ? 1 : 2;
                moveCooldownMs_ = 0;
            } else if (pointerMoved && (settings_.autoMove || pointerDown_ || rightDown_)) {
                backgroundWay_ = sideLeft ? 1 : 2;
            }
            if (pointerDown_) pressConsumed_ = true;
            stepBackgroundTurn();
            return;
        }
        const bool rightHeldTurns = has(Feature::edgeTurnHeldButton) && rightDown_;
        if (pointerDown_ || rightHeldTurns || (settings_.autoMove && hovering_)) {
            if (pointerDown_) pressConsumed_ = true;
            if (moveCooldownMs_ == 0 && !viewHeldByRecord()) {
                turnViewFrame(sideLeft);
                moveCooldownMs_ = has(Feature::edgeTurnHeldButton) ? buttonStepMs : boot_.slowMoveMs;
            }
        }
        return;
    }

    // (Games 17 and 18, as the original offers every kind of event: to the streams in the list's order, each with its
    // own scene, until one takes it or keeps events from those after it.)
    if (streamsSideBySide() && !parallelStreams_.empty() && ((rightClicked && !pointerDown_) || pressedNow)) {
        std::vector<ParallelStream*> order;
        for (const auto& s : parallelStreams_) {
            if (!s->ended) order.push_back(s.get());
        }
        for (ParallelStream* s : order) {
            if (!s->main) {
                swapInStream(*s);
                streamIn_ = s;
            }
            bool took = false;
            for (size_t i = 0; i < records_.size() && !took; ++i) {
                Record& r = *records_[i];
                if (!r.active || r.done) continue;
                if (rightClicked && !pointerDown_) {
                    took = r.rightTap(*this, vx, vy);
                } else if (r.pressed(*this, vx, vy)) {
                    dragging_ = &r;
                    dragStream_ = s->main ? nullptr : s;
                    pressConsumed_ = true;
                    took = true;
                }
            }
            if (!s->main) {
                swapInStream(*s);
                streamIn_ = nullptr;
            }
            if (took) return;
            if (s->blocks) break;
        }
        if (rightClicked && !pointerDown_) return;
    } else if (rightClicked && !pointerDown_) {
        for (size_t i = 0; i < records_.size(); ++i) {
            Record& r = *records_[i];
            if (r.active && !r.done && r.rightTap(*this, vx, vy)) return;
        }
    }
    if (pressedNow && !streamsSideBySide()) {
        for (size_t i = 0; i < records_.size(); ++i) {
            Record& r = *records_[i];
            if (!r.active || r.done || !r.pressed(*this, vx, vy)) continue;
            dragging_ = &r;
            pressConsumed_ = true;
            return;
        }
    }
    if (!released || pressConsumed_) return;
    // (Games 17 and 18, as the original offers it: to the streams in the list's order, each with its own scene; the
    // first that takes it ends the walk, and so does a stream that keeps clicks from those after it.)
    if (streamsSideBySide() && !parallelStreams_.empty()) {
        std::vector<ParallelStream*> order;
        for (const auto& s : parallelStreams_) {
            if (!s->ended) order.push_back(s.get());
        }
        for (ParallelStream* s : order) {
            bool took = false;
            if (s->main) {
                took = clickRecords(records_, vx, vy, false);
            } else {
                swapInStream(*s);
                streamIn_ = s;
                took = clickRecords(records_, vx, vy, false);
                swapInStream(*s);
                streamIn_ = nullptr;
            }
            if (took) return;
            if (s->blocks) break;
        }
        tapPending_ = true;
        return;
    }
    if (clickRecords(records_, vx, vy, false)) return;
    // (Game 15: a click with an item in hand that no place takes gets a remark when the
    // channel of remarks is free: one of the item's own sounds of the character's PUIV chunk, picked by chance, on that
    // chunk's channel. The game first says a sound a record has set for that item and character (ItemRemark), in
    // place of the chunk's: the override's sound description is loaded into its own channel with its loop count,
    // volume and pan, then channel 17 (the channel tested) is played; with captions on its words (the text table's
    // under its name, at most 150 letters, else the name itself) go straight to the caption pop-up. A "NO SOUND"
    // override loads nothing: channel 17's last remark, still loaded, is heard again; none loaded, nothing. Its words
    // are a text buffer's leftovers, written as leftover.h's kText (below). No record of the released game
    // sets an override (its record type appears in none of the game's scripts), so the override paths are never
    // reached in released play. The PUIV sound is played first, and only if the play
    // succeeded are its words written, by the general sound player's rule: two lines or fewer in the bar's strip, more
    // in the caption pop-up, both only with captions on (the strip's writer tests the setting itself for this caller;
    // with captions off it writes an empty text, so the strip is cleared). After either, the words stay up for the boot
    // file's INV chunk's first word in milliseconds (the game reads that chunk once, from the boot file; the
    // characters' files have none). Krolmeister's own limits: an override naming another channel
    // than 17 is loaded there unheard in the original, which is not kept here (never reached, as above), and the pan
    // (every PUIV description's pan is its volume number) is not heard, the mixer having none.)
    if (has(Feature::itemRemarksPerCharacter) && heldItem_ != -1 && !soundPlaying(kCannotChannel) && size_t(player_) < itemSounds_.size()) {
        const ItemSounds& own = itemSounds_[size_t(player_)];
        const int16_t key = itemRemarkKey(player_, uint16_t(heldItem_));
        const auto listed = own.sounds.find(uint8_t(heldItem_));
        const auto set = itemRemarks_.find(key);
        const auto words = [this](const std::string& name) {
            const std::string found = text(name);
            return !found.empty() && found.size() <= 150 ? found : name;
        };
        const auto keepUp = [&](const std::string& said) {
            if (boot_.remarkWordsMs > 0 && !caption_.empty() && caption_ == said) captionMs_ = boot_.remarkWordsMs;
        };
        if (set != itemRemarks_.end()) {
            const auto found = remarkSounds_.find(key);
            const RemarkSound sound = found != remarkSounds_.end() ? found->second : RemarkSound{kCannotChannel, 1, 100, 0};
            if (lowerAscii(set->second) != "no sound") {
                const std::string said = words(set->second);
                showSpokenIn(said, CaptionPlace::Box);
                keepUp(said);
                if (sound.channel == kCannotChannel) playSound(set->second, kCannotChannel, sound.loops, sound.volume);
                else if (!lastRemark_.empty()) playSound(lastRemark_, kCannotChannel, 1, 100);
            } else {
                // (The "NO SOUND" override's words: the original never fills them in, so they are
                // leftover memory, a text: by DD-031 leftover.h's kText, written as an override's
                // words are.)
                showSpokenIn(leftover::kText, CaptionPlace::Box);
                keepUp(leftover::kText);
                if (!lastRemark_.empty()) playSound(lastRemark_, kCannotChannel, 1, 100);
            }
        } else if (listed != own.sounds.end() && !listed->second.empty()) {
            const size_t pick = krol::UniformInt<size_t>(0, listed->second.size() - 1)(random_);
            playSound(listed->second[pick], own.channel, 1, own.volume);
            if (soundPlaying(own.channel)) {
                const std::string said = words(listed->second[pick]);
                const bool strip = captionLineCount(said) <= 2;
                const bool written = settings_.closedCaptions || modern();
                showText(TextKind::Spoken, strip && !written ? std::string() : said);
                placeCaption(said, strip ? CaptionPlace::Strip : CaptionPlace::Box);
                keepUp(said);
            }
        }
    }
    tapPending_ = true;
}

// The click offered to the records of one scene, in order: true if one took it (or said it wants an item).
bool Engine::clickRecords(std::vector<std::unique_ptr<Record>>& records, int32_t vx, int32_t vy, bool underneath) {
    for (size_t i = 0; i < records.size(); ++i) {
        Record& r = *records[i];
        if (r.active && !r.done && r.tap(*this, vx, vy)) {
            clickTaker_ = (uint32_t(r.fromScene) << 16) | r.fromIndex;
            return true;
        }
    }
    // (Game 17: the scene's list hands the click to every record whose conditions hold, in
    // the list's order, none keeping it from those after it; an item in hand, or the hand empty, is one of a record's
    // conditions like any other, so a place whose conditions do not hold simply does not take it, with no remark.
    // Game 18: the same, but the first record that takes the click keeps it from the rest.)
    if (has(Feature::clickToEveryRecord)) {
        bool took = false;
        for (size_t i = 0; i < records.size(); ++i) {
            Record& r = *records[i];
            if (!r.active || r.done || !touches(r, vx, vy)) continue;
            evaluate(r, *this, true);
            if (!r.dependencies.satisfied) continue;
            clickTaker_ = (uint32_t(r.fromScene) << 16) | r.fromIndex;
            useHeldItemOn(r);
            r.state = Record::State::Trigger;
            log(std::string(underneath ? "click, on the main scene under the side stream: " : "click: ") + r.description);
            took = true;
            if (has(Feature::firstRecordKeepsClick)) break;
        }
        return took;
    }
    for (size_t i = 0; i < records.size(); ++i) {
        Record& r = *records[i];
        if (!r.active || r.done || !touches(r, vx, vy)) continue;
        clickTaker_ = (uint32_t(r.fromScene) << 16) | r.fromIndex;
        evaluate(r, *this, true);
        if (!r.dependencies.satisfied) {
            if (r.itemWanted == -1) continue;
            // The thing wants an item that is not in the player's hand: a remark says so, as in the
            // original. It is the wanted item's own remark, one of those it has, picked by chance. There
            // is none when the thing wants an empty hand, or the item has no remark; and a remark still
            // being said is not started again.
            // (Games 3 to 8: the words are shown either way and stay up for the INV
            // head's word at 264 (ms); only the sound waits for channel 17 to be quiet. Game 9:
            // nothing at all unless channel 17 is quiet, the words only with a sound played, up for the same word.)
            // (Games 10 to 14: the item's own remark writes its words only
            // with captions on, and they come down the INV chunk's first word (ms) after they are written, whether or
            // not the sound still plays.)
            const bool quiet = !soundPlaying(kCannotChannel);
            const bool remarkWordsTimed = has(Feature::itemRemarkWordsTimed);
            using IL = InventoryLayout;
            const IL form = boot_.inventoryForm;
            const bool wordsAlways = form == IL::oneRemark || form == IL::oneRemarkWithCloseUp;
            const bool wordsTimed = wordsAlways || form == IL::threeRemarksWithCloseUp || remarkWordsTimed;
            const auto remarkWords = [&](const std::string& said) {
                if (remarkWordsTimed && !settings_.closedCaptions && !modern()) return;
                showCaption(said);
                if (wordsTimed && boot_.remarkWordsMs > 0 && !caption_.empty() && caption_ == said) captionMs_ = boot_.remarkWordsMs;
            };
            if ((quiet || wordsAlways) && r.itemWanted >= 0 && size_t(r.itemWanted) < boot_.items.size()) {
                const ItemInfo& wanted = boot_.items[size_t(r.itemWanted)];
                // (Game 15 keeps its overrides per character, for the item used where nothing takes it: see below.)
                const auto own = has(Feature::itemRemarksPerCharacter) ? itemRemarks_.end() : itemRemarks_.find(r.itemWanted);
                if (own != itemRemarks_.end() && has(Feature::ownItemRemark)) {
                    // (Game 12: a remark of "NO SOUND" says nothing; the words are the text
                    // table's under the sound's name if it has them, at most 150 letters, else the sound's name itself.
                    // Games 10 and 11 the override the same, but the words' limit is
                    // 60 letters, and the sound plays at its record's own volume, the game loading the override's
                    // whole sound description there.)
                    if (lowerAscii(own->second) != "no sound") {
                        const std::string words = text(own->second);
                        const size_t most = has(Feature::shortItemRemarks) ? 60 : 150;
                        showCaption(!words.empty() && words.size() <= most ? words : own->second);
                        const auto stored = has(Feature::remarkSoundStored) ? remarkSounds_.find(r.itemWanted) : remarkSounds_.end();
                        playSound(own->second, kCannotChannel, 1, stored != remarkSounds_.end() ? stored->second.volume : 100);
                    }
                } else if (own != itemRemarks_.end() && (wordsAlways || form == IL::threeRemarksWithCloseUp)) {
                    // (Games 3 to 9: a marked override shows its record's own
                    // words as they are, then plays its record's sound description as stored, unless "NO SOUND".)
                    const std::string said = keptTextOf("item remark words " + std::to_string(r.itemWanted));
                    const bool sounded = !own->second.empty() && lowerAscii(own->second) != "no sound";
                    if (!said.empty() && (form != IL::threeRemarksWithCloseUp || sounded)) remarkWords(said);
                    if (quiet && lowerAscii(own->second) != "no sound") {
                        const auto stored = remarkSounds_.find(r.itemWanted);
                        playSound(own->second, kCannotChannel, 1, stored != remarkSounds_.end() ? stored->second.volume : 100);
                    }
                } else if (own != itemRemarks_.end()) {
                    showCaption(text(own->second));
                    playSound(own->second, kCannotChannel, 1, 100);
                }
                size_t remarks = 0;
                while (remarks < 3 && !wanted.cannotSounds[remarks].empty() && lowerAscii(wanted.cannotSounds[remarks]) != "no sound") ++remarks;
                // (Games 2 to 9: the item's own words as they are, no text table. Game 2 says
                // its first remark for a place that names the item itself (its second, for a place naming the item's
                // number plus 100, no place of game 2 reaches: every item condition in its data has the value 0);
                // games 3 to 8 have one remark, played as its description
                // is stored, at its own volume; game 9 one of its three by chance, at volume 85.)
                if (form == IL::twoRemarks) remarks = std::min<size_t>(remarks, 1);
                if (remarks > 0 && own == itemRemarks_.end()) {
                    const size_t pick = krol::UniformInt<size_t>(0, remarks - 1)(random_);
                    const std::string listed = form != IL::none ? std::string() : text(wanted.cannotSounds[pick]);
                    remarkWords(listed.empty() ? wanted.cannotTexts[pick] : listed);
                    const uint32_t volume = form == IL::threeRemarksWithCloseUp ? 85 : form != IL::none ? wanted.cannotVolumes[pick] : 100;
                    if (quiet) playSound(wanted.cannotSounds[pick], kCannotChannel, 1, volume);
                }
            }
            log("click: " + r.description + " needs item " + std::to_string(r.itemWanted));
            return true;
        }
        useHeldItemOn(r);
        r.state = Record::State::Trigger;
        log(std::string(underneath ? "click, on the main scene under the side stream: " : "click: ") + r.description);
        return true;
    }
    return false;
}

// What becomes of the held item once it has been used on something.
void Engine::useHeldItemOn(Record& record) {
    if (record.itemUsed == -1 || record.itemUsed != heldItem_) return;
    // (Game 18: an item is taken into the hand only when its inventory entry says it is
    // kept in hand (1), and nothing empties the hand when it is used; only a record taking the item away does, or one
    // setting the hand anew. Its items' entries are read from the inventory file, as game 17's.)
    if (has(Feature::itemKeptInHandByEntry)) return;
    const uint16_t keep = size_t(heldItem_) < boot_.items.size() ? boot_.items[size_t(heldItem_)].keep : 0;
    if (keep == 1) return;            // stays in the hand
    const int16_t item = heldItem_;
    heldItem_ = -1;
    if (keep == 2) addItem(item);     // goes back to the inventory
}

// An amount as its digits, the last few of them after a point: 350 with two decimals is 3.50, and 5 is .05.
std::string amountText(double amount, uint16_t decimals) {
    std::string digits = std::to_string(int64_t(std::llround(std::max(amount, 0.0))));
    while (digits.size() < decimals) digits.insert(digits.begin(), '0');
    if (decimals > 0) digits.insert(digits.size() - decimals, ".");
    return digits;
}

void Engine::viewItem(int16_t item, bool keep) {
    if (item < 0 || size_t(item) >= boot_.items.size() || boot_.items[size_t(item)].scene == kNoScene) return;
    // (Games 17 and 18: an item a record shows is opened as one chosen in the inventory is.)
    if (openItemByKeep(item)) return;
    // As the original does it. The scene to come back to is kept in a place of the inventory's own, apart from
    // the one the push and pop records use. If an item is already being looked at, it goes back into the
    // inventory and the scene kept stays as it is: only the first close-up of a run of them is come back from.
    // The item now looked at leaves the inventory's row until its close-up is left.
    // (Games 10 to 12: the item looked at is taken out of the inventory altogether, so
    // that it does not count as carried while its close-up is up; one looked at before goes back as news, heard and
    // lighting the icon. Game 9 the same, the item then added as its close-up is left: see popScene.)
    const bool takenOut = has(Feature::lookedItemTakenOut) || has(Feature::viewedItemAddedOnReturn);
    if (viewedItem_ >= 0) {
        if (takenOut) addItem(viewedItem_, true);
        else if (std::find(itemOrder_.begin(), itemOrder_.end(), viewedItem_) == itemOrder_.end()) itemOrder_.push_back(viewedItem_);
    } else {
        viewReturn_ = loading_ ? next_ : current_;
    }
    // (Game 10: with its record's word 0 the item is taken out all the same, and the record of
    // the item being viewed cleared.)
    viewedItem_ = keep ? item : -1;
    if (takenOut && size_t(item) < items_.size()) items_[size_t(item)] = false;
    itemOrder_.erase(std::remove(itemOrder_.begin(), itemOrder_.end(), item), itemOrder_.end());
    SceneChange to;
    to.scene = boot_.items[size_t(item)].scene;
    if (has(Feature::itemCloseUpFrame)) to.frame = boot_.items[size_t(item)].frame;
    // (Games 7 to 9: the change's continue-sound word is the item's own, from the INV chunk.)
    to.continueSound = boot_.items[size_t(item)].viewKeepsSound;
    changeScene(to);
}

// (Games 17 and 18, as they open an item by its entry's keep word: one looked at (3) first ends the stream of the
// item looked at before, then, unless its stream is running already, begins its scene on a stream of its own, named
// "INVSTR_" and the item's name, over the scene the player is in; once begun the item is taken out of the inventory
// and the stream noted as the item's, until it ends (Engine::itemStreamEnded). One run (4, 6) has the stream noted as
// its own and begins it, unless it runs already, the item staying in the inventory; the item taken away while the
// stream runs ends it (Engine::removeItem). Any other is not opened so.)
bool Engine::openItemByKeep(int16_t item) {
    if (!has(Feature::itemCloseUpByKeep) || item < 0 || size_t(item) >= boot_.items.size()) return false;
    const ItemInfo& info = boot_.items[size_t(item)];
    if ((info.keep != 3 && info.keep != 4 && info.keep != 6) || info.scene == kNoScene) return false;
    if (info.keep == 3 && !viewStream_.empty()) {
        endStream(viewStream_);
        viewStream_.clear();
    }
    const std::string stream = "INVSTR_" + info.name;
    if (parallelStream(stream)) return true;
    if (info.keep != 3) keptText(itemStreamKey(item)) = stream;
    beginStream(stream, "s" + std::to_string(info.scene), 0);
    if (info.keep == 3 && parallelStream(stream)) {
        removeItem(item);
        viewStream_ = stream;
        keptText(itemStreamKey(item)) = stream;
    }
    return true;
}

// (Games 17 and 18: a stream named "INVSTR_" let go: no longer the stream of the item looked at; the item whose
// stream it is noted as is let go of it, and comes back into the inventory, as an item given does, if it is looked at
// (3).)
void Engine::itemStreamEnded(const std::string& stream) {
    if (!has(Feature::itemCloseUpByKeep) || stream.rfind("INVSTR_", 0) != 0) return;
    if (stream == viewStream_) viewStream_.clear();
    for (size_t i = 0; i < boot_.items.size(); ++i) {
        const std::string key = itemStreamKey(int16_t(i));
        if (keptTextOf(key) != stream) continue;
        forgetText(key);
        if (boot_.items[i].keep == 3) addItem(int16_t(i));
        return;
    }
}

// The bar's buttons and the inventory pop-up. Returns true if the pointer was dealt with here.
bool Engine::handleInterface(bool released) {
    if (inventoryOpen_) {
        if (!released) return true;  // the pop-up takes every touch while it is open
        const std::vector<int16_t> shown = inventoryShown();
        int16_t over = -1;
        for (size_t n = 0; n < shown.size() && n < boot_.inventorySlots.size(); ++n) {
            if (boot_.inventorySlots[n].contains(pointerX_, pointerY_)) over = shown[n];
        }
        // (Games 10 and 11: a click in the open inventory goes first to its close
        // button, then to its tabs (see clickInventoryControls); then over an item that is looked at (kind 3, a scene
        // other than 0 and none) and not disabled, its close-up opens, an item in hand staying there; over a disabled
        // item that speaks its remark is said; with the hand empty an item not disabled is taken, the pop-up closing
        // only when its description asks it (game 11's does, game 10's not); with an item in hand, wherever the click,
        // the item comes back in, heard as news, the GLOB sound plays on its channel, and the pop-up stays up. Nothing
        // else closes it: a click on nothing does nothing.)
        if (boot_.inventoryControls.read && clickInventoryControls()) return true;
        if (has(Feature::inventoryPopup) && boot_.inventoryControls.read) {
            clickPopupItem(over);
            return true;
        }
        // (Games 12 to 15: a click on the slider's thumb or its track is the slider's (see stepInventoryControls).)
        if (boot_.inventoryControls.read && (inventoryThumbHover_.contains(pointerX_, pointerY_) ||
                                             boot_.inventoryControls.slider.track.contains(pointerX_, pointerY_))) {
            return true;
        }
        if (over != -1) {
            takeItemNow(over);
            return true;
        }
        inventoryOpen_ = false;
        return true;
    }
    if (!released) return false;
    for (const BarButton& button : boot_.buttons) {
        if (!button.area.contains(pointerX_, pointerY_)) continue;
        pressBarButtonNow(button.id);
        return true;
    }
    return false;
}

void Engine::setPresentation(Presentation p) {
    presentation_ = p;
    // (Game 16: the conversation's box and the caption strip are the modern view's own to draw.)
    panels_.leaveOut(modern() ? std::set<std::string>{"ConvoDialogContainer", "ConvoDialog", "CCTextDialog"} : std::set<std::string>{});
}

// Game 16's bar is in its panels: each of the buttons that open a panel ("Show" and the panel's name, with a "Hide"
// twin in its place while it is open), of the panel that holds the inventory's. The modern view numbers them as the
// earlier bars are: 0 its own menu, 1 the inventory, 2 the journal, 3 the phone, 17 the task list, any other from 20.
std::vector<std::pair<uint32_t, std::string>> Engine::panelBar() const {
    std::vector<std::pair<uint32_t, std::string>> out;
    ndui::Panels& panels = const_cast<ndui::Panels&>(panels_);
    ndui::Panel* bar = nullptr;
    if (!panels.control("ShowInv", &bar) || !bar) return out;
    out.push_back({kMenuBarButton, ""});
    uint32_t other = 20;
    // (A "Show" button may be an inventory button of the interface's: game 18's PDA and paper doll, as its panels have
    // them, the "Hide" twin a plain button.)
    for (const ndui::Control& c : bar->children) {
        if ((c.kind != ndui::Kind::Button && c.kind != ndui::Kind::InvButton) || !c.visible) continue;
        std::string what;
        if (c.name.rfind("Show", 0) == 0 || c.name.rfind("Hide", 0) == 0) what = lowerAscii(c.name.substr(4));
        if (what.empty()) continue;
        const uint32_t id = what == "inv" ? kInventoryButton : what == "journal" ? kNotebookButton : what == "cellphone" ? kPhoneButton
                            : what == "tasklist" ? 17u : other++;
        out.push_back({id, c.name});
    }
    return out;
}

std::vector<Engine::PanelButton> Engine::panelButtons() const {
    std::vector<PanelButton> out;
    for (const auto& [id, name] : panelBar()) {
        if (!name.empty()) out.push_back({id, name, lowerAscii(name.substr(4)), true});
    }
    uint32_t next = kPanelButtonFirst;
    for (const ndui::Panel& p : panels_.all()) {
        for (const ndui::Control& c : p.children) {
            if ((c.kind != ndui::Kind::Button && c.kind != ndui::Kind::InvButton) || !(c.name.rfind("Show", 0) == 0 || c.name.rfind("Hide", 0) == 0) ||
                c.name.size() <= 4) {
                continue;
            }
            const std::string what = lowerAscii(c.name.substr(4));
            bool known = false;
            // (The bar's own panels keep their numbers while their buttons are out of the bar's list.)
            const uint32_t fixed = what == "inv" ? kInventoryButton : what == "journal" ? kNotebookButton : what == "cellphone" ? kPhoneButton
                                   : what == "tasklist" ? 17u : 0u;
            uint32_t id = fixed ? fixed : next;
            for (const PanelButton& b : out) {
                if (b.name == c.name) known = true;
                if (b.what == what) id = b.id;
            }
            if (known) continue;
            if (!fixed && id == next) ++next;
            out.push_back({id, c.name, what, false});
        }
    }
    return out;
}

void Engine::pressBarButton(uint32_t id) {
    // (The menu: only while the classic view's way into it takes a click, see gameMenuOpenable.)
    if (id == kMenuBarButton && !gameMenuOpenable()) {
        log("bar button 0: the game's menu cannot be opened now");
        return;
    }
    pressBarButtonNow(id);
}

void Engine::pressBarButtonNow(uint32_t id) {
    // (Games 12 to 15: while the pointer is held to the conversation pop-up the bar's buttons are out of reach, as in
    // the original. See pointerHold.)
    Rect held;
    if (popupPointerHold(held)) return;
    if (panels_.loaded() && screen_now_ == Screen::Game) {
        if (id == kMenuBarButton) {
            panelMenu_ = true;
            // (Game 16: the menu opening stops channels 0 to 13.)
            if (has(Feature::menuStopsChannels)) {
                for (int c = 0; c < kSceneSoundChannels; ++c) mixer_.stop(c);
            }
            mixer_.holdBelow(kScreenChannel);
            return;
        }
        if (id == kInventoryButton) {
            if (heldItem_ != -1) setHeldItem(-1);  // put it away (the platform shows the items itself)
            return;
        }
        // (A "Show" button and its "Hide" twin share a number: the one shown is pressed.)
        for (const PanelButton& b : panelButtons()) {
            const ndui::Control* c = b.id == id ? panels_.control(b.name) : nullptr;
            if (c && c->visible) {
                panels_.press(b.name);
                return;
            }
        }
        return;
    }
    if (screen_now_ != Screen::Game) return;
    if (id == kUiCloseInventory) {
        closeInventoryPopup();  // (the "inventory" dialog's own action: see uiFacts)
        return;
    }
    // (Game V01 and games 1 to 9: the frame's own buttons, which uiFacts reports, pressed as a click on each does:
    // Menu and Help through the frame's press (its pressed look, its sound, then the screen), the map and the clock as
    // their clicks. Games 1 to 9: the inventory's action puts away the item in hand, the modern view
    // showing the items itself.)
    if (boot_.buttons.empty()) {
        if ((id == kMenuBarButton || id == kUiFrameHelp) && hasFrameButtons() && framePressed_ < 0 && talking_ == nullptr &&
            !(secondaryFilmUp_ && has(Feature::secondaryFilmButtonsOff))) {
            startFramePress(id == kMenuBarButton ? 0 : 1);
        } else if (id == kUiMap && mapButtonLive()) {
            askMap();
        } else if (id == kUiClock && clockButtonLive()) {
            clickClock();
        } else if (id == kInventoryButton && heldItem_ != -1) {
            setHeldItem(-1);
        }
        return;
    }
    // (Game 10: in the bar's raised state, while the framed text box is up, the bar's buttons
    // take no click and every button asked of it meanwhile is dropped.)
    if (framedBoxUp()) {
        log("bar button " + std::to_string(id) + ": the bar is raised under the framed text box");
        return;
    }
    // (Games 10 to 15: while the inventory, notebook or phone pop-up is up the
    // click goes to that pop-up alone, and the bar takes none. Krolmeister's inventory pop-up takes every click in the
    // classic view; the modern view's bar presses come here, so the same holds for them, the menu among them.)
    if (has(Feature::popupTakesClicks) && inventoryOpen_) {
        log("bar button " + std::to_string(id) + ": the inventory pop-up is up");
        return;
    }
    for (const BarButton& button : boot_.buttons) {
        if (button.id != id) continue;
        if (barIconOff(button.id)) {
            clickOffIcon(button);  // switched off: the click is taken, and a remark may be made
            return;
        }
        if (int32_t(button.id) == boot_.purseButton) {
            // nothing: it only shows the money
        } else if (button.id == kInventoryButton) {
            // (Games 10 and 11: the bar's button only asks the inventory to open, the
            // item in hand staying there; the open inventory then takes it back on a click, see handleInterface. The
            // modern view follows it through the interface it is given (docs/modern-ui-interface.md): the pop-up is
            // reported open, the client shows its own inventory for it, and its taps come back through takeItem. The
            // other engines' modern inventory is the platform's own, so there the button puts the item away.)
            const bool popupInventory = has(Feature::inventoryPopup) && (!modern() || boot_.inventoryControls.read);
            if (heldItem_ != -1 && popupInventory) {
                inventoryOpen_ = true;
                iconNews_[kInventoryButton] = 0;
            } else if (heldItem_ != -1) {
                setHeldItem(-1, true);  // put away by the player: heard
            } else {
                inventoryOpen_ = !modern() || popupInventory;  // the modern presentation's inventory is the platform's own
                iconNews_[kInventoryButton] = 0;
            }
            log(inventoryOpen_ || (heldItem_ == -1 && modern()) ? "inventory: opened" : "inventory: put item away");
        } else if (button.id == kNotebookButton) {
            openNotebook();
        } else if (button.id == kPhoneButton) {
            if (phoneBuilt_) openPhone();
            else log("bar button 3: the phone of this game is not built yet");
        } else if (button.id == kMenuBarButton) {
            gameUnderWay_ = true;
            openScreen(Screen::Menu);
        } else if (button.id == boot_.helpButton) {
            openScreen(Screen::Help);
        } else {
            log("bar button " + std::to_string(button.id) + " is not built yet");
        }
        return;
    }
}

void Engine::takeItem(int16_t item) {
    // (The modern view's tap in its inventory while games 10 and 11's pop-up is reported up: the pop-up's own click on
    // that item, or on nothing for -1, as in the classic view (handleInterface): an item in hand goes back in, the
    // pop-up staying up.)
    if (modern() && inventoryOpen_ && has(Feature::inventoryPopup) && boot_.inventoryControls.read && screen_now_ == Screen::Game) {
        clickPopupItem(item);
        return;
    }
    takeItemNow(item);
}

void Engine::takeItemNow(int16_t item) {
    Rect held;
    if (popupPointerHold(held)) return;  // (the inventory out of reach while the pointer is held: see pressBarButton)
    inventoryOpen_ = false;
    if (item == -1) {
        setHeldItem(-1);
        return;
    }
    if (!hasItem(item)) return;
    const ItemInfo* info = size_t(item) < boot_.items.size() ? &boot_.items[size_t(item)] : nullptr;
    // (Games 10 and 11: a disabled item is neither looked at nor taken. One that speaks (1) says
    // a remark, only while channel 17 is free: the item-remark record's override when the item has one ("NO SOUND"
    // says nothing), else one of the item's own remarks picked by chance; with captions the words are the text table's
    // under the sound's name when it has them and they are at most 60 letters, else the item's own words, or for the
    // override its record's own words. The item's own remark plays at the volume of the inventory's "cannot" sound
    // (BootData::cannotVolume), the override at its record's own volume.)
    // (Games 6 to 9, games 7 to 9: the same, but for the remark: game 7 says
    // only the item's own one sound, never the override; game 8 the override, else the item's own one sound; game 9 as
    // game 10. The words are the item's own (no text table). Game 9: the override at its
    // record's own volume with its record's own words as they are. The item's own remark plays in game 7 (and 8)
    // at its own description's volume, in game 9 at the INV chunk's "cannot" sound's (BootData::cannotVolume).
    // Game 8's override as game 9's, but its words are written before the channel is tested, so they show even while
    // channel 17 is busy (the sound then not played). The game is told by the item-enable record's form.)
    if (has(Feature::disabledItemRemark) && itemDisabled(item)) {
        const std::string form = has(Feature::itemEnableForms) ? keptTextOf("item enable form") : std::string();
        if (form == "8" && itemSpeaks(item) == 1 && info && soundPlaying(kCannotChannel)) {
            const auto set = itemRemarks_.find(item);
            if (set != itemRemarks_.end() && lowerAscii(set->second) != "no sound") {
                const std::string said = keptTextOf("item remark words " + std::to_string(item));
                if (!said.empty()) showSpoken(said);
            }
        }
        if (itemSpeaks(item) == 1 && info && !soundPlaying(kCannotChannel)) {
            const auto words = [this](const std::string& sound, const std::string& own) {
                if (has(Feature::itemEnableForms) && !own.empty()) return own;
                const std::string found = text(sound);
                return !found.empty() && found.size() <= 60 ? found : own;
            };
            const auto set = form == "7" ? itemRemarks_.end() : itemRemarks_.find(item);
            if (form == "7" || form == "8") {
                if (set == itemRemarks_.end() && !info->cannotSounds[0].empty() && lowerAscii(info->cannotSounds[0]) != "no sound") {
                    const std::string said = words(info->cannotSounds[0], info->cannotTexts[0]);
                    if (!said.empty()) showSpoken(said);
                    playSound(info->cannotSounds[0], kCannotChannel, 1, info->cannotVolumes[0]);
                }
            }
            if ((form == "7" || form == "8") && set == itemRemarks_.end()) {
            } else if (set != itemRemarks_.end()) {
                if (lowerAscii(set->second) != "no sound") {
                    const bool game9 = has(Feature::itemEnableForms);  // (games 8 and 9: game 7 has no override here)
                    const bool recordRemarks = has(Feature::disabledItemRemark);
                    const std::string recordWords = recordRemarks ? keptTextOf("item remark words " + std::to_string(item)) : "";
                    const std::string said = game9 ? recordWords : words(set->second, recordWords);
                    if (!said.empty()) showSpoken(said);
                    const auto own = recordRemarks ? remarkSounds_.find(item) : remarkSounds_.end();
                    playSound(set->second, kCannotChannel, 1, own != remarkSounds_.end() ? own->second.volume : 100);
                }
            } else {
                size_t remarks = 0;
                while (remarks < 3 && !info->cannotSounds[remarks].empty() && lowerAscii(info->cannotSounds[remarks]) != "no sound") ++remarks;
                if (remarks > 0) {
                    const size_t pick = krol::UniformInt<size_t>(0, remarks - 1)(random_);
                    const std::string said = words(info->cannotSounds[pick], info->cannotTexts[pick]);
                    if (!said.empty()) showSpoken(said);
                    // (Games 10 and 11: the words come down the INV chunk's first
                    // word (ms) after they are written, whether or not the sound still plays.)
                    if (has(Feature::remarkWordsTimedByInventory) && boot_.remarkWordsMs > 0 && !said.empty() && !caption_.empty() && caption_ == said) {
                        captionMs_ = boot_.remarkWordsMs;
                    }
                    playSound(info->cannotSounds[pick], kCannotChannel, 1, has(Feature::cannotVolumeFromInventory) || boot_.inventoryForm == InventoryLayout::threeRemarksWithCloseUp ? boot_.cannotVolume : 100);
                }
            }
        }
        log("inventory: " + (info ? info->name : std::to_string(item)) + " is disabled");
        return;
    }
    if (openItemByKeep(item)) {
    } else if (info && info->keep == 3 && info->scene != kNoScene) {
        // An item that is looked at, not carried: go to its close-up and come back after.
        viewItem(item);
    } else if (info && (info->keep == 4 || info->keep == 6) && info->scene != kNoScene) {
        // (game 16, as in the original) An item used from the inventory, as a warmth pack or the snowshoes: the
        // scene is kept as the push records keep it, and the item's own scene opens, the item staying in the
        // inventory (that scene takes it away if it is used up, and goes back).
        pushScene();
        SceneChange to;
        to.scene = info->scene;
        to.continueSound = true;
        changeScene(to);
    } else {
        if (info && info->keep != 0 && info->keep != 1 && info->keep != 2) {
            KROL_FALLBACK("chunk.inventory.keep_kind", info->name + " keep " + std::to_string(info->keep) + " scene " + std::to_string(info->scene));
        }
        setHeldItem(item);
    }
    log("inventory: took " + (info ? info->name : std::to_string(item)));
}

}  // namespace krol::game
