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

// ── interface and text drawing ───────────────────────────────────────────

void Engine::renderInterface() {
    renderFrameInventory();
    renderFrameButtonLooks();
    const auto drawIcon = [&](int16_t item, const Rect& slot, bool lit) {
        if (!itemIcons_ || item < 0 || size_t(item) >= boot_.items.size()) return;
        const ItemInfo& info = boot_.items[size_t(item)];
        const Rect& icon = lit && !info.litIcon.empty() ? info.litIcon : info.icon;
        blit(screen_, slot.left + (slot.width() - icon.width()) / 2, slot.top + (slot.height() - icon.height()) / 2,
             *itemIcons_, icon, screen_.bounds());
    };
    // Each bar icon in the look that fits: switched off, pressed, or with the pointer over it.
    // (As it rests it is already part of the frame's picture.)
    // (Game 10: in the bar's raised state, while the framed text box is up, the bar draws none
    // of its buttons' looks, so each shows its resting look, the frame's.)
    for (const BarButton& button : boot_.buttons) {
        if (framedBoxUp()) break;
        const bool over = pointerShown_ && !inventoryOpen_ && button.area.contains(pointerX_, pointerY_);
        const bool purse = int32_t(button.id) == boot_.purseButton;
        const int look = barIconOff(button.id) ? 3 : over && pointerDown_ && !purse ? 2 : over ? 1 : 0;
        if (button.image.empty() || !resources_.has(button.image)) continue;
        if (look == 0) {
            const uint8_t news = button.id == kPhoneButton ? phone_.news() : button.id < iconNews_.size() ? iconNews_[button.id] : 0;
            if (news && !button.news.empty()) {
                blit(screen_, button.area.left, button.area.top, *resources_.image(button.image), button.news, screen_.bounds());
            }
            continue;
        }
        blit(screen_, button.area.left, button.area.top, *resources_.image(button.image), button.look[size_t(look)], screen_.bounds());
        // The purse is not pressed: with the pointer over it, it shows how much money there is.
        // (Game 12: always resource 0, its amount cut toward zero, and nothing at all when
        // it has no decimals. The game writes its money sign before the digits.)
        // (Game 13: as game 12. Game 14: resource 0 cut toward zero, written 15 in and 8
        // below the middle, nothing only when its decimals are below 0, with none no point. Game 15: resource 0 of
        // the character played, cut toward zero, 20 in and at the middle, the same rule for the decimals. The sign
        // is each game's own text, read from the package: the text of the sign and the point the game writes
        // for an amount below one, of which the sign is all but the point; a package without it writes none.)
        const bool firstResource = has(Feature::purseShowsFirstResource);
        const int32_t shownResource = firstResource ? 0 : moneyResource_;
        const bool shown = shownResource >= 0 && size_t(shownResource) < boot_.resources.size() &&
                           (form<PurseForm>(Layout::purseForm) != PurseForm::none ? int16_t(boot_.resources[size_t(shownResource)].decimals) >= 0
                            : !(firstResource && boot_.resources[size_t(shownResource)].decimals == 0));
        if (purse && over && shown && boot_.resources[size_t(shownResource)].font < fonts_.count()) {
            const BootData::Resource& money = boot_.resources[size_t(shownResource)];
            const PurseForm purse = form<PurseForm>(Layout::purseForm);
            const int32_t inX = purse == PurseForm::nearMiddle ? 15 : purse == PurseForm::atMiddle ? 20 : 12;
            const int32_t belowMiddle = purse == PurseForm::nearMiddle ? 8 : purse == PurseForm::atMiddle ? 0 : 10;
            const int32_t x = button.area.left + inX;
            const int32_t y = button.area.top + button.area.height() / 2 + belowMiddle - fonts_.lineHeight(money.font) + 1;
            const double amount = firstResource ? std::trunc(resource(size_t(shownResource))) : resource(size_t(shownResource));
            std::string sign = firstResource ? placedText("purse", "sign_point") : std::string();
            if (!sign.empty()) sign.pop_back();  // (the point)
            fonts_.draw(screen_, money.font, x, y, sign + amountText(amount, money.decimals), screen_.bounds());
        }
    }
    // An item in hand shows as the pointer only: the bar's icon keeps its usual look. (The items'
    // small pictures stand on black, made for the black places of the inventory and nowhere else.)
    if (!inventoryOpen_) return;
    if (inventoryPicture_) {
        blit(screen_, boot_.inventoryArea.left, boot_.inventoryArea.top, *inventoryPicture_, boot_.inventorySource, screen_.bounds());
    } else {
        darken(screen_, boot_.inventoryArea, 200);
    }
    if (boot_.inventoryControls.read) renderInventoryControls();
    const std::vector<int16_t> shown = inventoryShown();
    for (size_t n = 0; n < shown.size() && n < boot_.inventorySlots.size(); ++n) {
        drawIcon(shown[n], boot_.inventorySlots[n], n < inventoryLit_.size() && inventoryLit_[n]);
    }
}

bool Engine::conversationRecordRunning() const {
    return talking_ != nullptr && std::any_of(records_.begin(), records_.end(), [&](const std::unique_ptr<Record>& r) {
               return r.get() == talking_ && !r->done;
           });
}

size_t Engine::captionLineCount(const std::string& text) const {
    if (fonts_.count() == 0) return 0;
    const size_t font = std::min<size_t>(textFont(), fonts_.count() - 1);
    const Rect& strip = boot_.captionArea;
    const int32_t left = strip.left + boot_.captionLeft;
    return fonts_.wrap(font, text, strip.right - left).size();
}

bool Engine::captionInTextBox() const {
    if (boot_.conversationBox.image.empty() && boot_.captionBox.image.empty()) return false;
    if (textKind_ == TextKind::Conversation || !choices_.empty()) return true;
    if (fonts_.count() == 0 || boot_.captionBox.image.empty()) return false;
    if (captionPlace_ != CaptionPlace::ByLength) return captionPlace_ == CaptionPlace::Box;
    const size_t font = std::min<size_t>(textFont(), fonts_.count() - 1);
    const Rect& strip = boot_.captionArea;
    const int32_t left = strip.left + boot_.captionLeft;
    return fonts_.wrap(font, caption_, strip.right - left).size() > 2;
}

