// Part of the Krolmeister Project (2019-2026).

#include "text.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>

#ifdef KROL_TEST_TOOLS
#include "../testaids/testhooks.h"
#endif

namespace krol::game {

namespace {

// Layout of one font record in game 11.
constexpr size_t kOffsetCount = 56;
constexpr size_t kGlyphCount = 115;
// Marks that wrap() leaves in its lines for draw(): the font's second color from here on, and the first again.
constexpr unsigned char kSecondColor = 1, kFirstColor = 2;
// And: underlining on and off, and a change to another font (one mark for each of the first sixteen).
constexpr unsigned char kUnderlineOn = 3, kUnderlineOff = 4, kFontFirst = 14, kFontLast = 29;
// And (games 10 and 11's <l> and <r>): the short line step on and off, and a move to the right by the pixels written in
// the two characters that follow the mark (high, then low), which those who read the line skip.
constexpr unsigned char kShortStep = 5, kNormalStep = 6, kShift = 7;
constexpr bool isMark(unsigned char c) { return (c >= kSecondColor && c <= kShift) || (c >= kFontFirst && c <= kFontLast); }
// And (games 3 to 5, see Fonts::redrawOnControl): the character that follows is one of the text's own control
// characters, not a mark.
constexpr unsigned char kRawControl = 30;
int32_t shiftOf(const std::string& text, size_t at) {
    return at + 2 < text.size() ? int32_t((unsigned char)text[at + 1]) * 256 + (unsigned char)text[at + 2] : 0;
}
constexpr size_t kFontSize = 33 + 30 + 16 + 4 + kOffsetCount * 2 + kGlyphCount * 16;
// Game 15's: two offsets and two letters more, ^ and @.
constexpr size_t kExtraLetters = 2;
constexpr size_t kFontSizeWithAt = kFontSize + kExtraLetters * (2 + 16);

// Positions in the offsets table.
enum : size_t {
    kUpper = 0, kLower, kDigit, kPeriod, kComma, kEquals, kColon, kDash, kQuestion, kExclaim, kPercent,
    kAmpersand, kAsterisk, kLeftParen, kRightParen, kPlus, kApostrophe, kSemicolon, kSlash,
    kUnderscore = 46, kHash = 49, kDollar, kLess, kGreater, kLeftCurly, kRightCurly, kEuro, kCaret, kAt,
};

}  // namespace

void Fonts::load(Resources& resources, const std::string& file, bool withAt) {
    inks_.clear();
    if (!resources.has(file)) return;
    const size_t size = withAt ? kFontSizeWithAt : kFontSize;
    const size_t offsets = kOffsetCount + (withAt ? kExtraLetters : 0);
    const size_t glyphs = kGlyphCount + (withAt ? kExtraLetters : 0);
    for (const Chunk& chunk : parseChunks(resources.data(file))) {
        if (chunk.tag != "FONT") continue;
        for (size_t at = 0; at + size <= chunk.data.size(); at += size) {
            In in(chunk.data.data() + at, size);
            Font font;
            const std::string image = in.name();
            in.skip(30 + 8);  // description; where the first color's letters are (nowhere but at the start)
            font.secondX = in.s32();
            font.secondY = in.s32();
            font.spaceWidth = in.u16();
            font.spacing = in.s16();
            for (size_t i = 0; i < offsets; ++i) font.offsets.push_back(in.u16());
            for (size_t i = 0; i < glyphs; ++i) font.glyphs.push_back(in.rect());
            if (resources.has(image)) font.image = resources.image(image);
            fonts_.push_back(std::move(font));
        }
    }
}

void Fonts::loadFromBootChunk(const Bytes& chunk, size_t count,
                         const std::function<std::shared_ptr<const Surface>(const std::string&)>& picture, size_t nameSize,
                         size_t classes, size_t letters) {
    const size_t kSize = bootFontSize(nameSize, classes, letters), kOffsets = classes, kLetters = letters;
    fonts_.clear();
    inks_.clear();
    for (size_t f = 0; f < count && (f + 1) * kSize <= chunk.size(); ++f) {
        In in(chunk.data() + f * kSize, kSize);
        Font font;
        const std::string image = in.name(nameSize);
        in.skip(30);  // description
        font.firstX = in.s32();
        font.firstY = in.s32();
        font.secondX = in.s32();
        font.secondY = in.s32();
        font.spaceWidth = in.s16();
        font.spacing = in.s16();
        font.onBottom = true;
        for (size_t i = 0; i < kOffsets; ++i) font.offsets.push_back(in.u16());
        for (size_t i = 0; i < kLetters; ++i) {
            // (Its right column and bottom row taken in: games 1 to 9 take a letter's width as right -
            // left + 1 and its height as bottom - top + 1, from the four numbers as they stand.)
            const int32_t left = in.s32(), top = in.s32(), right = in.s32(), bottom = in.s32();
            font.glyphs.push_back(Rect{left, top, right + 1, bottom + 1});
        }
        font.image = picture(image);
        fonts_.push_back(std::move(font));
    }
}

const Rect* Fonts::glyph(const Font& font, unsigned char c) const {
    size_t index;
    // (A class the font's offsets do not reach (game V01's fonts have the first 19) has no letter.)
    const auto at = [&](size_t cls, size_t n = 0) {
        return cls < font.offsets.size() ? size_t(font.offsets[cls]) + n : font.glyphs.size();
    };
    // (Games 6 to 15: a character of the code page above 127 is looked up among the
    // classes; 19 to 45 are these letters, in this order; games 10 to 15 add Å, å and the euro sign (47, 48, 55), and
    // games 14 and 15 also take Ç, û, œ and ï as the classes of Ä, Ö, Å and å.)
    if (codePage_ != CodePage::None && c >= 0x80) {
        static const unsigned char kAccented[] = {0xe0, 0xe7, 0xe8, 0xe9, 0xea, 0xeb, 0xf4, 0xc0, 0xe2, 0xee, 0xf9, 0xc4, 0xe4, 0xd6,
                                                  0xf6, 0xdc, 0xfc, 0xa1, 0xbf, 0xd1, 0xf1, 0xc9, 0xe1, 0xed, 0xf3, 0xfa, 0xdf};
        size_t cls = 0;
        for (size_t k = 0; k < sizeof kAccented && !cls; ++k) {
            if (kAccented[k] == c) cls = 19 + k;
        }
        if (!cls && codePage_ != CodePage::Accented) cls = c == 0xc5 ? 47 : c == 0xe5 ? 48 : c == 0x80 ? kEuro : 0;
        if (!cls && codePage_ == CodePage::AccentedEuroAndSubstitutes) cls = c == 0xc7 ? 30 : c == 0xfb ? 32 : c == 0x9c ? 47 : c == 0xef ? 48 : 0;
        if (!cls) return nullptr;
        index = at(cls);
        return index < font.glyphs.size() ? &font.glyphs[index] : nullptr;
    }
    if (c >= 'A' && c <= 'Z') index = at(kUpper, size_t(c - 'A'));
    else if (c >= 'a' && c <= 'z') index = at(kLower, size_t(c - 'a'));
    else if (c >= '0' && c <= '9') index = at(kDigit, size_t(c - '0'));
    else {
        switch (c) {
            case '.': index = at(kPeriod); break;
            case ',': index = at(kComma); break;
            case '=': index = at(kEquals); break;
            case ':': index = at(kColon); break;
            case '-': index = at(kDash); break;
            case '?': index = at(kQuestion); break;
            case '!': index = at(kExclaim); break;
            case '%': index = at(kPercent); break;
            case '&': index = at(kAmpersand); break;
            case '*': index = at(kAsterisk); break;
            case '(': index = at(kLeftParen); break;
            case ')': index = at(kRightParen); break;
            case '+': index = at(kPlus); break;
            case '\'': index = at(kApostrophe); break;
            // (Game V01: only the apostrophe itself; see refuseOthers.)
            case '"': case '`': case 0x91: case 0x92: case 0x93: case 0x94:
                if (refused_ || codePage_ != CodePage::None) return nullptr;
                index = at(kApostrophe);
                break;
            case ';': index = at(kSemicolon); break;
            case '/': index = at(kSlash); break;
            case '_': index = at(kUnderscore); break;
            case '#': index = at(kHash); break;
            case '$': index = at(kDollar); break;
            case '<': index = at(kLess); break;
            case '>': index = at(kGreater); break;
            case '{': index = at(kLeftCurly); break;
            case '}': index = at(kRightCurly); break;
            case '^': if (font.offsets.size() <= kCaret) return nullptr; index = at(kCaret); break;
            case '@': if (font.offsets.size() <= kAt) return nullptr; index = at(kAt); break;
            default: return nullptr;
        }
    }
    return index < font.glyphs.size() ? &font.glyphs[index] : nullptr;
}

int32_t Fonts::lineHeight(size_t f) const {
    if (f >= fonts_.size() || fonts_[f].glyphs.empty()) return 12;
    // As in the original: a line is as tall as the font's first letter and a ninth as much again. (Games 1 to 9,
    // games 1 to 9: a quarter as much again, cut toward zero.)
    const int32_t letter = fonts_[f].glyphs[0].height();
    return letter + (quarterStep_ ? letter / 4 : letter / 9);
}

void Fonts::drawPiece(Surface& dst, size_t f, const Rect& piece, int32_t x, int32_t y, const Rect& clip) const {
    if (f < fonts_.size() && fonts_[f].image) blit(dst, x, y, *fonts_[f].image, piece, clip);
}

std::string Fonts::writable(size_t f) const {
    std::string out;
    if (f >= fonts_.size()) return out;
    for (int c = 32; c < 256; ++c) {
        const Rect* g = c == 32 ? nullptr : glyph(fonts_[f], static_cast<unsigned char>(c));
        if (c == 32 || (g && !g->empty())) out.push_back(char(c));
    }
    return out;
}

int32_t Fonts::letterHeight(size_t f) const {
    if (f >= fonts_.size() || fonts_[f].glyphs.empty()) return 11;
    return fonts_[f].glyphs[0].height();
}

uint32_t Fonts::ink(size_t f, bool second) const {
    if (f >= fonts_.size() || !fonts_[f].image) return 0;
    const auto kept = inks_.find(f * 2 + (second ? 1 : 0));
    if (kept != inks_.end()) return kept->second;
    const Font& font = fonts_[f];
    // (The color most of the letters' solid pixels have: a letter's edges and shading are of other colors, and a
    // mean of them all came out gray for every game.)
    std::map<uint32_t, uint32_t> counts;
    for (const char* letters : {"abcdefghijklmnopqrstuvwxyz", "ABCDEFGHIJKLMNOPQRSTUVWXYZ"}) {
        for (const char* c = letters; *c; ++c) {
            const Rect* g = glyph(font, static_cast<unsigned char>(*c));
            if (!g) continue;
            Rect letter = *g;
            if (second) letter = Rect{g->left + font.secondX, g->top + font.secondY, g->right + font.secondX, g->bottom + font.secondY};
            const Rect in = letter.clipped(font.image->bounds());
            for (int32_t y = in.top; y < in.bottom; ++y) {
                for (int32_t x = in.left; x < in.right; ++x) {
                    const uint32_t p = font.image->pixels[size_t(y) * font.image->width + x];
                    if ((p >> 24) == 255 && p != kKeyColor) ++counts[p];
                }
            }
        }
    }
    uint32_t best = 0, most = 0;
    for (const auto& [color, n] : counts) {
        if (n > most) best = color, most = n;
    }
    return inks_[f * 2 + (second ? 1 : 0)] = best;
}

int32_t Fonts::width(size_t f, const std::string& text) const {
    if (f >= fonts_.size()) return 0;
    int32_t w = 0;
    size_t last = SIZE_MAX;  // (games 3 to 5: the letter last measured in this run, see redrawOnControl)
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c == kShift) {
            w += shiftOf(text, i);
            i += 2;
            continue;
        }
        bool raw = false;
        if (redraw_ && c == kRawControl && i + 1 < text.size()) {
            raw = true;
            ++i;
        } else if (isMark(c)) {
            if (c >= kFontFirst && size_t(c - kFontFirst) < fonts_.size()) f = size_t(c - kFontFirst);
            last = SIZE_MAX;
            continue;
        }
        const Font& font = fonts_[f];
        if (raw || unsorted(c)) {
            // (Games 3 to 5: the letter before it again; at a run's start, no letter and no width.)
            if (last < font.glyphs.size()) w += font.glyphs[last].width() + font.spacing;
            continue;
        }
        // (Games 3 to 5: a byte above 127 takes its class from memory outside the character table, so the typed
        // invalid index (leftover.h): no letter and no width.)
        if (redraw_ && c >= 0x80) continue;
        const Rect* g = glyph(font, (unsigned char)text[i]);
        if (!g && refuses((unsigned char)text[i], text, Routine::Measuring)) return w;
        if (g) last = size_t(g - font.glyphs.data());
        w += g ? g->width() + font.spacing : font.spaceWidth;
    }
    return w;
}

