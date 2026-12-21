// Part of the Krolmeister Project (2019-2026).
// The chunk engine's cheat menus, in three parts: game 18's Flags, Variables and Timers sheet (first),
// the cheat key and cheat menu of games 17 and 18, and the makers' cheat sheet of games 1 to 16.
//
// Game 18's Flags, Variables and Timers sheet: the makers' cheat menu's three tabs open a window of the original's
// own there (a Windows property sheet), which cannot be shown as such; Krolmeister draws a sheet of its own
// in its place (DD-040), with the original's wording where it is generic. As the original's,
// it shows every flag (by its name in the game's flag table), every variable and every timer, takes changes, and
// carries them out on Apply or OK; Cancel and Escape drop them.

#include "../engine.h"
#include "engine_internal.h"
#include "dialog_sheet.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace krol::game {

// ── dialogs as the system keeps them: their parts and their standard keys 

// A dialog resource as Windows keeps it (the plain form or the extended one): its title, its size in dialog units, and
// each control's number, kind, style, words (the "&" marks of a key dropped) and place.
bool Engine::parseDialog(const std::string& b, DialogPage& page) {
    const auto u16 = [&](size_t o) -> uint32_t { return o + 2 <= b.size() ? uint32_t(uint8_t(b[o]) | (uint8_t(b[o + 1]) << 8)) : 0u; };
    const auto u32 = [&](size_t o) -> uint32_t { return u16(o) | (u16(o + 2) << 16); };
    const auto s16 = [&](size_t o) { return int32_t(int16_t(uint16_t(u16(o)))); };
    const auto field = [&](size_t& o, int32_t& ordinal) {
        std::string text;
        ordinal = -1;
        if (u16(o) == 0xFFFF) {
            ordinal = int32_t(u16(o + 2));
            o += 4;
            return text;
        }
        while (o + 2 <= b.size() && u16(o) != 0) {
            const uint32_t c = u16(o);
            text += c < 256 ? char(c) : '?';
            o += 2;
        }
        o += 2;
        return text;
    };
    if (b.size() < 26) return false;
    const bool extended = u16(2) == 0xFFFF;
    size_t o = extended ? 26 : 18;
    const uint32_t style = extended ? u32(12) : u32(0);
    const uint32_t count = extended ? u16(16) : u16(8);
    page.width = extended ? s16(22) : s16(14);
    page.height = extended ? s16(24) : s16(16);
    int32_t ordinal = -1;
    field(o, ordinal);  // the menu
    field(o, ordinal);  // the class
    page.title = field(o, ordinal);
    if (style & 0x40) {  // a font named
        o += extended ? 6 : 2;
        field(o, ordinal);
    }
    for (uint32_t i = 0; i < count && o < b.size(); ++i) {
        o = (o + 3) & ~size_t(3);
        DialogControl c;
        int32_t x, y, w, h;
        if (extended) {
            c.style = u32(o + 8);
            x = s16(o + 12), y = s16(o + 14), w = s16(o + 16), h = s16(o + 18);
            c.id = uint16_t(u32(o + 20));
            o += 24;
        } else {
            c.style = u32(o);
            x = s16(o + 8), y = s16(o + 10), w = s16(o + 12), h = s16(o + 14);
            c.id = uint16_t(u16(o + 16));
            o += 18;
        }
        int32_t atom = -1, textOrdinal = -1;
        const std::string kind = field(o, atom);
        const std::string words = field(o, textOrdinal);
        o += 2 + u16(o);
        c.at = Rect{x, y, x + w, y + h};
        const uint32_t button = c.style & 0xF;
        if (atom == 0x80) {
            c.kind = button == 7 ? kGroup : (button == 2 || button == 3 || button == 5 || button == 6) ? kCheck
                     : (button == 4 || button == 9) ? kRadio : kPush;
        } else if (atom == 0x81) {
            c.kind = kEdit;
        } else if (atom == 0x83) {
            c.kind = kListBox;
        } else if (atom == 0x85) {
            c.kind = kCombo;
        } else if (lowerAscii(kind) == "msctls_updown32") {
            c.kind = kSpin;
        } else {
            c.kind = kStatic;
        }
        for (size_t k = 0; k < words.size(); ++k) {
            if (words[k] == '&' && k + 1 < words.size() && words[k + 1] != '&') continue;
            c.text += words[k];
        }
        page.controls.push_back(c);
    }
    return true;
}