// Draws the caption and any replies. The original shows these in a pop-up
// panel; this pass uses a plain dark box that grows upward from the text strip.
void Engine::renderText() {
    choiceAreas_.clear();
    textThumbHover_ = {};
    textBoxUp_ = false;
    tallCaptionUp_ = false;
    textWheelStep_ = 0;  // (set again by renderTextBox for the pop-up it draws)
    if (boot_.frameTextBox.read) {
        renderFrameTextBox();  // (game V01, games 1 and 2: the text box on the frame, see "The text box on the frame")
        // (Games 1 and 2: their other records' words are written on the same box (writeFramePlainText); only words
        // of Krolmeister's own, which the originals do not have, keep the plain box.)
        // (Games 3 to 9: every text of theirs is on the box, see showText.)
        if (has(Feature::captionOnlyInFrameTextBox) || has(Feature::captionsInFrameWindow) || textKind_ == TextKind::Conversation ||
            caption_.empty()) {
            return;
        }
    }
    if (fonts_.count() == 0) return;
    // (A conversation keeps its pop-up from its first line to its end, also between lines, when no words are up:
    // shown and taken away with each line, the pop-up flickered back to the bar at every change of scene.)
    // (Also while the scene holds a conversation that has not yet begun: some wait on a short record first.)
    // (Games 10 to 12: the pop-up goes with each conversation
    // record, shown as it begins and put away as it ends; between two lines no frame is shown (see render).)
    const bool popupPerRecord = has(Feature::conversationPopupPerRecord);
    const bool conversing = (!boot_.conversationBox.image.empty() || !boot_.captionBox.image.empty()) &&
                            (popupPerRecord ? conversationRecordRunning()
                                       : talking_ != nullptr || std::any_of(records_.begin(), records_.end(), [](const std::unique_ptr<Record>& r) {
                                             return r->isConversation() && !r->done;
                                         }));
    if (caption_.empty() && choices_.empty() && !conversing) return;
    const size_t font = std::min<size_t>(textFont(), fonts_.count() - 1);
    const size_t choiceFont = std::min<size_t>(kChoiceFont, fonts_.count() - 1);
    if (!boot_.conversationBox.image.empty() || !boot_.captionBox.image.empty()) {
        // (Games 10 and 11 on: a conversation is written in its pop-up over the bar, and so is a caption of more than
        // two lines; a shorter caption is written in the bar's own strip, at its caption rectangle. As in games
        // 11, 13, 14 and 15; the line count's limit and the insets are the boot data's.)
        const bool talk = textKind_ == TextKind::Conversation || !choices_.empty() || conversing;
        const Rect& strip = boot_.captionArea;
        if (!talk && captionPlace_ == CaptionPlace::TallBar && !boot_.raisedTaskBar.empty() && !boot_.captionBox.image.empty()) {
            // (Game 13: the caption pop-up, drawn over the bar with its words: see renderTallCaption.)
            tallCaptionUp_ = true;
            textBoxUp_ = true;
            return;
        }
        if (!talk && captionPlace_ == CaptionPlace::Framed && boot_.framedWidth > 0 && boot_.framedHeight > 0) {
            // (Game 10: the framed text box's words go on a surface of their own, of the
            // description's size (see BootData::framedWidth), filled black and shown opaque at the bar's caption
            // rectangle. The words are written in font 9 in the conversation text box's layout: the pen from the
            // description's 32nd and 36th bytes (down, then in), as many rows as the room down (its 12th-byte number
            // less its 4th) holds, each row kept short of its 24th-byte number less the 38th byte.)
            const Rect place{strip.left, strip.top, strip.left + boot_.framedWidth, strip.top + boot_.framedHeight};
            fill(screen_, place, rgb(0, 0, 0));
            const int32_t left = place.left + boot_.conversationLeft;
            const int32_t right = place.left + boot_.pageRight - boot_.conversationRightRoom;
            const int32_t room = place.top + boot_.shownBottom - boot_.shownTop;
            int32_t y = place.top + boot_.conversationTop - fonts_.letterHeight(font) + 1;
            for (const std::string& line : fonts_.wrap(font, caption_, std::max(right - left, 1))) {
                if (y >= place.bottom || y > room) break;
                fonts_.draw(screen_, font, left, y, line, place);
                y += fonts_.lineHeight(font);
            }
            return;
        }
        if (!talk) {
            // (Game 15: the strip's words are written in the conversation's layout, from the
            // text box description's 36th byte in and on its 32nd byte down as the pen, never the caption's. The strip
            // has no surface of its own: its words go into the text box's own surface, shown at the boot summary's
            // text box rectangle and clipped to it, each row kept short of the page's right less the description's
            // 38th byte, strictly, as the conversation's page.)
            const bool usesConversationPen = has(Feature::conversationPen);
            const Rect& stripPlace = usesConversationPen ? boot_.textbox : strip;
            const int32_t left = stripPlace.left + (usesConversationPen ? boot_.conversationLeft : boot_.captionLeft);
            const int32_t stripWidth =
                usesConversationPen ? std::max(boot_.pageRight - boot_.conversationRightRoom - boot_.conversationLeft - 1, 1) : strip.right - left;
            const std::vector<std::string> lines = fonts_.wrap(font, caption_, stripWidth);
            const bool strip2 = captionPlace_ == CaptionPlace::Strip ||
                                (captionPlace_ == CaptionPlace::ByLength && lines.size() <= 2);
            if (strip2 || boot_.captionBox.image.empty()) {
                // (Game 11: the strip's surface is drawn at the bar's caption rectangle and
                // its letters stand on the caption pen, the description's 72nd byte down: each row's top is that
                // less the font's height, plus one; games 12, 13 and 14 the same, the strip at
                // the TASK chunk's caption rectangle. Game 15: the same rule on the conversation layout's pen, from
                // the text box rectangle's top.)
                const bool stripPen = has(Feature::textLayouts);
                const int32_t pen = usesConversationPen ? boot_.conversationTop : boot_.captionTop;
                int32_t y = stripPen ? stripPlace.top + pen - fonts_.letterHeight(font) + 1 : stripPlace.top + 2;
                for (size_t i = 0; i < lines.size() && i < 2; ++i) {
                    fonts_.draw(screen_, font, left, y, lines[i], stripPlace);
                    y += fonts_.lineHeight(font);
                }
                return;
            }
        }
        textBoxUp_ = true;
        return;
    }
    // (Games 3 to 9: the words go in the frame's text window, as wide as the window; the others under the view, as
    // wide as the view.)
    const bool inWindow = has(Feature::captionsInFrameWindow);
    const Rect across = inWindow ? boot_.captionArea : boot_.viewport;
    const int32_t left = across.left + 8;
    const int32_t width = across.width() - 16;
    const int32_t lineHeight = fonts_.lineHeight(font);
    const std::vector<std::string> captionLines = fonts_.wrap(font, caption_, width);
    std::vector<std::vector<std::string>> choiceLines;
    size_t total = captionLines.size();
    for (const std::string& choice : choices_) {
        choiceLines.push_back(fonts_.wrap(choiceFont, choice, width - 12));
        total += choiceLines.back().size();
    }
    const int32_t gap = choices_.empty() ? 0 : 6 * int32_t(choices_.size());
    const int32_t height = int32_t(total) * lineHeight + gap + 6;
    const int32_t stripTop = boot_.captionArea.top, bottom = boot_.captionArea.bottom;
    const int32_t top = std::min(stripTop, bottom - height);
    const Rect panel{across.left, top, across.right, bottom};
    if (top < stripTop) darken(screen_, {panel.left, top, panel.right, stripTop}, 215);
    int32_t y = top + 3;
    for (const std::string& line : captionLines) {
        fonts_.draw(screen_, font, left, y, line, panel);
        y += lineHeight;
    }
    for (size_t i = 0; i < choiceLines.size(); ++i) {
        y += 6;
        const int32_t startY = y;
        for (const std::string& line : choiceLines[i]) {
            fonts_.draw(screen_, choiceFont, left + 12, y, line, panel);
            y += lineHeight;
        }
        choiceAreas_.push_back({panel.left, startY - 3, panel.right, y + 3});
    }
}

