// Part of the Krolmeister Project (2019-2026).
// What the makers' cheat sheet and the title's launcher share in drawing a dialog of their own: its controls'
// kinds, the sheet's colors, a frame's lines, whether a control is shown, and where a page's controls go.
#pragma once

#include "../engine.h"

namespace krol::game {

enum DialogKind : uint8_t { kStatic, kPush, kCheck, kRadio, kGroup, kEdit, kListBox, kCombo, kSpin };

constexpr uint32_t kSheetGround = 0xFF182C30, kSheetBar = 0xFF24424A, kSheetBox = 0xFF3C4648, kSheetLit = 0xFF5A787E,
                   kSheetLine = 0xFFC8D2D2, kSheetText = 0xFFFFFFFF;

inline uint32_t argbColor(uint32_t argb) { return rgb(uint8_t(argb >> 16), uint8_t(argb >> 8), uint8_t(argb)); }

// A rectangle's edge, a pixel wide inside it, drawn in a color (as argbColor takes it).
inline void frameLines(Surface& out, const Rect& r, uint32_t color) {
    fill(out, Rect{r.left, r.top, r.right, r.top + 1}, argbColor(color));
    fill(out, Rect{r.left, r.bottom - 1, r.right, r.bottom}, argbColor(color));
    fill(out, Rect{r.left, r.top, r.left + 1, r.bottom}, argbColor(color));
    fill(out, Rect{r.right - 1, r.top, r.right, r.bottom}, argbColor(color));
}

// (A control whose dialog style lacks the visible mark is not shown, as Windows does; only game 16's Values page has
// such controls (its nine float boxes), and game 16 never shows them.)
template <class Control>
inline bool devVisible(const Control& c) { return (c.style & 0x10000000) != 0; }

// Where a page's controls go: the dialog's units (horizontally a quarter, vertically an eighth of the 8-point font's
// letter, taken as 6 by 13 pixels) shrunk to fit.
struct SheetLayout {
    Rect frame, tabs, page, ok, cancel, message;
    double sx = 1.5, sy = 1.625;
    Rect place(const Rect& at) const {
        return Rect{page.left + int32_t(at.left * sx), page.top + int32_t(at.top * sy), page.left + int32_t(at.right * sx),
                    page.top + int32_t(at.bottom * sy)};
    }
};

}  // namespace krol::game