// ── a dialog's standard keys ──
// The keys the system's dialog manager gives a dialog a program runs modally, by what the dialog's template says (as
// for the launcher, game V01): the focus starts on the first control marked a tab stop (the dialog's
// set-up asking for the system's focus); Tab moves it to the next such control, visible and not disabled, in the
// template's order (Shift+Tab back), going round; a push button with the focus is drawn as the default and Enter, going
// down, presses it, else Enter presses the template's default button (none: OK, number 1); the space bar going down
// holds the focused push button in and coming up presses it (a focus move lets it out); Escape, going down, gives
// Cancel (number 2) whether or not the dialog has such a button. A press of the pointer on a push
// button gives it the focus.
// The result is the command given (the button's number), or 0.
namespace {
bool dialogTabStop(uint32_t style) {
    return (style & 0x10000000) != 0 && (style & 0x08000000) == 0 && (style & 0x00010000) != 0;
}
}  // namespace

void Engine::dialogFocusFirst(const DialogPage& page, DialogFocus& f) {
    f = DialogFocus{};
    for (const DialogControl& c : page.controls) {
        if (dialogTabStop(c.style)) {
            f.focus = c.id;
            return;
        }
    }
}

uint16_t Engine::dialogDefaultButton(const DialogPage& page, const DialogFocus& f) {
    for (const DialogControl& c : page.controls) {
        if (c.id == f.focus && c.kind == kPush) return c.id;
    }
    for (const DialogControl& c : page.controls) {
        if (c.kind == kPush && (c.style & 0xF) == 1) return c.id;
    }
    return 1;
}

uint16_t Engine::dialogKey(const DialogPage& page, DialogFocus& f, int code, bool down, bool shift) {
    const DialogControl* focused = nullptr;
    for (const DialogControl& c : page.controls) {
        if (c.id == f.focus) focused = &c;
    }
    if (code == 9 && down) {
        f.spaceHeld = 0;
        const size_t n = page.controls.size();
        size_t at = n;
        for (size_t i = 0; i < n; ++i) {
            if (&page.controls[i] == focused) at = i;
        }
        for (size_t step = 1; step <= n; ++step) {
            const size_t i = at == n ? (shift ? n - step : step - 1) : (shift ? (at + n - step) % n : (at + step) % n);
            if (dialogTabStop(page.controls[i].style)) {
                f.focus = page.controls[i].id;
                break;
            }
        }
        return 0;
    }
    // (The arrow keys, as Windows documents its dialog manager's group move: the dialog's keys are the system's,
    // a value outside the title's files, so settled by DD-046 to take the system's documented standard behavior:
    // left and up the push button before the focused one, right and down the one after, in the
    // dialog's order, going round; a dialog of one group, as the launcher's is.)
    if (code >= 37 && code <= 40 && down) {
        f.spaceHeld = 0;
        std::vector<size_t> buttons;
        size_t at = page.controls.size();
        for (size_t i = 0; i < page.controls.size(); ++i) {
            if (page.controls[i].kind != kPush) continue;
            if (&page.controls[i] == focused) at = buttons.size();
            buttons.push_back(i);
        }
        if (buttons.empty()) return 0;
        const size_t n = buttons.size();
        const bool back = code == 37 || code == 38;
        const size_t next = at >= n ? (back ? n - 1 : 0) : (back ? (at + n - 1) % n : (at + 1) % n);
        f.focus = page.controls[buttons[next]].id;
        return 0;
    }
    if (code == 13 && down) return dialogDefaultButton(page, f);
    if (code == 27 && down) return 2;
    if (code == 32 && focused && focused->kind == kPush) {
        if (down) {
            f.spaceHeld = focused->id;
            return 0;
        }
        const bool held = f.spaceHeld == focused->id;
        f.spaceHeld = 0;
        return held ? focused->id : 0;
    }
    return 0;
}

}  // namespace krol::game