// (Game 13: the tall state is the caption pop-up (SCTB), not the bar. Its normal part is drawn
// at its place, then its scroll bar: the track's own picture at the track's place and the thumb over it. The words go
// on a page as wide as the boot summary's raised area, in the conversation's layout (the game writes them as the
// conversation's): from the text box description's 36th byte in and its 32nd byte down, kept the description's 38th
// byte from the page's right, shown in that area of the screen and scrolled by the pop-up's
// scroll bar, whose thumb's full travel spans the words' overflow in steps of a hundredth; the thumb's picture follows
// the bar's state, and a bar whose description gives state 4 is not drawn. Game 12: the same
// routines, its tall state being its SCTB pop-up and its words written in the conversation's layout.)
void Engine::renderTallCaption() {
    const BootData::TextBox& box = boot_.captionBox;
    std::shared_ptr<const Surface>& picture = textBoxPictures_[box.image];
    try {
        if (!picture) picture = resources_.image(box.image);
    } catch (const Error& ex) {
        log("text box picture " + box.image + " could not be read: " + ex.what());
        textBoxUp_ = false;
        return;
    }
    blit(screen_, box.place.left, box.place.top, *picture, box.source, screen_.bounds());
    textBoxPlace_ = {box.place.left, box.place.top, box.place.left + box.source.width(), box.place.top + box.source.height()};
    const size_t font = std::min<size_t>(textFont(), fonts_.count() - 1);
    const Rect& bar = boot_.raisedTaskBar;
    const int32_t left = bar.left + boot_.conversationLeft;
    // (Game 13: words are taken while x + width stays short of the limit, strictly, and the pen is
    // the letters' bottom row: each row's top is the pen less the font's height, plus one.)
    const std::vector<std::string> lines = fonts_.wrap(font, caption_, std::max(bar.right - boot_.conversationRightRoom - left - 1, 1));
    const int32_t lineHeight = fonts_.lineHeight(font);
    textScrollMost_ = std::max(boot_.conversationTop + int32_t(lines.size()) * lineHeight - bar.height(), 0);
    textScroll_ = std::clamp(textScroll_, 0, textScrollMost_);
    int32_t y = bar.top + boot_.conversationTop - (fonts_.letterHeight(font) - 1) - textScroll_;
    for (const std::string& line : lines) {
        if (y >= bar.bottom) break;
        fonts_.draw(screen_, font, left, y, line, bar);
        y += lineHeight;
    }
    renderTextSlider(box, *picture);
}

// A pop-up's scroll bar (game 13's caption pop-up; games 11 to 15's conversation pop-up, the same slider class):
// the track's own picture at the track's place, then the thumb's picture for its state.
void Engine::renderTextSlider(const BootData::TextBox& box, const Surface& picture) {
    textBoxTrack_ = box.track;
    textThumbHeight_ = box.thumbSource.height();
    textThumbHover_ = {};
    if (!pointerDown_) tallThumbPressY_ = -1;
    if (box.barState == 4) {  // (the bar's description says it is not drawn: neither track nor thumb)
        textBoxTrack_ = {};
        return;
    }
    if (!box.trackSource.empty()) blit(screen_, box.track.left, box.track.top, picture, box.trackSource, screen_.bounds());
    const int32_t travel = std::max(box.track.height() - textThumbHeight_, 0);
    const int32_t at = box.track.top + std::clamp(tallThumbAt_, 0, travel);
    // The thumb's picture by the bar's state (game 13): the dragged picture is never shown; from
    // the press on the thumb to the release it is the pressed one when the description's 174th-byte word is set,
    // otherwise as the hover gives; hovered while the pointer is over it when the 170th-byte word is set; else normal.
    // (Game 13: the hover area runs across from the thumb's left + 5 to its right + 5 and down
    // from its top + 5 to its bottom + 10, edges included: a real shift, the pointer's own point and the thumb's drawn
    // rectangle being in the same figures.)
    const Rect thumbPlace{box.track.left, at, box.track.left + box.thumbSource.width(), at + textThumbHeight_};
    textThumbHover_ = {thumbPlace.left + 5, thumbPlace.top + 5, thumbPlace.right + 6, thumbPlace.bottom + 11};
    const bool overThumb = textThumbHover_.contains(pointerX_, pointerY_);
    size_t state = 0;
    if (box.hoverWord && overThumb) state = 1;
    if (tallThumbPressY_ >= 0 && box.pressWord) state = 2;
    const Rect& thumb = box.thumbStates[state].empty() ? box.thumbSource : box.thumbStates[state];
    if (!thumb.empty()) blit(screen_, box.track.left, at, picture, thumb, screen_.bounds());
}

