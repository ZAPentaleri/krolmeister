// Part of the Krolmeister Project (2019-2026).

#include "typefaces.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "fonts.h"
#ifdef KROL_TEST_TOOLS
#include "../testaids/testhooks.h"
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../../third_party/stb/stb_truetype.h"
#include "hinter.h"

namespace krol::game {

struct Typefaces::Faces {
    struct Face : LetterShapes {
        Bytes file;
        stbtt_fontinfo info{};
        std::unique_ptr<hinting::Hinter> hinter;
        // (Native-resolution text: the glyph grid-fitted at the larger size and finely gray-edged, else from the
        // unfitted outline.)
        bool cover(int glyph, double scaleX, double scaleY, std::vector<uint8_t>& out, int& left, int& top, int& width, int& height) const override {
            if (hinter) {
                if (const hinting::Rendered* r = hinter->glyph(glyph, scaleX, scaleY, false, true); r && r->width > 0 && r->height > 0) {
                    out = r->cover;
                    left = r->left;
                    top = r->top;
                    width = r->width;
                    height = r->height;
                    return true;
                }
            }
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            stbtt_GetGlyphBitmapBox(&info, glyph, float(scaleX), float(scaleY), &x0, &y0, &x1, &y1);
            width = x1 - x0;
            height = y1 - y0;
            if (width <= 0 || height <= 0) return false;
            out.assign(size_t(width) * size_t(height), 0);
            stbtt_MakeGlyphBitmap(&info, out.data(), width, height, width, float(scaleX), float(scaleY), glyph);
            left = x0;
            top = y0;
            return true;
        }
    };
    std::map<std::string, std::shared_ptr<Face>> faces;
    // A kind's face: its own, else its family's, else Verdana's in its style, else Verdana's; its name too.
    const std::shared_ptr<Face>* find(const std::string& kind, std::string* name) const {
        auto found = faces.find(kind);
        if (found == faces.end()) found = faces.find(kind.substr(0, kind.find('-')));
        if (found == faces.end() && kind.find('-') != std::string::npos) found = faces.find("verdana" + kind.substr(kind.find('-')));
        if (found == faces.end()) found = faces.find("verdana");
        if (found == faces.end()) return nullptr;
        if (name) *name = found->first;
        return &found->second;
    }
};

namespace {

// The cell heights, in whole points, at which Typefaces::d3dxFonts draws each face gray-edged: at or below upTo and at
// or above from; between, hard-edged. Italic takes its upright face's row; a face not listed takes Verdana's.
struct GrayEdged {
    const char* family;
    bool bold;
    int upTo, from;
};
constexpr GrayEdged kGrayEdged[] = {
    {"tahoma", false, 10, 21},  {"tahoma", true, 10, 21},  {"verdana", false, 11, 20}, {"verdana", true, 11, 20},
    {"arial", false, 11, 21},   {"arial", true, 10, 14},   {"courier", false, 11, 40}, {"courier", true, 11, 18},
    {"lucida handwriting", false, 13, 24}, {"lucida handwriting", true, 13, 24},
};

bool grayEdged(const std::string& kind, int height) {
    const bool bold = kind.find("-bold") != std::string::npos;
    const std::string face = kind.substr(0, kind.find('-'));
    const GrayEdged* row = &kGrayEdged[bold ? 3 : 2];  // Verdana's
    for (const GrayEdged& g : kGrayEdged) {
        if (g.bold == bold && face.find(g.family) != std::string::npos) row = &g;
    }
    return height <= row->upTo || height >= row->from;
}

}  // namespace

Typefaces::Typefaces() : faces_(std::make_unique<Faces>()) {}
Typefaces::~Typefaces() = default;

bool Typefaces::set(const std::string& kind, Bytes file) {
    // (A new face each time: letters kept with pictures keep the face they were drawn in.)
    auto made = std::make_shared<Faces::Face>();
    faces_->faces[kind] = made;
    Faces::Face& face = *made;
    face.file = std::move(file);
    if (face.file.empty() || !stbtt_InitFont(&face.info, face.file.data(), stbtt_GetFontOffsetForIndex(face.file.data(), 0))) {
        faces_->faces.erase(kind);
        return false;
    }
    // The grid-fitter: the face's own instructions, else outlines (font units) for the autohinter.
    const stbtt_fontinfo* info = &face.info;
    face.hinter = std::make_unique<hinting::Hinter>();
    face.hinter->load(
        face.file.data(), face.file.size(),
        [info](int glyph, hinting::Outline* out) {
            stbtt_vertex* v = nullptr;
            const int n = stbtt_GetGlyphShape(info, glyph, &v);
            *out = {};
            for (int i = 0; i < n; ++i) {
                const stbtt_vertex& e = v[i];
                if (e.type == STBTT_vmove) {
                    if (!out->points.empty()) out->ends.push_back(int(out->points.size()) - 1);
                } else if (e.type == STBTT_vcurve) {
                    out->points.push_back({e.cx, e.cy});
                    out->tags.push_back(0);
                } else if (e.type == STBTT_vcubic) {
                    out->points.push_back({e.cx, e.cy});
                    out->tags.push_back(hinting::kCubic);
                    out->points.push_back({e.cx1, e.cy1});
                    out->tags.push_back(hinting::kCubic);
                }
                out->points.push_back({e.x, e.y});
                out->tags.push_back(hinting::kOn);
            }
            if (!out->points.empty()) out->ends.push_back(int(out->points.size()) - 1);
            stbtt_FreeShape(info, v);
            return true;
        },
        [info](int character) { return stbtt_FindGlyphIndex(info, character); });
    return true;
}

bool Typefaces::any() const { return !faces_->faces.empty(); }

int ansiCharacter(uint8_t byte) {
    // (Windows-1252's characters for bytes 0x80 to 0x9F; its five unassigned bytes widen to their own values, as
    // Windows widens them.)
    static const uint16_t kAnsi[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                       0x2039, 0x0152, 0x8D, 0x017D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                       0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
    return byte >= 0x80 && byte < 0xA0 ? kAnsi[byte - 0x80] : byte;
}

// The text as characters (UTF-8, with a byte that is not part of a proper sequence taken as Windows-1252, as the
// originals widen their single-byte texts by the code page; see ansiPage).
std::vector<int> Typefaces::characters(const std::string& text) const {
    std::vector<int> chars;
    // (Windows-1251's characters for bytes 0x80 to 0xBF, see Narrow; 0xC0 to 0xFF are А to я in order; its one
    // unassigned byte, 0x98, widens to its own value.)
    static const uint16_t kCyrillic[64] = {
        0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
        0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
        0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
        0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457};
    for (size_t i = 0; ansi_ && i < text.size(); ++i) {
        const uint8_t c = uint8_t(text[i]);
        if (cyrillic_ && c >= 0x80) chars.push_back(c >= 0xC0 ? 0x0410 + (c - 0xC0) : kCyrillic[c - 0x80]);
        else chars.push_back(ansiCharacter(c));
    }
    for (size_t i = ansi_ ? text.size() : 0; i < text.size();) {
        const uint8_t c = uint8_t(text[i]);
        const size_t extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        bool proper = extra > 0;
        for (size_t k = 1; proper && k <= extra; ++k) proper = i + k < text.size() && (uint8_t(text[i + k]) & 0xC0) == 0x80;
        if (!proper) {
            chars.push_back(ansiCharacter(c));
            ++i;
            continue;
        }
        int v = c & (0x3F >> extra);
        for (size_t k = 1; k <= extra; ++k) v = (v << 6) | (uint8_t(text[i + k]) & 0x3F);
        chars.push_back(v);
        i += extra + 1;
    }
    return chars;
}

size_t Typefaces::missing(const std::string& text, const std::string& kind) const {
    const auto* own = faces_->find(kind, nullptr);
    size_t count = 0;
    for (int c : characters(text)) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        bool drawn = own && stbtt_FindGlyphIndex(&(*own)->info, c) != 0;
        for (size_t f = 0; !drawn && f < fallbacks_.size(); ++f) {
            const auto* other = faces_->find(fallbacks_[f], nullptr);
            drawn = other && stbtt_FindGlyphIndex(&(*other)->info, c) != 0;
        }
        if (!drawn) ++count;
    }
    return count;
}

double Typefaces::draw(Surface* screen, const Rect& clip, const std::string& text, const std::string& kind, double height, const Rect& in,
                       int alignX, int alignY, bool wrap, const uint32_t color[4], double* widest) const {
    std::string name;
    const auto* ownFace = faces_->find(kind, &name);
    if (!ownFace || in.empty() || height < 2) return 0;
    const Faces::Face* own = ownFace->get();
#ifdef KROL_TEST_TOOLS
    if (screen) testhooks::glyphs(text);
#endif
    const stbtt_fontinfo* font = &own->info;
    const float scale = stbtt_ScaleForPixelHeight(font, float(height));
    // (Across, the stand-in is brought to the width of the face it stands for: see fonts.h.)
    const float scaleX = scale * float(lua::standInWidth(name.c_str()));
    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(font, &ascent, &descent, &gap);
    const double lineHeight = (ascent - descent + gap) * scale;
    const std::vector<int> chars = characters(text);
    // Each character's face: the kind's own, or the first fallback that has the character when it has none.
    // And its grid-fitter (see hinter.h).
    struct Setting {
        const stbtt_fontinfo* font;
        float scale, scaleX;
        hinting::Hinter* hinter;
        std::shared_ptr<const LetterShapes> shapes;
    };
    const auto setting = [](const std::shared_ptr<Faces::Face>& face, float s, float sX) {
        return Setting{&face->info, s, sX, face->hinter.get(), face};
    };
    std::vector<Setting> settings;
    std::vector<uint8_t> faceAt(chars.size(), 0);
    settings.push_back(setting(*ownFace, scale, scaleX));
    if (!fallbacks_.empty()) {
        std::vector<int> made(fallbacks_.size(), -1);
        for (size_t i = 0; i < chars.size(); ++i) {
            const int c = chars[i];
            if (c == ' ' || c == '\n' || stbtt_FindGlyphIndex(font, c) != 0) continue;
            for (size_t f = 0; f < fallbacks_.size(); ++f) {
                std::string otherName;
                const auto* other = faces_->find(fallbacks_[f], &otherName);
                if (!other || stbtt_FindGlyphIndex(&(*other)->info, c) == 0) continue;
                if (made[f] < 0 && settings.size() < 255) {
                    const float s = stbtt_ScaleForPixelHeight(&(*other)->info, float(height));
                    made[f] = int(settings.size());
                    settings.push_back(setting(*other, s, s * float(lua::standInWidth(otherName.c_str()))));
                }
                if (made[f] >= 0) faceAt[i] = uint8_t(made[f]);
                break;
            }
        }
    }
    // Gray edges or hard ones, and whether hard edges keep every stroke: see d3dxFonts and smooth. The rule of
    // d3dxFonts takes the height cut to a whole number; without it, hard edges from 14 points up, gray below.
    const bool ruleGray = d3dx_ ? grayEdged(kind, int(height)) : height < 14;
    const bool smooth = look_ == TextLook::smoothed;
    const bool gray = smooth || ruleGray;
    // Each letter as the rule draws it, grid-fitted (see hinter.h).
    const auto fitAsRuled = [&](size_t i) -> const hinting::Rendered* {
        const Setting& f = settings[faceAt[i]];
        if (!f.hinter) return nullptr;
        return f.hinter->glyph(stbtt_FindGlyphIndex(f.font, chars[i]), f.scaleX, f.scale, !ruleGray);
    };
    // The letter drawn: grid-fitted, unless the player's smooth text is on.
    const auto fit = [&](size_t i) -> const hinting::Rendered* { return smooth ? nullptr : fitAsRuled(i); };
    const auto advance = [&](size_t i) {
        // (A letter takes its fitted advance, as Windows sets a hinted face; with smooth text too, so that lines break
        // where they would without it.)
        const hinting::Rendered* fitted = fitAsRuled(i);
        if (fitted && fitted->advance >= 0) return double(fitted->advance);
        const Setting& f = settings[faceAt[i]];
        int a = 0, bearing = 0;
        stbtt_GetCodepointHMetrics(f.font, chars[i], &a, &bearing);
        // (A whole number of points, as the original's letters go: Windows sets them letter by letter on whole
        // points.)
        return double(std::round(a * f.scaleX));
    };
    // Into lines: at each "\n", and where a word would pass the rectangle's right edge.
    struct Line {
        size_t from, to;
        double width;
    };
    std::vector<Line> lines;
    size_t start = 0;
    // (The interface library's breaking: see libraryBreaks. The place to break is marked only after the character has
    // been measured with the line; the line ends after its place, its trailing spaces not counted in its width.)
    while (wrap && libraryBreaks_ && start <= chars.size()) {
        const double room = in.width() - 1;
        size_t end = start, place = SIZE_MAX;
        double width = 0;
        while (end < chars.size() && chars[end] != '\n') {
            const double w = advance(end);
            if (place != SIZE_MAX && width + w > room) break;
            width += w;
            if (chars[end] == ' ' || chars[end] == '-') place = end;
            ++end;
        }
        const bool broken = end < chars.size() && chars[end] != '\n';
        size_t to = broken ? place + 1 : end;
        const size_t next = broken ? place + 1 : end + 1;
        while (to > start && chars[to - 1] == ' ') --to;
        double drawn = 0;
        for (size_t i = start; i < to; ++i) drawn += advance(i);
        lines.push_back({start, to, drawn});
        start = next;
    }
    while (!(wrap && libraryBreaks_) && start <= chars.size()) {
        size_t end = start, lastSpace = SIZE_MAX;
        double width = 0, widthAtSpace = 0;
        while (end < chars.size() && chars[end] != '\n') {
            const double w = advance(end);
            if (wrap && width + w > in.width() && lastSpace != SIZE_MAX && chars[end] != ' ') break;
            if (chars[end] == ' ') {
                lastSpace = end;
                widthAtSpace = width;
            }
            width += w;
            ++end;
        }
        if (end < chars.size() && chars[end] != '\n') {  // broken at the last space
            lines.push_back({start, lastSpace, widthAtSpace});
            start = lastSpace + 1;
        } else {
            lines.push_back({start, end, width});
            start = end + 1;
        }
    }
    const double total = lines.size() * lineHeight;
    if (widest) {
        *widest = 0;
        for (const Line& line : lines) *widest = std::max(*widest, line.width);
    }
    if (!screen || color[0] == 0) return total;
    const bool keep = d3dx_ && !gray;
    // (The mark a point's coverage must reach to be drawn when edges are hard: 150, or 64 for the Courier stand-in,
    // whose strokes are thinner than Courier New's hinted one-point strokes and would otherwise break into dots.)
    const uint32_t mark = kind.find("courier") != std::string::npos ? 64u : 150u;
    double y = alignY < 0 ? in.top : alignY > 0 ? in.bottom - total : in.top + (in.height() - total) / 2;
    std::vector<uint8_t> glyph;
    for (const Line& line : lines) {
        double x = alignX < 0 ? in.left : alignX > 0 ? in.right - line.width : in.left + (in.width() - line.width) / 2;
        const double baseline = y + ascent * scale;
        for (size_t i = line.from; i < line.to; ++i) {
            int x0, y0, x1, y1;
            const float shift = 0;
            const Setting& f = settings[faceAt[i]];
            const hinting::Rendered* fitted = fit(i);
            if (fitted) {
                x0 = fitted->left;
                y0 = fitted->top;
                x1 = x0 + fitted->width;
                y1 = y0 + fitted->height;
            } else {
                stbtt_GetCodepointBitmapBoxSubpixel(f.font, chars[i], f.scaleX, f.scale, shift, 0, &x0, &y0, &x1, &y1);
            }
            const int w = x1 - x0, h = y1 - y0;
            if (fitted && w > 0 && h > 0) {
                glyph = fitted->cover;
            } else if (w > 0 && h > 0) {
                glyph.assign(size_t(w) * size_t(h), 0);
                stbtt_MakeCodepointBitmapSubpixel(f.font, glyph.data(), w, h, w, f.scaleX, f.scale, shift, 0, chars[i]);
                // (Hard edges by the d3dx9 rule, as the hinted face draws them: every stroke whole and one point
                // across. A point is on from a low mark of coverage, so a stroke the outline spreads over several
                // light points is not lost. Then a run of points on that covers no more than a stroke and a half in
                // all keeps only its strongest point, taken across the stroke: along a row where the point's run down
                // its column is at least as long (a stem), down a column where its run along the row is longer (a
                // bar). The rest are drawn off.)
                if (keep) {
                    constexpr int kLow = 64, kStroke = 383;
                    std::vector<uint8_t> length[2] = {std::vector<uint8_t>(glyph.size(), 0), std::vector<uint8_t>(glyph.size(), 0)};
                    std::vector<uint8_t> thin[2] = {std::vector<uint8_t>(glyph.size(), 0), std::vector<uint8_t>(glyph.size(), 0)};
                    const auto runs = [&](int way, int lines, int along, auto at) {
                        for (int l = 0; l < lines; ++l) {
                            for (int k = 0; k < along;) {
                                if (glyph[at(l, k)] < kLow) {
                                    ++k;
                                    continue;
                                }
                                int end = k, sum = 0, best = k;
                                for (; end < along && glyph[at(l, end)] >= kLow; ++end) {
                                    sum += glyph[at(l, end)];
                                    if (glyph[at(l, end)] > glyph[at(l, best)]) best = end;
                                }
                                for (int j = k; j < end; ++j) {
                                    length[way][at(l, j)] = uint8_t(std::min(end - k, 255));
                                    if (end - k >= 2 && sum <= kStroke && j != best) thin[way][at(l, j)] = 1;
                                }
                                k = end;
                            }
                        }
                    };
                    runs(0, h, w, [&](int y, int x) { return size_t(y) * size_t(w) + size_t(x); });  // rows
                    runs(1, w, h, [&](int x, int y) { return size_t(y) * size_t(w) + size_t(x); });  // columns
                    for (size_t p = 0; p < glyph.size(); ++p) {
                        const bool drop = (thin[0][p] && length[1][p] >= length[0][p]) || (thin[1][p] && length[0][p] > length[1][p]);
                        glyph[p] = glyph[p] >= kLow && !drop ? 255 : 0;
                    }
                }
            }
            if (w > 0 && h > 0) {
                const int32_t left = int32_t(std::floor(x)) + x0, top = int32_t(std::lround(baseline)) + y0;
                // (Native-resolution text: the letter kept with the picture, with its box's points before and after it,
                // a point about it each way for the larger letter's edges.)
                Letter letter;
                if (look_ == TextLook::native) {
                    letter.box = Rect{left - 1, top - 1, left + w + 1, top + h + 1}.clipped(clip).clipped(screen->bounds());
                    for (int32_t py = letter.box.top; py < letter.box.bottom; ++py)
                        letter.before.insert(letter.before.end(), &screen->pixels[size_t(py) * screen->width + size_t(letter.box.left)],
                                             &screen->pixels[size_t(py) * screen->width + size_t(letter.box.right)]);
                }
                for (int gy = 0; gy < h; ++gy) {
                    const int32_t sy = top + gy;
                    if (sy < clip.top || sy >= clip.bottom) continue;
                    uint32_t* row = &screen->pixels[size_t(sy) * screen->width];
                    for (int gx = 0; gx < w; ++gx) {
                        const int32_t sx = left + gx;
                        // (Hard edges: each point wholly on or off, at the mark.)
                        if (sx < clip.left || sx >= clip.right) continue;
                        const uint32_t cover = glyph[size_t(gy) * w + gx];
                        const uint32_t a = (gray || fitted ? cover : cover >= mark ? 255u : 0u) * color[0] / 255;
                        if (a == 0) continue;
                        const uint32_t q = row[sx];
                        row[sx] = rgb((color[1] * a + (q & 0xFF) * (255 - a)) / 255, (color[2] * a + ((q >> 8) & 0xFF) * (255 - a)) / 255,
                                      (color[3] * a + ((q >> 16) & 0xFF) * (255 - a)) / 255);
                    }
                }
                if (look_ == TextLook::native && !letter.box.empty()) {
                    for (int32_t py = letter.box.top; py < letter.box.bottom; ++py)
                        letter.after.insert(letter.after.end(), &screen->pixels[size_t(py) * screen->width + size_t(letter.box.left)],
                                            &screen->pixels[size_t(py) * screen->width + size_t(letter.box.right)]);
                    letter.shown.assign(letter.after.size(), 1);
                    letter.shapes = f.shapes;
                    letter.glyph = stbtt_FindGlyphIndex(f.font, chars[i]);
                    letter.scaleX = f.scaleX;
                    letter.scaleY = f.scale;
                    letter.x = int32_t(std::floor(x));
                    letter.y = int32_t(std::lround(baseline));
                    std::copy(color, color + 4, letter.color);
                    keepLetter(*screen, std::move(letter));
                }
            }
            x += advance(i);
        }
        y += lineHeight;
    }
    return total;
}

}  // namespace krol::game
