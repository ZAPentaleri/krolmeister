// Part of the Krolmeister Project (2019-2026).

// Fingers on a touch screen, turned into the mouse the games expect (DD-014).
//
// The engine knows only a pointer with two buttons. This class takes raw
// touches and a description of the screen, and works out where that pointer
// is and which buttons are down:
//
//   - a tap on game content clicks there; press, move, release is a drag;
//   - two fingers together on game content is a right click midway between;
//   - a steering pad moves the pointer without a finger covering it, as a
//     trackpad, an absolute pad, or a thumbstick;
//   - two mouse-button areas hold the left or right button down.
//
// It has no platform code. The platform passes touches in, calls tick() once a
// frame, and hands the result to Engine::pointer().
#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace krol::input {

struct Box {
    float left = 0, top = 0, right = 0, bottom = 0;
    bool contains(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
    bool empty() const { return right <= left || bottom <= top; }
    float width() const { return right - left; }
    float height() const { return bottom - top; }
};

// A part of the screen showing game content, and the game pixels it stands for.
// The exact replica of a game has one, covering the whole picture; a rearranged
// layout may have several.
struct ContentArea {
    Box screen;
    Box game;
};

enum class PadMode {
    Trackpad,  // the pointer moves as far as the finger moves, from where it was
    Absolute,  // the pad stands for the whole game picture
    Stick,     // the further from the middle, the faster the pointer travels
};

struct TouchSettings {
    PadMode mode = PadMode::Trackpad;
    float trackpadSpeed = 1.5f;      // pointer travel for one unit of finger travel
    float stickTopSpeed = 500.0f;    // game pixels a second at full deflection
    float stickDeadZone = 0.15f;     // share of the stick's reach that does nothing
    uint32_t twoFingerMs = 120;      // a second finger within this time of the first makes a two-finger tap
    float slop = 12.0f;              // screen pixels a finger may wander and still count as a tap
};

enum class TouchAction { Down, Move, Up, Cancel };

class TouchPointer {
public:
    enum : uint32_t { kLeft = 1, kRight = 2 };

    // The screen as it is laid out now. Any of the three control boxes may be empty.
    void setLayout(std::vector<ContentArea> content, Box pad, Box leftButton, Box rightButton);
    void setSettings(const TouchSettings& settings) { settings_ = settings; }
    const TouchSettings& settings() const { return settings_; }

    // One finger's news. Positions are in screen pixels, times in milliseconds.
    void touch(int id, TouchAction action, float x, float y, uint32_t timeMs);
    // Once a frame: lets time-dependent things happen (the thumbstick, a press
    // held long enough to become a drag, the release that ends a click).
    void tick(uint32_t timeMs);

    // A part of the game picture the pointer is held to (the game holding its pointer, as games 12 to 15 do during a
    // conversation; see Engine::pointerHold), in game pixels, every edge included. While it is on, a finger landing on
    // game content outside it is ignored and, with clampPointer, the pointer is kept inside it (the pads' pointer too).
    void setHold(bool on, Box area, bool clampPointer) {
        holding_ = on;
        hold_ = area;
        holdClamp_ = on && clampPointer;
        if (holdClamp_) clampToGame();
    }

    // Puts the pointer somewhere, as when a real mouse has moved it.
    void setPosition(float x, float y) {
        x_ = x;
        y_ = y;
        clampToGame();
    }

    // The pointer, in game pixels, and the buttons held.
    int32_t x() const { return int32_t(x_); }
    int32_t y() const { return int32_t(y_); }
    uint32_t buttons() const;
    // True once after anything moved or pressed the pointer, for the timer that hides it.
    bool takeUsed();

    // For drawing the pad: how far the stick is pushed (-1 to 1 each way), and
    // where the pointer is as a share of the game picture (0 to 1).
    float stickX() const { return stickX_; }
    float stickY() const { return stickY_; }
    float shareX() const;
    float shareY() const;

private:
    enum class Role { Content, Pad, LeftButton, RightButton, Ignored };
    struct Finger {
        Role role = Role::Ignored;
        float startX = 0, startY = 0, x = 0, y = 0;
        float gameX = 0, gameY = 0;  // where it landed on game content, in game pixels
        uint32_t downMs = 0;
        bool wandered = false;  // moved further than a tap allows
    };

    bool toGame(float sx, float sy, float& gx, float& gy) const;
    void padToPoint(float x, float y);  // the absolute pad: the pointer put at the point the finger stands for
    void clampToGame();
    void arrive(float gx, float gy);
    void click(uint32_t button);
    int count(Role role) const;

    std::vector<ContentArea> content_;
    Box pad_, leftButton_, rightButton_;
    Box gameBounds_;
    bool holding_ = false, holdClamp_ = false;  // (see setHold)
    Box hold_;
    TouchSettings settings_;
    std::map<int, Finger> fingers_;

    float x_ = 0, y_ = 0;
    bool used_ = false;
    uint32_t nowMs_ = 0, lastTickMs_ = 0;

    // The finger on game content that is steering, if any, and what it has become.
    int contentFinger_ = -1;
    bool dragging_ = false;      // the left button is down under that finger
    // A finger that wandered into a drag presses where it landed: 1 until a frame has shown the press there, 2 for
    // that frame; the pointer then goes to where the finger is now (heldX_, heldY_). See tick.
    int pressAtLanding_ = 0;
    float heldX_ = 0, heldY_ = 0;
    bool twoFinger_ = false;     // a second finger joined in time: waiting to see if it is a tap
    bool twoFingerSpoiled_ = false;
    float midX_ = 0, midY_ = 0;
    int padFinger_ = -1;
    // Where the pointer was at each recent moment of the pad finger's travel on the absolute pad (time, x, y):
    // a finger rolls as it lifts, and the pointer is put back to where it rested just before (see kLiftBackMs).
    struct Trail {
        uint32_t timeMs;
        float x, y;
    };
    std::vector<Trail> padTrail_;
    float stickX_ = 0, stickY_ = 0;

    // A pointer put at a finger's point then settles one small step beside it on the next frame (arriveX_), the way a
    // mouse never lands on a point without moving across it: a game that tells which thing is under the pointer from
    // the place it last moved from then hears a move from the finger's point. The step is two game pixels, enough to
    // reach the next point of a picture drawn larger than its own size. Clicks wait until the step is made.
    static constexpr float kSettleStep = 2;
    bool arriving_ = false;
    float arriveX_ = 0;

    // A click is the button held for a couple of frames, then let go.
    uint32_t pulseButton_ = 0;
    int pulseTicks_ = 0;
    std::vector<uint32_t> queuedClicks_;
};

}  // namespace krol::input
