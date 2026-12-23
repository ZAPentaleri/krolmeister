// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"
#include "engine_panelhost.h"

namespace krol::game {

// ── The text box on the frame (game V01) ──────────────────────────────
// (BootData::FrameTextBox.) A conversation writes its caption and replies on a page as tall as
// TBOX's page, of which a window of TBOX's window size is shown at the summary's text box rectangle; a thumb beside it
// scrolls the window over the rows written. The fourteen pieces and the thumb are drawn over it at every frame, the
// window only while words are on the page, the frame showing there otherwise. The words stay after the conversation; a
// scene load takes them down. Every copy leaves out its rectangle's right column and bottom row, as the original's.

int32_t Engine::frameTextFullRange() const {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    return (t.page.bottom - t.page.top + 1) - (t.window.bottom - t.window.top + 1);
}

// (The new game's set-up: the thumb at the top, the whole page to scroll and nothing written; the page itself is left.)
void Engine::resetFrameText() {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    FrameTextRun& r = frameText_;
    r.written = false;
    r.latch = -1;
    r.drag = 0;
    r.replyCount = r.markCount = 0;
    r.share = 0;
    r.thumbTop = t.trackTop;
    r.range = frameTextFullRange();
    r.scroll = int32_t(double(r.range) * double(r.share));
}

// (Each scene load, and a conversation with captions off and no reply to show: the frame shows in the box again, and
// the thumb's travel spans the whole page.)
void Engine::blankFrameText() {
    frameText_.written = false;
    frameText_.range = frameTextFullRange();
}

void Engine::frameTextBoxDone() {
    if (!boot_.frameTextBox.read) return;
    frameText_.range = frameTextFullRange();
    slideFrameText(0);
}

// (The original's slide to a place: hundredths of the thumb's travel, the thumb's top cut to a whole row; the window's
// top that share of the rows to scroll. As its page steps, it is skipped within four frames of the last step.)
void Engine::slideFrameText(int32_t hundredths) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    FrameTextRun& r = frameText_;
    if (r.latch != -1) return;
    r.latch = 0;
    const int32_t travel = t.trackBottom - t.trackTop + 1;
    r.thumbTop = std::clamp(int32_t(double(hundredths) / 100.0 * double(travel)) + t.trackTop, t.trackTop, t.trackBottom);
    r.share = float(r.thumbTop - t.trackTop) / float(travel);
    r.scroll = int32_t(double(r.range) * double(r.share));
    const int32_t rows = t.window.bottom - t.window.top;
    if (r.scroll < t.page.top) r.scroll = t.page.top;
    else if (r.scroll + rows > t.page.bottom) r.scroll = t.page.bottom - rows;
}

// (A page step: way 1 up by the share of the window's rows counted with its last, way 2 down by the share of them
// counted without it, each cut to a whole row; then the thumb is put at the window's share of the rows to scroll.)
void Engine::pageFrameText(int way) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    FrameTextRun& r = frameText_;
    if (r.latch != -1) return;
    r.latch = 0;
    const int32_t rows = t.window.bottom - t.window.top;
    if (way == 1) r.scroll -= int32_t(double(rows + 1) * double(t.pageShare));
    else if (way == 2) r.scroll += int32_t(double(rows) * double(t.pageShare));
    if (r.scroll < t.page.top) r.scroll = t.page.top;
    else if (r.scroll + rows > t.page.bottom) r.scroll = t.page.bottom - rows;
    else if (t.page.top + r.range <= r.scroll) r.scroll = t.page.top + r.range;
    const float share = r.scroll > 0 ? float(r.scroll) / float(r.range) : 0.0f;
    const int32_t travel = t.trackBottom - t.trackTop + 1;
    r.thumbTop = std::clamp(int32_t(double(travel) * double(share)) + t.trackTop, t.trackTop, t.trackBottom);
}

bool Engine::overFrameTextThumb() const {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    const int32_t left = t.thumbMiddle - (t.thumbSource.right - t.thumbSource.left) / 2 - 1;
    const int32_t right = left + (t.thumbSource.right - t.thumbSource.left);
    const int32_t top = frameText_.thumbTop, bottom = top + (t.thumbSource.bottom - t.thumbSource.top);
    return pointerX_ >= left && pointerX_ <= right && pointerY_ >= top && pointerY_ <= bottom;
}