int32_t Fonts::lineHeight(size_t f, const std::string& line) const {
    int32_t height = 0, letters = 0;
    bool any = false, shortStep = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const unsigned char c = (unsigned char)line[i];
        if (c == kShift) {
            i += 2;
        } else if (redraw_ && c == kRawControl) {
            ++i;
            height = std::max(height, lineHeight(f));
            letters = std::max(letters, letterHeight(f));
            any = true;
        } else if (c == kShortStep || c == kNormalStep) {
            shortStep = c == kShortStep;
        } else if (c >= kFontFirst && c <= kFontLast && size_t(c - kFontFirst) < fonts_.size()) {
            f = size_t(c - kFontFirst);
        } else if (!isMark(c)) {
            height = std::max(height, lineHeight(f));
            letters = std::max(letters, letterHeight(f));
            any = true;
        }
    }
    // (Games 10 and 11: the step to the next line is the height of the font in use as the line
    // is written out, the one current at its end, and a ninth of it again unless its <l> is on, when the step is the
    // font's height alone.)
    if (lineTags_) return shortStep ? letterHeight(f) : lineHeight(f);
    // (Games 1 to 9: the step down before a line is taken from the font of the
    // run that begins it, the other fonts of the line above playing no part; a line carries on in the font current
    // at the end of the one before. See stepBefore.)
    if (quarterStep_) return lineHeight(f);
    if (shortStep) return any ? letters : letterHeight(f);
    return any ? height : lineHeight(f);
}