// (Games 10 to 15: the conversation's line and replies are
// one page, written twice as the record begins, into a normal page in the description's normal font (its 84th-byte
// word) and a lit page in its lit font (86th); the reply areas and the scroll's most are those the second writing
// leaves. The pen starts at the 36th byte in and the 32nd byte down, and the pen's y is the letters' bottom row: each
// letter's top is the pen less its height, plus one. Words are taken while the pen's x and the line's width stay
// short of the page's right less the 38th byte; each further line is the font's step (its height and a ninth) lower;
// before each reply a full step and then a half step (with captions off the first reply starts at the pen's start);
// no indent. A reply's area runs from the pen's left to that limit and from its first row's pen less the font's
// height to its last row's pen plus half the height, edges in. The page is shown from its view top, the thumb's
// hundredths of the scroll's most, which is the last row's pen and three times the 34th byte, less the shown rows,
// at least 1. Under the pointer, inside the text rectangle, a reply's area is drawn from the lit page.)
void Engine::renderConversationPage(const BootData::TextBox& box, const Surface& picture) {
    const Rect& area = box.text;
    const size_t last = fonts_.count() - 1;
    const size_t fonts[2] = {std::min(boot_.normalFont, last), std::min(boot_.litFont, last)};
    const int32_t left = boot_.conversationLeft, limit = boot_.pageRight - boot_.conversationRightRoom;
    struct Row {
        std::string text;
        int32_t pen;
    };
    std::vector<Row> rows[2];
    std::vector<Rect> areas;
    int32_t lastPen = boot_.conversationTop;
    for (int which = 0; which < 2; ++which) {
        const size_t f = fonts[which];
        const int32_t h = fonts_.letterHeight(f), step = fonts_.lineHeight(f);
        const int32_t wrapWidth = std::max(limit - left - 1, 1);  // (x + width < limit, strictly)
        areas.clear();
        int32_t pen = boot_.conversationTop;
        bool any = false;
        for (const std::string& line : fonts_.wrap(f, caption_, wrapWidth)) {
            if (any) pen += step;
            rows[which].push_back({line, pen});
            any = true;
        }
        for (const std::string& choice : choices_) {
            if (any) pen += step + step / 2;
            const int32_t first = pen;
            bool row = false;
            for (const std::string& line : fonts_.wrap(f, choice, wrapWidth)) {
                if (row) pen += step;
                rows[which].push_back({line, pen});
                row = true;
            }
            any = true;
            int32_t top = first - h, bottom = pen + h / 2;
            if (bottom - top + 1 < 6) {
                top -= h / 2;
                bottom += h / 2;
            }
            top = std::max(top, boot_.conversationTop);
            bottom = std::min(bottom, boot_.pageBottom - boot_.conversationBottomRoom);
            areas.push_back({left, top, limit + 1, bottom + 1});
        }
        lastPen = pen;
    }
    const int32_t shown = std::max(boot_.shownBottom - boot_.shownTop + 1, 1);
    textScrollMost_ = std::max(lastPen + 3 * boot_.conversationBottomRoom - boot_.pageTop + 1 - shown, 1);
    // The view top follows the thumb, each frame: its offset in whole hundredths of its travel, that many hundredths
    // of the scroll's most.
    const int32_t travel = std::max(box.track.height() - box.thumbSource.height(), 0);
    tallThumbAt_ = std::clamp(tallThumbAt_, 0, travel);
    textScroll_ = 0;
    if (box.slider && travel > 0) {
        const long position = std::lround(100.0 * tallThumbAt_ / travel);
        textScroll_ = int32_t(std::lround(double(position) / 100.0 * textScrollMost_));
    }
    textScroll_ = std::clamp(textScroll_, 0, textScrollMost_);
    const int32_t viewTop = boot_.pageTop + textScroll_;
    // The two pages, then the hovered reply's area of the lit one over the normal one.
    const int32_t width = std::max(area.width(), limit + 1);
    const int32_t height = std::max(lastPen + fonts_.letterHeight(fonts[0]), viewTop + shown) + 1;
    Surface pages[2];
    for (int which = 0; which < 2; ++which) {
        pages[which].resize(width, height, 0);
        const int32_t h = fonts_.letterHeight(fonts[which]);
        for (const Row& row : rows[which]) fonts_.draw(pages[which], fonts[which], left, row.pen - h + 1, row.text, pages[which].bounds());
    }
    int hovered = -1;
    for (size_t i = 0; i < areas.size(); ++i) {
        const Rect onScreen = areas[i].moved(area.left, area.top - viewTop).clipped(area);
        choiceAreas_.push_back(onScreen.empty() ? Rect{} : onScreen);
        if (hovered < 0 && !inventoryOpen_ && talking_ != nullptr && onScreen.contains(pointerX_, pointerY_)) hovered = int(i);
    }
    if (hovered >= 0) {
        const Rect copy = areas[size_t(hovered)].clipped(pages[0].bounds());
        for (int32_t y = copy.top; y < copy.bottom; ++y) {
            for (int32_t x = copy.left; x < copy.right; ++x) {
                pages[0].pixels[size_t(y) * width + x] = pages[1].pixels[size_t(y) * width + x];
            }
        }
    }
    blit(screen_, area.left, area.top, pages[0], Rect{0, viewTop, width, viewTop + shown}, area);
    textBoxTrack_ = {};
    textThumbHover_ = {};
    if (box.slider) renderTextSlider(box, picture);
}