// (The box answers while words are up or a conversation runs, the pointer within its rectangle, edges in; then the
// first reply whose area holds the pointer's place on the page, else the first page mark's.)
bool Engine::frameTextHit(int16_t& reply, int16_t& mark) const {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    const FrameTextRun& r = frameText_;
    reply = mark = -1;
    if (!(r.written || talking_ != nullptr)) return false;
    if (pointerX_ < t.place.left || pointerX_ > t.place.right || pointerY_ < t.place.top || pointerY_ > t.place.bottom) return false;
    const int32_t x = int32_t(int16_t(pointerX_ - t.place.left));
    const int32_t y = int32_t(int16_t(r.scroll + int16_t(pointerY_ - t.place.top)));
    const auto holds = [&](const FrameTextRun::Area& a) { return a.left <= x && a.right >= x && a.top <= y && a.bottom >= y; };
    for (int16_t i = 0; i < r.replyCount && size_t(i) < r.replies.size(); ++i) {
        if (holds(r.replies[size_t(i)])) {
            reply = i;
            return true;
        }
    }
    for (int16_t i = 0; i < r.markCount && size_t(i) < r.marks.size(); ++i) {
        if (holds(r.marks[size_t(i)])) {
            mark = i;
            return true;
        }
    }
    return true;
}

// (Each frame of play: four frames after a page step or slide, another may be taken.)
void Engine::tickFrameText() {
    int16_t& latch = frameText_.latch;
    latch = latch >= 0 && latch <= 2 ? int16_t(latch + 1) : int16_t(-1);
}

// (Each frame, the pointer over the thumb: pressed, it is taken; moved up or down while pressed, the thumb follows the
// pointer's rows and the window that share of the rows to scroll; let go, it is dropped. Off the thumb nothing of
// this runs. The thumb is lit, and a reply under the pointer while the box answers.)
bool Engine::hoverFrameText(bool& over) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    FrameTextRun& r = frameText_;
    if (!t.read || modern() || screen_now_ != Screen::Game) return false;
    if (overFrameTextThumb()) {
        over = true;
        if (r.drag == 0) {
            if (pointerDown_) {
                r.dragY = pointerY_;
                r.drag = 1;
            }
        } else if (r.drag == 1) {
            if (!pointerDown_) r.drag = 0;
            else if (pointerY_ != r.dragY) r.drag = 2;
        } else if (!pointerDown_) {
            r.drag = 0;
        } else if (pointerY_ != r.dragY) {
            r.latch = 0;
            const int32_t travel = t.trackBottom - t.trackTop + 1;
            r.thumbTop = std::clamp<int32_t>(r.thumbTop + int16_t(pointerY_ - r.dragY), t.trackTop, t.trackBottom);
            r.share = float(r.thumbTop - t.trackTop) / float(travel);
            r.scroll = int32_t(double(r.range) * double(r.share));
            const int32_t rows = t.window.bottom - t.window.top;
            if (r.scroll < t.page.top) r.scroll = t.page.top;
            else if (r.scroll + rows > t.page.bottom) r.scroll = t.page.bottom - rows;
            r.dragY = pointerY_;
        }
        return true;
    }
    int16_t reply = -1, mark = -1;
    if (!frameTextHit(reply, mark)) return false;
    over = reply >= 0;
    return true;
}

// (A click: on the thumb, not being dragged, the left button a page down and the right a page up; in the box, the
// left on a reply sets its reply mark (the last clicked is the one a conversation takes), on a page mark a page down,
// the right on a page mark a page up.)
bool Engine::handleFrameText(bool released, bool rightClicked) {
    if (!boot_.frameTextBox.read || modern() || (!released && !rightClicked)) return false;
    if (overFrameTextThumb()) {
        if (frameText_.drag != 2) pageFrameText(released ? 2 : 1);
        return true;
    }
    int16_t reply = -1, mark = -1;
    if (!frameTextHit(reply, mark)) return false;
    if (released && reply >= 0) {
        markReply(reply);
        if (size_t(reply) < choices_.size()) pickedChoice_ = reply;
    } else if (mark >= 0) {
        pageFrameText(released ? 2 : 1);
    }
    return true;
}