int32_t Fonts::stepBefore(size_t f, const std::string& nextLine) const {
    for (size_t i = 0; i < nextLine.size(); ++i) {
        const unsigned char c = (unsigned char)nextLine[i];
        if (c == kShift) {
            i += 2;
        } else if (redraw_ && c == kRawControl) {
            break;
        } else if (c >= kFontFirst && c <= kFontLast && size_t(c - kFontFirst) < fonts_.size()) {
            f = size_t(c - kFontFirst);
        } else if (!isMark(c)) {
            break;
        }
    }
    return lineHeight(f);
}

int32_t Fonts::tallest(size_t f) const {
    if (f >= fonts_.size()) return 0;
    int32_t most = 0;
    for (const Rect& g : fonts_[f].glyphs) most = std::max(most, g.height());
    return most;
}

bool Fonts::refuses(unsigned char c, const std::string& text, Routine routine) const {
    if (!refused_ || c < 0x21 || c > 0x7e || std::isalnum(c)) return false;
    std::string plain;
    for (size_t i = 0; i < text.size(); ++i) {
        if ((unsigned char)text[i] == kShift) i += 2;
        else if (redraw_ && (unsigned char)text[i] == kRawControl && i + 1 < text.size()) plain.push_back(text[++i]);
        else if (!isMark((unsigned char)text[i])) plain.push_back(text[i]);
    }
    refused_(c, plain, routine);
    return true;
}

