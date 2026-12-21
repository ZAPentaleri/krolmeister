// Part of the Krolmeister Project (2019-2026).

#include "touch.h"

#include <algorithm>
#include <cmath>

namespace krol::input {

namespace {

constexpr int kPulseTicks = 2;  // frames a click's button stays down, so the engine is sure to see it

float clampTo(float v, float low, float high) { return std::max(low, std::min(v, high)); }

}  // namespace

void TouchPointer::setLayout(std::vector<ContentArea> content, Box pad, Box leftButton, Box rightButton) {
    content_ = std::move(content);
    pad_ = pad;
    leftButton_ = leftButton;
    rightButton_ = rightButton;
    gameBounds_ = Box{};
    for (const ContentArea& a : content_) {
        if (gameBounds_.empty()) {
            gameBounds_ = a.game;
        } else {
            gameBounds_.left = std::min(gameBounds_.left, a.game.left);
            gameBounds_.top = std::min(gameBounds_.top, a.game.top);
            gameBounds_.right = std::max(gameBounds_.right, a.game.right);
            gameBounds_.bottom = std::max(gameBounds_.bottom, a.game.bottom);
        }
    }
    clampToGame();
}

bool TouchPointer::toGame(float sx, float sy, float& gx, float& gy) const {
    for (const ContentArea& a : content_) {
        if (!a.screen.contains(sx, sy) || a.screen.empty()) continue;
        gx = a.game.left + (sx - a.screen.left) * a.game.width() / a.screen.width();
        gy = a.game.top + (sy - a.screen.top) * a.game.height() / a.screen.height();
        return true;
    }
    return false;
}

void TouchPointer::padToPoint(float x, float y) {
    // The absolute pad stands for the whole picture, or, while the pointer is held to a part of it, for that part.
    const float sx = (x - pad_.left) / pad_.width(), sy = (y - pad_.top) / pad_.height();
    if (holdClamp_) {
        x_ = hold_.left + sx * (hold_.right - hold_.left);
        y_ = hold_.top + sy * (hold_.bottom - hold_.top);
    } else {
        x_ = gameBounds_.left + sx * gameBounds_.width();
        y_ = gameBounds_.top + sy * gameBounds_.height();
    }
}

void TouchPointer::clampToGame() {
    if (gameBounds_.empty()) return;
    x_ = clampTo(x_, gameBounds_.left, gameBounds_.right - 1);
    y_ = clampTo(y_, gameBounds_.top, gameBounds_.bottom - 1);
    if (holdClamp_) {
        x_ = clampTo(x_, hold_.left, hold_.right);
        y_ = clampTo(y_, hold_.top, hold_.bottom);
    }
}

int TouchPointer::count(Role role) const {
    int n = 0;
    for (const auto& [id, f] : fingers_) n += f.role == role ? 1 : 0;
    return n;
}

void TouchPointer::arrive(float gx, float gy) {
    x_ = gx;
    y_ = gy;
    clampToGame();
    const float from = x_;
    for (const float step : {kSettleStep, -kSettleStep}) {
        x_ = from + step;
        clampToGame();
        arriveX_ = x_;
        if (int32_t(arriveX_) != int32_t(from)) break;
    }
    x_ = from;
    arriving_ = int32_t(arriveX_) != int32_t(from);
}

void TouchPointer::click(uint32_t button) {
    if (arriving_ || pulseTicks_ > 0 || !queuedClicks_.empty()) {
        queuedClicks_.push_back(button);
    } else {
        pulseButton_ = button;
        pulseTicks_ = kPulseTicks;
    }
}

uint32_t TouchPointer::buttons() const {
    uint32_t held = pulseTicks_ > 0 ? pulseButton_ : 0;
    if (dragging_) held |= kLeft;
    if (count(Role::LeftButton) > 0) held |= kLeft;
    if (count(Role::RightButton) > 0) held |= kRight;
    return held;
}

bool TouchPointer::takeUsed() {
    const bool was = used_;
    used_ = false;
    return was;
}

float TouchPointer::shareX() const {
    return gameBounds_.empty() ? 0 : (x_ - gameBounds_.left) / gameBounds_.width();
}

float TouchPointer::shareY() const {
    return gameBounds_.empty() ? 0 : (y_ - gameBounds_.top) / gameBounds_.height();
}

// How far back the pointer is put when a finger lifts from the absolute pad: long enough to cover the roll of
// a lifting finger, short enough that a deliberate last movement is kept.
static constexpr uint32_t kLiftBackMs = 80;

void TouchPointer::touch(int id, TouchAction action, float x, float y, uint32_t timeMs) {
    nowMs_ = timeMs;
    used_ = true;

    if (action == TouchAction::Down) {
        Finger f;
        f.startX = f.x = x;
        f.startY = f.y = y;
        f.downMs = timeMs;
        float gx = 0, gy = 0;
        if (leftButton_.contains(x, y)) {
            f.role = Role::LeftButton;
        } else if (rightButton_.contains(x, y)) {
            f.role = Role::RightButton;
        } else if (pad_.contains(x, y)) {
            // The first finger to land steers; a pad finger arriving while one is on the picture is ignored.
            if (padFinger_ == -1 && contentFinger_ == -1) {
                f.role = Role::Pad;
                padFinger_ = id;
                if (settings_.mode == PadMode::Absolute && !gameBounds_.empty()) {
                    padToPoint(x, y);
                    clampToGame();
                    padTrail_.clear();
                    padTrail_.push_back({timeMs, x_, y_});
                }
            }
        } else if (toGame(x, y, gx, gy) &&
                   !(holding_ && (gx < hold_.left || gx > hold_.right || gy < hold_.top || gy > hold_.bottom))) {
            // (A finger landing outside the part the pointer is held to is ignored: see setHold.)
            if (contentFinger_ == -1 && padFinger_ == -1) {
                f.role = Role::Content;
                contentFinger_ = id;
                dragging_ = twoFinger_ = twoFingerSpoiled_ = false;
                pressAtLanding_ = 0;
                f.gameX = gx;  // the pointer goes to the finger at once; the button waits (see tick)
                f.gameY = gy;
                arrive(gx, gy);
            } else if (contentFinger_ != -1 && !dragging_ && !twoFinger_) {
                // A second finger: a two-finger tap if it came soon enough and the first has stayed put.
                const Finger& first = fingers_[contentFinger_];
                f.role = Role::Content;
                if (timeMs - first.downMs <= settings_.twoFingerMs && !first.wandered) {
                    twoFinger_ = true;
                    float fx = 0, fy = 0;
                    toGame(first.x, first.y, fx, fy);
                    midX_ = (fx + gx) / 2;
                    midY_ = (fy + gy) / 2;
                } else {
                    f.role = Role::Ignored;
                }
            }
        }
        fingers_[id] = f;
        return;
    }

    auto it = fingers_.find(id);
    if (it == fingers_.end()) return;
    Finger& f = it->second;
    const float dx = x - f.x, dy = y - f.y;
    f.x = x;
    f.y = y;
    if (std::hypot(x - f.startX, y - f.startY) > settings_.slop) f.wandered = true;

    if (action == TouchAction::Move) {
        if (f.role == Role::Content) {
            if (twoFinger_) {
                if (f.wandered) twoFingerSpoiled_ = true;
            } else if (id == contentFinger_) {
                // Once it has wandered it is a drag: the button goes down where the finger landed, as a mouse's would
                // before it moved (a scroll bar's thumb, an item taken up), and the pointer follows from the next
                // frame on (see tick).
                if (f.wandered && !dragging_) {
                    dragging_ = true;
                    pressAtLanding_ = 1;
                    heldX_ = x_ = f.gameX;
                    heldY_ = y_ = f.gameY;
                    if (holdClamp_) clampToGame();
                }
                float gx = 0, gy = 0;
                if (toGame(x, y, gx, gy)) {
                    if (pressAtLanding_ != 0) {
                        heldX_ = gx;
                        heldY_ = gy;
                    } else {
                        x_ = gx;
                        y_ = gy;
                        if (holdClamp_) clampToGame();  // (a drag kept inside the part the pointer is held to)
                    }
                }
            }
        } else if (f.role == Role::Pad && id == padFinger_) {
            if (settings_.mode == PadMode::Trackpad && !content_.empty()) {
                // Finger travel is in screen pixels; the pointer's is in game pixels.
                const ContentArea& a = content_.front();
                const float scale = a.screen.empty() ? 1 : a.game.width() / a.screen.width();
                x_ += dx * scale * settings_.trackpadSpeed;
                y_ += dy * scale * settings_.trackpadSpeed;
            } else if (settings_.mode == PadMode::Absolute && !gameBounds_.empty()) {
                padToPoint(x, y);
            } else if (settings_.mode == PadMode::Stick) {
                const float reach = std::min(pad_.width(), pad_.height()) / 2;
                float sx = (x - (pad_.left + pad_.right) / 2) / reach, sy = (y - (pad_.top + pad_.bottom) / 2) / reach;
                const float length = std::hypot(sx, sy);
                if (length > 1) {
                    sx /= length;
                    sy /= length;
                }
                stickX_ = sx;
                stickY_ = sy;
            }
            clampToGame();
            if (settings_.mode == PadMode::Absolute) {
                padTrail_.push_back({timeMs, x_, y_});
                while (padTrail_.size() > 1 && timeMs - padTrail_[1].timeMs > kLiftBackMs) padTrail_.erase(padTrail_.begin());
            }
        }
        return;
    }

    // Up or Cancel.
    const Role role = f.role;
    const bool wandered = f.wandered;
    fingers_.erase(it);
    if (role == Role::Pad && id == padFinger_) {
        // On the absolute pad a small thing (one reply among several, say) is a millimetre or two of the pad, and
        // a finger rolls about that far as it lifts: the pointer goes back to where it was a moment before the
        // lift, which is where the finger was resting. (The trail's first entry is the latest one at least that
        // long ago.)
        if (settings_.mode == PadMode::Absolute && !padTrail_.empty() && timeMs - padTrail_.front().timeMs >= kLiftBackMs) {
            x_ = padTrail_.front().x;
            y_ = padTrail_.front().y;
        }
        padTrail_.clear();
        padFinger_ = -1;
        stickX_ = stickY_ = 0;
        return;
    }
    if (role != Role::Content) return;
    if (twoFinger_) {
        if (wandered) twoFingerSpoiled_ = true;
        if (count(Role::Content) > 0) return;  // wait for the other finger
        if (!twoFingerSpoiled_ && action == TouchAction::Up) {
            arrive(midX_, midY_);
            click(kRight);
        }
        twoFinger_ = twoFingerSpoiled_ = false;
        contentFinger_ = -1;
        return;
    }
    if (id != contentFinger_) return;
    contentFinger_ = -1;
    if (pressAtLanding_ != 0) {
        // (Lifted before the pointer followed: it goes to where the finger lifted.)
        pressAtLanding_ = 0;
        x_ = heldX_;
        y_ = heldY_;
        clampToGame();
    }
    if (dragging_) {
        dragging_ = false;  // the drag ends where the finger lifted
    } else if (action == TouchAction::Up) {
        click(kLeft);       // a tap that never became a drag
    }
}

void TouchPointer::tick(uint32_t timeMs) {
    const uint32_t passed = lastTickMs_ == 0 || timeMs < lastTickMs_ ? 0 : std::min<uint32_t>(timeMs - lastTickMs_, 250);
    lastTickMs_ = timeMs;
    nowMs_ = timeMs;

    // The pointer's settling step beside a finger's point, unless a drag has already taken it to where it landed. A
    // click waiting for it starts on the next frame, after the game has seen the step.
    bool arrivedNow = false;
    if (arriving_) {
        arriving_ = false;
        arrivedNow = true;
        if (!dragging_ && pressAtLanding_ == 0) {
            x_ = arriveX_;
            clampToGame();
        }
    }

    // A click in progress, and any waiting behind it.
    if (pulseTicks_ > 0) {
        --pulseTicks_;
    } else if (!queuedClicks_.empty() && !arrivedNow) {
        pulseButton_ = queuedClicks_.front();
        queuedClicks_.erase(queuedClicks_.begin());
        pulseTicks_ = kPulseTicks;
    }

    // A drag's press shown at the finger's landing for one frame; then the pointer goes to the finger.
    if (pressAtLanding_ == 1) {
        pressAtLanding_ = 2;
    } else if (pressAtLanding_ == 2) {
        pressAtLanding_ = 0;
        x_ = heldX_;
        y_ = heldY_;
        clampToGame();
    }

    // A finger held on the picture long enough, alone, is a press: the button goes down.
    if (contentFinger_ != -1 && !dragging_ && !twoFinger_) {
        auto it = fingers_.find(contentFinger_);
        if (it != fingers_.end() && timeMs - it->second.downMs > settings_.twoFingerMs) dragging_ = true;
    }

    // The thumbstick moves the pointer for as long as it is held over.
    if (padFinger_ != -1 && settings_.mode == PadMode::Stick && passed > 0) {
        const float length = std::hypot(stickX_, stickY_);
        if (length > settings_.stickDeadZone) {
            // Speed grows with the square of the push, for fine control near the middle.
            const float push = (length - settings_.stickDeadZone) / (1 - settings_.stickDeadZone);
            const float speed = settings_.stickTopSpeed * push * push * float(passed) / 1000.0f;
            x_ += stickX_ / length * speed;
            y_ += stickY_ / length * speed;
            clampToGame();
            used_ = true;
        }
    }
}

}  // namespace krol::input