void Engine::renderFrameTextBox() {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    FrameTextRun& r = frameText_;
    // (Game 2: the page reaches the screen only on a frame its draw is asked for, and the
    // hover asks it for the next frame while words are up and the pointer, across and down each, is within the box's
    // rectangle now or was at the last frame.)
    const bool redrawn = r.redrawAsked;
    if (t.litFont >= 0) {
        const auto within = [](int32_t v, int32_t low, int32_t high) { return v >= low && v <= high; };
        r.redrawAsked = r.written &&
                        (within(pointerX_, t.place.left, t.place.right) || within(r.lastX, t.place.left, t.place.right)) &&
                        (within(pointerY_, t.place.top, t.place.bottom) || within(r.lastY, t.place.top, t.place.bottom));
        r.lastX = pointerX_;
        r.lastY = pointerY_;
    }
    if (r.written && r.page.width > 0) {
        const Rect source{t.page.left, r.scroll, t.page.right, r.scroll + (t.window.bottom - t.window.top)};
        const Rect place{t.place.left, t.place.top, t.place.left + source.width(), t.place.top + source.height()};
        blit(screen_, place.left, place.top, r.page, source, place.clipped(screen_.bounds()));
        // (Game 2: while a conversation runs, the reply under the pointer is copied from the lit
        // page over the page, its area as the game hands it to its copying, by the hover, after the conversation
        // has put the plain page's area back and before the frame is drawn: so the highlight shows on every frame the
        // page is drawn, from the frame after the pointer comes over the box; on the first, the page as last drawn,
        // without it.)
        int16_t reply = -1, mark = -1;
        if (t.litFont >= 0 && redrawn && talking_ != nullptr && r.litPage.width > 0 && frameTextHit(reply, mark) &&
            reply >= 0) {
            const FrameTextRun::Area& a = r.replies[size_t(reply)];
            const Rect lit{std::max(a.left, source.left), std::max(a.top, source.top), std::min(a.right, source.right),
                           std::min(a.bottom, source.bottom)};
            if (lit.right > lit.left && lit.bottom > lit.top) {
                blit(screen_, place.left + (lit.left - source.left), place.top + (lit.top - source.top), r.litPage, lit,
                     place.clipped(screen_.bounds()));
            }
        }
    }
    // (Game V01 its keyed objects' picture; games 1 and 2 the objects' picture as their frame buttons take it.
    // Games 1 and 2 never read TBOX's fourteen pieces: only game V01 draws them.)
    const Surface* objects = has(Feature::frameTextBoxOrnaments) ? &objectsPicture_ : pointerPicture_.get();
    if (objects == nullptr || objects->width <= 0) return;
    if (has(Feature::frameTextBoxOrnaments)) {
        for (const auto& [source, place] : t.ornaments) blit(screen_, place.left, place.top, *objects, source, screen_.bounds());
    }
    const int32_t left = t.thumbMiddle - (t.thumbSource.right - t.thumbSource.left) / 2 - 1;
    blit(screen_, left, r.thumbTop, *objects, t.thumbSource, screen_.bounds());
}

// (The line writer of the text box's writers: a new line asked steps down by the letter's height and a quarter of it;
// reaching the page's foot less its room there, the words are dropped (false). Then as many characters as stay short
// of the limit (each taken while the piece so far is), drawn back to the last space when more follow, are drawn on the
// row from the pen, which moves on by the whole gathered text's width; past 10 short of the limit it goes back to the
// box's left and asks a new line; so on until the text is drawn. A word too wide for the line, which would keep the
// writer at it for ever, ends the writing of the rest.)
bool Engine::writeFrameLine(Surface& target, size_t font, int32_t color, const std::string& whole, int32_t& x, int32_t& y,
                            bool& newline, int32_t limit, int32_t bottomLimit) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    size_t i = 0;
    for (;;) {
        if (newline) {
            const int32_t h = fonts_.letterHeight(font);
            y += h + h / 4;
            if (y >= bottomLimit) return false;
            newline = false;
        }
        const size_t from = i;
        std::string piece;
        while (fonts_.width(font, piece) + x < limit && i < whole.size()) piece += whole[i++];
        if (quitAsked_) return true;
        if (i < whole.size()) {
            if (!piece.empty()) piece.pop_back();
            const size_t space = piece.rfind(' ');
            piece.resize(space == std::string::npos ? 0 : space + 1);
            i = from + piece.size();
        }
        if (!piece.empty()) {
            fonts_.draw(target, font, x, y, piece, target.bounds(), true, color == 1);
            x += fonts_.width(font, whole);
            if (quitAsked_) return true;
        }
        if (x + 10 > limit) {
            x = t.left;
            newline = true;
        }
        if (i >= whole.size() || (i == from && !newline)) break;
    }
    return true;
}