void Fonts::draw(Surface& dst, size_t f, int32_t x, int32_t y, const std::string& text, const Rect& clip, bool onBaseline,
                 bool second) const {
    if (f >= fonts_.size()) return;
#ifdef KROL_TEST_TOOLS
    testhooks::glyphs(text);
#endif
    // An underlined run, as the original draws it: a line one pixel thick from the run's start to its
    // end, nine tenths of the way down its first letter, in a color taken from the font's picture.
    bool under = false, underSet = false;
    int32_t underFrom = 0, underY = 0;
    uint32_t underColor = 0;
    const auto endRun = [&] {
        if (underSet) {
            for (int32_t px = std::max(underFrom, clip.left); px < std::min(x, clip.right); ++px) {
                if (underY >= clip.top && underY < clip.bottom && px >= 0 && px < dst.width && underY >= 0 && underY < dst.height) {
                    dst.pixels[size_t(underY) * dst.width + px] = underColor;
                }
            }
        }
        underSet = false;
    };
    size_t last = SIZE_MAX;  // (games 3 to 5: the letter last drawn in this run, see redrawOnControl)
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c == kShift) {
            x += shiftOf(text, i);
            i += 2;
            continue;
        }
        bool raw = false;
        if (redraw_ && c == kRawControl && i + 1 < text.size()) {
            raw = true;
            ++i;
        } else if (isMark(c)) {
            last = SIZE_MAX;
            if (c == kSecondColor || c == kFirstColor) {
                second = c == kSecondColor;
            } else if (c == kUnderlineOn || c == kUnderlineOff) {
                endRun();
                under = c == kUnderlineOn;
            } else if (c >= kFontFirst && size_t(c - kFontFirst) < fonts_.size()) {
                endRun();
                f = size_t(c - kFontFirst);
            }
            continue;
        }
        const Font& font = fonts_[f];
        const Rect* g = nullptr;
        if (raw || unsorted(c)) {
            // (Games 3 to 5: the letter before it again; at a run's start, no letter and the pen kept.)
            if (last >= font.glyphs.size() || !font.image) continue;
            g = &font.glyphs[last];
        } else if (redraw_ && c >= 0x80) {
            // (Games 3 to 5: a byte above 127, the typed invalid index: nothing drawn, the pen kept.)
            continue;
        } else {
            g = font.image ? glyph(font, c) : nullptr;
            if (!g && refuses(c, text, second_ ? Routine::SecondDrawing : Routine::FirstDrawing)) break;
            if (!g) {
                x += font.spaceWidth;
                continue;
            }
            last = size_t(g - font.glyphs.data());
        }
        Rect source = Rect{g->left + font.firstX, g->top + font.firstY, g->right + font.firstX, g->bottom + font.firstY};
        if (second) source = Rect{g->left + font.secondX, g->top + font.secondY, g->right + font.secondX, g->bottom + font.secondY};
        if (under && !underSet) {
            underSet = true;
            underFrom = x;
            underY = y + g->height() * 9 / 10;
            underColor = 0xFF000000u;
            // The color is that of the first solid pixel of the font's capital A, in the color in use.
            Rect letter = source;
            if (const Rect* capital = glyph(font, 'A')) {
                letter = second ? Rect{capital->left + font.secondX, capital->top + font.secondY, capital->right + font.secondX,
                                       capital->bottom + font.secondY}
                                : *capital;
            }
            const Rect in = letter.clipped(font.image->bounds());
            for (int32_t sy = in.top; sy < in.bottom && underColor == 0xFF000000u; ++sy) {
                for (int32_t sx = in.left; sx < in.right; ++sx) {
                    const uint32_t p = font.image->pixels[size_t(sy) * font.image->width + sx];
                    if ((p >> 24) == 255 && p != kKeyColor) {
                        underColor = p;
                        break;
                    }
                }
            }
        }
        // (Game V01: each letter's bottom row is put on the line's; here, y being the line's
        // top, the row the font's first letter ends on.)
        const int32_t top = onBaseline ? y - g->height() + 1 : font.onBottom ? y + letterHeight(f) - g->height() : y;
        if (edgesLeftOut_ && source.width() > 1 && source.height() > 1) {
            source.right -= 1;
            source.bottom -= 1;
        }
        blit(dst, x, top, *font.image, source, clip);
        x += g->width() + font.spacing;
    }
    endRun();
}

