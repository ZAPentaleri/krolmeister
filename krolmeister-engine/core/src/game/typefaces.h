// Part of the Krolmeister Project (2019-2026).
// Text set in TrueType faces: the typefaces the later games ask Windows for by name. Those games carry none, and the
// ones they name cannot be shipped, so each kind of face has an open stand-in (src/game/fonts.h lists them), which a
// platform hands over as a file (Typefaces::set). Used by the Lua games and by the panels of
// game 16.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../base/bytes.h"
#include "gfx.h"

namespace krol::game {

// The character Windows-1252 gives a byte (0x80 to 0x9F its own table, the rest their own values).
int ansiCharacter(uint8_t byte);

// How letters are drawn: the player's text setting (DD-033).
enum class TextLook {
    original,  // as the game draws them (see Typefaces::d3dxFonts)
    smoothed,  // gray-edged at every height
    native,    // as the game draws them, each also kept with the picture it is drawn into, to be drawn again at the
               // resolution of the screen it is shown on (native_text.h); laid out as at the game's own resolution
};

class Typefaces {
public:
    Typefaces();
    ~Typefaces();
    Typefaces(const Typefaces&) = delete;
    Typefaces& operator=(const Typefaces&) = delete;

    // A face for a kind: the family named, in small letters, then "-bold", "-italic" or "-bolditalic". False if
    // the file could not be read as a typeface.
    bool set(const std::string& kind, Bytes file);
    bool any() const;
    // (Games 16 to 18: a text's bytes are widened by the system's ANSI code
    // page, each byte one character. Krolmeister's choice, on every platform: Windows-1252, the page of the systems
    // the English releases were made for.) Unset, a text is UTF-8 where it is proper UTF-8, else Latin-1.
    void ansiPage(bool on) { ansi_ = on; }
    // On, letters are drawn as d3dx9's fonts have Windows draw them: gray-edged at the heights listed for the face
    // (kGrayEdged in typefaces.cpp), else hard-edged. Either way a letter is grid-fitted first (hinter.h) unless the
    // look is smoothed; a letter that cannot be fitted is drawn from the unfitted outline, where hard edges keep a stroke
    // about a point thick that falls across two rows or columns (t's bar, a thin stem) at its strongest point. Off
    // unless set; set for games 16 to 18 in Engine::loadPanels and for the Lua games in LuaGame::LuaGame.
    void d3dxFonts(bool on) { d3dx_ = on; }
    // On, wrapped text breaks as the games' interface library breaks a text control's words: a line may end after a
    // space or a hyphen, and a character that takes the line, its trailing spaces counted, past the room (the
    // rectangle's width less one point) moves the line's end back to the last such place before it, so a space or
    // hyphen that does not fit goes to the next line; a word with no such place before it stays on its line. Off unless
    // set; set with d3dxFonts for the Lua games that draw with D3DX fonts.
    void libraryBreaks(bool on) { libraryBreaks_ = on; }
    // The player's text setting (see TextLook): smoothed, every letter is drawn gray-edged at every height, whatever
    // the rule above; native, as the original look, each letter also kept with the picture (Surface::letters). The
    // original look unless set.
    void look(TextLook look) { look_ = look; }
    TextLook look() const { return look_; }
    // (Games 17 and 18: text handed to their library as narrow text is drawn by the D3DX
    // font's DrawTextA, which widens it by the code page of the font's character set, and both libraries make every
    // font with the Cyrillic set; so, while one of these is alive with on, an ansiPage text's bytes above 127 are
    // Windows-1251's characters: the quiz's boxes, Scopa's numbers.)
    class Narrow {
    public:
        Narrow(const Typefaces& faces, bool on) : faces_(faces), was_(faces.cyrillic_) { faces.cyrillic_ = was_ || on; }
        ~Narrow() { faces_.cyrillic_ = was_; }
        Narrow(const Narrow&) = delete;
        Narrow& operator=(const Narrow&) = delete;

    private:
        const Typefaces& faces_;
        bool was_;
    };

    // Sets text in a rectangle, aligned across (-1 left, 0 center, 1 right) and down (-1 top, 0 middle, 1 bottom),
    // broken into lines at "\n" and, with wrap, where a word would pass the right edge; drawn within clip in the
    // color given as alpha, red, green, blue (an alpha of nothing only measures). A kind with no face takes its
    // family's, then Verdana's in its style. Returns the height the lines take; widest, if given,
    // is set to the widest line.
    double draw(Surface* screen, const Rect& clip, const std::string& text, const std::string& kind, double height, const Rect& in, int alignX,
                int alignY, bool wrap, const uint32_t color[4], double* widest = nullptr) const;

    // The kinds whose faces a character is taken from, in order, when the face drawing a text has none for it (a
    // script the face cannot draw). None unless set.
    void fallbacks(std::vector<std::string> kinds) { fallbacks_ = std::move(kinds); }
    // How many of a text's characters (other than spaces and line breaks) neither the kind's face nor a fallback
    // can draw; every one when no face is set.
    size_t missing(const std::string& text, const std::string& kind) const;

private:
    struct Faces;
    std::vector<int> characters(const std::string& text) const;
    std::vector<std::string> fallbacks_;
    std::unique_ptr<Faces> faces_;
    bool ansi_ = false;  // (see ansiPage)
    bool d3dx_ = false;  // (see d3dxFonts)
    bool libraryBreaks_ = false;  // (see libraryBreaks)
    TextLook look_ = TextLook::original;  // (see look)
    mutable bool cyrillic_ = false;  // (see Narrow)
};

}  // namespace krol::game