// (The original's writing of a conversation's text box: its text is the record's caption field, with captions on a
// <n>, then each reply shown as <h n><s n and its sound's name>, its words and <n>, then <e>. The caption must hold its
// begin and end marks (<i>, <o>) within its field, or the game ends with its box. The page is filled with the
// summary's screen color; with captions off the writing begins after <o>. Each character outside the printable set and
// the backslash is passed over; a tag's letter is the first after its <, the rest its argument; a > outside a tag
// works the last tag's letter again with none. The words gather in a line buffer of 5000 bytes, each added at its
// string's end, of which a flush clears only the first 200: so a run of words past 200 characters after a longer one
// takes on the longer one's tail, as in the original. Tags: c the color, f the font, h a reply's area (with a number
// its left and top, the first one clearing the reply marks; without one its right and bottom, grown by half
// the letter's height each way when under 6 rows tall), n a new line, p a page mark's area (r before its number:
// written to the right), r the words to the right then a new line, s the reply's sound (kept by the game, nothing
// drawn), t the indent's spaces, e the end. Each flushing tag writes the words gathered first (see the flush below). At
// the end the rows written, with three times the foot's room, set how far the window may scroll, and
// the thumb goes to the top.)
void Engine::writeFrameTextBox(const std::string& caption, const std::vector<std::pair<std::string, std::string>>& replies) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    if (!t.read || fonts_.count() == 0 || quitAsked_) return;
    FrameTextRun& r = frameText_;
    const bool captions = closedCaptions();
    if (!captions && replies.empty()) {
        blankFrameText();
        return;
    }
    std::string box = caption;
    if (captions) box += "<n>";
    for (size_t k = 0; k < replies.size(); ++k) {
        box += "<h" + std::to_string(k) + "><s" + std::to_string(k) + replies[k].second + ">" + replies[k].first + "<n>";
    }
    box += "<e>";
    writeFrameTextPage(caption, box, false);
    // (Game 2: the same writing again on the lit page, in the lit font; the reply areas and
    // the thumb's range are this second writing's.)
    if (t.litFont >= 0 && !quitAsked_) writeFrameTextPage(caption, box, true);
}