Surface Fonts::render(size_t f, const std::string& text, int32_t width, int32_t minHeight, int32_t left, int32_t top,
                      int32_t& usedHeight, int32_t firstIndent) const {
    const std::vector<std::string> lines = wrap(f, text, std::max(width - left, 16), firstIndent);
    // (Games 1 to 9: the step after a line is by the font the next line begins in; see stepBefore.)
    const auto stepAfter = [&](size_t i) {
        return quarterStep_ && i + 1 < lines.size() ? stepBefore(f, lines[i + 1]) : lineHeight(f, lines[i]);
    };
    usedHeight = top;
    for (size_t i = 0; i < lines.size(); ++i) usedHeight += stepAfter(i);
    Surface out(width, std::max(minHeight, usedHeight + lineHeight(f)), 0);
    int32_t y = top;
    for (size_t i = 0; i < lines.size(); ++i) {
        draw(out, f, left, y, lines[i], out.bounds());
        y += stepAfter(i);
    }
    return out;
}

std::vector<std::string> Fonts::wrap(size_t f, const std::string& text, int32_t maxWidth, int32_t firstIndent) const {
    // Reduce markup, following the original: <n> breaks the line, <cN> changes color, <fN> changes
    // font, <u> turns underlining on and then off, and <e> ends the text. Anything else in angle
    // brackets goes.
    std::vector<std::string> paragraphs(1);
    std::vector<bool> toRight(1, false);  // (games 10 and 11's <r>: the paragraph's last line is put against the right edge)
    bool underlined = false, shortStep = false;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '<') {
            const size_t close = text.find('>', i);
            if (close != std::string::npos && close - i <= 4) {
                char tag = text[i + 1];
                if (tag == 'N' || tag == 'C') tag = char(tag + 32);
                const std::string number = text.substr(i + 2, close - i - 2);
                const bool numbered = !number.empty() && number.find_first_not_of("0123456789") == std::string::npos;
                if (close == i + 2 && (tag == 'n' || tag == 'w')) {
                    paragraphs.emplace_back();
                    toRight.push_back(false);
                }
                // (Games 10 and 11: <r> writes the text before it against the right edge, then
                // breaks the line; <l> toggles a line step of the font's height alone. Games 12 and 13 the same;
                // games 14 and 15 have no <r> and skip it.)
                if (lineTags_ && rightTag_ && close == i + 2 && tag == 'r') {
                    toRight.back() = true;
                    paragraphs.emplace_back();
                    toRight.push_back(false);
                }
                if (lineTags_ && close == i + 2 && tag == 'l') {
                    shortStep = !shortStep;
                    paragraphs.back().push_back(char(shortStep ? kShortStep : kNormalStep));
                }
                if (close == i + 2 && tag == 'e') break;
                if (close == i + 2 && tag == 'u') {
                    underlined = !underlined;
                    paragraphs.back().push_back(char(underlined ? kUnderlineOn : kUnderlineOff));
                }
                if (tag == 'c' && numbered) paragraphs.back().push_back(number == "0" ? char(kFirstColor) : char(kSecondColor));
                if (tag == 'f' && numbered) {
                    const size_t to = size_t(std::stoul(number));
                    if (to < fonts_.size() && to <= size_t(kFontLast - kFontFirst)) paragraphs.back().push_back(char(kFontFirst + to));
                }
                i = close;
                continue;
            }
        }
        // (Games 3 to 5: a control character of the text's own is kept apart from the marks.)
        if (unsorted((unsigned char)text[i])) paragraphs.back().push_back(char(kRawControl));
        paragraphs.back().push_back(text[i]);
    }
    std::vector<std::string> lines;
    // A color, a font, underlining or the short line step switched on carries over to the lines that follow.
    bool second = false, under = false, shortOn = false;
    size_t current = f;
    const auto push = [&](const std::string& line) {
        std::string start;
        if (current != f) start.push_back(char(kFontFirst + current));
        if (second) start.push_back(char(kSecondColor));
        if (under) start.push_back(char(kUnderlineOn));
        if (shortOn) start.push_back(char(kShortStep));
        if (lines.empty() && firstIndent > 0) {
            const int32_t shift = std::min(firstIndent, 0xFFFF);
            start += std::string{char(kShift), char(shift >> 8), char(shift & 0xFF)};
        }
        lines.push_back(start + line);
        for (size_t k = 0; k < line.size(); ++k) {
            const unsigned char c = (unsigned char)line[k];
            if (redraw_ && c == kRawControl) ++k;  // (the text's own control character, not a mark)
            else if (c == kSecondColor || c == kFirstColor) second = c == kSecondColor;
            else if (c == kUnderlineOn || c == kUnderlineOff) under = c == kUnderlineOn;
            else if (c == kShortStep || c == kNormalStep) shortOn = c == kShortStep;
            else if (c >= kFontFirst && c <= kFontLast) current = size_t(c - kFontFirst);
        }
    };
    for (size_t p = 0; p < paragraphs.size(); ++p) {
        const std::string& paragraph = paragraphs[p];
        // As in the original, each line break moves down a line, so two together leave a line empty.
        // (A break at the very end of the text leaves nothing after it to show.)
        if (paragraph.empty()) {
            if (p + 1 < paragraphs.size()) lines.emplace_back();
            continue;
        }
        std::string line;
        size_t pos = 0;
        while (pos < paragraph.size()) {
            size_t end = paragraph.find(' ', pos);
            if (end == std::string::npos) end = paragraph.size();
            const std::string word = paragraph.substr(pos, end - pos);
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && width(current, candidate) > maxWidth - (lines.empty() ? firstIndent : 0)) {
                push(line);
                line = word;
            } else {
                line = candidate;
            }
            pos = end + 1;
        }
        if (!line.empty()) push(line);
        if (toRight[p] && !line.empty()) {
            // (The line's state marks come first; the move goes after them, before its letters.)
            std::string& last = lines.back();
            const int32_t shift = std::clamp(maxWidth - width(f, last), 0, 0xFFFF);
            size_t at = 0;
            while (at < last.size() && isMark((unsigned char)last[at])) ++at;
            last.insert(at, std::string{char(kShift), char(shift >> 8), char(shift & 0xFF)});
        }
    }
    return lines;
}

}  // namespace krol::game
