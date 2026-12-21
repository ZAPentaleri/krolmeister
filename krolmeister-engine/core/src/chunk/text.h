// Part of the Krolmeister Project (2019-2026).

// The games' bitmap fonts and plain text layout.
#pragma once

#include "../game/resources.h"

#include <functional>
#include <map>

namespace krol::game {

class Fonts {
public:
    // Reads every font in the game's font file. A game without one has no fonts. The later fonts (withAt) have two
    // letters more, ^ and @.
    void load(Resources& resources, const std::string& file, bool withAt = false);
    // (Game V01 and games 1 to 9) Reads the boot's FONT chunk in place of a font file:
    // count fonts, each its picture's name (nameSize bytes: 10 in V01 and games 1 and 2, 33 in games 3 to 9), a
    // description (30), where each of its two colors' letters lie (two pairs of 32-bit numbers), the space's width,
    // the spacing, the classes' offsets (19; 46 in games 6 to 9) and the letters' places (78; 105 in games 6 to 9),
    // rectangles taking in their right column and bottom row. picture gives a font's picture by its name. Its letters
    // stand on a common bottom row (see draw).
    void loadFromBootChunk(const Bytes& chunk, size_t count,
                      const std::function<std::shared_ptr<const Surface>(const std::string&)>& picture,
                      size_t nameSize = 10, size_t classes = 19, size_t letters = 78);
    // The size of one font of loadFromBootChunk's form.
    static size_t bootFontSize(size_t nameSize, size_t classes, size_t letters) {
        return nameSize + 30 + 16 + 4 + classes * 2 + letters * 16;
    }

    size_t count() const { return fonts_.size(); }
    int32_t lineHeight(size_t font) const;
    int32_t letterHeight(size_t font) const;  // of the font's first letter
    // Every character the font can write (the space among them), in order of their codes.
    std::string writable(size_t font) const;
    // The color a font writes in (its second color with second): the mean of its letters' solid pixels, in the
    // pictures' own form (red lowest); 0 if it has none.
    uint32_t ink(size_t font, bool second = false) const;
    // Draws a piece of the font's own picture (a mark kept there beside the letters).
    void drawPiece(Surface& dst, size_t font, const Rect& piece, int32_t x, int32_t y, const Rect& clip) const;
    // The height of one of wrap()'s lines: that of the tallest font its letters are in (games 1 to 9: of the font
    // current at its end, which the next line begins in).
    int32_t lineHeight(size_t font, const std::string& line) const;
    // (Games 1 to 9) The step from a line down to the next, by the font the next line's first letter is in.
    int32_t stepBefore(size_t font, const std::string& nextLine) const;
    int32_t width(size_t font, const std::string& text) const;
    // Draws one line with its top left at (x, y); with onBaseline, y is the row each letter's own bottom row is put on.
    // With second, the line begins in the font's second color (as a <c1> before it would).
    void draw(Surface& dst, size_t font, int32_t x, int32_t y, const std::string& text, const Rect& clip,
              bool onBaseline = false, bool second = false) const;
    // The height of the font's tallest letter.
    int32_t tallest(size_t font) const;
    // Lays text out, wrapped to width, onto a new see-through surface at least
    // minHeight tall, starting at (left, top). Returns the surface; usedHeight
    // is set to where the text ends. The first line may start firstIndent further in (and so holds less).
    Surface render(size_t font, const std::string& text, int32_t width, int32_t minHeight, int32_t left, int32_t top,
                   int32_t& usedHeight, int32_t firstIndent = 0) const;
    // Splits text into lines no wider than maxWidth. Of the games' markup, <n> breaks the line,
    // <c1> and <c0> switch the font's second color on and off, <fN> changes to font N, <u> turns
    // underlining on and then off, and <e> ends the text. Color, font and underlining are kept in
    // the lines as marks that draw() and width() understand; other tags are dropped.
    // The first line may be given firstIndent: it starts that much further in and holds that much less.
    std::vector<std::string> wrap(size_t font, const std::string& text, int32_t maxWidth, int32_t firstIndent = 0) const;
    // (Games 10 to 15) whether <l> is read as those games read it, and (games 10 to 13) <r> (see wrap); other
    // engines drop them.
    void readLineTags(bool on, bool right) {
        lineTags_ = on;
        rightTag_ = right;
    }
    // (Games 1 to 9) the step to the next line is the letter's height and a quarter of it, by the
    // font in use where that line begins (see lineHeight).
    void quarterLineStep(bool on) { quarterStep_ = on; }
    // (Game V01) whether a letter is copied without its rectangle's right column and bottom
    // row: its width and height stay the whole rectangle's for measuring, placing and the pen's step.
    void edgesLeftOut(bool on) { edgesLeftOut_ = on; }
    // (Game V01) A character its fonts have no class for: its measuring and its drawing of a
    // line take a letter, a digit or one of the 19 classes' marks, a white space as the space; any other mark of the
    // printable set (" # $ < > @ [ \ ] ^ _ ` { | } ~) is refused, and refused is told it (the game's error box and
    // its end, see Engine::refusedCharacter). Unset, such a character is left out.
    // (Games 3 to 5: the same refusal, by the measuring and by both line drawings, each
    // with its own message, which also names the text: told here as the line without wrap()'s marks, and by whom.)
    enum class Routine { Measuring, FirstDrawing, SecondDrawing };
    void refuseOthers(std::function<void(unsigned char)> refused) {
        refused_ = refused ? [refused](unsigned char c, const std::string&, Routine) { refused(c); }
                           : std::function<void(unsigned char, const std::string&, Routine)>();
    }
    void refuseOthers(std::function<void(unsigned char, const std::string&, Routine)> refused) { refused_ = std::move(refused); }
    // (Games 3 to 5) While one of these is alive, draw() is the games' second line
    // drawing (theirs for the password puzzle's fields, the riddle's entry, the build line and the developer
    // figures), whose refusal has its own words.
    class SecondDrawing {
    public:
        explicit SecondDrawing(const Fonts& fonts) : fonts_(fonts), was_(fonts.second_) { fonts.second_ = true; }
        ~SecondDrawing() { fonts_.second_ = was_; }
        SecondDrawing(const SecondDrawing&) = delete;
        SecondDrawing& operator=(const SecondDrawing&) = delete;