void Engine::writeFrameTextPage(const std::string& caption, const std::string& box, bool lit) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    FrameTextRun& r = frameText_;
    const bool captions = closedCaptions();
    Surface& target = lit ? r.litPage : r.page;
    const int32_t pageWidth = t.page.right + 1, pageHeight = t.page.bottom + 1;
    // (A page whose pixels went with a load, as the lit page does when the load keeps only the plain page, is made
    // again at its size.)
    if (target.width != pageWidth || target.height != pageHeight || target.pixels.size() != size_t(pageWidth) * size_t(pageHeight)) {
        target = Surface(pageWidth, pageHeight);
    }
    if (has(Feature::frameTextBoxOrnaments)) {
        const Palette& p = resources_.palette();
        const uint8_t index = boot_.screenColorIndex;
        fill(target, target.bounds(), rgb(p.rgb[index][0], p.rgb[index][1], p.rgb[index][2]));
    } else {
        const std::array<uint8_t, 3>& c = lit ? t.litFill : t.fill;  // (games 1 and 2: see FrameTextBox::fill)
        fill(target, target.bounds(), rgb(c[0], c[1], c[2]));
    }
    r.replyCount = r.markCount = 0;
    const size_t begin = caption.find("<i>"), end = caption.find("<o>");
    if (begin == std::string::npos || begin >= 1497) {
        messageBoxThenEnd("text-box", "no_begin", "a conversation's caption has no begin mark");
        return;
    }
    if (end == std::string::npos || end >= 1497) {
        messageBoxThenEnd("text-box", "no_end", "a conversation's caption has no end mark");
        return;
    }
    size_t font = std::min(has(Feature::frameTextBoxOrnaments) ? textFont() : size_t(std::max(lit ? t.litFont : t.font, 0)), fonts_.count() - 1);
    int32_t color = t.color;
    int32_t x = t.left, y = t.penTop;
    const int32_t bottomLimit = t.page.bottom - t.bottomRoom, rightLimit = t.page.right - t.rightRoom;
    bool newline = false, ended = false, inTag = false, tagStarted = false, marksCleared = false, toRight = false;
    char tagLetter = 0;
    std::string argument;
    int16_t replyAt = 0, markAt = 0;
    std::array<char, 5000> line{};
    const auto lineText = [&] { return std::string(line.data(), std::find(line.begin(), line.end(), '\0') - line.begin()); };
    const auto add = [&](char c) {
        const size_t at = size_t(std::find(line.begin(), line.end(), '\0') - line.begin());
        if (at + 1 < line.size()) line[at] = c;
    };
    // (The line writer up to the right limit, a page full ending the game with its box (see writeFrameLine); then the
    // buffer's first 200 bytes are cleared.)
    const auto flush = [&]() -> bool {
        if (!writeFrameLine(target, font, color, lineText(), x, y, newline, rightLimit, bottomLimit)) {
            messageBoxThenEnd("text-box", "line_full", "a conversation's text runs past the text box's page");
            return false;
        }
        if (quitAsked_) return false;
        std::fill(line.begin(), line.begin() + 200, '\0');
        return true;
    };
    const auto areaOf = [](auto& areas, int16_t at) -> FrameTextRun::Area& {
        return areas[size_t(std::clamp<int>(at, 0, int(areas.size()) - 1))];
    };
    const auto tag = [&]() -> bool {
        switch (tagLetter) {
            case 'c':
                if (!flush()) return false;
                color = std::atoi(argument.c_str());
                break;
            case 'e':
                ended = true;
                break;
            case 'f':
                if (!flush()) return false;
                font = size_t(std::clamp(std::atoi(argument.c_str()), 0, int(fonts_.count()) - 1));
                break;
            case 'h': {
                if (!flush()) return false;
                if (!argument.empty()) {
                    ++r.replyCount;
                    replyAt = int16_t(std::atoi(argument.c_str()));
                    FrameTextRun::Area& a = areaOf(r.replies, replyAt);
                    a.left = t.left;
                    a.top = y;
                    if (!marksCleared) {
                        clearReplyMarks();
                        marksCleared = true;
                    }
                } else {
                    FrameTextRun::Area& a = areaOf(r.replies, replyAt);
                    a.right = rightLimit;
                    a.bottom = y;
                    if (a.bottom - a.top < 6) {
                        const int32_t half = fonts_.letterHeight(font) / 2;
                        a.top -= half;
                        a.bottom += half;
                        if (a.top < t.penTop) a.top = t.penTop;
                        if (a.bottom > bottomLimit) a.bottom = bottomLimit;
                    }
                }
                break;
            }
            case 'n':
                if (!flush()) return false;
                x = t.left;
                newline = true;
                break;
            case 'p': {
                if (toRight) {
                    x = rightLimit - fonts_.width(font, lineText());
                    areaOf(r.marks, markAt).left = x;
                }
                if (!flush()) return false;
                if (toRight) areaOf(r.marks, markAt).right = x;
                if (!argument.empty()) {
                    ++r.markCount;
                    toRight = argument[0] == 'r';
                    markAt = int16_t(std::atoi(argument.c_str() + (toRight ? 1 : 0)));
                    if (!toRight) areaOf(r.marks, markAt).left = x;
                    areaOf(r.marks, markAt).top = y;
                } else {
                    if (!toRight) areaOf(r.marks, markAt).right = x;
                    areaOf(r.marks, markAt).bottom = y;
                    toRight = false;
                }
                break;
            }
            case 'r':
                x = rightLimit - fonts_.width(font, lineText());
                if (!flush()) return false;
                x = t.left;
                newline = true;
                break;
            case 't':
                for (size_t k = 0; k < t.indent; ++k) add(' ');
                break;
            default:  // (i, o, s and any other: nothing written)
                break;
        }
        return !quitAsked_;
    };
    for (size_t p = captions ? 0 : end + 3; p < box.size() && !ended; ++p) {
        const unsigned char c = (unsigned char)box[p];
        if (c < 0x20 || c > 0x7e || c == '\\') continue;
        if (c == '<') {
            inTag = true;
            tagStarted = false;
            continue;
        }
        if (c == '>') {
            inTag = false;
            if (!tag()) return;
            argument.clear();
            continue;
        }
        if (inTag && !tagStarted) {
            tagLetter = char(c);
            tagStarted = true;
        } else if (inTag) {
            if (argument.size() < 24) argument.push_back(char(c));
        } else {
            add(char(c));
        }
    }
    y += 3 * t.bottomRoom;
    if (bottomLimit <= y) {
        messageBoxThenEnd("text-box", "page_full", "a conversation's text runs past the text box's page");
        return;
    }
    const int32_t windowRows = t.window.bottom - t.window.top + 1;
    r.range = t.page.top + t.window.bottom < y ? (y - t.page.top + 1) - windowRows : 1;
    if (r.range <= 0) r.range = 1;
    slideFrameText(0);
    r.written = true;
}