void Engine::renderTextBox() {
    if (tallCaptionUp_) {
        renderTallCaption();
        return;
    }
    const bool talk = textKind_ == TextKind::Conversation || !choices_.empty() ||
                      (has(Feature::conversationPopupPerRecord)
                           ? conversationRecordRunning()
                           : talking_ != nullptr || std::any_of(records_.begin(), records_.end(), [](const std::unique_ptr<Record>& r) {
                                 return r->isConversation() && !r->done;
                             }));
    const BootData::TextBox& box = talk && !boot_.conversationBox.image.empty() ? boot_.conversationBox
                                   : !boot_.captionBox.image.empty() ? boot_.captionBox : boot_.conversationBox;
    std::shared_ptr<const Surface>& picture = textBoxPictures_[box.image];
    try {
        if (!picture) picture = resources_.image(box.image);
    } catch (const Error& ex) {
        log("text box picture " + box.image + " could not be read: " + ex.what());
        textBoxUp_ = false;
        return;
    }
    const Rect& part = box.source;
    blit(screen_, box.place.left, box.place.top, *picture, part, screen_.bounds());
    textBoxPlace_ = {box.place.left, box.place.top, box.place.left + part.width(), box.place.top + part.height()};
    // (Games 12 to 15: the wheel moves the shown pop-up's slider, while it has one, by the
    // pop-up's step: the conversation pop-up's 15 in 12 to 14, every slider's 20 in 15; 12 to 14's caption pop-up has
    // none (0). See Engine::wheelTurned.)
    const bool conversationPage = has(Feature::conversationPageThumb) && &box == &boot_.conversationBox;
    textWheelPage_ = conversationPage;
    textWheelStep_ = 0;
    textWheelTravel_ = std::max(box.track.height() - box.thumbSource.height(), 0);
    if (box.slider && has(Feature::textBoxWheel)) {
        textWheelStep_ = has(Feature::sliderStep20) ? 20 : conversationPage ? 15 : 0;
    }
    if (conversationPage) {
        renderConversationPage(box, *picture);
        return;
    }
    const Rect& area = box.text;
    const size_t font = std::min<size_t>(textFont(), fonts_.count() - 1);
    const size_t choiceFont = std::min<size_t>(kChoiceFont, fonts_.count() - 1);
    // (Games 10 to 15: the writer has two layouts. The conversation's text begins at the
    // text box description's 36th byte in and its 32nd byte down; any other text (a caption) at its 76th byte in and
    // its 72nd byte down. Games 11 and 12 give the conversation's layout to the conversation's own text only; from
    // game 13 on, any text written while a conversation runs takes it too. The replies are kept with the line's
    // layout, and the wrap width is the text rectangle's, not the writer's own limits, in 11 and 12.
    // Games 13 to 15: a row takes words while x + width stays short
    // of the layout's page right less its right room (the conversation's the 24th byte less the 38th, a caption's the
    // 64th less the 78th), strictly. Games 10 to 15's conversation pop-up: see renderConversationPage.)
    const bool layouts = has(Feature::textLayouts);
    const bool ownText = textKind_ == TextKind::Conversation || !choices_.empty();
    const bool talkLayout = layouts && (has(Feature::talkLayoutForCaptions) ? talk || captionTalkLayout_ : ownText);
    int32_t left = area.left + boot_.captionLeft;
    int32_t topInset = talk ? boot_.conversationBottomRoom : 0;
    if (layouts) {
        left = area.left + (talkLayout ? boot_.conversationLeft : boot_.captionLeft);
        topInset = talkLayout ? boot_.conversationTop : boot_.captionTop;
    }
    int32_t width = area.right - left;
    if (has(Feature::textWidthStrict)) {
        const int32_t limit = talkLayout ? boot_.pageRight - boot_.conversationRightRoom : boot_.captionPageRight - boot_.captionRightRoom;
        width = std::max(limit - (left - area.left) - 1, 1);  // (x + width < limit, strictly)
    }
    const int32_t lineHeight = fonts_.lineHeight(font);
    const std::vector<std::string> captionLines = fonts_.wrap(font, caption_, width);
    std::vector<std::vector<std::string>> choiceLines;
    int32_t height = topInset + int32_t(captionLines.size()) * lineHeight;
    for (const std::string& choice : choices_) {
        choiceLines.push_back(fonts_.wrap(choiceFont, choice, width - 12));
        height += 6 + int32_t(choiceLines.back().size()) * fonts_.lineHeight(choiceFont);
    }
    textScrollMost_ = std::max(height - area.height(), 0);
    textScroll_ = std::clamp(textScroll_, 0, textScrollMost_);
    // (Games 10 to 15: a caption pop-up's letters stand on the
    // pen, the 72nd byte down (the 32nd in the conversation's layout): each row's top is the pen less the font's
    // height, plus one.)
    const int32_t standing = has(Feature::textLayouts) ? fonts_.letterHeight(font) - 1 : 0;
    int32_t y = area.top + topInset - standing - textScroll_;
    for (const std::string& line : captionLines) {
        fonts_.draw(screen_, font, left, y, line, area);
        y += lineHeight;
    }
    for (size_t i = 0; i < choiceLines.size(); ++i) {
        y += 6;
        const int32_t startY = y;
        for (const std::string& line : choiceLines[i]) {
            fonts_.draw(screen_, choiceFont, left + 12, y, line, area);
            y += fonts_.lineHeight(choiceFont);
        }
        // (A reply scrolled out of the box cannot be clicked: an empty area stands in its place.)
        const Rect reply{area.left, std::max(startY - 3, area.top), area.right, std::min(y + 3, area.bottom)};
        choiceAreas_.push_back(reply.bottom > reply.top ? reply : Rect{});
    }
    // The slider, while there is more than the box shows: its thumb down the track as far as the text is scrolled.
    textBoxTrack_ = {};
    if (box.slider && textScrollMost_ > 0) {
        const Rect& thumb = box.thumbSource;
        textBoxTrack_ = box.track;
        textThumbHeight_ = thumb.height();
        const int32_t travel = std::max(textBoxTrack_.height() - thumb.height(), 0);
        const int32_t at = textBoxTrack_.top + int32_t(int64_t(travel) * textScroll_ / std::max(textScrollMost_, 1));
        blit(screen_, textBoxTrack_.left, at, *picture, thumb, screen_.bounds());
    }
}

size_t Engine::textFont() const {
    return has(Feature::textBoxFontFromSummary) ? boot_.normalFont : kTextFont;
}

// ── typefaces and typesetting ────────────────────────────────────────────

void Engine::setFont(const std::string& kind, Bytes file) {
    if (!typefaces_.set(kind, std::move(file))) log("the typeface given for " + kind + " could not be read");
}

void Engine::applyTextScale() {
    // (Game 18's library: each font marked to scale takes its written height times the text size, cut to a
    // whole number; the others keep theirs.)
    const double scale = double(settings_.fontScale) / 1000.0;
    bool changed = false;
    const auto rescale = [&](PanelFont& f) {
        const double height = f.scales ? double(int32_t(f.written * scale)) : f.written;
        changed = changed || height != f.height;
        f.height = height;
    };
    for (auto& entry : panelFonts_) rescale(entry.second);
    for (auto& entry : numberedFonts_) rescale(entry.second);
    if (changed && panels_.loaded()) panels_.fontsChanged();
}

