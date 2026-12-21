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

namespace krol::game {

struct Typefaces::Faces {
    struct Face {
        Bytes file;
        stbtt_fontinfo info{};
    };
    std::map<std::string, Face> faces;
    // A kind's face: its own, else its family's, else Verdana's in its style, else Verdana's; its name too.
    const Face* find(const std::string& kind, std::string* name) const {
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
    Faces::Face& face = faces_->faces[kind];
    face.file = std::move(file);
    if (face.file.empty() || !stbtt_InitFont(&face.info, face.file.data(), stbtt_GetFontOffsetForIndex(face.file.data(), 0))) {
        faces_->faces.erase(kind);
        return false;
    }
    return true;
}

bool Typefaces::any() const { return !faces_->faces.empty(); }

// The text as characters (UTF-8, with a byte that is not part of a proper sequence taken as Latin-1; see ansiPage).
std::vector<int> Typefaces::characters(const std::string& text) const {
    std::vector<int> chars;
    // (Windows-1252's characters for bytes 0x80 to 0x9F; its five unassigned bytes widen to their own values, as
    // Windows widens them.)
    static const uint16_t kAnsi[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                       0x2039, 0x0152, 0x8D, 0x017D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                       0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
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
        else chars.push_back(c >= 0x80 && c < 0xA0 ? kAnsi[c - 0x80] : c);
    }
    for (size_t i = ansi_ ? text.size() : 0; i < text.size();) {
        const uint8_t c = uint8_t(text[i]);
        const size_t extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        bool proper = extra > 0;
        for (size_t k = 1; proper && k <= extra; ++k) proper = i + k < text.size() && (uint8_t(text[i + k]) & 0xC0) == 0x80;
        if (!proper) {
            chars.push_back(c);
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
    const Faces::Face* own = faces_->find(kind, nullptr);
    size_t count = 0;
    for (int c : characters(text)) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        bool drawn = own && stbtt_FindGlyphIndex(&own->info, c) != 0;
        for (size_t f = 0; !drawn && f < fallbacks_.size(); ++f) {
            const Faces::Face* other = faces_->find(fallbacks_[f], nullptr);
            drawn = other && stbtt_FindGlyphIndex(&other->info, c) != 0;
        }
        if (!drawn) ++count;
    }
    return count;
}

double Typefaces::draw(Surface* screen, const Rect& clip, const std::string& text, const std::string& kind, double height, const Rect& in,
                       int alignX, int alignY, bool wrap, const uint32_t color[4], double* widest) const {
    std::string name;
    const Faces::Face* own = faces_->find(kind, &name);
    if (!own || in.empty() || height < 2) return 0;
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
    struct Setting {
        const stbtt_fontinfo* font;
        float scale, scaleX;
    };
    std::vector<Setting> settings;
    std::vector<uint8_t> faceAt(chars.size(), 0);
    settings.push_back({font, scale, scaleX});
    if (!fallbacks_.empty()) {
        std::vector<int> made(fallbacks_.size(), -1);
        for (size_t i = 0; i < chars.size(); ++i) {
            const int c = chars[i];
            if (c == ' ' || c == '\n' || stbtt_FindGlyphIndex(font, c) != 0) continue;
            for (size_t f = 0; f < fallbacks_.size(); ++f) {
                std::string otherName;
                const Faces::Face* other = faces_->find(fallbacks_[f], &otherName);
                if (!other || stbtt_FindGlyphIndex(&other->info, c) == 0) continue;
                if (made[f] < 0 && settings.size() < 255) {
                    const float s = stbtt_ScaleForPixelHeight(&other->info, float(height));
                    made[f] = int(settings.size());
                    settings.push_back({&other->info, s, s * float(lua::standInWidth(otherName.c_str()))});
                }
                if (made[f] >= 0) faceAt[i] = uint8_t(made[f]);
                break;
            }
        }
    }
    const auto advance = [&](size_t i) {
        const Setting& f = settings[faceAt[i]];
        int a = 0, bearing = 0;
        stbtt_GetCodepointHMetrics(f.font, chars[i], &a, &bearing);
        // (A whole number of points, as the original's letters go: Windows sets them letter by letter on whole
        // points.)
        return std::round(a * f.scaleX);
    };
    // Into lines: at each "\n", and where a word would pass the rectangle's right edge.
    struct Line {
        size_t from, to;
        double width;
    };
    std::vector<Line> lines;
    size_t start = 0;
    while (start <= chars.size()) {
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
    // Gray edges or hard ones, and whether hard edges keep every stroke: see d3dxFonts and smooth. The rule of
    // d3dxFonts takes the height cut to a whole number; without it, hard edges from 14 points up, gray below.
    const bool gray = smooth_ || (d3dx_ ? grayEdged(kind, int(height)) : height < 14);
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
            stbtt_GetCodepointBitmapBoxSubpixel(f.font, chars[i], f.scaleX, f.scale, shift, 0, &x0, &y0, &x1, &y1);
            const int w = x1 - x0, h = y1 - y0;
            if (w > 0 && h > 0) {
                glyph.assign(size_t(w) * size_t(h), 0);
                stbtt_MakeCodepointBitmapSubpixel(f.font, glyph.data(), w, h, w, f.scaleX, f.scale, shift, 0, chars[i]);
                // (Hard edges by the d3dx9 rule: a stroke one or two points across, down a column or along a row,
                // with no point at the mark but covering one point's worth in all, keeps its strongest point, as the
                // hinted face keeps each stroke.)
                if (keep) {
                    std::vector<uint8_t> kept(glyph.size(), 0);
                    const auto runs = [&](int lines, int along, auto at) {
                        for (int l = 0; l < lines; ++l) {
                            for (int k = 0; k < along;) {
                                if (glyph[at(l, k)] == 0) {
                                    ++k;
                                    continue;
                                }
                                int end = k, sum = 0, best = k;
                                bool marked = false;
                                for (; end < along && glyph[at(l, end)] != 0; ++end) {
                                    sum += glyph[at(l, end)];
                                    marked = marked || glyph[at(l, end)] >= mark;
                                    if (glyph[at(l, end)] > glyph[at(l, best)]) best = end;
                                }
                                if (end - k <= 2 && !marked && sum >= int(mark)) kept[at(l, best)] = 1;
                                k = end;
                            }
                        }
                    };
                    runs(w, h, [&](int x, int y) { return size_t(y) * size_t(w) + size_t(x); });
                    runs(h, w, [&](int y, int x) { return size_t(y) * size_t(w) + size_t(x); });
                    for (size_t p = 0; p < glyph.size(); ++p) {
                        if (kept[p]) glyph[p] = 255;
                    }
                }
                const int32_t left = int32_t(std::floor(x)) + x0, top = int32_t(std::lround(baseline)) + y0;
                for (int gy = 0; gy < h; ++gy) {
                    const int32_t sy = top + gy;
                    if (sy < clip.top || sy >= clip.bottom) continue;
                    uint32_t* row = &screen->pixels[size_t(sy) * screen->width];
                    for (int gx = 0; gx < w; ++gx) {
                        const int32_t sx = left + gx;
                        // (Hard edges: each point wholly on or off, at the mark.)
                        const uint32_t cover = glyph[size_t(gy) * w + gx];
                        const uint32_t a = (gray ? cover : cover >= mark ? 255u : 0u) * color[0] / 255;
                        if (a == 0 || sx < clip.left || sx >= clip.right) continue;
                        const uint32_t q = row[sx];
                        row[sx] = rgb((color[1] * a + (q & 0xFF) * (255 - a)) / 255, (color[2] * a + ((q >> 8) & 0xFF) * (255 - a)) / 255,
                                      (color[3] * a + ((q >> 16) & 0xFF) * (255 - a)) / 255);
                    }
                }
            }
            x += advance(i);
        }
        y += lineHeight;
    }
    return total;
}

}  // namespace krol::game