// (Games 1 and 2: the other records' writer on the box, the one their text box record, their
// telephone and game 1's hints share, and game 2's riddle in the record's own font. Game V01 has the same
// writer, its text box record its only user, of which its data has no record. Games 3 to 6 the same, for the words
// other than a conversation's (sound captions, notices); games 7 to 9 wrap them instead (writeFramePlainLines). It slides the thumb to the top, counts
// no replies or page marks, fills the page with black and writes the text whole, then shows the page; the scroll's
// range stays as it was. Only <, > and the end of the text are its own: every other character is a word's or a tag's.
// The words gather in a buffer of 400 bytes; each flushing tag measures them, adds their width to the line's (past the
// line's room, from the left margin to the right limit, the game ends with its "too wide" box), steps a new line
// asked first (at the page's foot less its room, its "too long" box), draws them at the pen and moves it on by their
// width. Tags: c the color, f the font, h a reply's area (no growing of a short one), p a page mark's area, as the
// conversation's writer; n steps a new line asked first, draws the words without moving on, and asks a new line at the
// left margin; r draws them at the line's room less their width (counted from 0, not the margin) and asks a new line;
// t adds the indent's width to the line's (past its room the "too wide with TAB" box) and the spaces to the words; s
// the reply's sound (kept by the game, nothing drawn); e the end. A > outside a tag works the last tag's letter
// again with none, as the conversation's writer.)
bool Engine::writeFramePlainText(const std::string& text, int32_t fontAsked) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    if (!t.read || !has(Feature::plainTextInFrameTextBox) || modern() || fonts_.count() == 0) return false;
    if (quitAsked_) return true;
    const auto fontAt = [&](int32_t n) { return size_t(std::clamp(n, 0, int(fonts_.count()) - 1)); };
    size_t font = fontAt(fontAsked >= 0 ? fontAsked : t.plainFont);
    if (has(Feature::plainTextWrapsLines)) {
        writeFramePlainLines(text, font);
        return true;
    }
    FrameTextRun& r = frameText_;
    slideFrameText(0);
    r.replyCount = r.markCount = 0;
    const int32_t pageWidth = t.page.right + 1, pageHeight = t.page.bottom + 1;
    if (r.page.width != pageWidth || r.page.height != pageHeight) r.page = Surface(pageWidth, pageHeight);
    fill(r.page, r.page.bounds(), rgb(0, 0, 0));
    int32_t color = t.color;
    int32_t x = t.left, y = t.penTop, lineWidth = 0;
    const int32_t rightLimit = t.page.right - t.rightRoom, bottomLimit = t.page.bottom - t.bottomRoom;
    const int32_t room = rightLimit - t.left + 1;
    bool newline = false, ended = false, inTag = false, tagStarted = false, marksCleared = false, toRight = false;
    char tagLetter = 0;
    std::string argument, words;
    int16_t replyAt = 0, markAt = 0;
    const auto areaOf = [](auto& areas, int16_t at) -> FrameTextRun::Area& {
        return areas[size_t(std::clamp<int>(at, 0, int(areas.size()) - 1))];
    };
    const auto stepLine = [&]() -> bool {
        const int32_t h = fonts_.letterHeight(font);
        y += h + h / 4;
        if (y < bottomLimit) return true;
        messageBoxThenEnd("text-box", "too_long", "a text runs past the text box's page");
        return false;
    };
    const auto tooWide = [&](const char* name) {
        messageBoxThenEnd("text-box", name, "a line of text is wider than the text box", -1, words);
        return false;
    };
    // (The flush of c, f, h and p; a mark to the right is placed at the line's room less the words' width.)
    const auto flush = [&](bool markRight) -> bool {
        if (words.empty()) return true;
        const int32_t w = fonts_.width(font, words);
        lineWidth += w;
        if (lineWidth > room) return tooWide("too_wide");
        if (newline) {
            if (!stepLine()) return false;
            newline = false;
        }
        if (markRight) {
            x = room - w;
            areaOf(r.marks, markAt).left = x;
        }
        fonts_.draw(r.page, font, x, y, words, r.page.bounds(), true, color == 1);
        x += w;
        if (markRight) areaOf(r.marks, markAt).right = x;
        words.clear();
        return true;
    };
    // (n and r: a new line asked is stepped first; the words drawn at the pen, or to the right; then a new line.)
    const auto endLine = [&](bool right) -> bool {
        if (newline && !stepLine()) return false;
        if (!words.empty()) {
            const int32_t w = fonts_.width(font, words);
            if (lineWidth + w > room) return tooWide("too_wide");
            fonts_.draw(r.page, font, right ? room - w : x, y, words, r.page.bounds(), true, color == 1);
            words.clear();
        }
        x = t.left;
        newline = true;
        lineWidth = 0;
        return true;
    };
    const auto tag = [&]() -> bool {
        switch (tagLetter) {
            case 'c':
                if (!flush(false)) return false;
                color = std::atoi(argument.c_str());
                break;
            case 'e':
                ended = true;
                break;
            case 'f':
                if (!flush(false)) return false;
                font = fontAt(std::atoi(argument.c_str()));
                break;
            case 'h':
                if (!flush(false)) return false;
                if (!argument.empty()) {
                    ++r.replyCount;
                    replyAt = int16_t(std::atoi(argument.c_str()));
                    FrameTextRun::Area& a = areaOf(r.replies, replyAt);
                    a.left = t.left;
                    a.top = y;
                    if (!marksCleared) {
                        clearReplyMarks();
                        marksCleared = true;
                    }
                } else {
                    FrameTextRun::Area& a = areaOf(r.replies, replyAt);
                    a.right = rightLimit;
                    a.bottom = y;
                }
                break;
            case 'n':
                if (!endLine(false)) return false;
                break;
            case 'p':
                if (!flush(toRight)) return false;
                if (!argument.empty()) {
                    ++r.markCount;
                    toRight = argument[0] == 'r';
                    markAt = int16_t(std::atoi(argument.c_str() + (toRight ? 1 : 0)));
                    if (!toRight) areaOf(r.marks, markAt).left = x;
                    areaOf(r.marks, markAt).top = y;
                } else {
                    if (!toRight) areaOf(r.marks, markAt).right = x;
                    areaOf(r.marks, markAt).bottom = y;
                    toRight = false;
                }
                break;
            case 'r':
                if (!endLine(true)) return false;
                break;
            case 't': {
                const std::string spaces(t.indent, ' ');
                lineWidth += fonts_.width(font, spaces);
                if (lineWidth > room) return tooWide("too_wide_tab");
                if (words.size() + spaces.size() < 400) words += spaces;
                break;
            }
            default:  // (s and any other: nothing written)
                break;
        }
        return !quitAsked_;
    };
    for (size_t p = 0; p < text.size() && !ended; ++p) {
        const char c = text[p];
        if (c == '\0') continue;
        if (c == '<') {
            inTag = true;
            tagStarted = false;
            continue;
        }
        if (c == '>') {
            inTag = false;
            if (!tag()) return true;
            argument.clear();
            continue;
        }
        if (inTag && !tagStarted) {
            tagLetter = c;
            tagStarted = true;
        } else if (inTag) {
            if (argument.size() < 20) argument.push_back(c);
        } else if (words.size() + 1 < 400) {
            words.push_back(c);
        }
    }
    r.written = true;
    return true;
}