Surface Engine::typesetText(const std::string& text, uint32_t font, int32_t width, int alignX, bool heavier, int32_t color) {
    const auto found = numberedFonts_.find(font);
    // (Game 17: every text it writes goes through its interface library's font, laid out as a
    // control's text is, its marks read and one line height for the whole text, the tallest face used so far. Games 16
    // and 18 the same, each with its own library's marks.)
    if (has(Feature::panelInterface) && !heavier && found != numberedFonts_.end() && panels_.loaded()) {
        ndui::Font f;
        f.name = "#" + std::to_string(font);
        f.alignX = alignX < 0 ? 0 : alignX > 0 ? 1 : 2;
        f.alignY = 3;
        f.wrap = true;
        uint32_t argb = 0xFFFFFFFFu;
        if (const auto c = panelColors_.find(uint32_t(color)); color >= 0 && c != panelColors_.end()) argb = c->second[0];
        return panels_.typeset(text, f, width, argb);
    }
    PanelFont face = found != numberedFonts_.end() ? found->second : PanelFont{"tahoma", 16};
    if (heavier && found != numberedFonts_.end()) {
        const auto weight = numberedFontWeights_.find(font);
        const bool bold = weight != numberedFontWeights_.end() && weight->second + 300 >= 700;
        const bool already = face.kind.size() > 5 && face.kind.compare(face.kind.size() - 5, 5, "-bold") == 0;
        if (bold && !already) face.kind += "-bold";
    }
    // (The game's marks are left out, but for a new line.)
    std::string plain;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '<') {
            const size_t close = text.find('>', i);
            if (close != std::string::npos) {
                if (text.compare(i, close - i + 1, "<n>") == 0) plain += '\n';
                i = close;
                continue;
            }
        }
        plain += text[i];
    }
    uint32_t white[4] = {255, 255, 255, 255};
    if (const auto c = panelColors_.find(uint32_t(color)); color >= 0 && c != panelColors_.end()) {
        const uint32_t argb = c->second[0];
        white[0] = (argb >> 24) & 0xFF;
        white[1] = (argb >> 16) & 0xFF;
        white[2] = (argb >> 8) & 0xFF;
        white[3] = argb & 0xFF;
    }
    const Rect wide{0, 0, std::max(width, 1), 100000};
    const int32_t height = std::max(1, int32_t(std::ceil(typefaces_.draw(nullptr, Rect{}, plain, face.kind, face.height, wide, alignX, -1, true, white))));
    Surface out(wide.width(), height, 0);
    typefaces_.draw(&out, out.bounds(), plain, face.kind, face.height, {0, 0, wide.width(), height}, alignX, -1, true, white);
    return out;
}

