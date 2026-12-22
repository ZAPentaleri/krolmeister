// Part of the Krolmeister Project (2019-2026).
// The typefaces the Lua games' text is drawn in. Those games ask Windows for typefaces by name and carry
// none; the ones they name cannot be shipped, so each has an open stand-in (the project's choice), kept
// in third_party/fonts with its license:
//
//   Verdana              DejaVu Sans
//   Tahoma               Wine's Tahoma (italic: DejaVu Sans Condensed Oblique)
//   Arial                Arimo
//   Courier, Courier New TeX Gyre Cursor
//
// A platform gives LuaGame each file under its kind (LuaGame::setFont): the family the game names, in
// small letters, then "-bold", "-italic" or "-bolditalic" for those styles.
#pragma once

namespace krol::lua {

// A stand-in does not run to the same width as the face it stands for, so lines would break in other places
// than the original's. Each has a figure its letters' widths are multiplied by: the width of a passage of plain
// English set in the named face over its width in the stand-in, both at the same height of line (measured from
// the two typefaces' own tables; Arimo and Wine's Tahoma are made to their faces' widths, so their figure is one).
struct StandInFont {
    const char* kind;
    const char* file;  // within third_party/fonts
    double width;      // see above
};

inline constexpr StandInFont kStandInFonts[] = {
    {"verdana", "dejavu/DejaVuSans.ttf", 0.966},
    {"verdana-bold", "dejavu/DejaVuSans-Bold.ttf", 0.955},
    {"verdana-italic", "dejavu/DejaVuSans-Oblique.ttf", 0.966},
    {"verdana-bolditalic", "dejavu/DejaVuSans-BoldOblique.ttf", 0.955},
    {"tahoma", "wine-tahoma/tahoma.ttf", 1.0},
    {"tahoma-bold", "wine-tahoma/tahomabd.ttf", 1.0},
    {"tahoma-italic", "dejavu/DejaVuSansCondensed-Oblique.ttf", 0.944},
    {"tahoma-bolditalic", "dejavu/DejaVuSansCondensed-BoldOblique.ttf", 0.952},
    {"arial", "arimo/Arimo-Regular.ttf", 1.0},
    {"arial-bold", "arimo/Arimo-Bold.ttf", 1.0},
    {"arial-italic", "arimo/Arimo-Italic.ttf", 1.0},
    {"arial-bolditalic", "arimo/Arimo-BoldItalic.ttf", 1.0},
    {"courier", "tex-gyre-cursor/texgyrecursor-regular.otf", 1.059},
    {"courier-bold", "tex-gyre-cursor/texgyrecursor-bold.otf", 1.19},
    {"courier-italic", "tex-gyre-cursor/texgyrecursor-italic.otf", 1.059},
    {"courier-bolditalic", "tex-gyre-cursor/texgyrecursor-bolditalic.otf", 1.19},
};

// The figure for a kind of face (one if it is not listed).
inline double standInWidth(const char* kind) {
    for (const StandInFont& f : kStandInFonts) {
        const char* a = f.kind;
        const char* b = kind;
        while (*a && *a == *b) ++a, ++b;
        if (!*a && !*b) return f.width;
    }
    return 1.0;
}

}  // namespace krol::lua