    private:
        const Fonts& fonts_;
        bool was_;
    };
    // The characters of the code page above 127 the fonts have classes for: none (games 1 to 5, V01); games 6 to 9's
    // classes 19 to 45, 27 accented letters; games 10 to 13's the same and their classes 47, 48 and 55 (two more
    // letters and the euro sign); games 14 and 15's the same with four more characters taking the classes of others
    // (see glyph). With any of these, a character in no class (the double quote, the grave accent and the curly quotes
    // among them) has no letter and is written as the space.
    enum class CodePage { None, Accented, AccentedAndEuro, AccentedEuroAndSubstitutes };
    void codePageClasses(CodePage form) { codePage_ = form; }
    // (Games 3 to 5) A control character other than the white spaces is sorted into no
    // class and taken as the letter written before it in the same run, drawn and measured again; at a run's start
    // the class is a leftover (the typed invalid index, see leftover.h), which names no letter: nothing is drawn and
    // the pen does not move. A byte above 127 has the games read its class from memory outside their character
    // table, so it takes the typed invalid index too: nothing drawn, the pen kept.
    void redrawOnControl(bool on) { redraw_ = on; }

private:
    struct Font {
        std::shared_ptr<const Surface> image;
        int32_t firstX = 0, firstY = 0;    // (game V01) where the first color's letters are, from the places given
        int32_t secondX = 0, secondY = 0;  // where the second color's letters are, from the first's
        bool onBottom = false;  // (game V01) letters of a line stand on one bottom row, that of the first letter's
        int32_t spaceWidth = 4;
        int32_t spacing = 1;
        std::vector<uint16_t> offsets;  // first glyph of each character class
        std::vector<Rect> glyphs;
    };

    const Rect* glyph(const Font& font, unsigned char c) const;

    std::vector<Font> fonts_;
    bool lineTags_ = false;
    bool rightTag_ = false;
    bool quarterStep_ = false;
    bool edgesLeftOut_ = false;  // (game V01: see edgesLeftOut)
    // (game V01, games 3 to 5: see refuseOthers)
    std::function<void(unsigned char, const std::string&, Routine)> refused_;
    CodePage codePage_ = CodePage::None;  // (see codePageClasses)
    bool redraw_ = false;  // (games 3 to 5, see redrawOnControl)
    mutable bool second_ = false;  // (see SecondDrawing)
    // Whether c is one refuseOthers refuses (with it set), told to refused_ if so, with the text it is in and the
    // routine.
    bool refuses(unsigned char c, const std::string& text, Routine routine) const;
    // (Games 3 to 5) Whether c is a control character those games sort into no class (see redrawOnControl).
    bool unsorted(unsigned char c) const { return redraw_ && ((c < 0x20 && (c < 0x09 || c > 0x0d)) || c == 0x7f); }
    mutable std::map<size_t, uint32_t> inks_;  // (see ink(): each font's, worked out once)
};

}  // namespace krol::game