Surface Engine::typesetNamed(const std::string& text, const std::string& font, int32_t width, int32_t height, int alignX, uint32_t argb) {
    auto found = panelFonts_.end();
    for (auto it = panelFonts_.begin(); it != panelFonts_.end(); ++it) {
        if (lowerAscii(it->first) == lowerAscii(font)) found = it;
    }
    const PanelFont face = found != panelFonts_.end() ? found->second : PanelFont{"tahoma", 16};
    const uint32_t color[4] = {(argb >> 24) & 0xFF, (argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF};
    Surface out(std::max(width, 1), std::max(height, 1), 0);
    typefaces_.draw(&out, out.bounds(), text, face.kind, face.height, out.bounds(), alignX, 0, false, color);
    return out;
}

// ── autotext surfaces (game 6) ──────────────────────────────────────────

// (Game 6: the overlay (54) and the peephole (216) take the picture names USE_AUTOTEXT1 to 3
// as the surfaces 0 to 2 and USE_AUTOJOURNALn (the digits after the name) as n + 2; the names are the original's,
// placed by the packager. A surface is made by the first autotext panel that writes to it and kept for the game; see
// TextPanel for what is written.)
int Engine::autotextIndex(const std::string& name) {
    const std::string wanted = lowerAscii(name);
    int index = -1;
    for (int i = 0; i < 3 && index < 0; ++i) {
        const std::string plain = lowerAscii(placedText("autotext", "text" + std::to_string(i + 1)));
        if (!plain.empty() && wanted == plain) index = i;
    }
    const std::string journal = lowerAscii(placedText("autotext", "journal"));
    if (index < 0 && !journal.empty() && wanted.rfind(journal, 0) == 0) index = std::atoi(wanted.c_str() + journal.size()) + 2;
    // (Games 8 and 9: the list page name with n after it is the surface n + 2, as the
    // scroll panels name it for their peephole (TextScroll): the surface less 2, so -2 to 3 for surfaces 0 to 5.)
    const std::string listPage = lowerAscii(placedText("autotext", "listpage"));
    if (index < 0 && !listPage.empty() && wanted.rfind(listPage, 0) == 0) {
        const int n = std::atoi(wanted.c_str() + listPage.size());
        if (n >= -2 && n <= 3) index = n + 2;
    }
    return index;
}

int32_t Engine::autotextTextHeight(const std::string& name) {
    const int index = autotextIndex(name);
    if (!autotextPicture(name)) return -1;
    const auto at = autotextLastLine_.find(index);
    return at == autotextLastLine_.end() ? -1 : at->second;
}

// (Games 8 and 9: a mark in a list page's words is a tag whose first letter is 1 to 5, the rest passed over (so <10> is
// mark 1's), standing for the MARK chunk's picture of that number. The writer draws it where it stands and moves on by
// the mark's right less its left, edges in, and 3; at a line's end it goes back to the left edge. So a mark's run of
// words, up to the next mark, is wrapped with its first line short by that room and the rest the whole width. A run
// that ends with a break goes on with the next run on the next line. A mark's top is 3 above its line's.)
std::vector<Engine::MarkedLine> Engine::markedLines(size_t f, const std::string& words, int32_t width) const {
    std::vector<MarkedLine> out;
    if (boot_.entryMarks.empty() || !pointerPicture_) return out;
    const auto markAt = [&](size_t i, size_t& end) -> int {
        if (words[i] != '<' || i + 1 >= words.size() || words[i + 1] < '1' || words[i + 1] > '5') return -1;
        const size_t close = words.find('>', i + 1);
        const int mark = words[i + 1] - '1';
        if (close == std::string::npos || size_t(mark) >= boot_.entryMarks.size()) return -1;
        end = close + 1;
        return mark;
    };
    std::vector<std::pair<size_t, int>> runs{{0, -1}};  // (where each run's words begin, and its mark)
    std::vector<std::string> texts{std::string()};
    for (size_t c = 0; c < words.size(); ++c) {
        size_t end = 0;
        const int mark = markAt(c, end);
        if (mark < 0) {
            texts.back() += words[c];
            continue;
        }
        runs.emplace_back(c, mark);
        texts.emplace_back();
        c = end - 1;
    }
    if (runs.size() == 1) return out;
    for (size_t r = 0; r < runs.size(); ++r) {
        const std::string& text = texts[r];
        if (r == 0 && text.empty()) continue;
        const int mark = runs[r].second;
        // (The pen moves on by the mark's right less its left, edges in, and 3.)
        const int32_t room = mark >= 0 ? boot_.entryMarks[size_t(mark)].width() - 1 + 3 : 0;
        std::vector<std::string> lines = fonts_.wrap(f, text, width, room);
        for (size_t i = 0; i < lines.size(); ++i) out.push_back({lines[i], i == 0 ? mark : -1, runs[r].first});
    }
    return out;
}

// (Game 9: as the writer sets a list page down it notes, for each entry, the x and line where the entry begins (the top
// taken as 0 on the first line), the furthest x reached while writing it and the line where it stands as the entry
// ends; a list page's peephole makes its entries' places of these. Here the page is laid out as autotextPicture lays
// it out: lines by wrap, the first at the record's y and two widths of "o" down, each next one a step on.)
std::vector<Rect> Engine::autotextEntryRects(int index, const std::vector<std::string>& texts) {
    std::vector<Rect> out(texts.size());
    const std::string kept = keptTextOf("autotext surface " + std::to_string(index));
    if (kept.empty() || !fonts_.count()) return out;
    const std::string headLine = kept.substr(0, kept.find('\n'));
    std::istringstream head(headLine.substr(0, headLine.find('\x1d')));
    int32_t width = 0, height = 0, fill = 0, font = 0, x = 0, y = 0;
    head >> width >> height >> fill >> font >> x >> y;
    const size_t f = std::min<size_t>(size_t(std::max(font, 0)), fonts_.count() - 1);
    const int32_t o = fonts_.width(f, "o");
    std::string all;
    for (const std::string& t : texts) all += t;
    const int32_t left = x + o, wrapWidth = std::max(width - left, 16);
    // (Games 8 and 9: a page with entry marks is laid out as autotextPicture writes it: each entry from the line
    // where its run of lines begins to the line before the next run, as wide as its lines and its mark.)
    const std::vector<MarkedLine> marked = markedLines(f, all, wrapWidth);
    if (!marked.empty()) {
        std::vector<int32_t> tops(marked.size() + 1, y + 2 * o);
        for (size_t i = 0; i < marked.size(); ++i) {
            tops[i + 1] = tops[i] + (i + 1 < marked.size() ? fonts_.stepBefore(f, marked[i + 1].words) : fonts_.lineHeight(f, marked[i].words));
        }
        std::vector<size_t> runEnd(marked.size(), all.size());
        for (size_t k = marked.size(); k-- > 1;) {
            runEnd[k - 1] = marked[k].from != marked[k - 1].from ? marked[k].from : runEnd[k];
        }
        size_t start = 0;
        for (size_t i = 0; i < texts.size(); ++i) {
            const size_t end = start + texts[i].size();
            size_t first = marked.size(), last = 0;
            int32_t furthest = 0;
            for (size_t k = 0; k < marked.size(); ++k) {
                if (marked[k].from >= end || runEnd[k] <= start) continue;
                first = std::min(first, k);
                last = std::max(last, k);
                furthest = std::max(furthest, left + fonts_.width(f, marked[k].words));  // (a mark's room is in its line)
            }
            if (first < marked.size()) out[i] = Rect{left, first == 0 ? 0 : tops[first], furthest, tops[last + 1]};
            start = end;
        }
        return out;
    }
    const std::vector<std::string> lines = fonts_.wrap(f, all, wrapWidth);
    const auto lineTop = [&](size_t k) {
        int32_t at = y + 2 * o;
        for (size_t i = 0; i < k && i < lines.size(); ++i) {
            at += i + 1 < lines.size() ? fonts_.stepBefore(f, lines[i + 1]) : fonts_.lineHeight(f, lines[i]);
        }
        return at;
    };
    const auto endsWithBreak = [](const std::string& t) { return t.size() >= 3 && t.compare(t.size() - 3, 3, "<n>") == 0; };
    std::string before;
    for (size_t i = 0; i < texts.size(); ++i) {
        const std::vector<std::string> prefix = before.empty() ? std::vector<std::string>{} : fonts_.wrap(f, before, wrapWidth);
        size_t firstLine = 0;
        int32_t startX = left;
        if (!prefix.empty()) {
            if (endsWithBreak(before)) firstLine = prefix.size();
            else {
                firstLine = prefix.size() - 1;
                startX = left + fonts_.width(f, prefix.back());
            }
        }
        before += texts[i];
        const std::vector<std::string> upTo = fonts_.wrap(f, before, wrapWidth);
        const size_t lastLine = upTo.empty() ? 0 : upTo.size() - 1;
        const size_t endLine = endsWithBreak(texts[i]) ? upTo.size() : lastLine;
        int32_t furthest = 0;
        for (size_t k = firstLine; k <= lastLine && k < upTo.size(); ++k) furthest = std::max(furthest, left + fonts_.width(f, upTo[k]));
        out[i] = Rect{startX, firstLine == 0 ? 0 : lineTop(firstLine), furthest, lineTop(endLine)};
    }
    return out;
}

std::shared_ptr<const Surface> Engine::autotextPicture(const std::string& name) {
    const int index = autotextIndex(name);
    if (index < 0 || index > 22) return nullptr;
    const std::string kept = keptTextOf("autotext surface " + std::to_string(index));
    if (kept.empty()) return nullptr;
    auto& made = autotextMade_[index];
    if (made.second && made.first == kept) return made.second;
    // (Game 7: the writer's line position after it has written the page, kept per surface: the
    // top of the last line written; see autotextTextHeight.)
    int32_t& lastLine = autotextLastLine_[index];
    lastLine = -1;
    // The kept form: "width height fill font x y order", then (game 7) the latest record's pictures, each part after a
    // \x1d (the picture's name, then "line left top right bottom" each), a line break, then the entries, each
    // "key \x1f words", apart by \x1e.
    const size_t lineEnd = kept.find('\n');
    const std::string headLine = kept.substr(0, lineEnd);
    std::istringstream head(headLine.substr(0, headLine.find('\x1d')));
    int32_t width = 0, height = 0, fill = 0, font = 0, x = 0, y = 0, newestFirst = 0;
    head >> width >> height >> fill >> font >> x >> y >> newestFirst;
    if (width <= 0 || height <= 0) return nullptr;
    struct Inline {
        int32_t line = 0;
        Rect source;
    };
    std::string inlineImage;
    std::vector<Inline> inlines;
    for (size_t at = headLine.find('\x1d'); at != std::string::npos;) {
        const size_t end = headLine.find('\x1d', at + 1);
        const std::string part = headLine.substr(at + 1, end == std::string::npos ? std::string::npos : end - at - 1);
        if (inlineImage.empty()) {
            inlineImage = part;
        } else {
            std::istringstream p(part);
            Inline one;
            p >> one.line >> one.source.left >> one.source.top >> one.source.right >> one.source.bottom;
            inlines.push_back(one);
        }
        at = end;
    }
    std::vector<std::string> texts;
    const std::string entries = lineEnd == std::string::npos ? std::string() : kept.substr(lineEnd + 1);
    for (size_t at = 0; at < entries.size();) {
        size_t end = entries.find('\x1e', at);
        if (end == std::string::npos) end = entries.size();
        const std::string entry = entries.substr(at, end - at);
        const size_t split = entry.find('\x1f');
        texts.push_back(split == std::string::npos ? entry : entry.substr(split + 1));
        at = end + 1;
    }
    // (Games 6 and 7: a page is its entries' texts joined with nothing between, a new line
    // coming only from an entry's own text; oldest first, or (game 7's pages written newest first) last to first.)
    if (newestFirst) std::reverse(texts.begin(), texts.end());
    std::string words;
    for (const std::string& t : texts) words += t;
    std::shared_ptr<const Surface> inlinePicture;
    if (!inlines.empty() && resources_.has(inlineImage)) inlinePicture = resources_.image(inlineImage);
    // (Filled before each writing: the see-through green when the record's first word is 2, else black.)
    if (!fonts_.count()) {
        lastLine = y;
        made = {kept, std::make_shared<const Surface>(width, height, fill == 2 ? 0u : 0xFF000000u)};
        return made.second;
    }
    const size_t f = std::min<size_t>(size_t(std::max(font, 0)), fonts_.count() - 1);
    // (At the record's x and y moved in by the width of the font's letter "o" across and twice that down.)
    const int32_t o = fonts_.width(f, "o");
    // (Games 8 and 9: a list page with entry marks, see markedLines: each mark drawn at its line's head, three pixels
    // above the line's top, the line's words three pixels past it.)
    const std::vector<MarkedLine> marked = inlinePicture ? std::vector<MarkedLine>{} : markedLines(f, words, std::max(width - (x + o), 16));
    if (!marked.empty()) {
        Surface out(width, height, fill == 2 ? 0u : 0xFF000000u);
        int32_t at = y + 2 * o;
        for (size_t i = 0; i < marked.size(); ++i) {
            // (A marked line's words carry the shift past the mark.)
            const int32_t markTop = at - 3;
            if (marked[i].mark >= 0) blit(out, x + o, markTop, *pointerPicture_, boot_.entryMarks[size_t(marked[i].mark)], out.bounds());
            fonts_.draw(out, f, x + o, at, marked[i].words, out.bounds());
            lastLine = at;
            at += i + 1 < marked.size() ? fonts_.stepBefore(f, marked[i + 1].words) : fonts_.lineHeight(f, marked[i].words);
        }
        made = {kept, std::make_shared<const Surface>(std::move(out))};
        return made.second;
    }
    if (!inlinePicture) {
        Surface out(width, height, fill == 2 ? 0u : 0xFF000000u);
        int32_t used = 0;
        const Surface text = fonts_.render(f, words, width, height, x + o, y + 2 * o, used);
        blit(out, 0, 0, text, text.bounds(), out.bounds());
        const std::vector<std::string> written = fonts_.wrap(f, words, std::max(width - (x + o), 16));
        lastLine = written.empty() ? y + 2 * o : used - fonts_.lineHeight(f, written.back());
        made = {kept, std::make_shared<const Surface>(std::move(out))};
        return made.second;
    }
    // (Game 7: as the writer comes to a line that a picture names (from 0), the picture is
    // drawn at the line's left, one spacing below where that line would go (the first line's place being the record's
    // top), and the writing goes on below it by the picture's height less one and three spacings on the first line,
    // two on a later one; the surface is the taller for them. The spacing is the width of the current font's "o", the
    // record's font here (the 18 records with pictures change no font).)
    const std::vector<std::string> lines = fonts_.wrap(f, words, std::max(width - (x + o), 16));
    const int32_t spacing = o;
    const auto stepAfter = [&](size_t i) {
        return i + 1 < lines.size() ? fonts_.stepBefore(f, lines[i + 1]) : fonts_.lineHeight(f, lines[i]);
    };
    struct Placed {
        Rect source;
        int32_t top = 0;
    };
    std::vector<Placed> placed;
    std::vector<int32_t> lineTop(lines.size(), 0);
    int32_t at = y + 2 * o;
    for (size_t i = 0; i < lines.size(); ++i) {
        for (const Inline& p : inlines) {
            if (p.line != int32_t(i)) continue;
            if (i == 0) at = y;
            placed.push_back({p.source, at + spacing});
            at += std::max(p.source.height() - 1, 0) + (i == 0 ? 3 : 2) * spacing;
        }
        lineTop[i] = at;
        at += stepAfter(i);
    }
    Surface out(width, std::max(height, at + spacing), fill == 2 ? 0u : 0xFF000000u);
    for (const Placed& p : placed) {
        blit(out, x + o, p.top, *inlinePicture, p.source, out.bounds());
    }
    for (size_t i = 0; i < lines.size(); ++i) fonts_.draw(out, f, x + o, lineTop[i], lines[i], out.bounds());
    lastLine = lineTop.empty() ? y + 2 * o : lineTop.back();
    made = {kept, std::make_shared<const Surface>(std::move(out))};
    return made.second;
}

}  // namespace krol::game
