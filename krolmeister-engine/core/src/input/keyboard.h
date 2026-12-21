// Part of the Krolmeister Project (2019-2026).
// The keyboard, the same for every platform (DD-019, DD-020): a platform hands over each key going down or up, by
// the number Windows gives it (the original games know keys so), with the character it types if any, and the
// characters an on-screen keyboard or an input method types; this turns them into what each engine takes.
//
//   The earlier games' engine takes typed characters (Latin-1, 8 for rubbing out, 13 for Enter), only those the
//   place being typed into takes, and the four arrow keys.
//   The Lua engine takes every key by its number, going down and up, and typed text ("\b" and "\n" within it).
//
// Turning a platform's own numbers for keys into Windows ones stays with each platform, as do controls of a
// platform's own interface that keys stand for (the Android app's modern view, for one).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace krol::game {
class Engine;
}

namespace krol::input {

// Some keys by their Windows numbers. (Letters are their capitals, 65 to 90; figures 48 to 57; F1 to F12 are 112
// to 123.)
enum WindowsKey : int {
    kBackspace = 8,
    kTab = 9,
    kEnter = 13,
    kShift = 16,
    kControl = 17,
    kEscape = 27,
    kSpace = 32,
    kLeft = 37,
    kUp = 38,
    kRight = 39,
    kDown = 40,
};

struct KeyAction {
    enum Kind { Key, Text } kind = Key;
    int code = 0;      // Key: the Windows number
    bool down = false;  // Key: going down, or coming up
    std::string text;   // Text: what was typed, in UTF-8 ("\b" rubs out, "\n" is Enter)
};

class Keyboard {
public:
    // A key going down or up, and the character it types going down (0 if none: a letter key with Ctrl held,
    // a function key). Backspace and Enter type "\b" and "\n" whatever the platform says they type.
    void key(int code, bool down, uint32_t character = 0);
    // A character typed by other means (an input method, an on-screen keyboard): 8 rubs out, 13 is Enter.
    void character(uint32_t c);
    // Text typed by other means, in UTF-8.
    void text(const std::string& utf8);

    // The window lost the focus or the game paused: every key still down is let go (a key going up for each, queued
    // as any other), so that a key whose release the platform never reports is not left held.
    void releaseAll();

    // What has come in since last taken, in order.
    std::vector<KeyAction> take();

private:
    std::vector<KeyAction> queued_;
    std::vector<int> held_;  // keys down now, in the order pressed
};

// Hands what came in to a game of the earlier kind. Gives true if a typed character was refused while the game
// wanted typing (the place being typed into does not take it): a platform may then offer a keyboard that can.
#if KROL_EMULATION
bool deliver(game::Engine& engine, const std::vector<KeyAction>& actions);
#endif

}  // namespace krol::input