// (Games 7 to 9: the other records' writer wraps its words. It slides the thumb to the top, counts no replies or page
// marks, fills the page with black and begins in the font given (else TBOX 510's) and TBOX 512's color, the pen at the
// box's left and first row. Only <, > and the end of the text are its own. The words gather until a flushing tag, which
// hands them to the line writer (see writeFrameLine), its limit the line's room (from the left margin to the right
// limit, counted from 0); past the page's foot the words are dropped. Tags: c the color, f the font; h a reply's area,
// with a number its left (the box's) and top (the pen's row less the letter's height), the first one clearing the reply
// marks, without one its right (the right limit) and bottom (the row and the letter's height), grown by half the
// letter's height each way, within the pen's first row and the page's foot less its room, when under 6 rows tall; p a
// page mark's area (r before its number: the words put against the room, less their width); n a new line at the left;
// r the words against the room, then a new line at the left; t the indent's spaces added to the words; s the reply's
// sound (kept by the game, nothing drawn); e the end, the words gathered since the last flush left unwritten, as at the
// text's end. A > outside a tag works the last tag's letter again with none. Then, with three times the foot's room
// added to the rows written, the page's end ends the game with its box; the rest sets how far the window may scroll,
// as a conversation's, and the thumb goes to the top.)
void Engine::writeFramePlainLines(const std::string& text, size_t font) {
    const BootData::FrameTextBox& t = boot_.frameTextBox;
    FrameTextRun& r = frameText_;
    const auto fontAt = [&](int32_t n) { return size_t(std::clamp(n, 0, int(fonts_.count()) - 1)); };
    int32_t color = t.color;
    int32_t x = t.left, y = t.penTop;
    const int32_t rightLimit = t.page.right - t.rightRoom, bottomLimit = t.page.bottom - t.bottomRoom;
    const int32_t room = rightLimit - t.left + 1;
    bool newline = false, ended = false, inTag = false, tagStarted = false, marksCleared = false, toRight = false;
    char tagLetter = 0;
    std::string argument, words;
    int16_t replyAt = 0, markAt = 0;
    const auto areaOf = [](auto& areas, int16_t at) -> FrameTextRun::Area& {
        return areas[size_t(std::clamp<int>(at, 0, int(areas.size()) - 1))];
    };
    const auto flush = [&]() {
        writeFrameLine(r.page, font, color, words, x, y, newline, room, bottomLimit);
        words.clear();
    };
    const auto tag = [&]() {
        switch (tagLetter) {
            case 'c':
                flush();
                color = std::atoi(argument.c_str());
                break;
            case 'e':
                ended = true;
                break;
            case 'f':
                flush();
                font = fontAt(std::atoi(argument.c_str()));
                break;
            case 'h': {
                flush();
                const int32_t h = fonts_.letterHeight(font);
                if (!argument.empty()) {
                    ++r.replyCount;
                    replyAt = int16_t(std::atoi(argument.c_str()));
                    FrameTextRun::Area& a = areaOf(r.replies, replyAt);
                    a.left = t.left;
                    a.top = y - h;
                    if (!marksCleared) {
                        clearReplyMarks();
                        marksCleared = true;
                    }
                } else {
                    FrameTextRun::Area& a = areaOf(r.replies, replyAt);
                    a.right = rightLimit;
                    a.bottom = y + h;
                    if (a.bottom - a.top < 6) {
                        a.top -= h / 2;
                        a.bottom += h / 2;
                        if (a.top < t.penTop) a.top = t.penTop;
                        if (a.bottom > bottomLimit) a.bottom = bottomLimit;
                    }
                }
                break;
            }
            case 'n':
                flush();
                x = t.left;
                newline = true;
                break;
            case 'p':
                if (toRight) {
                    x = room - fonts_.width(font, words);
                    areaOf(r.marks, markAt).left = x;
                }
                flush();
                if (toRight) areaOf(r.marks, markAt).right = x;
                if (!argument.empty()) {
                    ++r.markCount;
                    toRight = argument[0] == 'r';
                    markAt = int16_t(std::atoi(argument.c_str() + (toRight ? 1 : 0)));
                    if (!toRight) areaOf(r.marks, markAt).left = x;
                    areaOf(r.marks, markAt).top = y;
                } else {
                    if (!toRight) areaOf(r.marks, markAt).right = x;
                    areaOf(r.marks, markAt).bottom = y;
                    toRight = false;
                }
                break;
            case 'r':
                x = room - fonts_.width(font, words);
                flush();
                x = t.left;
                newline = true;
                break;
            case 't':
                words += std::string(t.indent, ' ');
                break;
            default:  // (s and any other: nothing written)
                break;
        }
    };
    slideFrameText(0);
    r.replyCount = r.markCount = 0;
    const int32_t pageWidth = t.page.right + 1, pageHeight = t.page.bottom + 1;
    if (r.page.width != pageWidth || r.page.height != pageHeight) r.page = Surface(pageWidth, pageHeight);
    fill(r.page, r.page.bounds(), rgb(0, 0, 0));
    for (size_t p = 0; p < text.size() && !ended && !quitAsked_; ++p) {
        const char c = text[p];
        if (c == '\0') continue;
        if (c == '<') {
            inTag = true;
            tagStarted = false;
            continue;
        }
        if (c == '>') {
            inTag = false;
            tag();
            argument.clear();
            continue;
        }
        if (inTag && !tagStarted) {
            tagLetter = c;
            tagStarted = true;
        } else if (inTag) {
            if (argument.size() < 24) argument.push_back(c);
        } else if (words.size() + 1 < 5000) {
            words.push_back(c);
        }
    }
    if (quitAsked_) return;
    y += 3 * t.bottomRoom;
    if (bottomLimit <= y) {
        messageBoxThenEnd("text-box", "page_full", "a text runs past the text box's page");
        return;
    }
    const int32_t windowRows = t.window.bottom - t.window.top + 1;
    r.range = t.page.top + t.window.bottom < y ? (y - t.page.top + 1) - windowRows : 1;
    if (r.range <= 0) r.range = 1;
    slideFrameText(0);
    r.written = true;
}

}  // namespace krol::game
